#include <android/log.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "page_guard.hpp"

extern "C" int pocketnt_vk_can_load_icd(const char* icd_path);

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
  long page = 0;
  bool shim = false;
  int vk = -1;
  std::string driver;
  bool ready = false;
};

int probe_vulkan(std::string& driver) {
  char value[PROP_VALUE_MAX] = {};
  __system_property_get("ro.hardware.vulkan", value);
  driver = value;
  if (driver.empty()) return pocketnt_vk_can_load_icd("");

  const char* dirs[] = {"/vendor/lib64/hw/", "/system/lib64/hw/"};
  int rc = -2;
  for (const char* dir : dirs) {
    std::string path = std::string(dir) + "vulkan." + driver + ".so";
    if (access(path.c_str(), R_OK) != 0) continue;
    rc = pocketnt_vk_can_load_icd(path.c_str());
    if (rc == 0 || rc == -3) break;
  }
  return rc;
}

const char* vk_text(int rc) {
  switch (rc) {
    case 0: return "OK";
    case -1: return "NO DRIVER";
    case -2: return "LOAD FAILED";
    case -3: return "NO ICD ENTRY";
    default: return "ERROR";
  }
}

void render_status(android_app* app) {
  if (!app->window) return;
  auto* st = static_cast<State*>(app->userData);
  if (!st || !st->ready) return;
  if (ANativeWindow_setBuffersGeometry(app->window, 0, 0,
                                      WINDOW_FORMAT_RGBA_8888) != 0) {
    return;
  }
  ANativeWindow_Buffer b;
  if (ANativeWindow_lock(app->window, &b, nullptr) != 0) return;
  if (!b.bits || b.stride <= 0) {
    ANativeWindow_unlockAndPost(app->window);
    return;
  }

  const int w = b.width, h = b.height, stride = b.stride;
  auto* px = static_cast<uint32_t*>(b.bits);
  uint32_t bg = pack_color(0x0F1B2D, b.format);
  for (int y = 0; y < h; ++y) {
    uint32_t* row = px + y * stride;
    for (int x = 0; x < w; ++x) row[x] = bg;
  }

  char lines[5][48];
  uint32_t colors[5];
  int count = 0;
  colors[count++] = pack_color(0x7FD1FF, b.format);
  std::snprintf(lines[count - 1], 48, "POCKETNT LAB");
  colors[count++] = pack_color(0xEAF2FF, b.format);
  std::snprintf(lines[count - 1], 48, "PAGE SIZE: %ld BYTES", st->page);
  colors[count++] = pack_color(0xEAF2FF, b.format);
  std::snprintf(lines[count - 1], 48, "16 KB SHIM NEEDED: %s",
                st->shim ? "YES" : "NO");
  colors[count++] = pack_color(st->vk == 0 ? 0x7CE38B : 0xFFB454, b.format);
  if (st->vk < -3) {
    std::snprintf(lines[count - 1], 48, "VULKAN PROBE: ERROR %d", st->vk);
  } else {
    std::snprintf(lines[count - 1], 48, "VULKAN PROBE: %s", vk_text(st->vk));
  }
  if (!st->driver.empty()) {
    colors[count++] = pack_color(0xEAF2FF, b.format);
    std::snprintf(lines[count - 1], 48, "VULKAN DRIVER: %s",
                  st->driver.c_str());
  }

  int margin = std::max(12, w / 24);
  size_t max_len = 0;
  for (int i = 0; i < count; ++i) {
    max_len = std::max(max_len, std::strlen(lines[i]));
  }
  int scale = std::min((w - 2 * margin) / static_cast<int>(max_len * 6),
                       (h - 2 * margin) / (count * 10 - 3));
  scale = std::max(1, std::min(scale, 10));

  int y = std::max(margin, (h - (count * 10 - 3) * scale) / 2);
  for (int i = 0; i < count; ++i) {
    draw_text(px, w, h, stride, margin, y, scale, lines[i], colors[i]);
    y += 10 * scale;
  }
  ANativeWindow_unlockAndPost(app->window);
}

void handle_cmd(android_app* app, int32_t cmd) {
  auto* st = static_cast<State*>(app->userData);
  if (cmd == APP_CMD_INIT_WINDOW) {
    if (st && !st->ready) {
      auto page = pocketnt::shim::query_page_info();
      st->page = page.host_page_bytes;
      st->shim = page.requires_16k_translation;
      st->vk = probe_vulkan(st->driver);
      st->ready = true;
      __android_log_print(ANDROID_LOG_INFO, "PocketNT",
                          "host_page=%ld requires_16k_shim=%d vk_probe=%d",
                          page.host_page_bytes,
                          page.requires_16k_translation ? 1 : 0, st->vk);
    }
    render_status(app);
  } else if (cmd == APP_CMD_WINDOW_RESIZED ||
             cmd == APP_CMD_CONTENT_RECT_CHANGED) {
    render_status(app);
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
    while (ALooper_pollOnce(-1, nullptr, &events,
                            reinterpret_cast<void**>(&source)) >= 0) {
      if (source) source->process(app, source);
    }
  }
  app->userData = nullptr;
}
