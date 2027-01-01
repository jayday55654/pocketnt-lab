#include <android/input.h>
#include <android/keycodes.h>
#include <android/native_activity.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "audio_probe.h"
#include "cpu_gate.h"
#include "input_layer.h"
#include "net_probe.h"
#include "launch_session.h"
#include "shader_cache.h"
#include "m3_bootstrap.h"
#include "page_guard.hpp"
#include "ui_android.h"
#include "ui_model.h"
#include "ui_render.h"
#include "vk_caps.h"

namespace {

// 5x7 pixel font: 47 glyphs, 7 rows each, 2 hex digits per row (5 bits).
const char kGlyphs[] =
    "000000000000000e11111f1111111e11111e11111e0e11101010110e1e111111"
    "11111e1f10101e10101f1f10101e1010100e11101711110f1111111f1111110e"
    "04040404040e0702020202120c111214181412111010101010101f111b151511"
    "1111111915131111110e11111111110e1e11111e1010100e11111115120d1e11"
    "111e1412110f10100e01011e1f0404040404041111111111110e11111111110a"
    "0411111115151b1111110a040a111111110a040404041f01020408101f0e1113"
    "1519110e040c040404040e0e11010204081f1e01010e01011e02060a121f0202"
    "1f101e0101110e0608101e11110e1f0102040808080e11110e11110e0e11110f"
    "01020c000404000404000000001f00000000000000000c0c0204080808040208"
    "0402020204080101020408101000001f001f00000004041f0404000000000000"
    "001f0e110102040004";
const char kChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.()/=+_?";

int hexval(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }

uint32_t pack_color(uint32_t rgb, int fmt) {
  uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
  if (fmt == WINDOW_FORMAT_RGB_565) {
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
  }
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

void draw_text(uint32_t* p, int w, int h, int stride, int x, int y, int sc,
               const char* s, uint32_t color) {
  for (; *s; ++s, x += 6 * sc) {
    char c = *s;
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    int idx = 0;
    while (kChars[idx] && kChars[idx] != c) ++idx;
    if (!kChars[idx]) idx = 46;
    const char* g = kGlyphs + idx * 14;
    for (int row = 0; row < 7; ++row) {
      unsigned bits = (hexval(g[row * 2]) << 4) | hexval(g[row * 2 + 1]);
      for (int col = 0; col < 5; ++col) {
        if ((bits & (1 << (4 - col))) == 0) continue;
        for (int dy = 0; dy < sc; ++dy) {
          for (int dx = 0; dx < sc; ++dx) {
            int px = x + col * sc + dx, py = y + row * sc + dy;
            if (px >= 0 && px < w && py >= 0 && py < h) {
              p[py * stride + px] = color;
            }
          }
        }
      }
    }
  }
}

struct State {
  PocketntVkCaps caps{};
  PocketntCpuGate cpu{};
  PocketntVkSurface* surface = nullptr;
  char surface_report[384] = {};
  char report_json[2048] = {};
  int report_len = 0;
  int surface_rc = -1;
  bool ready = false;
  bool drawn = false;
  bool m3_checked = false;
  bool ui_mode = false;
  bool intent_checked = false;
  bool touch_tracking = false;
  bool smoke_mode = false;
  bool window_cpu_owned = false; /* ANativeWindow_lock used on this window */
  bool ui_window_flags_set = false;
  unsigned int ui_window_flags_applied = 0;
  int touch_down_x = -1;
  int touch_down_y = -1;
  int ui_w = 0;
  int ui_h = 0;
  PocketntUiState* ui = nullptr;
  pocketnt::input::GamepadState gamepad{};
  pocketnt::m5::LaunchSession launch{};
  android_app* app = nullptr;
};

State* g_shell_state = nullptr;
volatile int g_shell_active = 0;
volatile int g_shell_safe_mode = 0;

/* Java-shell bridge state: last M3 bootstrap report, tracked child, input. */
PocketntM3BootstrapReport g_last_bootstrap{};
int g_last_bootstrap_rc = 999;
pid_t g_child_pid = -1;
int g_child_running = 0;
int g_child_started = 0;
int g_child_exit = 0;
char g_shell_dns_csv[256] = {};
int g_shell_dns_vpn = 0;
pocketnt::input::GamepadState g_pad_state{};
pocketnt::input::WinGiGamepadReading g_pad_win{};
pocketnt::input::TrackpadState g_trackpad{};
char g_pad_last_key[24] = "none";

const char* pad_key_name(int code) {
  switch (code) {
    case 19: return "DPAD_UP";
    case 20: return "DPAD_DOWN";
    case 21: return "DPAD_LEFT";
    case 22: return "DPAD_RIGHT";
    case 96: return "A";
    case 97: return "B";
    case 99: return "X";
    case 100: return "Y";
    case 102: return "L1";
    case 103: return "R1";
    case 104: return "L2";
    case 105: return "R2";
    case 106: return "THUMB_L";
    case 107: return "THUMB_R";
    case 108: return "START";
    case 109: return "SELECT";
    case 110: return "MODE";
    default: return "KEY";
  }
}

void shell_kv(char* out, size_t cap, size_t* off, const char* key,
              const char* val);
void shell_kv_int(char* out, size_t cap, size_t* off, const char* key,
                  long long val);

void pad_snapshot(char* buf, size_t cap, size_t* off) {
  pocketnt::input::gamepad_to_win_gi(&g_pad_state, &g_pad_win);
  shell_kv_int(buf, cap, off, "pad_connected", g_pad_state.connected);
  shell_kv_int(buf, cap, off, "pad_buttons", g_pad_state.buttons);
  shell_kv_int(buf, cap, off, "pad_win_buttons", g_pad_win.buttons);
  shell_kv(buf, cap, off, "pad_last", g_pad_last_key);
  char num[64];
  snprintf(num, sizeof(num), "%.2f", g_pad_win.left_x);
  shell_kv(buf, cap, off, "pad_lx", num);
  snprintf(num, sizeof(num), "%.2f", g_pad_win.left_y);
  shell_kv(buf, cap, off, "pad_ly", num);
  snprintf(num, sizeof(num), "%.2f", g_pad_win.right_x);
  shell_kv(buf, cap, off, "pad_rx", num);
  snprintf(num, sizeof(num), "%.2f", g_pad_win.right_y);
  shell_kv(buf, cap, off, "pad_ry", num);
  snprintf(num, sizeof(num), "%.2f", g_pad_win.left_trigger);
  shell_kv(buf, cap, off, "pad_lt", num);
  snprintf(num, sizeof(num), "%.2f", g_pad_win.right_trigger);
  shell_kv(buf, cap, off, "pad_rt", num);
}

void shell_kv(char* out, size_t cap, size_t* off, const char* key,
              const char* val) {
  if (!out || !off || !key || *off >= cap) return;
  char clean[384];
  size_t j = 0;
  if (val) {
    for (const char* s = val; *s && j + 1 < sizeof(clean); ++s) {
      char c = *s;
      clean[j++] = (c == '\n' || c == '\r') ? ' ' : c;
    }
  }
  clean[j] = '\0';
  int n = snprintf(out + *off, cap - *off, "%s=%s\n", key, clean);
  if (n > 0) {
    *off += static_cast<size_t>(n);
    if (*off >= cap) *off = cap - 1;
  }
}

void shell_kv_int(char* out, size_t cap, size_t* off, const char* key,
                  long long val) {
  char num[48];
  snprintf(num, sizeof(num), "%lld", val);
  shell_kv(out, cap, off, key, num);
}

void stop_surface(State* st) {
  if (st->surface) {
    pocketnt_vk_surface_destroy(st->surface);
    st->surface = nullptr;
  }
}

void store_surface_result(State* st, const char* report, int rc) {
  const char* text =
      report && report[0] ? report : (rc == 0 ? "PASS" : "FAIL no report");
  snprintf(st->surface_report, sizeof(st->surface_report), "%s", text);
  st->surface_rc = rc;
}

void log_device_report(State* st) {
  if (!st || !st->ready) return;
  int len = pocketnt_report_json(
      st->report_json, sizeof(st->report_json), &st->caps, &st->cpu,
      pocketnt_vk_abi_bits(), 16384, 1,
      "SKIP app does not run offscreen triangle", -1, "not checked by app",
      -1, st->surface_report, st->surface_rc);
  if (len < 0) {
    st->report_json[0] = '\0';
    st->report_len = 0;
    __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                        "report JSON failed: %d", len);
    return;
  }
  st->report_len = len;
  const int chunk = 800;
  int off = 0;
  bool first = true;
  while (off < len) {
    int n = len - off;
    if (n > chunk) n = chunk;
    __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                        first ? "PocketNT report: %.*s"
                              : "PocketNT report+: %.*s",
                        n, st->report_json + off);
    off += n;
    first = false;
  }
}

