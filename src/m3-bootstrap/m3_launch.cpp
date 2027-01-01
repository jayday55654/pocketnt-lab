#include "m3_launch.h"
#include "m3_bootstrap.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

bool join_path(const std::string& a, const std::string& b, std::string* out) {
  if (a.empty() || b.empty()) return false;
  std::string s = a;
  if (s.back() != '/') s.push_back('/');
  s += b;
  if (s.size() >= POCKETNT_M3_LAUNCH_PATH_MAX) return false;
  *out = s;
  return true;
}

void copy_text(char* dst, size_t cap, const std::string& src) {
  if (!dst || cap == 0) return;
  std::snprintf(dst, cap, "%s", src.c_str());
}

bool is_regular_file(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool is_dir_path(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool is_executable_file(const std::string& path) {
  return is_regular_file(path) && access(path.c_str(), X_OK) == 0;
}

std::string trim(const std::string& in) {
  size_t b = 0, e = in.size();
  while (b < e && (in[b] == ' ' || in[b] == '\t' || in[b] == '\r')) ++b;
  while (e > b && (in[e - 1] == ' ' || in[e - 1] == '\t' || in[e - 1] == '\r')) {
    --e;
  }
  return in.substr(b, e - b);
}

std::string lower(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

bool ends_with_exe(const std::string& path) {
  std::string low = lower(path);
  return low.size() > 4 && low.compare(low.size() - 4, 4, ".exe") == 0;
}

/* Strict Wow64 registry validation: both keys present, exact defaults
 * box64ec.dll / wowbox64.dll, no HODLL64, no HODLL alias in the key. */
bool validate_registry(const std::string& path, std::string* why) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    *why = "registry file missing";
    return false;
  }
  struct stat st {};
  if (fstat(fileno(f), &st) != 0 || !S_ISREG(st.st_mode)) {
    std::fclose(f);
    *why = "registry file is not a regular file";
    return false;
  }
  if (st.st_size <= 0 || st.st_size > 65536) {
    std::fclose(f);
    *why = "unexpected registry file size";
    return false;
  }
  std::string data(static_cast<size_t>(st.st_size), '\0');
  size_t got = std::fread(&data[0], 1, data.size(), f);
  std::fclose(f);
  if (got != data.size()) {
    *why = "short registry read";
    return false;
  }
  if (data.find('\0') != std::string::npos) {
    *why = "registry file contains NUL bytes";
    return false;
  }
  if (data.find("HODLL64") != std::string::npos) {
    *why = "registry must not contain HODLL64";
    return false;
  }
  bool amd64_key = false, x86_key = false;
  bool amd64_value = false, x86_value = false;
  int section = 0;
  size_t pos = 0;
  while (pos <= data.size()) {
    size_t nl = data.find('\n', pos);
    if (nl == std::string::npos) nl = data.size();
    std::string line = trim(data.substr(pos, nl - pos));
    if (!line.empty()) {
      if (line.front() == '[' && line.back() == ']') {
        std::string low = lower(line);
        if (low ==
            "[hkey_local_machine\\software\\microsoft\\wow64\\amd64]") {
          section = 1;
          amd64_key = true;
        } else if (low ==
                   "[hkey_local_machine\\software\\microsoft\\wow64\\x86]") {
          section = 2;
          x86_key = true;
        } else {
          section = 0;
        }
      } else if (section == 1) {
        if (line == "@=\"box64ec.dll\"") amd64_value = true;
        if (lower(line).find("hodll") != std::string::npos) {
          *why = "unexpected HODLL override in Wow64\\amd64";
          return false;
        }
      } else if (section == 2) {
        if (line == "@=\"wowbox64.dll\"") x86_value = true;
        if (lower(line).find("hodll") != std::string::npos) {
          *why = "unexpected HODLL override in Wow64\\x86";
          return false;
        }
      }
    }
    if (nl == data.size()) break;
    pos = nl + 1;
  }
  if (!amd64_key || !x86_key) {
    *why = "missing Wow64 amd64/x86 key";
    return false;
  }
  if (!amd64_value || !x86_value) {
    *why = "Wow64 defaults must be box64ec.dll and wowbox64.dll";
    return false;
  }
  return true;
}

int fail(PocketntM3LaunchPlan* out, int rc, const char* message) {
  if (out) {
    std::snprintf(out->error, sizeof(out->error), "%s", message);
    out->ready = 0;
    out->execution_allowed = 0;
  }
  return rc;
}

}  // namespace

