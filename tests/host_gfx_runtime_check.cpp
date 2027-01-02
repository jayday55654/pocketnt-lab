#include "gfx_runtime.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using pocketnt::m4::GfxDllSet;
using pocketnt::m4::GfxRuntimeConfig;
using pocketnt::m4::IcdProbeResult;

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

void write_file(const std::string& path, const std::string& data) {
  std::filesystem::create_directories(
      std::filesystem::path(path).parent_path());
  std::ofstream out(path, std::ios::binary);
  out << data;
}

bool contains(const std::string& hay, const char* needle) {
  return hay.find(needle) != std::string::npos;
}

}  // namespace

int main() {
  namespace fs = std::filesystem;
  char tmpl[] = "/tmp/pocketnt-gfx-runtime-XXXXXX";
  char* made = mkdtemp(tmpl);
  if (!made) {
    std::perror("mkdtemp");
    return 2;
  }
  std::string root(made);
  std::string sys32 = root + "/prefix/drive_c/windows/system32";
  fs::create_directories(sys32);

  // --- DLL scan ---
  GfxDllSet empty = pocketnt::m4::scan_gfx_dlls(sys32);
  check(!empty.dxgi && !empty.d3d11 && !empty.d3d12 &&
            empty.dxvk_present == 0 && empty.vkd3d_present == 0,
        "empty system32 finds no DXVK/VKD3D DLLs");
  GfxDllSet missing = pocketnt::m4::scan_gfx_dlls(root + "/nope");
  check(missing.dxvk_present == 0 && missing.vkd3d_present == 0,
        "missing system32 returns an empty DLL set");

  write_file(sys32 + "/dxgi.dll", "MZ");
  write_file(sys32 + "/D3D9.DLL", "MZ");
  check([&] {
    GfxDllSet s = pocketnt::m4::scan_gfx_dlls(sys32);
    return s.dxgi && s.d3d9 && s.dxvk_present == 1 && s.vkd3d_present == 0;
  }(),
        "scan finds DXVK DLLs case-insensitively (dxgi + d3d9)");

  GfxRuntimeConfig cfg = pocketnt::m4::build_gfx_runtime(
      empty, 0, 2048, 30);
  check(cfg.dxvk_hook == 0 && cfg.vkd3d_hook == 0 &&
            cfg.dll_overrides.empty() &&
            cfg.dxvk_config ==
                "dxgi.maxDeviceMemory = 2048; d3d9.maxFrameRate = 30",
        "no DLLs leaves hooks and overrides off but keeps DXVK caps config");

  GfxDllSet full;
  full.dxgi = full.d3d9 = full.d3d11 = full.d3d12 = true;
  cfg = pocketnt::m4::build_gfx_runtime(full, 0, 4096, 60);
  check(cfg.dlls.dxvk_present == 1 && cfg.dlls.vkd3d_present == 1 &&
            cfg.dxvk_hook == 1 && cfg.vkd3d_hook == 1,
        "DXVK and VKD3D-Proton DLLs enable both hooks");
  check(cfg.dll_overrides ==
            "d3d8,d3d9,d3d10core,d3d11,dxgi=n,b;d3d12=n,b",
        "WINEDLLOVERRIDES covers DXVK d3d8-11/dxgi and VKD3D d3d12");
  check(contains(cfg.dxvk_config, "dxgi.maxDeviceMemory = 4096") &&
            contains(cfg.dxvk_config, "d3d9.maxFrameRate = 60"),
        "DXVK_CONFIG carries VRAM cap and frame pacing");

  GfxRuntimeConfig safe = pocketnt::m4::build_gfx_runtime(full, 1, 4096, 60);
  check(safe.dxvk_hook == 0 && safe.vkd3d_hook == 0 &&
            safe.dll_overrides.empty(),
        "Safe Mode disables DXVK/VKD3D hooks and overrides");

  GfxDllSet vkd3d_only;
  vkd3d_only.d3d12 = true;
  GfxRuntimeConfig vkcfg = pocketnt::m4::build_gfx_runtime(vkd3d_only, 0, 0, 0);
  check(vkcfg.dlls.dxvk_present == 0 && vkcfg.dlls.vkd3d_present == 1 &&
            vkcfg.dxvk_hook == 0 && vkcfg.vkd3d_hook == 1 &&
            vkcfg.dll_overrides == "d3d12=n,b" && vkcfg.dxvk_config.empty(),
        "VKD3D-Proton alone overrides only d3d12 and no caps config");

  GfxDllSet dxvk_partial;
  dxvk_partial.dxgi = true;
  dxvk_partial.d3d12 = true;
  GfxRuntimeConfig partial =
      pocketnt::m4::build_gfx_runtime(dxvk_partial, 0, 0, 0);
  check(partial.dlls.dxvk_present == 0 && partial.dlls.vkd3d_present == 1 &&
            partial.dll_overrides == "d3d12=n,b",
        "dxgi without a D3D8-11 DLL does not enable DXVK");

  GfxRuntimeConfig defpace = pocketnt::m4::build_gfx_runtime(full, 0, 1024, 0);
  check(contains(defpace.dxvk_config, "d3d9.maxFrameRate = 60"),
        "zero D3D9 frame pacing falls back to 60");

  // --- Vulkan ICD discovery ---
  check(pocketnt::m4::icd_path_allowed("/vendor/etc/vulkan/icd.d/x.json") &&
            !pocketnt::m4::icd_path_allowed("/sdcard/x.json") &&
            !pocketnt::m4::icd_path_allowed("/storage/emulated/0/x.json") &&
            !pocketnt::m4::icd_path_allowed("relative/x.json") &&
            !pocketnt::m4::icd_path_allowed("/vendor/../etc/x.json") &&
            !pocketnt::m4::icd_path_allowed("/vendor/etc/x.txt"),
        "ICD path policy rejects shared storage, relative paths, traversal, and non-JSON");

  std::string icd1 = root + "/icd.d";
  write_file(icd1 + "/a.json", "{}");
  write_file(icd1 + "/b.json", "");
  write_file(icd1 + "/notes.txt", "x");
  fs::create_directories(icd1 + "/c.json");

  IcdProbeResult r = pocketnt::m4::discover_vulkan_icd({icd1}, nullptr, nullptr);
  check(r.found == 1 && r.path == icd1 + "/a.json" &&
            r.env_value == icd1 + "/a.json",
        "ICD discovery scans a directory for the first readable non-empty JSON");
  check(r.candidates.size() == 3 && r.valid.size() == 1 &&
            r.invalid.size() == 2,
        "ICD discovery records valid and invalid candidates");
  check(std::find(r.valid.begin(), r.valid.end(), icd1 + "/a.json") !=
            r.valid.end() &&
            std::find(r.invalid.begin(), r.invalid.end(), icd1 + "/b.json") !=
                r.invalid.end(),
        "ICD discovery separates empty and non-file JSON entries");

  std::string icd2 = root + "/more.d";
  write_file(icd2 + "/z.json", "{\"ICD\":{}}");
  IcdProbeResult scan2 = pocketnt::m4::discover_vulkan_icd(
      {root + "/empty.d", icd2}, nullptr, nullptr);
  check(scan2.found == 1 && scan2.path == icd2 + "/z.json",
        "ICD discovery skips missing dirs and finds a later directory");

  std::string env = icd1 + "/b.json:" + icd2 + "/z.json";
  IcdProbeResult envr = pocketnt::m4::discover_vulkan_icd(
      {}, env.c_str(), nullptr);
  check(envr.found == 1 && envr.path == icd2 + "/z.json" &&
            envr.valid.size() == 1 && envr.invalid.size() == 1 &&
            envr.env_value == icd2 + "/z.json",
        "ICD env skips an invalid entry and uses the valid one");

  std::string both = icd1 + "/a.json:" + icd2 + "/z.json";
  IcdProbeResult bothr = pocketnt::m4::discover_vulkan_icd(
      {}, nullptr, both.c_str());
  check(bothr.found == 1 && bothr.valid.size() == 2 &&
            bothr.invalid.empty() && bothr.env_value == both,
        "VK_DRIVER_FILES is accepted when VK_ICD_FILENAMES is unset and both entries are valid");

  std::string bad_env = "/sdcard/evil.json";
  IcdProbeResult fallback = pocketnt::m4::discover_vulkan_icd(
      {icd1}, bad_env.c_str(), nullptr);
  check(fallback.found == 1 && fallback.path == icd1 + "/a.json" &&
            fallback.invalid.size() == 3,
        "invalid shared-storage env entry falls back to directory scan");
  check(std::find(fallback.invalid.begin(), fallback.invalid.end(),
                  "/sdcard/evil.json") != fallback.invalid.end(),
        "shared-storage ICD env entry is recorded as invalid");

  IcdProbeResult blocked = pocketnt::m4::discover_vulkan_icd(
      {"/sdcard/vulkan/icd.d"}, nullptr, nullptr);
  check(blocked.found == 0 && blocked.path.empty() &&
            blocked.invalid.size() == 1,
        "shared-storage ICD directory is rejected");

  IcdProbeResult none = pocketnt::m4::discover_vulkan_icd(
      {root + "/empty.d"}, nullptr, nullptr);
  check(none.found == 0 && none.path.empty() && none.env_value.empty(),
        "no ICD files reports not found");

  std::error_code ec;
  fs::remove_all(root, ec);
  std::printf("gfx_runtime_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