bool start_surface(android_app* app, State* st) {
  if (st->surface) return true;
  char report[384] = {};
  st->surface = pocketnt_vk_surface_create(app->window, report,
                                           sizeof(report));
  const char* text =
      report[0] ? report : (st->surface ? "PASS" : "FAIL no report");
  store_surface_result(st, text, st->surface ? 0 : -1);
  __android_log_print(ANDROID_LOG_INFO, "PocketNT", "surface: %s", text);
  if (st->surface) st->drawn = true;
  return st->surface != nullptr;
}

const char* yes_no(int v) { return v ? "YES" : "NO"; }

bool render_status(android_app* app) {
  if (!app->window) return true;
  auto* st = static_cast<State*>(app->userData);
  if (!st || !st->ready) return true;
  if (ANativeWindow_setBuffersGeometry(app->window, 0, 0,
                                      WINDOW_FORMAT_RGBA_8888) != 0) {
    return false;
  }
  ANativeWindow_Buffer b;
  if (ANativeWindow_lock(app->window, &b, nullptr) != 0) return false;
  st->window_cpu_owned = true;
  if (!b.bits || b.stride <= 0) {
    ANativeWindow_unlockAndPost(app->window);
    return false;
  }

  const int w = b.width, h = b.height, stride = b.stride;
  auto* px = static_cast<uint32_t*>(b.bits);
  uint32_t bg = pack_color(0x0F1B2D, b.format);
  for (int y = 0; y < h; ++y) {
    uint32_t* row = px + y * stride;
    for (int x = 0; x < w; ++x) row[x] = bg;
  }

  const PocketntVkCaps& caps = st->caps;
  char lines[14][96];
  uint32_t colors[14];
  int count = 0;
  colors[count] = pack_color(0x7FD1FF, b.format);
  snprintf(lines[count++], 96, "POCKETNT LAB");
  colors[count] = pack_color(0xEAF2FF, b.format);
  snprintf(lines[count++], 96, "PAGE SIZE: %ld BYTES", caps.host_page_bytes);
  colors[count] = pack_color(caps.requires_16k_shim ? 0xFFE066 : 0xEAF2FF, b.format);
  snprintf(lines[count++], 96, "16 KB SHIM NEEDED: %s", yes_no(caps.requires_16k_shim));
  colors[count] = pack_color(caps.status == 0 ? 0x7CE38B : 0xFFB454, b.format);
  snprintf(lines[count++], 96, "VULKAN PROBE: %s", pocketnt_vk_status_text(caps.status));
  if (caps.status == 0) {
    colors[count] = pack_color(0xEAF2FF, b.format);
    snprintf(lines[count++], 96, "DRIVER: %s", caps.driver[0] ? caps.driver : "UNKNOWN");
    snprintf(lines[count++], 96, "VENDOR: %s 0X%04X",
             caps.vendor[0] ? caps.vendor : "UNKNOWN", caps.vendor_id);
    snprintf(lines[count++], 96, "GPU: %s", caps.device[0] ? caps.device : "UNKNOWN");
    snprintf(lines[count++], 96, "API %u.%u.%u  PROVIDER: %s",
             caps.api_major, caps.api_minor, caps.api_patch, caps.provider);
    colors[count] = pack_color(caps.single_process ? 0x7CE38B : 0xFFB454, b.format);
    snprintf(lines[count++], 96, "SINGLE-PROCESS: %s", yes_no(caps.single_process));
    colors[count] = pack_color(0xEAF2FF, b.format);
    snprintf(lines[count++], 96, "CROSS-PROCESS: %s  GPU FAMILY: %s",
             yes_no(caps.cross_process), caps.gpu_family);
    snprintf(lines[count++], 96, "BC:%s FD:%s DMABUF:%s GPL:%s",
             yes_no(caps.bcn), yes_no(caps.extmem_fd), yes_no(caps.dmabuf),
             yes_no(caps.gpl));
    if (caps.software) {
      colors[count] = pack_color(0xFFB454, b.format);
      snprintf(lines[count++], 96, "SOFTWARE VULKAN ACTIVE");
    }
    if (caps.fallback_reason[0] && strcmp(caps.fallback_reason, "none") != 0) {
      colors[count] = pack_color(0xFFE066, b.format);
      snprintf(lines[count++], 96, "FALLBACK: %s", caps.fallback_reason);
    }
  } else {
    colors[count] = pack_color(0xFFB454, b.format);
    snprintf(lines[count++], 96, "NO USABLE VULKAN GPU");
    snprintf(lines[count++], 96, "SOFTWARE FALLBACK MODE");
    colors[count] = pack_color(0xEAF2FF, b.format);
    snprintf(lines[count++], 96, "FALLBACK: %s",
             caps.fallback_reason[0] ? caps.fallback_reason : "NO VULKAN DRIVER");
  }
  const char* gate_label = "N/A";
  uint32_t gate_color = 0xEAF2FF;
  if (st->cpu.is_arm64) {
    gate_label = st->cpu.gate_ok ? "PASS" : "BLOCKED";
    gate_color = st->cpu.gate_ok ? 0x7CE38B : 0xFFB454;
  }
  colors[count] = pack_color(gate_color, b.format);
  snprintf(lines[count++], 96, "CPU: %s %d-BIT  GATE: %s", pocketnt_vk_abi_name(),
           pocketnt_vk_abi_bits(), gate_label);

  int margin = w / 24;
  if (margin < 12) margin = 12;
  size_t max_len = 0;
  for (int i = 0; i < count; ++i) {
    size_t len = strlen(lines[i]);
    if (len > max_len) max_len = len;
    if (len > 40) lines[i][40] = '\0';
    len = strlen(lines[i]);
    if (len > max_len) max_len = len;
  }
  max_len = 0;
  for (int i = 0; i < count; ++i) {
    size_t len = strlen(lines[i]);
    if (len > max_len) max_len = len;
  }
  int scale_w = (w - 2 * margin) / static_cast<int>(max_len * 6);
  int scale_h = (h - 2 * margin) / (count * 10 - 3);
  int scale = scale_w < scale_h ? scale_w : scale_h;
  if (scale > 10) scale = 10;
  if (scale < 1) scale = 1;

  int text_h = (count * 10 - 3) * scale;
  int y = (h - text_h) / 2;
  if (y < margin) y = margin;
  for (int i = 0; i < count; ++i) {
    draw_text(px, w, h, stride, margin, y, scale, lines[i], colors[i]);
    y += 10 * scale;
  }
  return ANativeWindow_unlockAndPost(app->window) == 0;
}

void copy_text(char* dst, size_t cap, const char* src) {
  if (dst && cap) snprintf(dst, cap, "%s", src ? src : "");
}

