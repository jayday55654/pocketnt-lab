#include "m3_launch.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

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
bool contains(const char* hay, const char* needle) {
  return hay && needle && std::strstr(hay, needle) != nullptr;
}
void write_file(const std::string& path, const std::string& data,
                bool executable = false) {
  std::filesystem::create_directories(
      std::filesystem::path(path).parent_path());
  std::ofstream out(path, std::ios::binary);
  out << data;
  out.close();
  if (executable) {
    std::filesystem::permissions(
        path,
        std::filesystem::perms::owner_read |
            std::filesystem::perms::owner_write |
            std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace);
  }
}
const char* kValidReg =
    "Windows Registry Editor Version 5.00\n"
    "\n"
    "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\n"
    "@=\"box64ec.dll\"\n"
    "\n"
    "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\n"
    "@=\"wowbox64.dll\"\n";
}  // namespace

int main() {
  namespace fs = std::filesystem;
  char tmpl[] = "/tmp/pocketnt-m3-launch-XXXXXX";
  char* made = mkdtemp(tmpl);
  if (!made) {
    std::perror("mkdtemp");
    return 2;
  }
  std::string root(made);
  std::string data = root + "/data";
  fs::create_directories(data);

  PocketntM3LaunchPlan plan{};
  // Argument and app-private path enforcement.
  check(pocketnt_m3_launch_plan_build(nullptr, nullptr, 4096, &plan) ==
            POCKETNT_M3_LAUNCH_ERR_ARG,
        "null data_dir rejected");
  check(pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 8192, &plan) ==
            POCKETNT_M3_LAUNCH_ERR_ARG,
        "unsupported host page rejected");
  check(pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 4096, nullptr) ==
            POCKETNT_M3_LAUNCH_ERR_ARG,
        "null plan rejected");
  check(pocketnt_m3_launch_plan_build("/sdcard/data", nullptr, 4096, &plan) ==
            POCKETNT_M3_LAUNCH_ERR_BLOCKED_PATH,
        "shared-storage data_dir blocked");
  check(pocketnt_m3_launch_plan_build("data", nullptr, 4096, &plan) ==
            POCKETNT_M3_LAUNCH_ERR_BLOCKED_PATH,
        "relative data_dir blocked");

  // Named-pipe and socket permission constants are always set.
  int rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_MISSING_BUNDLE, "empty dir missing bundle");
  check(plan.ready == 0 && plan.execution_allowed == 0,
        "never ready or executable on missing bundle");
  check(plan.bundle_present == 0 && plan.runtime_present == 0,
        "presence flags false");
  check(plan.named_pipe_flags == POCKETNT_M3_NAMED_PIPE_FLAGS &&
            plan.named_pipe_flags == 0x0008000Bu,
        "named pipe flags duplex+reject-remote+first-instance");
  check(std::strcmp(plan.pipe_flags_env, "0x0008000b") == 0,
        "pipe flags env string");
  check(plan.socket_dir_mode == 0700 && plan.pipe_permissions_ok == 1,
        "socket dir mode 0700");
  check(plan.no_hodll64 == 1, "no_hodll64 default");
  check(contains(plan.status, "M3 BUNDLE MISSING"), "missing bundle status");
  check(contains(plan.execution_allowed ? "1" : "0", "0"),
        "execution_allowed always zero");

  // Add bundle only.
  write_file(data + "/m3-bundle/proton-11.0-3-arm64ec.wcp", "synthetic");
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_MISSING_RUNTIME, "bundle only missing runtime");
  check(plan.bundle_present == 1 && plan.runtime_present == 0,
        "bundle present runtime missing");
  check(contains(plan.status, "M3 RUNTIME MISSING"), "runtime missing status");

  // Runtime with wine + wineserver + 4 KB preloader on a 16 KB host.
  write_file(data + "/m3/runtime/bin/wine", "#!/bin/sh\n", true);
  write_file(data + "/m3/runtime/bin/wineserver", "#!/bin/sh\n", true);
  write_file(data + "/m3/runtime/lib/wine/aarch64-unix/wine-preloader",
             "not-an-elf", false);
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_BAD_PRELOADER,
        "16 KB host rejects non-16 KB preloader");
  check(contains(plan.status, "M3 PRELOADER 4 KB"),
        "bad preloader status");
  // Same runtime is allowed on a 4 KB host, reaching the prefix check.
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 4096, &plan);
  check(rc == POCKETNT_M3_LAUNCH_MISSING_PREFIX,
        "4 KB host gets to missing prefix");
  check(plan.runtime_present == 1 && plan.prefix_present == 0,
        "runtime present prefix missing");
  check(std::strcmp(plan.wine_path, (data + "/m3/runtime/bin/wine").c_str()) ==
            0 &&
            std::strcmp(plan.wineserver_path,
                        (data + "/m3/runtime/bin/wineserver").c_str()) == 0,
        "wine/wineserver paths app-private");
  check(std::strcmp(plan.wineserver_env,
                    (data + "/m3/runtime/bin/wineserver").c_str()) == 0 &&
            std::strcmp(plan.wineloader_env,
                        (data + "/m3/runtime/bin/wine").c_str()) == 0,
        "wineserver/wineloader env paths");
  check(std::strcmp(plan.run_dir, (data + "/m3/run").c_str()) == 0 &&
            std::strcmp(plan.wineprefix, (data + "/m3/prefix").c_str()) == 0,
        "run dir and prefix env");
  check(std::strcmp(plan.preloader_path,
                    (data + "/m3/runtime/lib/wine/aarch64-unix/wine-preloader")
                        .c_str()) == 0,
        "preloader path");
  // Delete the 4k preloader (Wine PIE bypass) => no preloader check.
  fs::remove(data + "/m3/runtime/lib/wine/aarch64-unix/wine-preloader");
  // Missing wine/wineserver is reported as incomplete runtime.
  fs::remove(data + "/m3/runtime/bin/wine");
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_MISSING_WINE, "missing wine executable");
  write_file(data + "/m3/runtime/bin/wine", "#!/bin/sh\n", true);

  // Prefix exists but registry missing/invalid.
  fs::create_directories(data + "/m3/prefix");
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_BAD_REGISTRY,
        "prefix without registry rejected");
  check(plan.prefix_present == 1 && plan.registry_valid == 0,
        "prefix present registry invalid");
  check(contains(plan.status, "M3 REGISTRY INVALID"),
        "invalid registry status");
  // Registry with HODLL64 must fail.
  const std::string reg_path = data + "/m3/prefix/m3-box64-wow64.reg";
  write_file(reg_path,
             "Windows Registry Editor Version 5.00\n"
             "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\n"
             "@=\"HODLL64\"\n"
             "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\n"
             "@=\"wowbox64.dll\"\n");
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_BAD_REGISTRY, "HODLL64 registry rejected");
  check(contains(plan.error, "HODLL64"), "HODLL64 error text");
  check(plan.no_hodll64 == 0, "HODLL64 flag cleared");
  // Registry with wrong default DLL (FEX name) must fail.
  write_file(reg_path,
             "Windows Registry Editor Version 5.00\n"
             "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\n"
             "@=\"libarm64ecfex.dll\"\n"
             "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\n"
             "@=\"wowbox64.dll\"\n");
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_BAD_REGISTRY,
        "wrong Wow64 default rejected");
  // Registry with both keys but missing x86 key must fail.
  write_file(reg_path,
             "Windows Registry Editor Version 5.00\n"
             "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\n"
             "@=\"box64ec.dll\"\n");
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_BAD_REGISTRY, "missing x86 key rejected");

  // Valid registry => plan ready, execution still not allowed.
  write_file(reg_path, kValidReg);
  rc = pocketnt_m3_launch_plan_build(data.c_str(), nullptr, 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_OK, "valid plan ready");
  check(plan.ready == 1 && plan.execution_allowed == 0,
        "ready plan still execution_allowed=0");
  check(plan.registry_valid == 1 && plan.no_hodll64 == 1,
        "valid registry and no HODLL64");
  check(plan.bundle_present == 1 && plan.runtime_present == 1 &&
            plan.prefix_present == 1,
        "all presence flags true");
  check(std::strcmp(plan.prefix_reg_path,
                    (data + "/m3/prefix/m3-box64-wow64.reg").c_str()) == 0,
        "registry path in prefix");
  check(contains(plan.status, "LAUNCH PLAN READY - M3 BLOCKED"),
        "ready status keeps M3 blocked");
  check(std::strcmp(pocketnt_m3_launch_result_text(rc),
                    "ready (M3 still blocked on device)") == 0,
        "ready result text");
  check(std::strcmp(pocketnt_m3_launch_result_text(
                        POCKETNT_M3_LAUNCH_BAD_REGISTRY),
                    "Wow64 registry invalid") == 0,
        "bad registry result text");
  check(std::strcmp(pocketnt_m3_launch_result_text(
                        POCKETNT_M3_LAUNCH_BAD_PRELOADER),
                    "wine-preloader not 16 KB") == 0,
        "bad preloader result text");

  // Optional exe target must be app-private and .exe.
  rc = pocketnt_m3_launch_plan_build(data.c_str(), "/tmp/outside.exe", 16384,
                                     &plan);
  check(rc == POCKETNT_M3_LAUNCH_ERR_BLOCKED_PATH,
        "outside exe path blocked");
  rc = pocketnt_m3_launch_plan_build(data.c_str(),
                                     (data + "/drive_c/game.dll").c_str(),
                                     16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_MISSING_EXE, "non-exe target rejected");
  std::string exe = data + "/drive_c/game.exe";
  rc = pocketnt_m3_launch_plan_build(data.c_str(), exe.c_str(), 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_MISSING_EXE,
        "missing app-private exe reported");
  check(contains(plan.status, "M3 EXE TARGET MISSING"),
        "missing exe status");
  write_file(exe, "MZ-synthetic");
  rc = pocketnt_m3_launch_plan_build(data.c_str(), exe.c_str(), 16384, &plan);
  check(rc == POCKETNT_M3_LAUNCH_OK, "app-private exe plan ready");
  check(std::strcmp(plan.exe_path, exe.c_str()) == 0, "exe path stored");
  check(plan.execution_allowed == 0, "exe plan still not executed");
  // Cleanup.
  std::error_code ec;
  fs::remove_all(root, ec);

  std::printf("m3_launch_check: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
