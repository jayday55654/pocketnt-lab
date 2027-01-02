#include "launch_session.h"

#include "gpu_compat.h"
#include "m3_launch.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using pocketnt::m5::LaunchSession;
using pocketnt::m5::LaunchSessionConfig;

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

LaunchSessionConfig make_config(const std::string& data) {
  LaunchSessionConfig cfg{};
  cfg.data_dir = data.c_str();
  cfg.exe_path = nullptr;
  cfg.host_page_bytes = 16384;
  cfg.safe_mode = 0;
  cfg.allow_spawn = 0;
  cfg.cpu_gate_ok = 0;
  cfg.is_arm64 = 0;
  cfg.adapter_name = "Mali-Test";
  cfg.vendor = "arm";
  cfg.driver = "Mali Vulkan Test";
  cfg.gpu_family = "mali";
  cfg.vendor_id = 0x13B5;
  cfg.device_id = 0x1234;
  cfg.driver_id = 7;
  cfg.api_major = 1;
  cfg.api_minor = 3;
  cfg.api_patch = 0;
  cfg.bcn_native = 0;
  cfg.vulkan_ready = 1;
  cfg.android_surface = 1;
  cfg.extmem_fd = 0;
  cfg.dmabuf = 1;
  cfg.software = 0;
  cfg.total_ram_mb = 8192;
  cfg.available_ram_mb = 4096;
  return cfg;
}

void stage_bundle(const std::string& data) {
  write_file(data + "/m3-bundle/proton-11.0-3-arm64ec.wcp", "synthetic");
}

void stage_runtime(const std::string& data) {
  write_file(data + "/m3/runtime/bin/wine", "#!/bin/sh\n", true);
  write_file(data + "/m3/runtime/bin/wineserver", "#!/bin/sh\n", true);
}

void stage_prefix(const std::string& data) {
  write_file(data + "/m3/prefix/m3-box64-wow64.reg", kValidReg);
}

std::string pe_with_machine(uint16_t machine) {
  std::string pe(128, '\0');
  pe[0] = 'M';
  pe[1] = 'Z';
  pe[0x3c] = 0x40;
  pe[0x40] = 'P';
  pe[0x41] = 'E';
  pe[0x44] = static_cast<char>(machine & 0xff);
  pe[0x45] = static_cast<char>((machine >> 8) & 0xff);
  return pe;
}

}  // namespace