void fill_ui_device(android_app* app, State* st) {
  if (!st || !st->ui) return;
  PocketntUiDevice& d = st->ui->device;
  memset(&d, 0, sizeof(d));
  d.ready = 1;
  copy_text(d.abi, sizeof(d.abi), pocketnt_vk_abi_name());
  d.abi_bits = pocketnt_vk_abi_bits();
  d.page_size = st->caps.host_page_bytes;
  d.requires_16k_shim = st->caps.requires_16k_shim;
  d.is_arm64 = st->cpu.is_arm64;
  d.cpu_gate_ok = st->cpu.gate_ok;
  copy_text(d.cpu_gate, sizeof(d.cpu_gate), st->cpu.status);
  copy_text(d.cpu_missing, sizeof(d.cpu_missing), st->cpu.missing);
  d.vk_status = st->caps.status;
  copy_text(d.vk_status_text, sizeof(d.vk_status_text),
            pocketnt_vk_status_text(st->caps.status));
  copy_text(d.provider, sizeof(d.provider), st->caps.provider);
  copy_text(d.gpu_family, sizeof(d.gpu_family),
            st->caps.gpu_family[0] ? st->caps.gpu_family : "unknown");
  copy_text(d.driver, sizeof(d.driver), st->caps.driver);
  copy_text(d.device, sizeof(d.device), st->caps.device);
  copy_text(d.vendor, sizeof(d.vendor), st->caps.vendor);
  d.vendor_id = st->caps.vendor_id;
  d.api_major = st->caps.api_major;
  d.api_minor = st->caps.api_minor;
  d.api_patch = st->caps.api_patch;
  d.android_surface = st->caps.android_surface;
  d.single_process = st->caps.single_process;
  d.bcn = st->caps.bcn;
  d.software = st->caps.software;
  d.turnip_installed = st->caps.turnip_installed;
  d.battery_pct = -1;
  d.thermal_status = -1;
  d.network_state = -1;
  copy_text(d.app_version, sizeof(d.app_version), "0.3.1-alpha");
  if (app && app->activity) {
    pocketnt_ui_android_fill_runtime(app->activity, &d);
    pocketnt_ui_android_fill_insets(app->activity, &d);
  }
  copy_text(st->ui->device_report_json, sizeof(st->ui->device_report_json),
            st->report_json);
}

bool ensure_ui(android_app* app, State* st) {
  if (st->ui) return true;
  st->ui = static_cast<PocketntUiState*>(calloc(1, sizeof(PocketntUiState)));
  if (!st->ui) return false;
  const char* dir = (app && app->activity) ? app->activity->internalDataPath
                                           : nullptr;
  pocketnt_ui_state_init(st->ui, dir);
  int loaded = pocketnt_ui_state_load(st->ui);
  if (loaded < 0) {
    __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                        "ui: config corrupt, defaults restored");
  }
  if (dir && dir[0]) {
    snprintf(st->ui->last_crash_log_path,
             sizeof(st->ui->last_crash_log_path), "%s/logs/last-crash.log",
             dir);
  }
  fill_ui_device(app, st);
  pocketnt_ui_refresh_explorer(st->ui);
  pocketnt_ui_refresh_live_checks(st->ui);
  __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                      "ui: ready games=%d loaded=%d", st->ui->game_count,
                      loaded == 0 ? 1 : 0);
  return true;
}

bool render_ui(android_app* app) {
  auto* st = static_cast<State*>(app->userData);
  if (!st || !app->window || !st->ready) return true;
  if (!ensure_ui(app, st)) return true;
  const bool vk_window = st->surface != nullptr;
  int w = 0, h = 0, stride = 0;
  ANativeWindow_Buffer b{};
  if (vk_window) {
    w = ANativeWindow_getWidth(app->window);
    h = ANativeWindow_getHeight(app->window);
    if (w <= 0 || h <= 0) return false;
  } else {
    if (ANativeWindow_setBuffersGeometry(app->window, 0, 0,
                                        WINDOW_FORMAT_RGBA_8888) != 0) {
      return false;
    }
    if (ANativeWindow_lock(app->window, &b, nullptr) != 0) return false;
    st->window_cpu_owned = true;
    if (!b.bits || b.stride <= 0 || b.width <= 0 || b.height <= 0) {
      ANativeWindow_unlockAndPost(app->window);
      return false;
    }
    w = b.width;
    h = b.height;
    stride = b.stride;
  }
  uint32_t* frame =
      static_cast<uint32_t*>(malloc(static_cast<size_t>(w) * h * 4));
  if (!frame) {
    if (!vk_window) ANativeWindow_unlockAndPost(app->window);
    return false;
  }
  fill_ui_device(app, st);
  if (st->ui->explorer_open) pocketnt_ui_refresh_explorer(st->ui);
  unsigned int wf = pocketnt_ui_window_flags(st->ui);
  if (!st->ui_window_flags_set || wf != st->ui_window_flags_applied) {
    st->ui_window_flags_applied = wf;
    st->ui_window_flags_set = true;
    if (app->activity) {
      pocketnt_ui_android_apply_window_flags(app->activity, wf);
    }
  }
  PocketntUiCanvas canvas{w, h, frame};
  if (pocketnt_ui_render(st->ui, &canvas) != 0) {
    free(frame);
    if (!vk_window) ANativeWindow_unlockAndPost(app->window);
    return false;
  }
  bool ok = false;
  if (vk_window) {
    char report[384] = {};
    int rc = pocketnt_vk_surface_present_canvas(
        st->surface, frame, w, h, report, sizeof(report));
    if (rc == 0) {
      st->drawn = true;
    } else {
      __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                          "ui: Vulkan present failed: %s",
                          report[0] ? report : "unknown error");
      st->drawn = false;
    }
    ok = st->drawn;
  } else {
    auto* px = static_cast<uint32_t*>(b.bits);
    const int fmt = b.format;
    for (int y = 0; y < h; ++y) {
      uint32_t* row = px + y * stride;
      const uint32_t* src = frame + static_cast<size_t>(y) * w;
      for (int x = 0; x < w; ++x) {
        row[x] = pack_color(src[x] & 0xFFFFFFu, fmt);
      }
    }
    st->drawn = ANativeWindow_unlockAndPost(app->window) == 0;
    ok = st->drawn;
  }
  free(frame);
  st->ui_w = w;
  st->ui_h = h;
  return ok;
}

bool enter_ui(android_app* app, State* st, const char* how, int screen) {
  if (!st || !app->window) return false;
  if (!ensure_ui(app, st)) return false;
  /* Keep any Vulkan surface alive: it owns the ANativeWindow. UI frames are
   * presented through Vulkan instead of ANativeWindow_lock. */
  st->ui_mode = true;
  st->touch_tracking = false;
  st->ui->smoke_mode = st->smoke_mode ? 1 : 0;
  st->ui->screen = (screen >= 0 && screen <= 2) ? screen
                                                : POCKETNT_UI_SCREEN_HOME;
  st->ui->sheet_game = -1;
  st->ui->start_menu_open = 0;
  st->ui->explorer_open = 0;
  st->ui->hud_open = 0;
  st->ui->exit_requested = 0;
  fill_ui_device(app, st);
  pocketnt_ui_refresh_explorer(st->ui);
  pocketnt_ui_refresh_live_checks(st->ui);
  __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                      "ui: opened by %s screen=%d", how, st->ui->screen);
  return render_ui(app);
}

void exit_ui(android_app* app, State* st) {
  st->ui_mode = false;
  st->touch_tracking = false;
  if (!st->smoke_mode) {
    __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                        "ui: closed - normal launch finished");
    if (app && app->activity) ANativeActivity_finish(app->activity);
    return;
  }
  __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                      "ui: closed - back to Vulkan view");
  if (!app->window) return;
  if (st->surface) {
    char report[384] = {};
    int rc = pocketnt_vk_surface_render(st->surface, report,
                                        sizeof(report));
    const char* text =
        report[0] ? report : (rc == 0 ? "PASS" : "FAIL no report");
    store_surface_result(st, text, rc);
    if (rc == 0) {
      st->drawn = true;
      __android_log_print(ANDROID_LOG_INFO, "PocketNT", "surface: %s", text);
      log_device_report(st);
      return;
    }
    __android_log_print(ANDROID_LOG_WARN, "PocketNT", "surface: %s", text);
    stop_surface(st);
    if (st->window_cpu_owned) {
      st->drawn = render_status(app);
      return;
    }
  }
  if (st->caps.status == 0 && !st->window_cpu_owned &&
      start_surface(app, st)) {
    st->drawn = true;
    log_device_report(st);
  } else {
    st->drawn = render_status(app);
  }
}

