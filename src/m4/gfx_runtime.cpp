#include "gfx_runtime.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>

#include "path_gate.hpp"

namespace pocketnt::m4 {

namespace {

char lower_ascii(char c) {
  if (c >= 'A' && c <= 'Z') return static_cast<char>(c - 'A' + 'a');
  return c;
}

std::string lower_str(const std::string& s) {
  std::string out = s;
  for (char& c : out) c = lower_ascii(c);
  return out;
}

bool ends_with_json_ci(const std::string& path) {
  if (path.size() < 5) return false;
  std::string tail = lower_str(path.substr(path.size() - 5));
  return tail == ".json";
}

bool readable_nonempty_file(const std::string& path) {
  std::error_code ec;
  namespace fs = std::filesystem;
  if (!fs::is_regular_file(path, ec) || ec) return false;
  auto size = fs::file_size(path, ec);
  return !ec && size > 0;
}

std::vector<std::string> split_colon(const std::string& text) {
  std::vector<std::string> parts;
  size_t i = 0;
  while (i <= text.size()) {
    size_t sep = text.find(':', i);
    if (sep == std::string::npos) sep = text.size();
    if (sep > i) parts.push_back(text.substr(i, sep - i));
    if (sep == text.size()) break;
    i = sep + 1;
  }
  return parts;
}

}  // namespace

GfxDllSet scan_gfx_dlls(const std::string& system32_dir) {
  GfxDllSet set;
  namespace fs = std::filesystem;
  std::error_code ec;
  if (system32_dir.empty() || !fs::is_directory(system32_dir, ec) || ec) {
    return set;
  }
  fs::directory_iterator it(system32_dir,
                            fs::directory_options::skip_permission_denied, ec);
  if (ec) return set;
  for (const auto& entry : it) {
    std::error_code e;
    if (!entry.is_regular_file(e) || e) continue;
    std::string name = lower_str(entry.path().filename().string());
    if (name == "dxgi.dll") set.dxgi = true;
    else if (name == "d3d8.dll") set.d3d8 = true;
    else if (name == "d3d9.dll") set.d3d9 = true;
    else if (name == "d3d10core.dll") set.d3d10core = true;
    else if (name == "d3d11.dll") set.d3d11 = true;
    else if (name == "d3d12.dll") set.d3d12 = true;
  }
  set.dxvk_present =
      (set.dxgi && (set.d3d8 || set.d3d9 || set.d3d10core || set.d3d11)) ? 1 : 0;
  set.vkd3d_present = set.d3d12 ? 1 : 0;
  return set;
}

GfxRuntimeConfig build_gfx_runtime(const GfxDllSet& dlls, int safe_mode,
                                   uint64_t vram_cap_mb,
                                   int d3d9_frame_pacing_fps) {
  GfxRuntimeConfig cfg;
  cfg.dlls = dlls;
  cfg.dlls.dxvk_present =
      (dlls.dxgi && (dlls.d3d8 || dlls.d3d9 || dlls.d3d10core || dlls.d3d11))
          ? 1
          : 0;
  cfg.dlls.vkd3d_present = dlls.d3d12 ? 1 : 0;

  if (!safe_mode) {
    if (cfg.dlls.dxvk_present) {
      cfg.dxvk_hook = 1;
      cfg.dll_overrides = "d3d8,d3d9,d3d10core,d3d11,dxgi=n,b";
    }
    if (cfg.dlls.vkd3d_present) {
      cfg.vkd3d_hook = 1;
      if (!cfg.dll_overrides.empty()) cfg.dll_overrides += ";";
      cfg.dll_overrides += "d3d12=n,b";
    }
  }
  if (vram_cap_mb > 0) {
    char buf[192];
    std::snprintf(buf, sizeof(buf),
                  "dxgi.maxDeviceMemory = %llu; d3d9.maxFrameRate = %d",
                  static_cast<unsigned long long>(vram_cap_mb),
                  d3d9_frame_pacing_fps > 0 ? d3d9_frame_pacing_fps : 60);
    cfg.dxvk_config = buf;
  }
  return cfg;
}

bool icd_path_allowed(const std::string& path) {
  if (!ends_with_json_ci(path)) return false;
  return pocketnt::path_gate::is_safe_absolute_path(path.c_str());
}

IcdProbeResult discover_vulkan_icd(
    const std::vector<std::string>& explicit_dirs,
    const char* env_icd_filenames, const char* env_driver_files) {
  IcdProbeResult res;
  const char* env = nullptr;
  if (env_icd_filenames && env_icd_filenames[0]) env = env_icd_filenames;
  else if (env_driver_files && env_driver_files[0]) env = env_driver_files;

  if (env) {
    std::string env_text(env);
    for (const auto& item : split_colon(env_text)) {
      res.candidates.push_back(item);
      if (icd_path_allowed(item) && readable_nonempty_file(item)) {
        res.valid.push_back(item);
      } else {
        res.invalid.push_back(item);
      }
    }
    if (!res.valid.empty()) {
      res.found = 1;
      res.path = res.valid.front();
      res.env_value = res.invalid.empty() ? env_text : res.valid.front();
      return res;
    }
  }

  namespace fs = std::filesystem;
  for (const auto& dir : explicit_dirs) {
    if (dir.empty()) continue;
    if (!pocketnt::path_gate::is_safe_absolute_path(dir.c_str())) {
      res.invalid.push_back(dir);
      continue;
    }
    std::error_code ec;
    if (!fs::is_directory(dir, ec) || ec) {
      res.invalid.push_back(dir);
      continue;
    }
    std::vector<std::string> jsons;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied,
                              ec);
    if (ec) {
      res.invalid.push_back(dir);
      continue;
    }
    for (const auto& entry : it) {
      std::string name = entry.path().filename().string();
      if (ends_with_json_ci(name)) jsons.push_back(entry.path().string());
    }
    std::sort(jsons.begin(), jsons.end());
    for (const auto& file : jsons) {
      res.candidates.push_back(file);
      if (icd_path_allowed(file) && readable_nonempty_file(file)) {
        res.valid.push_back(file);
        if (!res.found) {
          res.found = 1;
          res.path = file;
          res.env_value = file;
        }
      } else {
        res.invalid.push_back(file);
      }
    }
    if (res.found) return res;
  }
  return res;
}

}  // namespace pocketnt::m4