int pocketnt_m3_launch_plan_build(const char* data_dir, const char* exe_path,
                                  long host_page_bytes,
                                  PocketntM3LaunchPlan* out) {
  if (!out) return POCKETNT_M3_LAUNCH_ERR_ARG;
  std::memset(out, 0, sizeof(*out));
  out->host_page_bytes = host_page_bytes;
  out->named_pipe_flags = POCKETNT_M3_NAMED_PIPE_FLAGS;
  out->socket_dir_mode = 0700;
  out->pipe_permissions_ok = 1;
  out->no_hodll64 = 1;
  std::snprintf(out->pipe_flags_env, sizeof(out->pipe_flags_env), "0x%08x",
                out->named_pipe_flags);
  if (!data_dir || !data_dir[0]) {
    return fail(out, POCKETNT_M3_LAUNCH_ERR_ARG, "missing data_dir");
  }
  if (host_page_bytes != 4096 && host_page_bytes != 16384) {
    return fail(out, POCKETNT_M3_LAUNCH_ERR_ARG,
                "host page size must be 4096 or 16384");
  }
  if (!pocketnt_m3_path_is_app_private(nullptr, data_dir)) {
    return fail(out, POCKETNT_M3_LAUNCH_ERR_BLOCKED_PATH,
                "data_dir is not app-private");
  }
  copy_text(out->data_dir, sizeof(out->data_dir), data_dir);
  if (exe_path && exe_path[0]) {
    if (!pocketnt_m3_path_is_app_private(data_dir, exe_path)) {
      return fail(out, POCKETNT_M3_LAUNCH_ERR_BLOCKED_PATH,
                  "exe path must stay inside app-private storage");
    }
    if (!ends_with_exe(exe_path)) {
      return fail(out, POCKETNT_M3_LAUNCH_MISSING_EXE,
                  "launch target must be a .exe file");
    }
    copy_text(out->exe_path, sizeof(out->exe_path), exe_path);
  }

  const std::string root(data_dir);
  std::string bundle, runtime, prefix, wine, wineserver, preloader, reg;
  std::string tmp, run;
  if (!join_path(root, "m3-bundle", &bundle) ||
      !join_path(bundle, "proton-11.0-3-arm64ec.wcp", &wine) ||
      !join_path(root, "m3/runtime", &runtime) ||
      !join_path(root, "m3/prefix", &prefix) ||
      !join_path(root, "m3/tmp", &tmp) || !join_path(root, "m3/run", &run) ||
      !join_path(prefix, "m3-box64-wow64.reg", &reg)) {
    return fail(out, POCKETNT_M3_LAUNCH_ERR_ARG, "launch path is too long");
  }
  copy_text(out->bundle_dir, sizeof(out->bundle_dir), bundle);
  copy_text(out->runtime_dir, sizeof(out->runtime_dir), runtime);
  copy_text(out->prefix_dir, sizeof(out->prefix_dir), prefix);
  copy_text(out->prefix_reg_path, sizeof(out->prefix_reg_path), reg);
  copy_text(out->tmp_dir, sizeof(out->tmp_dir), tmp);
  copy_text(out->run_dir, sizeof(out->run_dir), run);
  copy_text(out->wineprefix, sizeof(out->wineprefix), prefix);
  out->bundle_present = is_regular_file(wine) ? 1 : 0;
  out->runtime_present = is_dir_path(runtime) ? 1 : 0;
  out->prefix_present = is_dir_path(prefix) ? 1 : 0;

  if (!out->bundle_present) {
    std::snprintf(out->status, sizeof(out->status),
                  "M3 BUNDLE MISSING - STAGE BUNDLE IN APP-PRIVATE STORAGE");
    return fail(out, POCKETNT_M3_LAUNCH_MISSING_BUNDLE,
                "proton-11.0-3-arm64ec.wcp not present in app-private bundle");
  }
  if (!out->runtime_present) {
    std::snprintf(out->status, sizeof(out->status),
                  "M3 RUNTIME MISSING - RUN M3 BOOTSTRAP");
    return fail(out, POCKETNT_M3_LAUNCH_MISSING_RUNTIME,
                "m3/runtime missing; run the M3 bootstrap");
  }
  if (!join_path(runtime, "bin/wine", &wine) ||
      !join_path(runtime, "bin/wineserver", &wineserver) ||
      !join_path(runtime, "lib/wine/aarch64-unix/wine-preloader", &preloader)) {
    return fail(out, POCKETNT_M3_LAUNCH_ERR_ARG, "runtime path is too long");
  }
  copy_text(out->wine_path, sizeof(out->wine_path), wine);
  copy_text(out->wineserver_path, sizeof(out->wineserver_path), wineserver);
  copy_text(out->preloader_path, sizeof(out->preloader_path), preloader);
  copy_text(out->wineserver_env, sizeof(out->wineserver_env), wineserver);
  copy_text(out->wineloader_env, sizeof(out->wineloader_env), wine);
  if (!is_executable_file(wine) || !is_executable_file(wineserver)) {
    std::snprintf(out->status, sizeof(out->status),
                  "M3 RUNTIME INCOMPLETE - WINE/WINESERVER MISSING");
    return fail(out, POCKETNT_M3_LAUNCH_MISSING_WINE,
                "runtime bin/wine or bin/wineserver missing/not executable");
  }
  if (is_regular_file(preloader) && host_page_bytes == 16384 &&
      pocketnt_m3_elf_is_16k(preloader.c_str(), nullptr) != 1) {
    std::snprintf(out->status, sizeof(out->status),
                  "M3 PRELOADER 4 KB - REPLACE WITH 16 KB OR BYPASS");
    return fail(out, POCKETNT_M3_LAUNCH_BAD_PRELOADER,
                "16 KB host requires 16 KB wine-preloader or bypass");
  }
  if (!out->prefix_present) {
    std::snprintf(out->status, sizeof(out->status),
                  "M3 PREFIX MISSING - RUN M3 BOOTSTRAP");
    return fail(out, POCKETNT_M3_LAUNCH_MISSING_PREFIX,
                "m3/prefix missing; run the M3 bootstrap");
  }
  std::string why;
  out->registry_valid = validate_registry(reg, &why) ? 1 : 0;
  if (!out->registry_valid) {
    out->no_hodll64 = 0;
    std::snprintf(out->status, sizeof(out->status),
                  "M3 REGISTRY INVALID: %s", why.c_str());
    return fail(out, POCKETNT_M3_LAUNCH_BAD_REGISTRY, why.c_str());
  }
  if (exe_path && exe_path[0] && !is_regular_file(exe_path)) {
    std::snprintf(out->status, sizeof(out->status),
                  "M3 EXE TARGET MISSING");
    return fail(out, POCKETNT_M3_LAUNCH_MISSING_EXE,
                "app-private .exe target is missing");
  }

  out->ready = 1;
  out->execution_allowed = 0;
  std::snprintf(
      out->status, sizeof(out->status),
      "LAUNCH PLAN READY - M3 BLOCKED UNTIL REAL ARM64 .EXE STDOUT");
  out->error[0] = '\0';
  return POCKETNT_M3_LAUNCH_OK;
}

const char* pocketnt_m3_launch_result_text(int rc) {
  switch (rc) {
    case POCKETNT_M3_LAUNCH_OK: return "ready (M3 still blocked on device)";
    case POCKETNT_M3_LAUNCH_ERR_ARG: return "bad argument";
    case POCKETNT_M3_LAUNCH_ERR_BLOCKED_PATH: return "blocked path";
    case POCKETNT_M3_LAUNCH_MISSING_BUNDLE: return "bundle missing";
    case POCKETNT_M3_LAUNCH_MISSING_RUNTIME: return "runtime missing";
    case POCKETNT_M3_LAUNCH_MISSING_PREFIX: return "prefix missing";
    case POCKETNT_M3_LAUNCH_MISSING_WINE: return "wine/wineserver missing";
    case POCKETNT_M3_LAUNCH_BAD_REGISTRY: return "Wow64 registry invalid";
    case POCKETNT_M3_LAUNCH_MISSING_EXE: return "exe target missing";
    case POCKETNT_M3_LAUNCH_BAD_PRELOADER: return "wine-preloader not 16 KB";
  }
  return "unknown";
}