bool process_ui_requests(android_app* app, State* st) {
  if (!st || !st->ui) return false;
  PocketntUiState* ui = st->ui;
  bool changed = false;
  if (ui->saf_picker_request) {
    ui->saf_picker_request = 0;
    if (app && app->activity) {
      pocketnt_ui_android_start_saf_picker(app->activity);
    }
    changed = true;
  }
  if (ui->own_window_request) {
    ui->own_window_request = 0;
    if (app && app->activity) {
      pocketnt_ui_android_request_own_window(app->activity);
    }
    snprintf(ui->notice, sizeof(ui->notice),
             "WINDOW OF ITS OWN: SEPARATE TASK CARD REQUESTED");
    changed = true;
  }
  if (ui->pin_shortcut_request) {
    ui->pin_shortcut_request = 0;
    if (app && app->activity) {
      pocketnt_ui_android_request_pin_shortcut(app->activity);
    }
    snprintf(ui->notice, sizeof(ui->notice),
             "ADD TO HOME SCREEN: PINNED SHORTCUT REQUESTED");
    changed = true;
  }
  if (ui->m3_bootstrap_request) {
    ui->m3_bootstrap_request = 0;
    const char* dir = (app && app->activity) ? app->activity->internalDataPath
                                             : nullptr;
    if (dir && dir[0]) {
      PocketntM3BootstrapReport rep{};
      int rc = pocketnt_m3_bootstrap_auto(dir, st->cpu.gate_ok, &rep);
      ui->live.m3_bootstrap_ran = 1;
      ui->live.m3_bootstrap_rc = rc;
      snprintf(ui->live.m3_bootstrap_preloader,
               sizeof(ui->live.m3_bootstrap_preloader), "%s",
               rep.preloader_action[0] ? rep.preloader_action : "none");
      pocketnt_ui_refresh_live_checks(ui);
      if (rc == POCKETNT_M3_OK) {
        snprintf(ui->notice, sizeof(ui->notice),
                 "M3 BOOTSTRAP OK - PRELOADER %s",
                 ui->live.m3_bootstrap_preloader);
        __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                            "m3 bootstrap (setup): PASS preloader=%s",
                            ui->live.m3_bootstrap_preloader);
      } else {
        snprintf(ui->live.m3_status, sizeof(ui->live.m3_status),
                 "M3 BOOTSTRAP NOT COMPLETED rc=%d (GATE/BUNDLE/IO)", rc);
        snprintf(ui->notice, sizeof(ui->notice),
                 "M3 BOOTSTRAP NOT COMPLETED rc=%d", rc);
        __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                            "m3 bootstrap (setup): rc=%d \"%s\"", rc,
                            rep.error[0] ? rep.error : "skipped");
      }
    } else {
      snprintf(ui->notice, sizeof(ui->notice),
               "M3 BOOTSTRAP: NO APP-PRIVATE DATA DIR");
    }
    pocketnt_ui_state_save(ui);
    changed = true;
  }
  if (ui->m3_launch_request) {
    ui->m3_launch_request = 0;
    const char* dir = (app && app->activity) ? app->activity->internalDataPath
                                             : nullptr;
    long page = st->caps.host_page_bytes > 0
                    ? static_cast<long>(st->caps.host_page_bytes)
                    : 4096;
    pocketnt::m5::LaunchSessionConfig cfg{};
    cfg.data_dir = dir;
    char exe[POCKETNT_SESSION_PATH_MAX] = {};
    if (app && app->activity &&
        pocketnt_ui_android_requested_exe(app->activity, exe,
                                          static_cast<int>(sizeof(exe))) &&
        exe[0]) {
      cfg.exe_path = exe;
    }
    cfg.host_page_bytes = page;
    cfg.allow_spawn = 1;
    cfg.cpu_gate_ok = st->cpu.gate_ok;
    cfg.is_arm64 = st->cpu.is_arm64;
    for (int i = 0; i < ui->game_count; ++i) {
      if (ui->games[i].safe_mode) cfg.safe_mode = 1;
    }
    if (g_shell_safe_mode) cfg.safe_mode = 1;
    cfg.adapter_name = st->caps.device;
    cfg.vendor = st->caps.vendor;
    cfg.driver = st->caps.driver;
    cfg.gpu_family = st->caps.gpu_family;
    cfg.vendor_id = st->caps.vendor_id;
    cfg.device_id = st->caps.device_id;
    cfg.driver_id = st->caps.driver_id;
    cfg.api_major = st->caps.api_major;
    cfg.api_minor = st->caps.api_minor;
    cfg.api_patch = st->caps.api_patch;
    cfg.bcn_native = st->caps.bcn;
    cfg.vulkan_ready = st->caps.status == 0 ? 1 : 0;
    cfg.android_surface = st->caps.android_surface;
    cfg.extmem_fd = st->caps.extmem_fd;
    cfg.dmabuf = st->caps.dmabuf;
    cfg.software = st->caps.software;
    cfg.total_ram_mb = ui->device.ram_total_mb > 0
                           ? static_cast<uint64_t>(ui->device.ram_total_mb)
                           : 0;
    cfg.available_ram_mb = ui->device.ram_avail_mb > 0
                               ? static_cast<uint64_t>(ui->device.ram_avail_mb)
                               : 0;
    int rc = pocketnt::m5::session_launch(cfg, &st->launch);
    pocketnt::m5::LaunchSession& ls = st->launch;
    const char* lstatus =
        ls.setup_prompt && ls.setup_prompt_text[0]
            ? ls.setup_prompt_text
            : (ls.status[0] ? ls.status
                            : pocketnt::m5::session_result_text(rc));
    snprintf(ui->m3_launch_status, sizeof(ui->m3_launch_status), "%s",
             lstatus);
    if (ls.setup_prompt) {
      snprintf(ui->notice, sizeof(ui->notice), "%s", lstatus);
      __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                          "m3 session: rc=%d setup_prompt=1 plan_rc=%d "
                          "status=\"%s\"",
                          rc, ls.plan_rc, lstatus);
    } else {
      snprintf(ui->notice, sizeof(ui->notice), "M3 LAUNCH: %s", lstatus);
      __android_log_print(rc == pocketnt::m5::POCKETNT_SESSION_OK
                              ? ANDROID_LOG_INFO
                              : ANDROID_LOG_WARN,
                          "PocketNT",
                          "m3 session: rc=%d prepared=%d safe_mode=%d "
                          "registry_valid=%d no_hodll64=%d pipe_flags=0x%08x "
                          "dxvk=%d vkd3d=%d software_bcn=%d cache=%d "
                          "audio_ready=%d audio_integration=%d audio_teardown=%d "
                          "net_ready=%d net_status=\"%s\" net_dns=\"%s\" "
                          "net_stack=\"%s\" spawned=%d child_pid=%d "
                          "status=\"%s\"",
                          rc, ls.prepared, ls.safe_mode, ls.registry_valid,
                          ls.no_hodll64, ls.named_pipe_flags, ls.dxvk_hook,
                          ls.vkd3d_hook, ls.software_bcn, ls.shader_cache_ok,
                          ls.audio_ready, ls.audio_integration,
                          ls.audio_teardown_ok, ls.net_ready, ls.net_status,
                          ls.net_dns, ls.net_stack, ls.spawned, ls.child_pid,
                          lstatus);
    }
    changed = true;
  }
  char saf_uri[POCKETNT_UI_URI_MAX + 8];
  if (pocketnt_ui_android_take_saf_result(saf_uri,
                                          static_cast<int>(sizeof(saf_uri)))) {
    if (saf_uri[0]) {
      if (pocketnt_ui_saf_select_tree(ui, saf_uri) == 0) {
        __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                            "ui: SAF tree selected - mapped to D: contract");
      }
    } else {
      snprintf(ui->notice, sizeof(ui->notice),
               "SAF PICKER CANCELED - D: UNCHANGED");
    }
    pocketnt_ui_state_save(ui);
    changed = true;
  }
  return changed;
}

void apply_ui_tap(android_app* app, State* st, int x, int y) {
  if (!st || !st->ui || st->ui_w <= 0 || st->ui_h <= 0) return;
  int changed = pocketnt_ui_tap(st->ui, st->ui_w, st->ui_h, x, y);
  if (st->ui->exit_requested) {
    exit_ui(app, st);
    return;
  }
  if (process_ui_requests(app, st)) changed = 1;
  if (changed) {
    if (pocketnt_ui_state_save(st->ui) != 0) {
      __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                          "ui: state save failed");
    }
    render_ui(app);
  }
}

