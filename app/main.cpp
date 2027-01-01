#include <android/log.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "cpu_gate.h"
#include "m3_bootstrap.h"
#include "page_guard.hpp"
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
  int surface_rc = -1;
  bool ready = false;
  bool drawn = false;
  bool m3_checked = false;
};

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
  char json[2048] = {};
  int len = pocketnt_report_json(
      json, sizeof(json), &st->caps, &st->cpu, pocketnt_vk_abi_bits(), 16384,
      1, "SKIP app does not run offscreen triangle", -1, "not checked by app",
      -1, st->surface_report, st->surface_rc);
  if (len < 0) {
    __android_log_print(ANDROID_LOG_WARN, "PocketNT",
                        "report JSON failed: %d", len);
    return;
  }
  const int chunk = 800;
  int off = 0;
  bool first = true;
  while (off < len) {
    int n = len - off;
    if (n > chunk) n = chunk;
    __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                        first ? "PocketNT report: %.*s"
                              : "PocketNT report+: %.*s",
                        n, json + off);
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
      if (!(st->caps.status == 0 && start_surface(app, st))) {
        st->drawn = render_status(app);
      }
      log_device_report(st);
    }
  } else if (cmd == APP_CMD_TERM_WINDOW) {
    if (st) {
      stop_surface(st);
      st->drawn = false;
    }
  } else if (cmd == APP_CMD_WINDOW_RESIZED ||
             cmd == APP_CMD_CONTENT_RECT_CHANGED ||
             cmd == APP_CMD_WINDOW_REDRAW_NEEDED ||
             cmd == APP_CMD_GAINED_FOCUS || cmd == APP_CMD_RESUME) {
    if (!st) return;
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
  app->userData = &state;
  app->onAppCmd = handle_cmd;
  while (!app->destroyRequested) {
    android_poll_source* source = nullptr;
    int events = 0;
    const int timeout = (state.ready && !state.drawn && app->window) ? 100 : -1;
    int ident = ALooper_pollOnce(timeout, nullptr, &events,
                                 reinterpret_cast<void**>(&source));
    if (ident >= 0) {
      if (source) source->process(app, source);
    } else if (ident == ALOOPER_POLL_TIMEOUT) {
      if (state.ready && !state.drawn && app->window) {
        state.drawn = render_status(app);
      }
    } else if (ident != ALOOPER_POLL_WAKE) {
      usleep(10000);
    }
  }
  stop_surface(&state);
  app->userData = nullptr;
}