int main() {
  namespace fs = std::filesystem;
  char tmpl[] = "/tmp/pocketnt-session-XXXXXX";
  char* made = mkdtemp(tmpl);
  if (!made) {
    std::perror("mkdtemp");
    return 2;
  }
  std::string root(made);
  std::string data = root + "/data";
  fs::create_directories(data);

  LaunchSession s{};
  LaunchSessionConfig cfg = make_config(data);

  check(pocketnt::m5::session_prepare(cfg, nullptr) ==
            pocketnt::m5::POCKETNT_SESSION_ERR_ARG,
        "session prepare rejects null output");
  check(pocketnt::m5::session_launch(cfg, nullptr) ==
            pocketnt::m5::POCKETNT_SESSION_ERR_ARG,
        "session launch rejects null output");

  LaunchSessionConfig bad = cfg;
  bad.data_dir = nullptr;
  check(pocketnt::m5::session_prepare(bad, &s) ==
            pocketnt::m5::POCKETNT_SESSION_ERR_ARG,
        "session prepare rejects missing data dir");
  check(s.setup_prompt == 1 && s.prepared == 0 && s.audio_teardown_ok == 1,
        "bad data dir reports setup prompt and closes audio stub");

  bad = cfg;
  bad.data_dir = "/sdcard/pocketnt";
  check(pocketnt::m5::session_prepare(bad, &s) ==
            pocketnt::m5::POCKETNT_SESSION_ERR_BLOCKED_PATH,
        "session prepare blocks shared storage");
  check(s.setup_prompt == 1 && s.prepared == 0,
        "blocked path reports setup prompt without preparing");

  // Missing bundle -> Setup prompt, no crash, M5 probes still populated.
  int rc = pocketnt::m5::session_prepare(cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_SETUP_REQUIRED,
        "empty data dir requires setup");
  check(s.prepared == 0 && s.setup_prompt == 1 &&
            s.plan_rc == POCKETNT_M3_LAUNCH_MISSING_BUNDLE,
        "missing bundle sets setup prompt and plan rc");
  check(contains(s.status, "M3 BUNDLE MISSING") &&
            contains(s.setup_prompt_text, "SETUP REQUIRED"),
        "missing bundle text names the Setup prompt");
  check(s.spawn_ready == 0 && s.spawned == 0,
        "missing bundle never becomes spawnable");
  check(s.audio_ready == 1 && s.audio_integration == 0 &&
            s.audio_teardown_ok == 1 && s.audio_open == 0,
        "audio stub init/teardown stays clean on setup prompt");
  check(std::strcmp(s.audio_backend, "none") == 0 ||
            std::strlen(s.audio_backend) > 0,
        "audio backend reported honestly");
  check(std::strcmp(s.net_status, "TCP=OK UDP=OK QUEUED=OK") == 0 &&
            s.net_ready == 1 && s.net_ephemeral_bind == 1 &&
            s.net_tcp_port > 0 && s.net_udp_port > 0,
        "network readiness probed on setup prompt");
  check(contains(s.net_dns, "V4") && contains(s.net_stack, "V4=OK") &&
            contains(s.net_stack, "DUAL="),
        "DNS and dual-stack state reported");
  check(s.gamepad_connected == 1 && s.gamepad_buttons == 0 &&
            s.trackpad_events == 0,
        "input state initialized");

  LaunchSessionConfig spawn_cfg = cfg;
  spawn_cfg.allow_spawn = 1;
  spawn_cfg.is_arm64 = 1;
  spawn_cfg.cpu_gate_ok = 1;
  rc = pocketnt::m5::session_launch(spawn_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_SETUP_REQUIRED &&
            s.spawned == 0 && s.child_pid == -1,
        "missing bundle blocks launch even when spawn is allowed");

  // Incremental staging: bundle -> runtime -> prefix+registry.
  stage_bundle(data);
  rc = pocketnt::m5::session_prepare(cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_SETUP_REQUIRED &&
            s.plan_rc == POCKETNT_M3_LAUNCH_MISSING_RUNTIME &&
            contains(s.status, "M3 RUNTIME MISSING"),
        "bundle only still requires setup");
  stage_runtime(data);
  rc = pocketnt::m5::session_prepare(cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_SETUP_REQUIRED &&
            s.plan_rc == POCKETNT_M3_LAUNCH_MISSING_PREFIX,
        "runtime without prefix requires setup");
  stage_prefix(data);

  // Full app-private runtime: session prepared with M3/M4/M5 wiring.
  rc = pocketnt::m5::session_prepare(cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK, "valid runtime prepares session");
  check(s.prepared == 1 && s.setup_prompt == 0 && s.plan_rc == 0,
        "prepared session clears setup prompt");
  check(s.registry_valid == 1 && s.no_hodll64 == 1 &&
            s.pipe_permissions_ok == 1 && s.named_pipe_flags == 0x0008000Bu &&
            s.socket_dir_mode == 0700,
        "registry, HODLL64, pipe flags, and socket mode validated");
  check(std::strcmp(s.env_pipe_flags, "0x0008000b") == 0 &&
            std::strcmp(s.env_socket_dir_mode, "0700") == 0,
        "pipe flags and socket mode env strings");
  check(std::strcmp(s.env_wineprefix, (data + "/m3/prefix").c_str()) == 0 &&
            std::strcmp(s.env_wineloader,
                        (data + "/m3/runtime/bin/wine").c_str()) == 0 &&
            std::strcmp(s.env_wineserver,
                        (data + "/m3/runtime/bin/wineserver").c_str()) == 0,
        "Wine env paths stay app-private");
  check(contains(s.status, "LAUNCH SESSION READY") &&
            !contains(s.status, "HODLL64"),
        "prepared status keeps M3 blocked wording");

  // GPU/compat + budget + shader cache wiring.
  check(s.software_bcn == 1 && s.supported_bcn_mask == 0x7fu,
        "Mali/non-BCn GPU selects software BC1-BC7 decode");
  check((s.compat_flags & pocketnt::m4::kGpuCompatSoftwareBcn) != 0,
        "compat flags include software BCn");
  check(s.compat_d3d8 == 1 && s.compat_d3d9 == 1 &&
            (s.compat_flags & pocketnt::m4::kGpuCompatD3D8) != 0 &&
            (s.compat_flags & pocketnt::m4::kGpuCompatD3D9) != 0,
        "D3D8/D3D9 compat flags wired from Vulkan readiness");
  check(s.compat_256_color ==
            ((s.compat_flags & pocketnt::m4::kGpuCompat256Color) ? 1 : 0),
        "256-color flag matches compat bits");
  check(s.zero_copy_present == 1 &&
            (s.d3d9_frame_pacing_fps == 30 || s.d3d9_frame_pacing_fps == 60) &&
            (s.compat_flags & pocketnt::m4::kGpuCompatZeroCopyPresent) != 0 &&
            (s.compat_flags & pocketnt::m4::kGpuCompatD3D9FramePacing) != 0,
        "zero-copy and D3D9 frame pacing flags set");
  check(s.vram_tier_mb > 0 && s.dxdiag_display_memory_mb <= 4095 &&
            s.dxdiag_display_memory_mb > 0,
        "DxDiag-style 32-bit VRAM tier reported");
  check(s.guest_ram_cap_mb > 0 && s.vram_cap_mb > 0 &&
            s.shader_cache_cap_mb > 0,
        "RAM/VRAM/shader cache budget caps applied");
  check(s.shader_cache_ok == 1 &&
            std::strstr(s.shader_cache_dir, "/shader-cache/v1/") != nullptr &&
            std::strncmp(s.shader_cache_dir, data.c_str(), data.size()) == 0,
        "GPU/driver-keyed shader cache dir created app-private");
  check(std::strcmp(s.env_dxvk_state_cache, s.shader_cache_dir) == 0 &&
            contains(s.env_dxvk_config, "dxgi.maxDeviceMemory"),
        "DXVK state cache and memory config env prepared");
  check(s.dxvk_dlls_present == 0 && s.vkd3d_dlls_present == 0 &&
            s.dxvk_hook == 0 && s.vkd3d_hook == 0 &&
            s.env_winedlloverrides[0] == '\0',
        "absent DXVK/VKD3D DLLs leave overrides off");

  // Audio stub init remains open until explicit clean teardown.
  check(s.audio_ready == 1 && s.audio_open == 1 &&
            s.audio_integration == 0 && s.audio_sample_rate == 48000 &&
            s.audio_buffer_frames == 192 && s.audio_buffer_ms == 4 &&
            s.audio_underruns == 0 && s.audio_teardown_ok == 0,
        "prepared audio stub reports rate, buffer, and open state");
  check(pocketnt::m5::session_audio_teardown(&s) == 0 && s.audio_open == 0 &&
            s.audio_teardown_ok == 1 && s.audio_integration == 0,
        "session audio stub tears down cleanly");
  check(pocketnt::m5::session_audio_teardown(&s) == 0 &&
            s.audio_teardown_ok == 1,
        "session audio teardown is idempotent");
  check(pocketnt::m5::session_audio_teardown(nullptr) == -1,
        "session audio teardown rejects null");

  // DXVK / VKD3D DLL presence attaches overrides; Safe Mode disables them.
  write_file(data + "/m3/prefix/drive_c/windows/system32/dxgi.dll", "MZ");
  write_file(data + "/m3/prefix/drive_c/windows/system32/d3d11.dll", "MZ");
  write_file(data + "/m3/prefix/drive_c/windows/system32/d3d12.dll", "MZ");
  rc = pocketnt::m5::session_prepare(cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.prepared == 1 &&
            s.dxvk_dlls_present == 1 && s.vkd3d_dlls_present == 1 &&
            s.dxvk_hook == 1 && s.vkd3d_hook == 1,
        "DXVK/VKD3D DLLs attach native loader hooks");
  check(contains(s.env_winedlloverrides, "dxgi=n,b") &&
            contains(s.env_winedlloverrides, "d3d11") &&
            contains(s.env_winedlloverrides, "d3d12=n,b"),
        "WINEDLLOVERRIDES covers DXVK and VKD3D-Proton");
  check(s.d3d9_frame_pacing_fps == 30 || s.d3d9_frame_pacing_fps == 60 ||
            s.d3d9_frame_pacing_fps == 0,
        "D3D9 frame pacing target is a policy value");
  pocketnt::m5::session_audio_teardown(&s);

  LaunchSessionConfig safe_cfg = cfg;
  safe_cfg.safe_mode = 1;
  rc = pocketnt::m5::session_prepare(safe_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.safe_mode == 1 &&
            s.prepared == 1 && contains(s.status, "SAFE MODE"),
        "Safe Mode prepares a conservative session");
  check(s.dxvk_dlls_present == 1 && s.vkd3d_dlls_present == 1 &&
            s.dxvk_hook == 0 && s.vkd3d_hook == 0 &&
            s.env_winedlloverrides[0] == '\0',
        "Safe Mode disables DXVK/VKD3D overrides");
  pocketnt::m5::session_audio_teardown(&s);

  // Spawn gates: never spawn in host tests; verify each gate blocks.
  std::string exe = data + "/drive_c/game.exe";
  write_file(exe, "MZ-synthetic");
  LaunchSessionConfig no_spawn = cfg;
  no_spawn.exe_path = exe.c_str();
  no_spawn.allow_spawn = 0;
  no_spawn.is_arm64 = 1;
  no_spawn.cpu_gate_ok = 1;
  rc = pocketnt::m5::session_launch(no_spawn, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.prepared == 1 &&
            s.spawn_ready == 0 && s.spawned == 0 &&
            contains(s.status, "SPAWN NOT ALLOWED"),
        "allow_spawn=0 keeps the session plan-only");
  no_spawn.allow_spawn = 1;
  no_spawn.is_arm64 = 1;
  no_spawn.cpu_gate_ok = 0;
  rc = pocketnt::m5::session_launch(no_spawn, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.spawned == 0 &&
            s.spawn_ready == 0 && contains(s.status, "CPU GATE"),
        "CPU gate blocks .exe spawn");
  no_spawn.is_arm64 = 0;
  no_spawn.cpu_gate_ok = 1;
  rc = pocketnt::m5::session_launch(no_spawn, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.spawned == 0 &&
            contains(s.status, "CPU GATE"),
        "non-ARM64 host blocks .exe spawn");
  LaunchSessionConfig no_exe = cfg;
  no_exe.allow_spawn = 1;
  no_exe.is_arm64 = 1;
  no_exe.cpu_gate_ok = 1;
  rc = pocketnt::m5::session_launch(no_exe, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.spawned == 0 &&
            contains(s.status, "NO APP-PRIVATE .EXE TARGET"),
        "missing app-private exe target blocks spawn");
  check(s.audio_teardown_ok == 1 && s.audio_open == 0,
        "session_launch always tears down the audio stub");

  // Exe path policy.
  LaunchSessionConfig bad_exe = cfg;
  bad_exe.exe_path = "/tmp/outside.exe";
  check(pocketnt::m5::session_prepare(bad_exe, &s) ==
            pocketnt::m5::POCKETNT_SESSION_ERR_BLOCKED_PATH,
        "outside .exe path is blocked");
  std::string dll_path = data + "/drive_c/game.dll";
  LaunchSessionConfig non_exe = cfg;
  non_exe.exe_path = dll_path.c_str();
  check(pocketnt::m5::session_prepare(non_exe, &s) ==
            pocketnt::m5::POCKETNT_SESSION_SETUP_REQUIRED,
        "non-.exe target requires setup");

  // Gamepad and trackpad input wiring.
  rc = pocketnt::m5::session_prepare(cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK, "re-prepare for input checks");
  pocketnt::m5::session_record_gamepad_key(&s, 96, 1); /* Android button A */
  check((s.gamepad_buttons & pocketnt::input::kWinGiA) != 0 &&
            (s.win_gi.buttons & pocketnt::input::kWinGiA) != 0 &&
            s.gamepad.connected == 1,
        "gamepad A maps to Windows.Gaming.Input A");
  pocketnt::m5::session_record_gamepad_key(&s, 96, 0);
  check((s.gamepad_buttons & pocketnt::input::kWinGiA) == 0,
        "gamepad A release clears the bit");
  pocketnt::m5::session_record_gamepad_key(&s, 99, 1); /* Android button X */
  check((s.gamepad_buttons & pocketnt::input::kWinGiX) != 0,
        "gamepad X maps to Windows.Gaming.Input X");
  pocketnt::m5::session_record_gamepad_key(&s, 99, 0);

  check(pocketnt::m5::session_record_touch(&s, 0, 1, 100, 100, 0, 0, 1000) ==
            0,
        "trackpad down emits nothing");
  check(pocketnt::m5::session_record_touch(&s, 1, 1, 100, 100, 0, 0, 1100) ==
            1 &&
            s.trackpad_last_type == pocketnt::input::kTrackpadLeftClick &&
            s.trackpad_events == 1,
        "trackpad tap emits left click");
  pocketnt::m5::session_record_touch(&s, 0, 1, 100, 100, 0, 0, 2000);
  pocketnt::m5::session_record_touch(&s, 2, 1, 100, 100, 0, 0, 2700);
  check(s.trackpad_last_type == pocketnt::input::kTrackpadRightClick &&
            s.trackpad_events == 2,
        "trackpad long press emits right click");
  pocketnt::m5::session_record_touch(&s, 0, 1, 100, 100, 0, 0, 3000);
  pocketnt::m5::session_record_touch(&s, 2, 1, 130, 100, 0, 0, 3100);
  check(s.trackpad_last_type == pocketnt::input::kTrackpadScroll &&
            s.trackpad_events == 3,
        "one-finger drag emits scroll");
  pocketnt::m5::session_record_touch(&s, 0, 2, 0, 0, 100, 0, 4000);
  pocketnt::m5::session_record_touch(&s, 2, 2, 0, 0, 200, 0, 4100);
  pocketnt::m5::session_record_touch(&s, 2, 2, 0, 0, 400, 0, 4200);
  check(s.trackpad_last_type == pocketnt::input::kTrackpadZoom &&
            s.trackpad_events == 4,
        "two-finger pinch emits zoom");
  pocketnt::m5::session_record_touch(&s, 3, 1, 0, 0, 0, 0, 4300);
  check(s.trackpad.down == 0, "trackpad cancel resets state");
  check(std::strcmp(pocketnt::m5::session_result_text(
                        pocketnt::m5::POCKETNT_SESSION_OK),
                    "session ready") == 0 &&
            contains(pocketnt::m5::session_result_text(
                         pocketnt::m5::POCKETNT_SESSION_SETUP_REQUIRED),
                     "setup required"),
        "session result text");

  // Item 4: ICD discovery hook and child env value.
  std::string icd_dir = root + "/icd.d";
  fs::create_directories(icd_dir);
  LaunchSessionConfig icd_cfg = cfg;
  icd_cfg.vk_icd_dir = icd_dir.c_str();
  rc = pocketnt::m5::session_prepare(icd_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.icd_found == 0 &&
            s.env_vk_icd_filenames[0] == '\0',
        "empty ICD dir leaves VK_ICD_FILENAMES unset");
  pocketnt::m5::session_audio_teardown(&s);
  write_file(icd_dir + "/fake.json", "{}");
  rc = pocketnt::m5::session_prepare(icd_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.icd_found == 1 &&
            std::strcmp(s.env_vk_icd_filenames,
                        (icd_dir + "/fake.json").c_str()) == 0,
        "ICD discovery fills VK_ICD_FILENAMES from a readable ICD JSON");
  pocketnt::m5::session_audio_teardown(&s);
  LaunchSessionConfig icd_safe = icd_cfg;
  icd_safe.safe_mode = 1;
  rc = pocketnt::m5::session_prepare(icd_safe, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.icd_found == 1 &&
            s.dxvk_hook == 0 && s.vkd3d_hook == 0 &&
            s.env_winedlloverrides[0] == '\0',
        "Safe Mode keeps ICD discovery but disables DXVK/VKD3D hooks");

  // Item 6/7/8/9 wiring inside launch_session (prepare-only, no fork).
  LaunchSessionConfig exe_cfg = cfg;
  exe_cfg.exe_path = exe.c_str();
  rc = pocketnt::m5::session_prepare(exe_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK &&
            s.registry_stub_ok == 1 && s.page_map_ok == 1 &&
            s.page_map_host_page_bytes == 16384 &&
            s.page_map_guest_pages == 4356 &&
            s.page_map_host_pages == 1089 &&
            s.page_map_subpage_conflicts == 0,
        "session wires registry stub and 16 KB/4 KB page map plan");
  {
    std::ifstream reg_in(data + "/m3/prefix/registry-stub.json");
    std::string reg_text((std::istreambuf_iterator<char>(reg_in)),
                         std::istreambuf_iterator<char>());
    check(reg_text.find("box64ec.dll") != std::string::npos &&
              reg_text.find("wowbox64.dll") != std::string::npos,
          "session exports the registry stub JSON snapshot");
  }
  check(s.aaudio_request_valid == 1 && s.aaudio_encoding == 2 &&
            s.aaudio_channel_mask == 3 && s.aaudio_buffer_frames == 192 &&
            s.aaudio_frames_per_burst == 192 &&
            (s.aaudio_performance_mode == 10 ||
             s.aaudio_performance_mode == 12),
        "session audio uses the XAudio2->AAudio mapped request");
  check(s.wow64_is_32bit_x86 == 0 && s.wow64_target_class == 1 &&
            s.wow64_ready == 0 &&
            std::strcmp(s.wow64_amd64_translator, "box64ec.dll") == 0 &&
            contains(s.wow64_status, "missing amd64 translator DLL"),
        "x64 target without box64ec.dll reports missing translator");
  pocketnt::m5::session_audio_teardown(&s);

  LaunchSessionConfig page4 = exe_cfg;
  page4.host_page_bytes = 4096;
  rc = pocketnt::m5::session_prepare(page4, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.page_map_ok == 1 &&
            s.page_map_host_page_bytes == 4096 &&
            s.page_map_guest_pages == 4353 &&
            s.page_map_host_pages == 4353 &&
            s.page_map_subpage_conflicts == 0,
        "4 KB host maps each guest page one-to-one");
  pocketnt::m5::session_audio_teardown(&s);

  // Stage translator DLLs in the runtime and test PE-machine routing.
  std::string win_arch = data + "/m3/runtime/lib/wine/aarch64-windows";
  write_file(win_arch + "/box64ec.dll", "MZ");
  write_file(win_arch + "/wowbox64.dll", "MZ");
  std::string x64_exe = data + "/drive_c/modern64.exe";
  write_file(x64_exe, pe_with_machine(0x8664));
  std::string x86_exe = data + "/drive_c/legacy32.exe";
  write_file(x86_exe, pe_with_machine(0x014C));

  LaunchSessionConfig x64_cfg = exe_cfg;
  x64_cfg.exe_path = x64_exe.c_str();
  rc = pocketnt::m5::session_prepare(x64_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.wow64_ready == 1 &&
            s.wow64_is_32bit_x86 == 0 && s.wow64_target_class == 1 &&
            std::strcmp(s.wow64_amd64_translator, "box64ec.dll") == 0 &&
            std::strcmp(s.wow64_x86_translator, "wowbox64.dll") == 0 &&
            s.env_hodll[0] == '\0',
        "x64 PE target uses box64ec.dll amd64 translator");
  check(!contains(s.status, "WOW64"), "x64 ready status has no WOW64 block");
  pocketnt::m5::session_audio_teardown(&s);

  LaunchSessionConfig x86_cfg = x64_cfg;
  x86_cfg.exe_path = x86_exe.c_str();
  x86_cfg.allow_spawn = 1;
  x86_cfg.is_arm64 = 1;
  x86_cfg.cpu_gate_ok = 1;
  rc = pocketnt::m5::session_prepare(x86_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.wow64_ready == 1 &&
            s.wow64_is_32bit_x86 == 1 && s.wow64_target_class == 2 &&
            s.spawn_ready == 1 && s.env_hodll[0] == '\0',
        "i386 PE target with wowbox64.dll is spawn-ready without HODLL");
  pocketnt::m5::session_audio_teardown(&s);

  LaunchSessionConfig x86_fb = x86_cfg;
  x86_fb.wow64_i386_fallback = 1;
  rc = pocketnt::m5::session_prepare(x86_fb, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK &&
            std::strcmp(s.env_hodll, "wowbox64.dll") == 0 &&
            !contains(s.env_hodll, "HODLL64"),
        "explicit i386 fallback sets HODLL only for i386 targets");
  pocketnt::m5::session_audio_teardown(&s);

  fs::remove(win_arch + "/wowbox64.dll");
  rc = pocketnt::m5::session_prepare(x86_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.wow64_ready == 0 &&
            s.spawn_ready == 0 &&
            contains(s.status, "WOW64 X86 TRANSLATOR MISSING"),
        "i386 target without wowbox64.dll is blocked in prepare");
  rc = pocketnt::m5::session_launch(x86_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK && s.spawned == 0 &&
            s.spawn_ready == 0 &&
            contains(s.status, "LAUNCH BLOCKED - WOW64 32-BIT TRANSLATOR MISSING"),
        "session_launch blocks a 32-bit target when x86 translator is missing");
  write_file(win_arch + "/wowbox64.dll", "MZ");

  // Case-insensitive exe resolution inside the app-private data dir.
  std::string case_real = data + "/drive_c/CaseGame.exe";
  write_file(case_real, "MZ");
  std::string case_wrong = data + "/drive_c/CASEGAME.exe";
  LaunchSessionConfig case_cfg = cfg;
  case_cfg.exe_path = case_wrong.c_str();
  rc = pocketnt::m5::session_prepare(case_cfg, &s);
  check(rc == pocketnt::m5::POCKETNT_SESSION_OK &&
            std::string(s.exe_path) == case_real,
        "wrong-case exe path resolves to the on-disk file");
  pocketnt::m5::session_audio_teardown(&s);

  // XInput state routed through Android key events into WinGI.
  rc = pocketnt::m5::session_prepare(exe_cfg, &s);
  pocketnt::input::XInputGamepad xi{};
  xi.buttons = pocketnt::input::kXiA | pocketnt::input::kXiDpadUp;
  xi.left_trigger = 128;
  xi.thumb_ly = 16384;
  pocketnt::m5::session_record_xinput_state(&s, xi);
  check(s.xinput_events == 2 &&
            (s.gamepad_buttons & pocketnt::input::kWinGiA) != 0 &&
            (s.gamepad_buttons & pocketnt::input::kWinGiDpadUp) != 0 &&
            std::fabs(s.win_gi.left_trigger - 128.0f / 255.0f) < 1e-4 &&
            std::fabs(s.win_gi.left_y + 0.5f) < 1e-4,
        "xinput state routes through android events into WinGI");
  pocketnt::input::XInputGamepad xi_up{};
  pocketnt::m5::session_record_xinput_state(&s, xi_up);
  check(s.xinput_events == 4 &&
            (s.gamepad_buttons & pocketnt::input::kWinGiA) == 0 &&
            (s.gamepad_buttons & pocketnt::input::kWinGiDpadUp) == 0,
        "xinput release events clear WinGI buttons");
  pocketnt::m5::session_record_xinput_state(nullptr, xi);  // must not crash

  pocketnt::m5::session_audio_teardown(&s);
  std::error_code ec;
  fs::remove_all(root, ec);

  std::printf("launch_session_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