int32_t handle_input(android_app* app, AInputEvent* event) {
  auto* st = static_cast<State*>(app->userData);
  if (!st || !st->ready) return 0;
  int32_t type = AInputEvent_getType(event);
  if (type == AINPUT_EVENT_TYPE_MOTION) {
    int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
    int x = static_cast<int>(AMotionEvent_getX(event, 0));
    int y = static_cast<int>(AMotionEvent_getY(event, 0));
    if (st->launch.prepared) {
      int pointer_count = static_cast<int>(AMotionEvent_getPointerCount(event));
      if (pointer_count < 1) pointer_count = 1;
      float second_x = static_cast<float>(x);
      float second_y = static_cast<float>(y);
      if (pointer_count > 1) {
        second_x = AMotionEvent_getX(event, 1);
        second_y = AMotionEvent_getY(event, 1);
      }
      pocketnt::m5::session_record_touch(
          &st->launch, action, pointer_count, static_cast<float>(x),
          static_cast<float>(y), second_x, second_y,
          static_cast<long long>(AMotionEvent_getEventTime(event)));
    }
    if (!st->ui_mode) {
      if (action == AMOTION_EVENT_ACTION_UP && app->window) {
        enter_ui(app, st, "tap", POCKETNT_UI_SCREEN_HOME);
        return 1;
      }
      return action == AMOTION_EVENT_ACTION_DOWN ? 1 : 0;
    }
    if (action == AMOTION_EVENT_ACTION_DOWN) {
      st->touch_down_x = x;
      st->touch_down_y = y;
      st->touch_tracking = true;
      return 1;
    }
    if (action == AMOTION_EVENT_ACTION_UP && st->touch_tracking) {
      st->touch_tracking = false;
      int dx = x - st->touch_down_x, dy = y - st->touch_down_y;
      if (dx > -24 && dx < 24 && dy > -24 && dy < 24) {
        apply_ui_tap(app, st, x, y);
      }
      return 1;
    }
    if (action == AMOTION_EVENT_ACTION_CANCEL) {
      st->touch_tracking = false;
      return 1;
    }
    return 1;
  }
  if (type == AINPUT_EVENT_TYPE_KEY) {
    int32_t key = AKeyEvent_getKeyCode(event);
    int32_t key_action = AKeyEvent_getAction(event);
    pocketnt::input::gamepad_apply_android_key(
        &st->gamepad, key, key_action == AKEY_EVENT_ACTION_DOWN ? 1 : 0);
    if (st->launch.prepared) {
      pocketnt::m5::session_record_gamepad_key(
          &st->launch, key, key_action == AKEY_EVENT_ACTION_DOWN ? 1 : 0);
    }
    if (key_action != AKEY_EVENT_ACTION_DOWN) {
      return st->ui_mode ? 1 : 0;
    }
    if (!st->ui_mode) {
      if (key == AKEYCODE_BACK || key == AKEYCODE_MENU ||
          key == AKEYCODE_DPAD_CENTER || key == AKEYCODE_ENTER) {
        enter_ui(app, st, "key", POCKETNT_UI_SCREEN_HOME);
        return 1;
      }
      return 0;
    }
    if (key == AKEYCODE_BACK) {
      if (st->ui->start_menu_open) {
        st->ui->start_menu_open = 0;
      } else if (st->ui->explorer_open) {
        st->ui->explorer_open = 0;
      } else if (st->ui->hud_open) {
        st->ui->hud_open = 0;
      } else if (st->ui->sheet_game >= 0) {
        st->ui->sheet_game = -1;
      } else if (st->ui->screen != POCKETNT_UI_SCREEN_HOME) {
        st->ui->screen = POCKETNT_UI_SCREEN_HOME;
      } else {
        exit_ui(app, st);
        return 1;
      }
      render_ui(app);
      return 1;
    }
    if (key == AKEYCODE_MENU) {
      st->ui->screen = POCKETNT_UI_SCREEN_DESKTOP;
      st->ui->start_menu_open = !st->ui->start_menu_open;
      st->ui->explorer_open = 0;
      st->ui->hud_open = 0;
      pocketnt_ui_refresh_explorer(st->ui);
      render_ui(app);
      return 1;
    }
    return 1;
  }
  return 0;
}

void handle_cmd(android_app* app, int32_t cmd) {
  auto* st = static_cast<State*>(app->userData);
  if (cmd == APP_CMD_INIT_WINDOW) {
    if (st && !st->ready) {
      const char* internal_dir = app->activity ? app->activity->internalDataPath : nullptr;
      const char* external_dir = app->activity ? app->activity->externalDataPath : nullptr;
      pocketnt_vk_set_data_dirs(internal_dir, external_dir);
      pocketnt_cpu_gate_query(&st->cpu);
      pocketnt_vk_probe_caps(&st->caps);
      st->ready = true;
      __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                          "cpu: abi=%s gate=%s hwcap=0x%lx fp=%d crc32=%d missing=\"%s\"",
                          pocketnt_vk_abi_name(), st->cpu.status, st->cpu.hwcap,
                          st->cpu.fp, st->cpu.crc32, st->cpu.missing);
      __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                          "host_page=%ld requires_16k_shim=%d vk_probe=%d",
                          st->caps.host_page_bytes,
                          st->caps.requires_16k_shim, st->caps.status);
      __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                          "caps: provider=%s driver=\"%s\" vendor=%s vendor_id=0x%04x "
                          "device=\"%s\" api=%u.%u.%u bcn=%d extmem_fd=%d dmabuf=%d "
                          "gpl=%d android_surface=%d single_process=%d cross_process=%d "
                          "software=%d gpu_family=%s turnip=%d cpu=%s bits=%d "
                          "cpu_gate=%s page=%ld shim=%d fallback_reason=\"%s\"",
                          st->caps.provider, st->caps.driver, st->caps.vendor,
                          st->caps.vendor_id, st->caps.device,
                          st->caps.api_major, st->caps.api_minor, st->caps.api_patch,
                          st->caps.bcn, st->caps.extmem_fd, st->caps.dmabuf,
                          st->caps.gpl, st->caps.android_surface,
                          st->caps.single_process, st->caps.cross_process,
                          st->caps.software, st->caps.gpu_family,
                          st->caps.turnip_installed, pocketnt_vk_abi_name(),
                          pocketnt_vk_abi_bits(), st->cpu.status,
                          st->caps.host_page_bytes,
                          st->caps.requires_16k_shim,
                          st->caps.fallback_reason[0] ? st->caps.fallback_reason : "none");
      if (!st->m3_checked) {
        st->m3_checked = true;
        PocketntM3BootstrapReport m3{};
        int m3rc =
            pocketnt_m3_bootstrap_auto(internal_dir, st->cpu.gate_ok, &m3);
        if (m3rc != POCKETNT_M3_SKIPPED) {
          __android_log_print(m3rc == POCKETNT_M3_OK ? ANDROID_LOG_INFO
                                                     : ANDROID_LOG_WARN,
                              "PocketNT",
                              "m3 bootstrap: %s rc=%d preloader=%s entries=%d \"%s\"",
                              m3rc == POCKETNT_M3_OK ? "PASS" : "FAIL", m3rc,
                              m3.preloader_action, m3.extracted_entries,
                              m3.error);
        }
      }
    }
    if (st && app->window) {
      st->window_cpu_owned = false;
      if (st->ui_mode) {
        if (st->smoke_mode && st->caps.status == 0 && !st->surface) {
          start_surface(app, st);
        }
        if (!g_shell_active) st->drawn = render_ui(app);
      } else {
        int req = app->activity
                      ? pocketnt_ui_android_requested_screen(app->activity)
                      : -1;
        st->smoke_mode =
            app->activity
                ? pocketnt_ui_android_requested_mode(app->activity) != 0
                : false;
        if (req >= 0) {
          enter_ui(app, st, "intent", req);
        } else if (!st->smoke_mode) {
          enter_ui(app, st, "default", POCKETNT_UI_SCREEN_HOME);
        } else {
          if (!(st->caps.status == 0 && start_surface(app, st))) {
            st->drawn = render_status(app);
          }
          log_device_report(st);
        }
      }
    }
  } else if (cmd == APP_CMD_TERM_WINDOW) {
    if (st) {
      stop_surface(st);
      st->touch_tracking = false;
      st->drawn = false;
      st->window_cpu_owned = false;
    }
  } else if (cmd == APP_CMD_WINDOW_RESIZED ||
             cmd == APP_CMD_CONTENT_RECT_CHANGED ||
             cmd == APP_CMD_WINDOW_REDRAW_NEEDED ||
             cmd == APP_CMD_GAINED_FOCUS || cmd == APP_CMD_RESUME) {
    if (!st) return;
    if (st->ui_mode) {
      if (app->window && !g_shell_active) st->drawn = render_ui(app);
      return;
    }
    if (st->surface) {
      char report[384] = {};
      int rc = pocketnt_vk_surface_render(st->surface, report,
                                          sizeof(report));
      if (rc == 0) {
        store_surface_result(st, report, 0);
        st->drawn = true;
        if (strstr(report, "recreated=") != nullptr) {
          __android_log_print(ANDROID_LOG_INFO, "PocketNT", "surface: %s",
                              report);
          log_device_report(st);
        }
      } else {
        store_surface_result(st, report, rc);
        if (rc == -2) {
          __android_log_print(ANDROID_LOG_INFO, "PocketNT", "surface: %s",
                              report);
        } else {
          __android_log_print(ANDROID_LOG_WARN, "PocketNT", "surface: %s",
                              report);
        }
        stop_surface(st);
        if (app->window && st->caps.status == 0 && start_surface(app, st)) {
          st->drawn = true;
        } else {
          st->drawn = render_status(app);
        }
        log_device_report(st);
      }
    } else {
      st->drawn = render_status(app);
    }
  }
}

}  // namespace

