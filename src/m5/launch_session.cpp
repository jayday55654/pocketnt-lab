#include "launch_session.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "gfx_runtime.h"
#include "gpu_compat.h"
#include "m3_launch.h"
#include "net_probe.h"
#include "shader_cache.h"

#if !defined(_WIN32)
#include <cerrno>
#endif

namespace pocketnt::m5 {

namespace {

void copy_text(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  std::snprintf(dst, cap, "%s", src ? src : "");
}

bool is_regular_file(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string join_path(const std::string& a, const std::string& b) {
  std::string s = a;
  if (!s.empty() && s.back() != '/') s.push_back('/');
  s += b;
  return s;
}

void prepare_audio(LaunchSession* out) {
  PocketntAudioProbe probe{};
  pocketnt_audio_probe_run(&probe);
  out->audio_platform_ok = probe.platform_ok;
  out->audio_integration = 0;
  copy_text(out->audio_backend, sizeof(out->audio_backend), probe.backend);
  int rc = pocketnt_audio_stub_init(
      &out->audio_session, probe.backend, POCKETNT_AUDIO_DEFAULT_SAMPLE_RATE,
      POCKETNT_AUDIO_DEFAULT_BUFFER_FRAMES);
  if (rc == 0) {
    out->audio_ready = 1;
    out->audio_open = out->audio_session.initialized;
    out->audio_sample_rate = out->audio_session.sample_rate;
    out->audio_buffer_frames = out->audio_session.buffer_frames;
    out->audio_buffer_ms = out->audio_session.buffer_ms;
    out->audio_underruns = out->audio_session.underruns;
    out->audio_teardown_ok = 0;
  }
}

void sync_audio(LaunchSession* out) {
  out->audio_open = out->audio_session.initialized;
  out->audio_underruns = out->audio_session.underruns;
  out->audio_teardown_ok = out->audio_session.teardown_ok;
  out->audio_integration = 0;
}

void prepare_net(LaunchSession* out) {
  PocketntNetProbe net{};
  pocketnt_net_probe_run(&net);
  out->net_ready = net.ready;
  out->net_ephemeral_bind = net.ephemeral_bind;
  out->net_tcp_port = net.tcp_port;
  out->net_udp_port = net.udp_port;
  copy_text(out->net_status, sizeof(out->net_status), net.status);
  copy_text(out->net_dns, sizeof(out->net_dns), net.dns_state);
  copy_text(out->net_stack, sizeof(out->net_stack), net.stack_state);
}

void prepare_input(LaunchSession* out) {
  input::gamepad_reset(&out->gamepad);
  input::trackpad_reset(&out->trackpad);
  out->gamepad.connected = 1;
  input::gamepad_to_win_gi(&out->gamepad, &out->win_gi);
  out->gamepad_connected = 1;
  out->gamepad_buttons = out->win_gi.buttons;
  out->trackpad_events = 0;
  out->trackpad_last_type = 0;
}

bool setup_failed(LaunchSession* out, int rc, const char* message) {
  out->prepared = 0;
  out->setup_prompt = 1;
  out->plan_rc = rc;
  out->spawn_ready = 0;
  copy_text(out->status, sizeof(out->status), message);
  char prompt[POCKETNT_SESSION_MSG_MAX];
  std::snprintf(prompt, sizeof(prompt), "SETUP REQUIRED: %s", message);
  copy_text(out->setup_prompt_text, sizeof(out->setup_prompt_text), prompt);
  if (out->audio_session.initialized) {
    pocketnt_audio_stub_teardown(&out->audio_session);
    sync_audio(out);
  }
  return rc < 0 ? false : true;
}

}  // namespace

int session_audio_teardown(LaunchSession* out) {
  if (!out) return -1;
  int rc = pocketnt_audio_stub_teardown(&out->audio_session);
  sync_audio(out);
  return rc;
}

int session_prepare(const LaunchSessionConfig& cfg, LaunchSession* out) {
  if (!out) return POCKETNT_SESSION_ERR_ARG;
  *out = LaunchSession{};
  out->no_hodll64 = 1;
  out->child_pid = -1;
  out->safe_mode = cfg.safe_mode ? 1 : 0;
  out->plan_rc = POCKETNT_SESSION_ERR_ARG;

  prepare_audio(out);
  prepare_net(out);
  prepare_input(out);

  PocketntM3LaunchPlan plan{};
  int rc = pocketnt_m3_launch_plan_build(cfg.data_dir, cfg.exe_path,
                                         cfg.host_page_bytes, &plan);
  out->plan_rc = rc;
  if (rc != POCKETNT_M3_LAUNCH_OK) {
    const char* why = plan.status[0] ? plan.status
                                     : pocketnt_m3_launch_result_text(rc);
    if (rc < 0) {
      out->setup_prompt = 1;
      out->prepared = 0;
      out->spawn_ready = 0;
      copy_text(out->status, sizeof(out->status), why);
      char prompt[POCKETNT_SESSION_MSG_MAX];
      std::snprintf(prompt, sizeof(prompt), "SETUP REQUIRED: %s", why);
      copy_text(out->setup_prompt_text, sizeof(out->setup_prompt_text), prompt);
      if (out->audio_session.initialized) session_audio_teardown(out);
      return rc;
    }
    setup_failed(out, rc, why);
    return POCKETNT_SESSION_SETUP_REQUIRED;
  }

  out->prepared = 1;
  out->setup_prompt = 0;
  out->registry_valid = plan.registry_valid;
  out->no_hodll64 = plan.no_hodll64;
  out->pipe_permissions_ok = plan.pipe_permissions_ok;
  out->named_pipe_flags = plan.named_pipe_flags;
  out->socket_dir_mode = plan.socket_dir_mode;
  copy_text(out->data_dir, sizeof(out->data_dir), plan.data_dir);
  copy_text(out->runtime_dir, sizeof(out->runtime_dir), plan.runtime_dir);
  copy_text(out->prefix_dir, sizeof(out->prefix_dir), plan.prefix_dir);
  copy_text(out->wine_path, sizeof(out->wine_path), plan.wine_path);
  copy_text(out->exe_path, sizeof(out->exe_path), plan.exe_path);
  copy_text(out->run_dir, sizeof(out->run_dir), plan.run_dir);
  copy_text(out->env_wineprefix, sizeof(out->env_wineprefix),
            plan.wineprefix);
  copy_text(out->env_wineloader, sizeof(out->env_wineloader),
            plan.wineloader_env);
  copy_text(out->env_wineserver, sizeof(out->env_wineserver),
            plan.wineserver_env);
  copy_text(out->env_pipe_flags, sizeof(out->env_pipe_flags),
            plan.pipe_flags_env);
  std::snprintf(out->env_socket_dir_mode, sizeof(out->env_socket_dir_mode),
                "%04o", out->socket_dir_mode);
  copy_text(out->prefix_reg_path, sizeof(out->prefix_reg_path),
            plan.prefix_reg_path);
  copy_text(out->tmp_dir, sizeof(out->tmp_dir), plan.tmp_dir);
  std::string home_dir = join_path(out->data_dir, "m3/home");
  copy_text(out->env_home, sizeof(out->env_home), home_dir.c_str());

  m4::GpuCompatInput gi{};
  gi.adapter_name = cfg.adapter_name;
  gi.vendor = cfg.vendor;
  gi.driver = cfg.driver;
  gi.gpu_family = cfg.gpu_family;
  gi.vendor_id = cfg.vendor_id;
  gi.device_id = cfg.device_id;
  gi.driver_id = cfg.driver_id;
  gi.api_major = cfg.api_major;
  gi.api_minor = cfg.api_minor;
  gi.bcn_native = cfg.bcn_native;
  gi.vulkan_ready = cfg.vulkan_ready;
  gi.android_surface = cfg.android_surface;
  gi.extmem_fd = cfg.extmem_fd;
  gi.dmabuf = cfg.dmabuf;
  gi.software = cfg.software;
  gi.total_ram_mb = cfg.total_ram_mb;
  gi.available_ram_mb = cfg.available_ram_mb;
  m4::GpuCompatInfo info = m4::evaluate_gpu_compat(gi);
  out->compat_flags = info.compat_flags;
  out->supported_bcn_mask = info.supported_bcn_mask;
  out->older_vulkan_fallback = info.older_vulkan_fallback;
  out->software_bcn = info.needs_software_bcn;
  out->compat_256_color = info.compat_256_color;
  out->compat_d3d8 = info.compat_d3d8;
  out->compat_d3d9 = info.compat_d3d9;
  out->zero_copy_present = info.zero_copy_present;
  out->d3d9_frame_pacing_fps = info.d3d9_frame_pacing_fps;
  out->vram_tier_mb = info.vram_tier_mb;
  out->dxdiag_display_memory_mb = info.dxdiag_display_memory_mb;
  out->guest_ram_cap_mb = info.memory_budget.guest_ram_cap_mb;
  out->vram_cap_mb = info.memory_budget.vram_cap_mb;
  out->shader_cache_cap_mb = info.memory_budget.shader_cache_cap_mb;

  m4::GpuFingerprint fp{};
  fp.driver_name = cfg.driver ? cfg.driver : "";
  fp.driver_info = cfg.adapter_name ? cfg.adapter_name : "";
  fp.vendor_id = cfg.vendor_id;
  fp.device_id = cfg.device_id;
  fp.driver_id = cfg.driver_id;
  fp.api_major = cfg.api_major;
  fp.api_minor = cfg.api_minor;
  fp.api_patch = cfg.api_patch;
  fp.host_page_bytes = cfg.host_page_bytes;
  fp.cache_format_version = 1;
  bool cache_ok = false;
  std::string cache_dir = m4::shader_cache_dir(cfg.data_dir, fp, &cache_ok);
  if (cache_ok && !cache_dir.empty()) {
    copy_text(out->shader_cache_dir, sizeof(out->shader_cache_dir),
              cache_dir.c_str());
    char heal_report[48] = {};
    int heal = m4::shader_cache_launch_begin(cfg.data_dir, cache_dir.c_str(),
                                             heal_report, sizeof(heal_report));
    if (heal > 0) out->cache_healed = 1;
    copy_text(out->cache_heal_report, sizeof(out->cache_heal_report),
              heal_report);
    if ((heal == 0 || heal == 1) &&
        m4::shader_cache_ensure_dir(cache_dir.c_str())) {
      out->shader_cache_ok = 1;
      copy_text(out->env_dxvk_state_cache,
                sizeof(out->env_dxvk_state_cache), cache_dir.c_str());
    }
  }

  std::string sys32 = join_path(
      plan.prefix_dir, "drive_c/windows/system32");
  m4::GfxDllSet dlls = m4::scan_gfx_dlls(sys32);
  m4::GfxRuntimeConfig gfx = m4::build_gfx_runtime(
      dlls, cfg.safe_mode, out->vram_cap_mb, out->d3d9_frame_pacing_fps);
  out->dxvk_dlls_present = gfx.dlls.dxvk_present;
  out->vkd3d_dlls_present = gfx.dlls.vkd3d_present;
  out->dxvk_hook = gfx.dxvk_hook;
  out->vkd3d_hook = gfx.vkd3d_hook;
  copy_text(out->env_winedlloverrides, sizeof(out->env_winedlloverrides),
            gfx.dll_overrides.c_str());
  if (!gfx.dxvk_config.empty()) {
    copy_text(out->env_dxvk_config, sizeof(out->env_dxvk_config),
              gfx.dxvk_config.c_str());
  }

  /* Item 4: discover a usable Vulkan ICD JSON for the child environment. */
  std::vector<std::string> icd_dirs;
  if (cfg.vk_icd_dir && cfg.vk_icd_dir[0]) {
    icd_dirs.push_back(cfg.vk_icd_dir);
  } else {
    icd_dirs.push_back("/vendor/etc/vulkan/icd.d");
    const char* prefix = std::getenv("PREFIX");
    std::string termux_prefix =
        (prefix && prefix[0]) ? prefix : "/data/data/com.termux/files/usr";
    icd_dirs.push_back(termux_prefix + "/share/vulkan/icd.d");
    icd_dirs.push_back("/usr/share/vulkan/icd.d");
  }
  m4::IcdProbeResult icd = m4::discover_vulkan_icd(
      icd_dirs, std::getenv("VK_ICD_FILENAMES"),
      std::getenv("VK_DRIVER_FILES"));
  out->icd_found = icd.found;
  copy_text(out->env_vk_icd_filenames, sizeof(out->env_vk_icd_filenames),
            icd.env_value.c_str());

  out->spawn_ready = (cfg.allow_spawn && cfg.is_arm64 && cfg.cpu_gate_ok &&
                      plan.exe_path[0] && is_regular_file(plan.exe_path))
                         ? 1
                         : 0;

  const char* status = "LAUNCH SESSION READY - M3 BLOCKED UNTIL REAL DEVICE STDOUT";
  if (cfg.safe_mode) {
    status = "LAUNCH SESSION READY (SAFE MODE) - M3 BLOCKED UNTIL REAL DEVICE STDOUT";
  } else if (!plan.exe_path[0]) {
    status = "LAUNCH SESSION READY - NO .EXE TARGET (M3 PENDING DEVICE)";
  } else if (!cfg.is_arm64 || !cfg.cpu_gate_ok) {
    status = "LAUNCH SESSION READY - CPU GATE REQUIRED FOR .EXE (M3 BLOCKED)";
  }
  copy_text(out->status, sizeof(out->status), status);
  copy_text(out->setup_prompt_text, sizeof(out->setup_prompt_text), "");
  /* No child will start from this prepare-only path, so end the crash
   * marker cleanly. session_launch keeps it only when a child spawns. */
  if (!out->spawn_ready) {
    m4::shader_cache_launch_end(cfg.data_dir, 1);
  }
  return POCKETNT_SESSION_OK;
}

int session_launch(const LaunchSessionConfig& cfg, LaunchSession* out) {
  if (!out) return POCKETNT_SESSION_ERR_ARG;
  int rc = session_prepare(cfg, out);
  if (rc != POCKETNT_SESSION_OK) {
    m4::shader_cache_launch_end(cfg.data_dir, 1);
    if (out->audio_session.initialized) session_audio_teardown(out);
    return rc;
  }
  if (!out->spawn_ready) {
    if (cfg.allow_spawn && !out->exe_path[0]) {
      copy_text(out->status, sizeof(out->status),
                "LAUNCH SESSION READY - NO APP-PRIVATE .EXE TARGET");
    } else if (cfg.allow_spawn && (!cfg.is_arm64 || !cfg.cpu_gate_ok)) {
      copy_text(out->status, sizeof(out->status),
                "LAUNCH BLOCKED - ARM64 CPU GATE REQUIRED");
    } else if (!cfg.allow_spawn) {
      copy_text(out->status, sizeof(out->status),
                "LAUNCH SESSION READY - SPAWN NOT ALLOWED (PLAN ONLY)");
    }
    session_audio_teardown(out);
    return POCKETNT_SESSION_OK;
  }
#if !defined(_WIN32)
  if (out->run_dir[0]) {
    mkdir(out->run_dir, 0700);
    std::string log_path = join_path(out->run_dir, "last-launch.log");
    copy_text(out->stdout_log, sizeof(out->stdout_log), log_path.c_str());
  }
  if (out->tmp_dir[0]) mkdir(out->tmp_dir, 0700);
  if (out->env_home[0]) mkdir(out->env_home, 0700);
  pid_t pid = fork();
  if (pid == 0) {
    if (out->stdout_log[0]) {
      int fd = open(out->stdout_log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
      if (fd >= 0) {
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > 2) close(fd);
      }
    }
    if (out->env_home[0]) setenv("HOME", out->env_home, 1);
    if (out->tmp_dir[0]) setenv("TMPDIR", out->tmp_dir, 1);
    setenv("WINEPREFIX", out->env_wineprefix, 1);
    setenv("WINELOADER", out->env_wineloader, 1);
    setenv("WINESERVER", out->env_wineserver, 1);
    setenv("POCKETNT_M3_PIPE_FLAGS", out->env_pipe_flags, 1);
    setenv("POCKETNT_M3_SOCKET_DIR_MODE", out->env_socket_dir_mode, 1);
    if (out->env_winedlloverrides[0]) {
      setenv("WINEDLLOVERRIDES", out->env_winedlloverrides, 1);
    } else {
      setenv("WINEDLLOVERRIDES", "mscoree,mshtml=", 1);
    }
    if (out->env_dxvk_state_cache[0]) {
      setenv("DXVK_STATE_CACHE_PATH", out->env_dxvk_state_cache, 1);
    }
    if (out->env_dxvk_config[0]) {
      setenv("DXVK_CONFIG", out->env_dxvk_config, 1);
    }
    if (out->env_vk_icd_filenames[0]) {
      setenv("VK_ICD_FILENAMES", out->env_vk_icd_filenames, 1);
    }
    if (out->software_bcn) setenv("POCKETNT_SOFTWARE_BCN", "1", 1);
    if (out->older_vulkan_fallback) {
      setenv("POCKETNT_VK_LEGACY", "1", 1);
    }
    /* Import the strict Wow64 registry before the first .exe so Wine loads
     * box64ec.dll / wowbox64.dll. On a fresh prefix this also lets Wine run
     * wineboot once. Output stays in last-launch.log. */
    if (out->registry_valid && out->prefix_reg_path[0] &&
        is_regular_file(out->prefix_reg_path)) {
      pid_t rpid = fork();
      if (rpid == 0) {
        char* rargv[5] = {
            const_cast<char*>(out->wine_path), const_cast<char*>("reg"),
            const_cast<char*>("import"), out->prefix_reg_path, nullptr};
        execv(out->wine_path, rargv);
        _exit(127);
      }
      if (rpid > 0) {
        int st = 0;
        while (waitpid(rpid, &st, 0) < 0 && errno == EINTR) {
        }
      }
    }
    char* argv[3] = {const_cast<char*>(out->wine_path),
                     const_cast<char*>(out->exe_path), nullptr};
    execv(out->wine_path, argv);
    _exit(127);
  }
  if (pid > 0) {
    out->spawned = 1;
    out->child_pid = static_cast<int>(pid);
    char status[POCKETNT_SESSION_MSG_MAX];
    std::snprintf(status, sizeof(status),
                  "LAUNCH SPAWNED PID=%d LOG=%s", out->child_pid,
                  out->stdout_log[0] ? "m3/run/last-launch.log" : "none");
    copy_text(out->status, sizeof(out->status), status);
    session_audio_teardown(out);
    return POCKETNT_SESSION_OK;
  }
  copy_text(out->status, sizeof(out->status), "LAUNCH SPAWN FAILED (FORK)");
  m4::shader_cache_launch_end(cfg.data_dir, 1);
  session_audio_teardown(out);
  return POCKETNT_SESSION_ERR_SPAWN;
#else
  copy_text(out->status, sizeof(out->status),
            "LAUNCH SPAWN UNSUPPORTED ON THIS HOST");
  m4::shader_cache_launch_end(cfg.data_dir, 1);
  session_audio_teardown(out);
  return POCKETNT_SESSION_ERR_SPAWN;
#endif
}

void session_record_gamepad_key(LaunchSession* out, int android_keycode,
                                int down) {
  if (!out) return;
  input::gamepad_apply_android_key(&out->gamepad, android_keycode, down);
  input::gamepad_to_win_gi(&out->gamepad, &out->win_gi);
  out->gamepad_connected = out->gamepad.connected;
  out->gamepad_buttons = out->win_gi.buttons;
}

int session_record_touch(LaunchSession* out, int action, int pointer_count,
                         float x, float y, float second_x, float second_y,
                         long long time_ms) {
  if (!out) return 0;
  input::TrackpadEvent ev{};
  int emitted = 0;
  switch (action) {
    case 0: /* AMOTION_EVENT_ACTION_DOWN */
      input::trackpad_touch_down(&out->trackpad, pointer_count, x, y,
                                 time_ms);
      break;
    case 2: /* AMOTION_EVENT_ACTION_MOVE */
      emitted = input::trackpad_touch_move(&out->trackpad, pointer_count, x, y,
                                           second_x, second_y, time_ms, &ev);
      if (!emitted) {
        emitted = input::trackpad_tick(&out->trackpad, time_ms, &ev);
      }
      break;
    case 1: /* AMOTION_EVENT_ACTION_UP */
      emitted =
          input::trackpad_touch_up(&out->trackpad, pointer_count, time_ms, &ev);
      break;
    case 3: /* AMOTION_EVENT_ACTION_CANCEL */
      input::trackpad_reset(&out->trackpad);
      break;
    default:
      break;
  }
  if (emitted) {
    out->last_trackpad = ev;
    out->trackpad_last_type = ev.type;
    ++out->trackpad_events;
  }
  return emitted;
}

const char* session_result_text(int rc) {
  switch (rc) {
    case POCKETNT_SESSION_OK: return "session ready";
    case POCKETNT_SESSION_SETUP_REQUIRED: return "setup required (M3 bundle/runtime missing)";
    case POCKETNT_SESSION_ERR_ARG: return "bad argument";
    case POCKETNT_SESSION_ERR_BLOCKED_PATH: return "blocked shared-storage path";
    case POCKETNT_SESSION_ERR_SPAWN: return "launch spawn failed";
  }
  return "unknown";
}

}  // namespace pocketnt::m5
