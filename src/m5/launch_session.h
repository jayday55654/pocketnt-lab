#pragma once
#include <cstdint>

#include "audio_probe.h"
#include "input_layer.h"
#include "xinput_android.h"

/* Runtime launch session wiring for the Home/Desktop "Launch .exe" flow.
 *
 * It combines the validated app-private M3 launch plan (no HODLL64, exact
 * Wow64 registry, named-pipe flags, single-UID foreground process) with the
 * portable M4/M5 helpers: GPU/compat metadata, software BCn fallback flag,
 * RAM/VRAM budget, GPU/driver-keyed shader cache, DXVK/VKD3D-Proton hook
 * detection, audio init/teardown stub, gamepad/trackpad normalization, and the
 * loopback TCP/UDP + DNS/dual-stack readiness probe.
 *
 * Everything is gated on the real app-private M3 bundle/runtime/prefix. If
 * anything is missing, the session reports a Setup prompt and never crashes or
 * executes. A real Windows .exe is spawned only when allow_spawn is set, the
 * CPU is ARM64 with a passing CPU gate, and an app-private .exe target exists.
 * No Windows stdout is ever faked; Milestone 3 stays Blocked until real ARM64
 * phone stdout is observed. */

namespace pocketnt::m5 {

#define POCKETNT_SESSION_PATH_MAX 320
#define POCKETNT_SESSION_MSG_MAX 192

enum {
  POCKETNT_SESSION_OK = 0,
  POCKETNT_SESSION_SETUP_REQUIRED = 1,
  POCKETNT_SESSION_ERR_ARG = -1,
  POCKETNT_SESSION_ERR_BLOCKED_PATH = -2,
  POCKETNT_SESSION_ERR_SPAWN = -3,
};

struct LaunchSessionConfig {
  const char* data_dir = nullptr;
  const char* exe_path = nullptr; /* optional app-private .exe target */
  long host_page_bytes = 0;
  int safe_mode = 0;
  int allow_spawn = 0; /* 1 only from the real launch action */
  int cpu_gate_ok = 0;
  int is_arm64 = 0;
  const char* adapter_name = nullptr;
  const char* vendor = nullptr;
  const char* driver = nullptr;
  const char* gpu_family = nullptr;
  uint32_t vendor_id = 0;
  uint32_t device_id = 0;
  uint32_t driver_id = 0;
  uint32_t api_major = 0;
  uint32_t api_minor = 0;
  uint32_t api_patch = 0;
  int bcn_native = 0;
  int vulkan_ready = 0;
  int android_surface = 0;
  int extmem_fd = 0;
  int dmabuf = 0;
  int software = 0;
  uint64_t total_ram_mb = 0;
  uint64_t available_ram_mb = 0;
  const char* vk_icd_dir = nullptr; /* optional Vulkan ICD search dir override */
  int wow64_i386_fallback = 0; /* 1 = allow HODLL fallback for i386 targets */
};

struct LaunchSession {
  int prepared = 0;
  int setup_prompt = 0;
  int plan_rc = 0;
  int safe_mode = 0;
  int registry_valid = 0;
  int no_hodll64 = 1;
  int pipe_permissions_ok = 0;
  unsigned int named_pipe_flags = 0;
  int socket_dir_mode = 0;
  int spawn_ready = 0;
  int spawned = 0;
  int child_pid = -1;

  /* GPU/compat + budget + cache wiring. */
  int dxvk_hook = 0;
  int vkd3d_hook = 0;
  int dxvk_dlls_present = 0;
  int vkd3d_dlls_present = 0;
  int software_bcn = 0;
  int older_vulkan_fallback = 0;
  int compat_256_color = 0;
  int compat_d3d8 = 0;
  int compat_d3d9 = 0;
  int zero_copy_present = 0;
  int d3d9_frame_pacing_fps = 0;
  uint32_t compat_flags = 0;
  uint32_t supported_bcn_mask = 0;
  uint64_t vram_tier_mb = 0;
  uint32_t dxdiag_display_memory_mb = 0;
  uint64_t guest_ram_cap_mb = 0;
  uint64_t vram_cap_mb = 0;
  uint64_t shader_cache_cap_mb = 0;
  int shader_cache_ok = 0;
  /* Self-healing cache: 1 when a stale cache from a failed launch was
   * quarantined at the start of this session. */
  int cache_healed = 0;
  char cache_heal_report[48] = {};

  /* Audio readiness stub (integration is always 0: Oboe/SDL3 not linked). */
  PocketntAudioSession audio_session{};
  int audio_platform_ok = 0;
  int audio_ready = 0;
  int audio_open = 0;
  int audio_integration = 0;
  int audio_sample_rate = 0;
  int audio_buffer_frames = 0;
  int audio_buffer_ms = 0;
  int audio_underruns = 0;
  int audio_teardown_ok = 0;
  char audio_backend[24] = {};
  /* Item 9: XAudio2 -> AAudio stream request mapped in prepare_audio. */
  int aaudio_request_valid = 0;
  int aaudio_encoding = 0;
  int aaudio_channel_mask = 0;
  int aaudio_performance_mode = 0;
  int aaudio_frames_per_burst = 0;
  int aaudio_buffer_frames = 0;