void android_main(android_app* app) {
  State state;
  state.app = app;
  g_shell_state = &state;
  app->userData = &state;
  app->onAppCmd = handle_cmd;
  app->onInputEvent = handle_input;
  while (!app->destroyRequested) {
    android_poll_source* source = nullptr;
    int events = 0;
    int timeout = -1;
    if (state.ui_mode && app->window) {
      timeout = 500;
    } else if (state.ready && !state.drawn && app->window) {
      timeout = 100;
    }
    int ident = ALooper_pollOnce(timeout, nullptr, &events,
                                 reinterpret_cast<void**>(&source));
    if (ident >= 0) {
      if (source) source->process(app, source);
    } else if (ident == ALOOPER_POLL_TIMEOUT) {
      if (state.ui_mode && app->window) {
        if (process_ui_requests(app, &state)) {
          pocketnt_ui_state_save(state.ui);
        }
        if (!g_shell_active) state.drawn = render_ui(app);
      } else if (state.ready && !state.drawn && app->window) {
        state.drawn = render_status(app);
      }
    } else if (ident != ALOOPER_POLL_WAKE) {
      usleep(10000);
    }
    if (state.ui_mode && state.ui && process_ui_requests(app, &state)) {
      pocketnt_ui_state_save(state.ui);
      if (app->window && !g_shell_active) state.drawn = render_ui(app);
    }
  }
  g_shell_state = nullptr;
  g_shell_active = 0;
  stop_surface(&state);
  if (state.ui) {
    free(state.ui);
    state.ui = nullptr;
  }
  app->userData = nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellInfo(JNIEnv* env, jclass) {
  char buf[4096];
  size_t off = 0;
  buf[0] = '\0';
  State* st = g_shell_state;
  if (!st) {
    shell_kv(buf, sizeof(buf), &off, "error", "no-native-state");
    return env ? env->NewStringUTF(buf) : nullptr;
  }
  if (st->ui) pocketnt_ui_refresh_live_checks(st->ui);
  shell_kv(buf, sizeof(buf), &off, "version", "0.3.1-alpha");
  shell_kv(buf, sizeof(buf), &off, "abi", pocketnt_vk_abi_name());
  shell_kv_int(buf, sizeof(buf), &off, "bits", pocketnt_vk_abi_bits());
  shell_kv_int(buf, sizeof(buf), &off, "page", st->caps.host_page_bytes);
  shell_kv_int(buf, sizeof(buf), &off, "shim", st->caps.requires_16k_shim);
  shell_kv(buf, sizeof(buf), &off, "cpu_gate", st->cpu.status);
  shell_kv_int(buf, sizeof(buf), &off, "cpu_ok", st->cpu.gate_ok);
  shell_kv_int(buf, sizeof(buf), &off, "arm64", st->cpu.is_arm64);
  shell_kv(buf, sizeof(buf), &off, "vk_status",
           pocketnt_vk_status_text(st->caps.status));
  shell_kv(buf, sizeof(buf), &off, "vk_rc", st->caps.status == 0 ? "ok" : "fallback");
  shell_kv(buf, sizeof(buf), &off, "provider", st->caps.provider);
  shell_kv(buf, sizeof(buf), &off, "gpu_family",
           st->caps.gpu_family[0] ? st->caps.gpu_family : "unknown");
  shell_kv(buf, sizeof(buf), &off, "driver", st->caps.driver);
  shell_kv(buf, sizeof(buf), &off, "device", st->caps.device);
  shell_kv(buf, sizeof(buf), &off, "vendor", st->caps.vendor);
  if (st->ui) {
    PocketntUiState* ui = st->ui;
    shell_kv_int(buf, sizeof(buf), &off, "m3_bundle", ui->live.m3_bundle_present);
    shell_kv_int(buf, sizeof(buf), &off, "m3_runtime", ui->live.m3_runtime_present);
    shell_kv_int(buf, sizeof(buf), &off, "m3_prefix", ui->live.m3_prefix_present);
    shell_kv(buf, sizeof(buf), &off, "m3_status", ui->live.m3_status);
    shell_kv_int(buf, sizeof(buf), &off, "storage_known", ui->live.storage_known);
    shell_kv_int(buf, sizeof(buf), &off, "storage_free_mb",
                 ui->live.storage_free_mb);
    shell_kv_int(buf, sizeof(buf), &off, "storage_total_mb",
                 ui->live.storage_total_mb);
    shell_kv_int(buf, sizeof(buf), &off, "saf_selected", ui->saf_selected);
    shell_kv(buf, sizeof(buf), &off, "d_label",
             ui->d_drive_label[0] ? ui->d_drive_label : "Not mapped");
    shell_kv_int(buf, sizeof(buf), &off, "games", ui->game_count);
    shell_kv_int(buf, sizeof(buf), &off, "ram_total_mb", ui->device.ram_total_mb);
    shell_kv_int(buf, sizeof(buf), &off, "ram_avail_mb", ui->device.ram_avail_mb);
    shell_kv_int(buf, sizeof(buf), &off, "battery", ui->device.battery_pct);
    shell_kv_int(buf, sizeof(buf), &off, "thermal", ui->device.thermal_status);
    shell_kv_int(buf, sizeof(buf), &off, "network", ui->device.network_state);
  } else {
    shell_kv_int(buf, sizeof(buf), &off, "m3_bundle", 0);
    shell_kv(buf, sizeof(buf), &off, "m3_status",
             "CHECKING - NATIVE WINDOW NOT READY");
    shell_kv(buf, sizeof(buf), &off, "d_label", "Not mapped");
    shell_kv_int(buf, sizeof(buf), &off, "games", 0);
  }
  shell_kv_int(buf, sizeof(buf), &off, "safe_mode", g_shell_safe_mode);
  shell_kv_int(buf, sizeof(buf), &off, "m3_bootstrap_rc", g_last_bootstrap_rc);
  shell_kv(buf, sizeof(buf), &off, "m3_preloader",
           g_last_bootstrap.preloader_action);
  shell_kv(buf, sizeof(buf), &off, "m3_bootstrap_error", g_last_bootstrap.error);
  shell_kv_int(buf, sizeof(buf), &off, "launch_started", g_child_started);
  shell_kv_int(buf, sizeof(buf), &off, "launch_running", g_child_running);
  shell_kv_int(buf, sizeof(buf), &off, "launch_exit", g_child_exit);
  return env ? env->NewStringUTF(buf) : nullptr;
}

extern "C" JNIEXPORT void JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellSetActive(JNIEnv*, jclass,
                                                             jboolean active) {
  g_shell_active = active ? 1 : 0;
}

extern "C" JNIEXPORT void JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellSetSafeMode(JNIEnv*, jclass,
                                                               jboolean on) {
  g_shell_safe_mode = on ? 1 : 0;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellBootstrap(JNIEnv*, jclass) {
  State* st = g_shell_state;
  if (!st) return -1;
  const char* dir = (st->app && st->app->activity)
                        ? st->app->activity->internalDataPath
                        : nullptr;
  if (!dir || !dir[0]) return -2;
  PocketntM3BootstrapReport rep{};
  int rc = pocketnt_m3_bootstrap_auto(dir, st->cpu.gate_ok, &rep);
  g_last_bootstrap = rep;
  g_last_bootstrap_rc = rc;
  if (st->ui) {
    st->ui->live.m3_bootstrap_ran = 1;
    st->ui->live.m3_bootstrap_rc = rc;
    snprintf(st->ui->live.m3_bootstrap_preloader,
             sizeof(st->ui->live.m3_bootstrap_preloader), "%s",
             rep.preloader_action[0] ? rep.preloader_action : "none");
    pocketnt_ui_refresh_live_checks(st->ui);
    if (rc != POCKETNT_M3_OK) {
      snprintf(st->ui->live.m3_status, sizeof(st->ui->live.m3_status),
               "M3 BOOTSTRAP NOT COMPLETED rc=%d (GATE/BUNDLE/IO)", rc);
    }
    pocketnt_ui_state_save(st->ui);
  }
  if (rc == POCKETNT_M3_OK) {
    __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                        "m3 bootstrap (setup): PASS preloader=%s",
                        rep.preloader_action[0] ? rep.preloader_action
                                                : "none");
  } else {
    __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                        "m3 bootstrap (setup): rc=%d \"%s\"", rc,
                        rep.error[0] ? rep.error : "skipped");
  }
  return rc;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellBootstrapReport(
    JNIEnv* env, jclass) {
  char buf[1024];
  size_t off = 0;
  buf[0] = '\0';
  shell_kv_int(buf, sizeof(buf), &off, "rc", g_last_bootstrap_rc);
  shell_kv_int(buf, sizeof(buf), &off, "ok", g_last_bootstrap.ok);
  shell_kv(buf, sizeof(buf), &off, "preloader",
           g_last_bootstrap.preloader_action);
  shell_kv(buf, sizeof(buf), &off, "error",
           g_last_bootstrap.error[0]
               ? g_last_bootstrap.error
               : pocketnt_m3_result_text(g_last_bootstrap_rc));
  shell_kv_int(buf, sizeof(buf), &off, "entries",
               g_last_bootstrap.extracted_entries);
  shell_kv_int(buf, sizeof(buf), &off, "files",
               g_last_bootstrap.extracted_files);
  shell_kv_int(buf, sizeof(buf), &off, "bytes",
               (long long)g_last_bootstrap.extracted_bytes);
  return env ? env->NewStringUTF(buf) : nullptr;
}

extern "C" JNIEXPORT void JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellSetDns(
    JNIEnv* env, jclass, jstring jcsv, jboolean vpn) {
  g_shell_dns_csv[0] = '\0';
  g_shell_dns_vpn = vpn ? 1 : 0;
  if (!env || !jcsv) return;
  const char* chars = env->GetStringUTFChars(jcsv, nullptr);
  if (!chars) return;
  size_t j = 0;
  for (const char* s = chars; *s && j + 1 < sizeof(g_shell_dns_csv); ++s) {
    char c = *s;
    g_shell_dns_csv[j++] = (c == '\n' || c == '\r') ? ' ' : c;
  }
  g_shell_dns_csv[j] = '\0';
  env->ReleaseStringUTFChars(jcsv, chars);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellProbe(JNIEnv* env, jclass) {
  PocketntAudioProbe ap{};
  PocketntNetProbe np{};
  int arc = pocketnt_audio_probe_run(&ap);
  pocketnt_net_probe_set_active_dns(g_shell_dns_csv[0] ? g_shell_dns_csv
                                                       : nullptr,
                                    g_shell_dns_vpn);
  int nrc = pocketnt_net_probe_run(&np);
  char buf[2048];
  size_t off = 0;
  buf[0] = '\0';
  shell_kv_int(buf, sizeof(buf), &off, "audio_rc", arc);
  shell_kv_int(buf, sizeof(buf), &off, "aaudio", ap.aaudio);
  shell_kv_int(buf, sizeof(buf), &off, "opensles", ap.opensles);
  shell_kv_int(buf, sizeof(buf), &off, "sdl3", ap.sdl3);
  shell_kv_int(buf, sizeof(buf), &off, "audio_platform", ap.platform_ok);
  shell_kv_int(buf, sizeof(buf), &off, "audio_integration", ap.integration);
  shell_kv(buf, sizeof(buf), &off, "audio_backend", ap.backend);
  shell_kv_int(buf, sizeof(buf), &off, "audio_rate", ap.sample_rate);
  shell_kv_int(buf, sizeof(buf), &off, "audio_buffer", ap.buffer_frames);
  shell_kv_int(buf, sizeof(buf), &off, "net_rc", nrc);
  shell_kv_int(buf, sizeof(buf), &off, "net_tcp", np.tcp_loopback);
  shell_kv_int(buf, sizeof(buf), &off, "net_udp", np.udp_loopback);
  shell_kv_int(buf, sizeof(buf), &off, "net_queued", np.udp_queued_send);
  shell_kv_int(buf, sizeof(buf), &off, "net_ready", np.ready);
  shell_kv_int(buf, sizeof(buf), &off, "net_ephemeral", np.ephemeral_bind);
  shell_kv_int(buf, sizeof(buf), &off, "net_tcp_port", np.tcp_port);
  shell_kv_int(buf, sizeof(buf), &off, "net_udp_port", np.udp_port);
  shell_kv_int(buf, sizeof(buf), &off, "net_dns_v4", np.dns_ipv4);
  shell_kv_int(buf, sizeof(buf), &off, "net_dns_v6", np.dns_ipv6);
  shell_kv(buf, sizeof(buf), &off, "net_dns_state", np.dns_state);
  shell_kv(buf, sizeof(buf), &off, "net_stack_state", np.stack_state);
  shell_kv(buf, sizeof(buf), &off, "net_status", np.status);
  shell_kv_int(buf, sizeof(buf), &off, "net_vpn", np.vpn_network);
  shell_kv_int(buf, sizeof(buf), &off, "net_active_dns_count",
               np.active_dns_count);
  shell_kv(buf, sizeof(buf), &off, "net_active_dns", np.active_dns_servers);
  shell_kv(buf, sizeof(buf), &off, "net_active_dns_state",
           np.active_dns_state);
  return env ? env->NewStringUTF(buf) : nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellLaunch(
    JNIEnv* env, jclass, jstring jexe) {
  char buf[3072];
  size_t off = 0;
  buf[0] = '\0';
  State* st = g_shell_state;
  if (!st || !env || !jexe) {
    shell_kv_int(buf, sizeof(buf), &off, "rc", -1);
    shell_kv(buf, sizeof(buf), &off, "status", "no native state");
    return env ? env->NewStringUTF(buf) : nullptr;
  }
  const char* exe_chars = env->GetStringUTFChars(jexe, nullptr);
  char exe[POCKETNT_SESSION_PATH_MAX] = {};
  if (exe_chars) {
    snprintf(exe, sizeof(exe), "%s", exe_chars);
    env->ReleaseStringUTFChars(jexe, exe_chars);
  }
  const char* dir = (st->app && st->app->activity)
                        ? st->app->activity->internalDataPath
                        : nullptr;
  long page = st->caps.host_page_bytes > 0
                  ? static_cast<long>(st->caps.host_page_bytes)
                  : 4096;
  pocketnt::m5::LaunchSessionConfig cfg{};
  cfg.data_dir = dir;
  cfg.exe_path = exe[0] ? exe : nullptr;
  cfg.host_page_bytes = page;
  cfg.allow_spawn = 1;
  cfg.cpu_gate_ok = st->cpu.gate_ok;
  cfg.is_arm64 = st->cpu.is_arm64;
  cfg.safe_mode = g_shell_safe_mode ? 1 : 0;
  if (st->ui) {
    for (int i = 0; i < st->ui->game_count; ++i) {
      if (st->ui->games[i].safe_mode) cfg.safe_mode = 1;
    }
  }
  cfg.adapter_name = st->caps.device;
  cfg.vendor = st->caps.vendor;
  cfg.driver = st->caps.driver;
  cfg.gpu_family = st->caps.gpu_family;
  cfg.vendor_id = st->caps.vendor_id;
  cfg.device_id = st->caps.device_id;
  cfg.driver_id = st->caps.driver_id;
  cfg.api_major = st->caps.api_major;
  cfg.api_minor = st->caps.api_minor;
  cfg.api_patch = st->caps.api_patch;
  cfg.bcn_native = st->caps.bcn;
  cfg.vulkan_ready = st->caps.status == 0 ? 1 : 0;
  cfg.android_surface = st->caps.android_surface;
  cfg.extmem_fd = st->caps.extmem_fd;
  cfg.dmabuf = st->caps.dmabuf;
  cfg.software = st->caps.software;
  if (st->ui) {
    cfg.total_ram_mb = st->ui->device.ram_total_mb > 0
                           ? static_cast<uint64_t>(st->ui->device.ram_total_mb)
                           : 0;
    cfg.available_ram_mb =
        st->ui->device.ram_avail_mb > 0
            ? static_cast<uint64_t>(st->ui->device.ram_avail_mb)
            : 0;
  }
  static pocketnt::m5::LaunchSession session;
  memset(&session, 0, sizeof(session));
  int rc = pocketnt::m5::session_launch(cfg, &session);
  g_child_started = 0;
  g_child_running = 0;
  g_child_pid = -1;
  g_child_exit = 0;
  if (session.spawned && session.child_pid > 0) {
    g_child_pid = static_cast<pid_t>(session.child_pid);
    g_child_running = 1;
    g_child_started = 1;
  } else if (!session.setup_prompt) {
    g_child_started = 1;
    /* No child is running: end the crash marker cleanly. */
    if (dir && dir[0]) pocketnt::m4::shader_cache_launch_end(dir, 1);
  } else if (dir && dir[0]) {
    pocketnt::m4::shader_cache_launch_end(dir, 1);
  }
  const char* lstatus = session.setup_prompt && session.setup_prompt_text[0]
                            ? session.setup_prompt_text
                            : (session.status[0]
                                   ? session.status
                                   : pocketnt::m5::session_result_text(rc));
  shell_kv_int(buf, sizeof(buf), &off, "rc", rc);
  shell_kv_int(buf, sizeof(buf), &off, "setup_prompt", session.setup_prompt);
  shell_kv_int(buf, sizeof(buf), &off, "prepared", session.prepared);
  shell_kv_int(buf, sizeof(buf), &off, "spawned", session.spawned);
  shell_kv_int(buf, sizeof(buf), &off, "child_pid", session.child_pid);
  shell_kv(buf, sizeof(buf), &off, "status", lstatus);
  shell_kv(buf, sizeof(buf), &off, "stdout_log", session.stdout_log);
  shell_kv(buf, sizeof(buf), &off, "wine_path", session.wine_path);
  shell_kv_int(buf, sizeof(buf), &off, "safe_mode", session.safe_mode);
  shell_kv_int(buf, sizeof(buf), &off, "registry_valid", session.registry_valid);
  shell_kv_int(buf, sizeof(buf), &off, "no_hodll64", session.no_hodll64);
  char hex[32];
  snprintf(hex, sizeof(hex), "0x%08x", session.named_pipe_flags);
  shell_kv(buf, sizeof(buf), &off, "pipe_flags", hex);
  shell_kv_int(buf, sizeof(buf), &off, "dxvk", session.dxvk_hook);
  shell_kv_int(buf, sizeof(buf), &off, "vkd3d", session.vkd3d_hook);
  shell_kv_int(buf, sizeof(buf), &off, "audio_ready", session.audio_ready);
  shell_kv_int(buf, sizeof(buf), &off, "net_ready", session.net_ready);
  shell_kv(buf, sizeof(buf), &off, "net_status", session.net_status);
  shell_kv_int(buf, sizeof(buf), &off, "cache_healed", session.cache_healed);
  shell_kv(buf, sizeof(buf), &off, "cache_heal", session.cache_heal_report);
  shell_kv_int(buf, sizeof(buf), &off, "plan_rc", session.plan_rc);
  __android_log_print(
      rc == pocketnt::m5::POCKETNT_SESSION_OK ? ANDROID_LOG_INFO
                                               : ANDROID_LOG_WARN,
      "PocketNT",
      "shell m3 launch: rc=%d setup_prompt=%d spawned=%d pid=%d status=\"%s\"",
      rc, session.setup_prompt, session.spawned, session.child_pid, lstatus);
  return env->NewStringUTF(buf);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellPollLaunch(JNIEnv* env,
                                                              jclass) {
  char buf[256];
  size_t off = 0;
  buf[0] = '\0';
  if (g_child_running && g_child_pid > 0) {
    int status = 0;
    pid_t r = waitpid(g_child_pid, &status, WNOHANG);
    if (r == g_child_pid) {
      g_child_running = 0;
      g_child_exit = WIFEXITED(status) ? WEXITSTATUS(status)
                                        : 128 + WTERMSIG(status);
      g_child_pid = -1;
      const char* dir = (g_shell_state && g_shell_state->app &&
                         g_shell_state->app->activity)
                            ? g_shell_state->app->activity->internalDataPath
                            : nullptr;
      if (dir && dir[0]) {
        pocketnt::m4::shader_cache_launch_end(dir, g_child_exit == 0 ? 1 : 0);
      }
    } else if (r < 0) {
      g_child_running = 0;
      g_child_exit = -1;
      g_child_pid = -1;
      const char* dir = (g_shell_state && g_shell_state->app &&
                         g_shell_state->app->activity)
                            ? g_shell_state->app->activity->internalDataPath
                            : nullptr;
      if (dir && dir[0]) pocketnt::m4::shader_cache_launch_end(dir, 0);
    }
  }
  shell_kv_int(buf, sizeof(buf), &off, "started", g_child_started);
  shell_kv_int(buf, sizeof(buf), &off, "running", g_child_running);
  shell_kv_int(buf, sizeof(buf), &off, "exit_code", g_child_exit);
  return env ? env->NewStringUTF(buf) : nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellGamepadKey(
    JNIEnv* env, jclass, jint code, jboolean down) {
  pocketnt::input::gamepad_apply_android_key(&g_pad_state, code,
                                             down ? 1 : 0);
  snprintf(g_pad_last_key, sizeof(g_pad_last_key), "%s",
           pad_key_name(code));
  char buf[512];
  size_t off = 0;
  buf[0] = '\0';
  pad_snapshot(buf, sizeof(buf), &off);
  return env ? env->NewStringUTF(buf) : nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellGamepadAxis(
    JNIEnv* env, jclass, jint axis, jfloat value) {
  pocketnt::input::gamepad_apply_sdl_axis(&g_pad_state, axis, value);
  snprintf(g_pad_last_key, sizeof(g_pad_last_key), "AXIS_%d", axis);
  char buf[512];
  size_t off = 0;
  buf[0] = '\0';
  pad_snapshot(buf, sizeof(buf), &off);
  return env ? env->NewStringUTF(buf) : nullptr;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_pocketnt_lab_PocketntActivity_nativeShellTrackpad(
    JNIEnv*, jclass, jint action, jint pointers, jfloat x, jfloat y,
    jfloat x2, jfloat y2, jlong time_ms) {
  pocketnt::input::TrackpadEvent ev{};
  int emitted = 0;
  switch (action) {
    case 0:
      pocketnt::input::trackpad_touch_down(&g_trackpad, pointers, x, y,
                                           time_ms);
      break;
    case 2:
      emitted = pocketnt::input::trackpad_touch_move(
          &g_trackpad, pointers, x, y, x2, y2, time_ms, &ev);
      if (!emitted) {
        emitted = pocketnt::input::trackpad_tick(&g_trackpad, time_ms, &ev);
      }
      break;
    case 1:
      emitted = pocketnt::input::trackpad_touch_up(&g_trackpad, pointers,
                                                   time_ms, &ev);
      break;
    case 3:
      pocketnt::input::trackpad_reset(&g_trackpad);
      break;
    default:
      break;
  }
  return emitted ? ev.type : 0;
}