  /* Network readiness (loopback TCP/UDP + DNS/dual-stack state). */
  int net_ready = 0;
  int net_ephemeral_bind = 0;
  int net_tcp_port = 0;
  int net_udp_port = 0;
  char net_status[96] = {};
  char net_dns[32] = {};
  char net_stack[64] = {};

  /* Input wiring. */
  int gamepad_connected = 0;
  uint32_t gamepad_buttons = 0;
  int trackpad_events = 0;
  int trackpad_last_type = 0;
  pocketnt::input::GamepadState gamepad{};
  pocketnt::input::WinGiGamepadReading win_gi{};
  pocketnt::input::TrackpadState trackpad{};
  pocketnt::input::TrackpadEvent last_trackpad{};
  pocketnt::input::XInputGamepad xinput_state{};
  int xinput_events = 0;

  /* Item 6: WOW64 translator plan for the target .exe. */
  int wow64_ready = 0;
  int wow64_is_32bit_x86 = 0;
  int wow64_target_class = 0;
  char wow64_status[128] = {};
  char wow64_amd64_translator[32] = {};
  char wow64_x86_translator[32] = {};
  char env_hodll[32] = {};

  /* Item 8: Wow64 registry values verified through RegistryStub. */
  int registry_stub_ok = 0;

  /* Item 7: page map plan for image/heap/stack on the host page size. */
  int page_map_ok = 0;
  int page_map_host_page_bytes = 0;
  unsigned long long page_map_guest_pages = 0;
  unsigned long long page_map_host_pages = 0;
  unsigned long long page_map_subpage_conflicts = 0;

  /* App-private paths and prepared environment. */
  char data_dir[POCKETNT_SESSION_PATH_MAX] = {};
  char runtime_dir[POCKETNT_SESSION_PATH_MAX] = {};
  char prefix_dir[POCKETNT_SESSION_PATH_MAX] = {};
  char wine_path[POCKETNT_SESSION_PATH_MAX] = {};
  char exe_path[POCKETNT_SESSION_PATH_MAX] = {};
  char run_dir[POCKETNT_SESSION_PATH_MAX] = {};
  char shader_cache_dir[POCKETNT_SESSION_PATH_MAX] = {};
  char stdout_log[POCKETNT_SESSION_PATH_MAX] = {};
  char env_wineprefix[POCKETNT_SESSION_PATH_MAX] = {};
  char env_wineloader[POCKETNT_SESSION_PATH_MAX] = {};
  char env_wineserver[POCKETNT_SESSION_PATH_MAX] = {};
  char env_winedlloverrides[192] = {};
  char env_dxvk_state_cache[POCKETNT_SESSION_PATH_MAX] = {};
  char env_dxvk_config[192] = {};
  int icd_found = 0;
  char env_vk_icd_filenames[POCKETNT_SESSION_PATH_MAX] = {};
  char env_pipe_flags[32] = {};
  char env_socket_dir_mode[16] = {};
  char prefix_reg_path[POCKETNT_SESSION_PATH_MAX] = {};
  char tmp_dir[POCKETNT_SESSION_PATH_MAX] = {};
  char env_home[POCKETNT_SESSION_PATH_MAX] = {};

  char status[POCKETNT_SESSION_MSG_MAX] = {};
  char setup_prompt_text[POCKETNT_SESSION_MSG_MAX] = {};
};

/* Builds the launch session: launch plan, hooks/config, budget/cache,
 * audio stub, network probe, and input state. Returns POCKETNT_SESSION_OK
 * when the runtime is present and prepared, POCKETNT_SESSION_SETUP_REQUIRED
 * (with setup_prompt=1) when the M3 bundle/runtime/prefix is missing, or a
 * negative error for bad arguments / blocked shared-storage paths. */
int session_prepare(const LaunchSessionConfig& cfg, LaunchSession* out);

/* Calls session_prepare, then spawns Wine only when spawn_ready is true
 * (allow_spawn + ARM64 CPU gate pass + app-private .exe target). The child
 * stdout/stderr goes to <run_dir>/last-launch.log; stdout is never faked.
 * Tearing down the audio stub happens before return (clean teardown). */
int session_launch(const LaunchSessionConfig& cfg, LaunchSession* out);

/* Clean audio stub teardown; returns 0 (idempotent), -1 on bad argument. */
int session_audio_teardown(LaunchSession* out);

/* Feeds Android gamepad key events through the same normalization used for
 * Windows.Gaming.Input-style pass-through. */
void session_record_gamepad_key(LaunchSession* out, int android_keycode,
                                int down);

/* Feeds an XInput gamepad state change through the XInput -> Android key
 * event mapping and updates the canonical GamepadState / WinGI reading. */
void session_record_xinput_state(LaunchSession* out,
                                 const pocketnt::input::XInputGamepad& state);

/* Feeds Android pointer events into trackpad mouse mode. `action` uses the
 * masked Android MotionEvent values: 0=DOWN, 1=UP, 2=MOVE, 3=CANCEL.
 * Returns 1 when a trackpad event (click/right-click/scroll/zoom) emitted. */
int session_record_touch(LaunchSession* out, int action, int pointer_count,
                         float x, float y, float second_x, float second_y,
                         long long time_ms);

const char* session_result_text(int rc);

}  // namespace pocketnt::m5
