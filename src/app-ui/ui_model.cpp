#include "ui_model.h"

#include "path_gate.hpp"

#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <unistd.h>

namespace {

constexpr size_t kFsPath = 512;
constexpr int kMaxFiles = 512;
constexpr unsigned long long kMaxBytes = 32ULL * 1024 * 1024;
constexpr int kMaxCrashLogBytes = 2048;
constexpr size_t kDiagCap = 24576;

/* Pinned versions match config/upstreams.json. Keep this table in sync. */
const PocketntUiComponent kComponents[] = {
    {"box64", "Box64", "v0.4.6", "MIT", "M3", 1, 0, nullptr},
    {"fex", "FEX-Emu", "FEX-2612.1", "MIT", "M3", 1, 0, nullptr},
    {"proton-wine", "proton-wine", "proton-11.0-3-20261229",
     "LGPL-2.1-or-later", "M3", 1, 0, nullptr},
    {"dxvk", "DXVK", "v3.2.1", "Zlib", "M4", 0, 0, nullptr},
    {"vkd3d-proton", "VKD3D-Proton", "v3.2", "LGPL-2.1", "M4", 0, 0, nullptr},
    {"sdl3", "SDL3", "release-3.4.22", "Zlib", "M5", 0, 0, nullptr},
    {"mesa-turnip-panvk", "Mesa Turnip/PanVK", "mesa-26.3.3 (27.0-devel tracking)",
     "MIT", "M2/M4", 0, 1, "advisory: manual tag tracking"},
    {"ntsync-android", "ntsync-android", "v0.2.0", "LGPL-3.0", "M3", 0, 1,
     "advisory: kernel-gated NTSync"},
    {"pocketnt-advisory", "PocketNT (everettjf)", "v0.6.3", "GPL-3.0",
     "REFERENCE ONLY", 0, 1,
     "feature-parity reference only \xe2\x80\x94 do not copy code"},
};

void copy_str(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  std::snprintf(dst, cap, "%s", src ? src : "");
}

void set_notice(PocketntUiState* s, const char* msg) {
  if (s) copy_str(s->notice, sizeof(s->notice), msg);
}

bool safe_path(const char* p) {
  return p && p[0] &&
         pocketnt::path_gate::is_safe_absolute_path(p) &&
         !pocketnt::path_gate::is_blocked_shared_path(p);
}

bool is_shared_uri(const char* uri) {
  if (!uri) return true;
  if (std::strstr(uri, "/sdcard") || std::strstr(uri, "/storage") ||
      std::strstr(uri, "/mnt/") || std::strstr(uri, "/media/") ||
      std::strstr(uri, "/data/media")) {
    return true;
  }
  return pocketnt::path_gate::is_blocked_shared_prefix(uri);
}

bool id_ok(const char* id) {
  if (!id || !id[0]) return false;
  size_t n = 0;
  for (const char* p = id; *p; ++p, ++n) {
    char c = *p;
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
          c == '_')) {
      return false;
    }
  }
  return n < 40;
}

void encode_value(const char* in, char* out, size_t cap) {
  if (!out || cap == 0) return;
  size_t o = 0;
  for (const unsigned char* p =
           reinterpret_cast<const unsigned char*>(in ? in : "");
       *p && o + 4 < cap; ++p) {
    if (*p >= 0x21 && *p <= 0x7e && *p != '%') {
      out[o++] = static_cast<char>(*p);
    } else {
      std::snprintf(out + o, cap - o, "%%%02X", *p);
      o += 3;
    }
  }
  out[o] = '\0';
}

int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

void decode_value(const char* in, char* out, size_t cap) {
  if (!out || cap == 0) return;
  size_t o = 0;
  for (const char* p = in ? in : ""; *p && o + 1 < cap; ++p) {
    if (*p == '%' && p[1] && p[2]) {
      int hi = hexval(p[1]), lo = hexval(p[2]);
      if (hi >= 0 && lo >= 0) {
        out[o++] = static_cast<char>((hi << 4) | lo);
        p += 2;
        continue;
      }
    }
    out[o++] = *p;
  }
  out[o] = '\0';
}

int split_commas(char* line, char* out[], int max_out) {
  if (max_out <= 0) return 0;
  out[0] = line;
  int n = 1;
  for (char* p = line; *p; ++p) {
    if (*p == ',') {
      *p = '\0';
      if (n < max_out) out[n] = p + 1;
      ++n;
    }
  }
  return n;
}

void sanitize_profile(PocketntUiProfile* p) {
  if (!p) return;
  if (p->translator != POCKETNT_TRANSLATOR_BOX64 &&
      p->translator != POCKETNT_TRANSLATOR_FEX) {
    p->translator = POCKETNT_TRANSLATOR_BOX64;
  }
  if (p->driver < POCKETNT_DRIVER_AUTO || p->driver > POCKETNT_DRIVER_SYSTEM) {
    p->driver = POCKETNT_DRIVER_AUTO;
  }
  if (p->resolution < POCKETNT_RES_720P ||
      p->resolution > POCKETNT_RES_NATIVE) {
    p->resolution = POCKETNT_RES_720P;
  }
  if (p->fps_cap != 30 && p->fps_cap != 45 && p->fps_cap != 60 &&
      p->fps_cap != 120) {
    p->fps_cap = 60;
  }
  if (p->upscaling != POCKETNT_UPSCALE_OFF &&
      p->upscaling != POCKETNT_UPSCALE_FSR) {
    p->upscaling = POCKETNT_UPSCALE_OFF;
  }
  if (p->software_bcn != 0 && p->software_bcn != 1) p->software_bcn = 0;
  if (p->controller_layout < POCKETNT_CONTROLLER_TOUCH ||
      p->controller_layout > POCKETNT_CONTROLLER_8BITDO) {
    p->controller_layout = POCKETNT_CONTROLLER_TOUCH;
  }
  if (std::strcmp(p->translator_flags, "default") != 0 &&
      std::strcmp(p->translator_flags, "safe") != 0) {
    copy_str(p->translator_flags, sizeof(p->translator_flags), "default");
  }
}

int resolution_rank(int r) {
  if (r < POCKETNT_RES_720P || r > POCKETNT_RES_NATIVE) return 0;
  return r;
}

bool make_path(const char* a, const char* b, char* out, size_t cap) {
  if (!a || !b || cap == 0) return false;
  int n = std::snprintf(out, cap, "%s/%s", a, b);
  return n > 0 && static_cast<size_t>(n) < cap;
}

bool ensure_dir_tree(const char* dir) {
  if (!safe_path(dir)) return false;
  char cur[kFsPath];
  size_t len = std::strlen(dir);
  if (len == 0 || len >= sizeof(cur)) return false;
  std::memcpy(cur, dir, len + 1);
  for (size_t i = 1; i <= len; ++i) {
    if (cur[i] == '/' || cur[i] == '\0') {
      char saved = cur[i];
      cur[i] = '\0';
      struct stat st {};
      if (lstat(cur, &st) == 0) {
        if (!S_ISDIR(st.st_mode)) return false;
      } else if (errno == ENOENT) {
        if (mkdir(cur, 0755) != 0 && errno != EEXIST) return false;
      } else {
        return false;
      }
      cur[i] = saved;
    }
  }
  return true;
}

bool ensure_parent_dir(const char* path) {
  char parent[kFsPath];
  size_t len = std::strlen(path);
  if (len == 0 || len >= sizeof(parent)) return false;
  std::memcpy(parent, path, len + 1);
  char* slash = std::strrchr(parent, '/');
  if (!slash || slash == parent) return false;
  *slash = '\0';
  return ensure_dir_tree(parent);
}

bool remove_tree(const char* path, int depth) {
  struct stat st {};
  if (lstat(path, &st) != 0) return errno == ENOENT;
  if (S_ISDIR(st.st_mode)) {
    if (depth > 10) return false;
    DIR* d = opendir(path);
    if (!d) return false;
    bool ok = true;
    struct dirent* e = nullptr;
    while ((e = readdir(d)) != nullptr) {
      if (std::strcmp(e->d_name, ".") == 0 ||
          std::strcmp(e->d_name, "..") == 0) {
        continue;
      }
      char child[kFsPath];
      if (!make_path(path, e->d_name, child, sizeof(child)) ||
          !remove_tree(child, depth + 1)) {
        ok = false;
        break;
      }
    }
    closedir(d);
    if (ok && rmdir(path) != 0) ok = false;
    return ok;
  }
  if (S_ISLNK(st.st_mode)) return false;
  return unlink(path) == 0;
}

bool copy_tree(const char* src, const char* dst, int depth, int* files,
               unsigned long long* bytes) {
  if (depth > 10 || *files >= kMaxFiles || *bytes > kMaxBytes) return false;
  struct stat st {};
  if (lstat(src, &st) != 0) return false;
  if (S_ISDIR(st.st_mode)) {
    if (mkdir(dst, 0755) != 0 && errno != EEXIST) return false;
    DIR* d = opendir(src);
    if (!d) return false;
    bool ok = true;
    struct dirent* e = nullptr;
    while ((e = readdir(d)) != nullptr) {
      if (std::strcmp(e->d_name, ".") == 0 ||
          std::strcmp(e->d_name, "..") == 0) {
        continue;
      }
      char sp[kFsPath], dp[kFsPath];
      if (!make_path(src, e->d_name, sp, sizeof(sp)) ||
          !make_path(dst, e->d_name, dp, sizeof(dp)) ||
          !copy_tree(sp, dp, depth + 1, files, bytes)) {
        ok = false;
        break;
      }
    }
    closedir(d);
    return ok;
  }
  if (!S_ISREG(st.st_mode)) return false;
  if (st.st_size < 0 ||
      *bytes + static_cast<unsigned long long>(st.st_size) > kMaxBytes) {
    return false;
  }
  FILE* in = std::fopen(src, "rb");
  if (!in) return false;
  FILE* out = std::fopen(dst, "wb");
  if (!out) {
    std::fclose(in);
    return false;
  }
  char buf[8192];
  size_t n = 0;
  bool ok = true;
  while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) {
    if (std::fwrite(buf, 1, n, out) != n) {
      ok = false;
      break;
    }
    *bytes += n;
    if (*bytes > kMaxBytes) {
      ok = false;
      break;
    }
  }
  if (std::ferror(in)) ok = false;
  if (std::fclose(out) != 0) ok = false;
  std::fclose(in);
  if (ok) ++(*files);
  return ok;
}

void parse_profile(const char* value, PocketntUiProfile* p) {
  char buf[160];
  copy_str(buf, sizeof(buf), value);
  char* tok[8] = {};
  int n = split_commas(buf, tok, 8);
  pocketnt_ui_default_profile(p);
  if (n >= 7) {
    p->translator = std::atoi(tok[0]);
    p->driver = std::atoi(tok[1]);
    p->resolution = std::atoi(tok[2]);
    p->fps_cap = std::atoi(tok[3]);
    p->upscaling = std::atoi(tok[4]);
    p->software_bcn = std::atoi(tok[5]);
    p->controller_layout = std::atoi(tok[6]);
    if (n >= 8) decode_value(tok[7], p->translator_flags,
                             sizeof(p->translator_flags));
  }
  sanitize_profile(p);
}

void parse_backup(const char* value, PocketntUiBackupSlot* slot) {
  char buf[192];
  copy_str(buf, sizeof(buf), value);
  char* tok[4] = {};
  int n = split_commas(buf, tok, 4);
  std::memset(slot, 0, sizeof(*slot));
  copy_str(slot->label, sizeof(slot->label), "SLOT 1");
  copy_str(slot->note, sizeof(slot->note), "NO BACKUP");
  if (n >= 2) {
    slot->has = std::atoi(tok[0]) ? 1 : 0;
    slot->bytes = std::strtoull(tok[1], nullptr, 10);
    if (n >= 3) decode_value(tok[2], slot->label, sizeof(slot->label));
    if (n >= 4) decode_value(tok[3], slot->note, sizeof(slot->note));
  }
}

void write_profile(FILE* f, const char* key, const PocketntUiProfile* p) {
  char flags[96];
  encode_value(p->translator_flags, flags, sizeof(flags));
  std::fprintf(f, "%s=%d,%d,%d,%d,%d,%d,%d,%s\n", key, p->translator,
               p->driver, p->resolution, p->fps_cap, p->upscaling,
               p->software_bcn, p->controller_layout, flags);
}

void write_kv(FILE* f, const char* key, const char* value) {
  char enc[POCKETNT_UI_PATH_MAX * 3];
  encode_value(value, enc, sizeof(enc));
  std::fprintf(f, "%s=%s\n", key, enc);
}

void write_backup(FILE* f, const char* key, const PocketntUiBackupSlot* slot) {
  char label[96], note[200];
  encode_value(slot->label, label, sizeof(label));
  encode_value(slot->note, note, sizeof(note));
  std::fprintf(f, "%s=%d,%llu,%s,%s\n", key, slot->has ? 1 : 0, slot->bytes,
               label, note);
}

struct Buffer {
  char* data;
  size_t len;
  size_t cap;
  int overflow;
};

void bputs(Buffer* b, const char* s) {
  if (!b || !s) return;
  size_t n = std::strlen(s);
  if (b->len + n + 1 > b->cap) {
    b->overflow = 1;
    n = b->cap > b->len + 1 ? b->cap - b->len - 1 : 0;
  }
  if (n > 0) std::memcpy(b->data + b->len, s, n);
  b->len += n;
  b->data[b->len] = '\0';
}

void bprintf(Buffer* b, const char* fmt, ...) {
  char tmp[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(tmp, sizeof(tmp), fmt, ap);
  va_end(ap);
  bputs(b, tmp);
}

void sha256_hex(const void* data, size_t len, char out[65]) {
  static const uint32_t k[64] = {
      0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu,
      0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u,
      0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u,
      0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
      0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u,
      0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
      0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
      0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
      0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u,
      0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u, 0x1e376c08u,
      0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu,
      0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
      0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
  uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
  auto rotr = [](uint32_t v, int n) { return (v >> n) | (v << (32 - n)); };
  const uint8_t* p = static_cast<const uint8_t*>(data ? data : "");
  size_t total = len;
  uint8_t block[64];
  size_t fill = 0;
  uint64_t bits = static_cast<uint64_t>(len) * 8;
  auto transform = [&](const uint8_t* blk) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(blk[i * 4]) << 24) |
             (static_cast<uint32_t>(blk[i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(blk[i * 4 + 2]) << 8) |
             static_cast<uint32_t>(blk[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
      uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      uint32_t ch = (e & f) ^ (~e & g);
      uint32_t t1 = hh + s1 + ch + k[i] + w[i];
      uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = s0 + maj;
      hh = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  };
  for (size_t i = 0; i < total; ++i) {
    block[fill++] = p[i];
    if (fill == 64) { transform(block); fill = 0; }
  }
  block[fill++] = 0x80;
  if (fill > 56) {
    while (fill < 64) block[fill++] = 0;
    transform(block);
    fill = 0;
  }
  while (fill < 56) block[fill++] = 0;
  for (int i = 7; i >= 0; --i) block[fill++] = static_cast<uint8_t>(bits >> (8 * i));
  transform(block);
  static const char hex[] = "0123456789abcdef";
  for (int i = 0; i < 8; ++i) {
    for (int s = 28; s >= 0; s -= 4) {
      *out++ = hex[(h[i] >> s) & 0xf];
    }
  }
  *out = '\0';
}

void bjson(Buffer* b, const char* s) {
  bputs(b, "\"");
  for (const unsigned char* p =
           reinterpret_cast<const unsigned char*>(s ? s : "");
       *p; ++p) {
    switch (*p) {
      case '"': bputs(b, "\\\""); break;
      case '\\': bputs(b, "\\\\"); break;
      case '\b': bputs(b, "\\b"); break;
      case '\f': bputs(b, "\\f"); break;
      case '\n': bputs(b, "\\n"); break;
      case '\r': bputs(b, "\\r"); break;
      case '\t': bputs(b, "\\t"); break;
      default:
        if (*p < 0x20 || *p >= 0x7f) {
          bprintf(b, "\\u%04x", *p);
        } else {
          char ch[2] = {static_cast<char>(*p), '\0'};
          bputs(b, ch);
        }
    }
  }
  bputs(b, "\"");
}

}  // namespace

extern "C" {

const PocketntUiComponent* pocketnt_ui_components(int* count) {
  if (count) {
    *count = static_cast<int>(sizeof(kComponents) / sizeof(kComponents[0]));
  }
  return kComponents;
}

const char* pocketnt_ui_translator_name(int value) {
  return value == POCKETNT_TRANSLATOR_FEX ? "FEX-2612.1" : "BOX64 V0.4.6";
}

const char* pocketnt_ui_driver_name(int value) {
  switch (value) {
    case POCKETNT_DRIVER_TURNIP: return "TURNIP";
    case POCKETNT_DRIVER_PANVK: return "PANVK";
    case POCKETNT_DRIVER_SYSTEM: return "SYSTEM";
    default: return "AUTO";
  }
}

const char* pocketnt_ui_resolution_name(int value) {
  switch (value) {
    case POCKETNT_RES_1080P: return "1080P";
    case POCKETNT_RES_1440P: return "1440P";
    case POCKETNT_RES_NATIVE: return "NATIVE";
    default: return "720P";
  }
}

void pocketnt_ui_resolution_pixels(int value, int* width, int* height) {
  int w = 1280, h = 720;
  switch (value) {
    case POCKETNT_RES_1080P: w = 1920; h = 1080; break;
    case POCKETNT_RES_1440P: w = 2560; h = 1440; break;
    case POCKETNT_RES_NATIVE: w = 0; h = 0; break;
    default: break;
  }
  if (width) *width = w;
  if (height) *height = h;
}

const char* pocketnt_ui_upscaling_name(int value) {
  return value == POCKETNT_UPSCALE_FSR ? "FSR" : "OFF";
}

const char* pocketnt_ui_controller_name(int value) {
  switch (value) {
    case POCKETNT_CONTROLLER_XBOX: return "XBOX";
    case POCKETNT_CONTROLLER_PLAYSTATION: return "PLAYSTATION";
    case POCKETNT_CONTROLLER_BACKBONE: return "BACKBONE";
    case POCKETNT_CONTROLLER_8BITDO: return "8BITDO";
    default: return "TOUCH";
  }
}

const char* pocketnt_ui_autocheck_name(int value) {
  switch (value) {
    case POCKETNT_AUTOCHECK_WIFI_DAILY: return "WI-FI DAILY";
    case POCKETNT_AUTOCHECK_MANUAL: return "MANUAL";
    default: return "LAUNCH";
  }
}

const char* pocketnt_ui_channel_name(int value) {
  return value == POCKETNT_CHANNEL_PREVIEW ? "PREVIEW" : "STABLE";
}

const char* pocketnt_ui_theme_name(int value) {
  return value == POCKETNT_THEME_LIGHT ? "LIGHT" : "DARK";
}

const char* pocketnt_ui_network_name(int value) {
  switch (value) {
    case 0: return "NONE";
    case 1: return "WIFI";
    case 2: return "CELLULAR";
    case 3: return "ETHERNET";
    case 4: return "OTHER";
    default: return "UNKNOWN";
  }
}

const char* pocketnt_ui_thermal_name(int value) {
  switch (value) {
    case 0: return "NONE";
    case 1: return "LIGHT";
    case 2: return "MODERATE";
    case 3: return "SEVERE";
    case 4: return "CRITICAL";
    case 5: return "EMERGENCY";
    case 6: return "SHUTDOWN";
    default: return "UNKNOWN";
  }
}

const char* pocketnt_ui_fps_name(int value) {
  switch (value) {
    case 30: return "30";
    case 45: return "45";
    case 120: return "120";
    default: return "60";
  }
}

void pocketnt_ui_default_profile(PocketntUiProfile* out) {
  if (!out) return;
  std::memset(out, 0, sizeof(*out));
  out->translator = POCKETNT_TRANSLATOR_BOX64;
  out->driver = POCKETNT_DRIVER_AUTO;
  out->resolution = POCKETNT_RES_720P;
  out->fps_cap = 60;
  out->upscaling = POCKETNT_UPSCALE_OFF;
  out->software_bcn = 0;
  out->controller_layout = POCKETNT_CONTROLLER_TOUCH;
  copy_str(out->translator_flags, sizeof(out->translator_flags), "default");
}

void pocketnt_ui_safe_profile(PocketntUiProfile* out) {
  if (!out) return;
  pocketnt_ui_default_profile(out);
  out->translator = POCKETNT_TRANSLATOR_BOX64;
  out->driver = POCKETNT_DRIVER_SYSTEM;
  out->resolution = POCKETNT_RES_720P;
  out->fps_cap = 30;
  out->upscaling = POCKETNT_UPSCALE_OFF;
  out->software_bcn = 1;
  out->controller_layout = POCKETNT_CONTROLLER_TOUCH;
  copy_str(out->translator_flags, sizeof(out->translator_flags), "safe");
}

int pocketnt_ui_profile_valid(const PocketntUiProfile* p) {
  if (!p) return 0;
  if (p->translator != POCKETNT_TRANSLATOR_BOX64 &&
      p->translator != POCKETNT_TRANSLATOR_FEX) return 0;
  if (p->driver < POCKETNT_DRIVER_AUTO || p->driver > POCKETNT_DRIVER_SYSTEM)
    return 0;
  if (p->resolution < POCKETNT_RES_720P ||
      p->resolution > POCKETNT_RES_NATIVE) return 0;
  if (p->fps_cap != 30 && p->fps_cap != 45 && p->fps_cap != 60 &&
      p->fps_cap != 120) return 0;
  if (p->upscaling != POCKETNT_UPSCALE_OFF &&
      p->upscaling != POCKETNT_UPSCALE_FSR) return 0;
  if (p->software_bcn != 0 && p->software_bcn != 1) return 0;
  if (p->controller_layout < POCKETNT_CONTROLLER_TOUCH ||
      p->controller_layout > POCKETNT_CONTROLLER_8BITDO) return 0;
  return std::strcmp(p->translator_flags, "default") == 0 ||
         std::strcmp(p->translator_flags, "safe") == 0;
}

int pocketnt_ui_autotune(const PocketntUiDevice* d, PocketntUiProfile* out,
                         char* summary, int summary_cap) {
  if (!out) return -1;
  pocketnt_ui_default_profile(out);
  const char* tier = "RAM UNKNOWN";
  int ram = d ? d->ram_total_mb : 0;
  bool vk_ok = d && d->ready && d->vk_status == 0;
  if (ram > 0 && ram <= 8192) {
    tier = "6-8 GB";
    out->resolution = POCKETNT_RES_720P;
    out->fps_cap = 30;
    out->upscaling = POCKETNT_UPSCALE_OFF;
  } else if (ram > 8192 && ram <= 12288) {
    tier = "8-12 GB";
    out->resolution = POCKETNT_RES_1080P;
    out->fps_cap = 60;
    out->upscaling = POCKETNT_UPSCALE_FSR;
  } else if (ram > 12288) {
    tier = "12-16 GB+";
    out->resolution = POCKETNT_RES_NATIVE;
    out->fps_cap = 120;
    out->upscaling = POCKETNT_UPSCALE_FSR;
  } else {
    out->resolution = POCKETNT_RES_720P;
    out->fps_cap = 30;
    out->upscaling = POCKETNT_UPSCALE_OFF;
  }
  if (!vk_ok) {
    out->resolution = POCKETNT_RES_720P;
    out->fps_cap = 30;
    out->upscaling = POCKETNT_UPSCALE_OFF;
  }
  out->translator = POCKETNT_TRANSLATOR_BOX64;
  out->driver = POCKETNT_DRIVER_AUTO;
  out->software_bcn = (vk_ok && d->bcn == 0) ? 1 : 0;
  if (summary && summary_cap > 0) {
    std::snprintf(summary, summary_cap, "TIER %s - %s %d FPS - %s - %s", tier,
                  pocketnt_ui_resolution_name(out->resolution), out->fps_cap,
                  pocketnt_ui_driver_name(out->driver),
                  pocketnt_ui_upscaling_name(out->upscaling));
  }
  return 0;
}

int pocketnt_ui_effective_translator(const PocketntUiProfile* profile,
                                     long page_size, int cpu_gate_ok) {
  if (!profile) return POCKETNT_TRANSLATOR_BOX64;
  if (profile->translator == POCKETNT_TRANSLATOR_FEX) {
    if (page_size != 4096 || !cpu_gate_ok) return POCKETNT_TRANSLATOR_BOX64;
  }
  return profile->translator;
}

int pocketnt_ui_effective_resolution(const PocketntUiProfile* profile,
                                     const PocketntUiGuard* guard) {
  int r = profile ? resolution_rank(profile->resolution) : POCKETNT_RES_720P;
  if (guard && guard->level > 0) {
    int cap = resolution_rank(guard->resolution);
    if (r > cap) r = cap;
  }
  return r;
}

int pocketnt_ui_resolve_driver(const PocketntUiProfile* profile,
                               const char* gpu_family, int safe_mode) {
  if (safe_mode) return POCKETNT_DRIVER_SYSTEM;
  if (!profile) return POCKETNT_DRIVER_SYSTEM;
  if (profile->driver != POCKETNT_DRIVER_AUTO) return profile->driver;
  if (gpu_family && std::strcmp(gpu_family, "adreno") == 0) {
    return POCKETNT_DRIVER_TURNIP;
  }
  if (gpu_family && std::strcmp(gpu_family, "mali") == 0) {
    return POCKETNT_DRIVER_PANVK;
  }
  return POCKETNT_DRIVER_SYSTEM;
}

void pocketnt_ui_thermal_guard(const PocketntUiDevice* d,
                               PocketntUiGuard* out) {
  if (!out) return;
  std::memset(out, 0, sizeof(*out));
  out->level = 0;
  out->fps_cap = 0;
  out->resolution = POCKETNT_RES_NATIVE;
  copy_str(out->message, sizeof(out->message), "THERMAL GUARD: NORMAL");
  int t = d ? d->thermal_status : -1;
  int bat = d ? d->battery_pct : -1;
  int level = 0;
  if (t == 2 || (bat >= 0 && bat <= 20)) level = 1;
  if (t >= 3 || (bat >= 0 && bat <= 10)) level = 2;
  if (t >= 4) level = 3;
  out->level = level;
  if (level == 1) {
    out->fps_cap = 45;
    out->resolution = POCKETNT_RES_720P;
    copy_str(out->message, sizeof(out->message),
             "GUARD: ADVISORY 720P + 45 FPS");
  } else if (level == 2) {
    out->fps_cap = 30;
    out->resolution = POCKETNT_RES_720P;
    copy_str(out->message, sizeof(out->message),
             "GUARD: ADVISORY 720P + 30 FPS");
  } else if (level == 3) {
    out->fps_cap = 30;
    out->resolution = POCKETNT_RES_720P;
    copy_str(out->message, sizeof(out->message),
             "GUARD: CRITICAL - PAUSE + 720P 30 FPS");
  }
}

void pocketnt_ui_effective_profile(const PocketntUiGame* game,
                                   const PocketntUiDevice* d,
                                   const PocketntUiGuard* guard,
                                   PocketntUiProfile* out) {
  if (!out) return;
  pocketnt_ui_default_profile(out);
  if (game) {
    if (game->safe_mode) {
      pocketnt_ui_safe_profile(out);
    } else {
      *out = game->profile;
      sanitize_profile(out);
    }
  }
  long page = d ? d->page_size : 4096;
  int gate = d ? d->cpu_gate_ok : 0;
  out->translator =
      pocketnt_ui_effective_translator(out, page, gate);
  if (d && d->ready && d->vk_status == 0 && d->bcn == 0) {
    out->software_bcn = 1;
  }
  if (guard && guard->level > 0) {
    if (guard->fps_cap > 0 && out->fps_cap > guard->fps_cap) {
      out->fps_cap = guard->fps_cap;
    }
    out->resolution = pocketnt_ui_effective_resolution(out, guard);
  }
}

void pocketnt_ui_state_init(PocketntUiState* s, const char* data_dir) {
  if (!s) return;
  std::memset(s, 0, sizeof(*s));
  s->device.ready = 0;
  s->device.page_size = 0;
  s->device.battery_pct = -1;
  s->device.thermal_status = -1;
  s->device.network_state = -1;
  copy_str(s->device.abi, sizeof(s->device.abi), "UNKNOWN");
  copy_str(s->device.cpu_gate, sizeof(s->device.cpu_gate), "n/a");
  copy_str(s->device.vk_status_text, sizeof(s->device.vk_status_text),
           "UNTESTED");
  copy_str(s->device.gpu_family, sizeof(s->device.gpu_family), "unknown");
  copy_str(s->device.app_version, sizeof(s->device.app_version), "0.2.0");
  s->setup.autocheck = POCKETNT_AUTOCHECK_LAUNCH;
  s->setup.channel = POCKETNT_CHANNEL_STABLE;
  s->setup.theme = POCKETNT_THEME_DARK;
  s->setup.display_scale_pct = 100;
  copy_str(s->setup.rollback_status, sizeof(s->setup.rollback_status),
           "Not installed yet");
  copy_str(s->d_drive_label, sizeof(s->d_drive_label),
           "C: APP-PRIVATE DRIVE");
  copy_str(s->live.m3_status, sizeof(s->live.m3_status),
           "M3 BLOCKED - NEEDS REAL ARM64 PHONE RUN");
  copy_str(s->m3_launch_status, sizeof(s->m3_launch_status),
           "M3 LAUNCH CONTRACT ONLY - HARDWARE RUN REQUIRED");
  s->screen = POCKETNT_UI_SCREEN_HOME;
  s->sheet_game = -1;
  if (data_dir && data_dir[0] && safe_path(data_dir)) {
    copy_str(s->data_dir, sizeof(s->data_dir), data_dir);
    char p[kFsPath];
    if (make_path(s->data_dir, "drive_c", p, sizeof(p))) {
      copy_str(s->explorer_path, sizeof(s->explorer_path), p);
    }
  } else {
    copy_str(s->explorer_path, sizeof(s->explorer_path),
             "(NO APP-PRIVATE DIR)");
  }
}

int pocketnt_ui_state_load(PocketntUiState* s) {
  if (!s) return -1;
  if (!safe_path(s->data_dir)) return 1;
  char path[kFsPath];
  if (!make_path(s->data_dir, "ui-state.cfg", path, sizeof(path))) return -1;
  FILE* f = std::fopen(path, "rb");
  if (!f) return errno == ENOENT ? 1 : -1;
  PocketntUiState backup = *s;
  s->game_count = 0;
  s->setup.autocheck = POCKETNT_AUTOCHECK_LAUNCH;
  s->setup.channel = POCKETNT_CHANNEL_STABLE;
  s->setup.theme = POCKETNT_THEME_DARK;
  s->setup.display_scale_pct = 100;
  copy_str(s->setup.rollback_status, sizeof(s->setup.rollback_status),
           "Not installed yet");
  s->saf_selected = 0;
  s->saf_tree_uri[0] = '\0';
  copy_str(s->d_drive_label, sizeof(s->d_drive_label),
           "C: APP-PRIVATE DRIVE");
  bool have_header = false;
  bool in_game = false;
  bool ok = true;
  PocketntUiGame cur{};
  auto commit = [&]() {
    if (!in_game) return;
    in_game = false;
    if (s->game_count >= POCKETNT_UI_MAX_GAMES) return;
    if (!id_ok(cur.id)) {
      ok = false;
      return;
    }
    sanitize_profile(&cur.profile);
    sanitize_profile(&cur.last_good);
    if (!cur.saves.label[0])
      copy_str(cur.saves.label, sizeof(cur.saves.label), "SLOT 1");
    if (!cur.prefix.label[0])
      copy_str(cur.prefix.label, sizeof(cur.prefix.label), "SLOT 1");
    if (!cur.saves.note[0])
      copy_str(cur.saves.note, sizeof(cur.saves.note), "NO BACKUP");
    if (!cur.prefix.note[0])
      copy_str(cur.prefix.note, sizeof(cur.prefix.note), "NO BACKUP");
    if (cur.imported != 0 && cur.imported != 1) cur.imported = 1;
    cur.safe_mode = cur.safe_mode ? 1 : 0;
    cur.has_last_good = cur.has_last_good ? 1 : 0;
    if (cur.crash_count < 0) cur.crash_count = 0;
    s->games[s->game_count++] = cur;
  };
  char line[1024];
  while (std::fgets(line, sizeof(line), f)) {
    size_t len = std::strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
      line[--len] = '\0';
    if (len == 0) continue;
    if (!have_header) {
      if (std::strcmp(line, "pocketnt-ui-state 1") != 0) {
        ok = false;
        break;
      }
      have_header = true;
      continue;
    }
    if (std::strcmp(line, "game") == 0) {
      commit();
      if (!ok) break;
      std::memset(&cur, 0, sizeof(cur));
      in_game = true;
      cur.imported = 1;
      copy_str(cur.saves.label, sizeof(cur.saves.label), "SLOT 1");
      copy_str(cur.prefix.label, sizeof(cur.prefix.label), "SLOT 1");
      copy_str(cur.saves.note, sizeof(cur.saves.note), "NO BACKUP");
      copy_str(cur.prefix.note, sizeof(cur.prefix.note), "NO BACKUP");
      pocketnt_ui_default_profile(&cur.profile);
      pocketnt_ui_default_profile(&cur.last_good);
      continue;
    }
    char* eq = std::strchr(line, '=');
    if (!eq) continue;
    *eq = '\0';
    const char* key = line;
    const char* val = eq + 1;
    if (!in_game) {
      if (std::strcmp(key, "setup") == 0) {
        int a = 0, b = 0, c = 0;
        if (std::sscanf(val, "%d,%d,%d", &a, &b, &c) == 3) {
          s->setup.autocheck = (a >= 0 && a <= 2) ? a : 0;
          s->setup.channel = (b >= 0 && b <= 1) ? b : 0;
          s->setup.theme = (c >= 0 && c <= 1) ? c : 0;
        }
      } else if (std::strcmp(key, "rollback") == 0) {
        decode_value(val, s->setup.rollback_status,
                     sizeof(s->setup.rollback_status));
      } else if (std::strcmp(key, "scale") == 0) {
        int v = 100;
        if (std::sscanf(val, "%d", &v) == 1) {
          if (v < POCKETNT_UI_SCALE_MIN) v = POCKETNT_UI_SCALE_MIN;
          if (v > POCKETNT_UI_SCALE_MAX) v = POCKETNT_UI_SCALE_MAX;
          s->setup.display_scale_pct = v;
        }
      } else if (std::strcmp(key, "saf") == 0) {
        char uri[POCKETNT_UI_URI_MAX];
        uri[0] = '\0';
        decode_value(val, uri, sizeof(uri));
        if (uri[0] && pocketnt_ui_saf_validate_tree_uri(uri)) {
          copy_str(s->saf_tree_uri, sizeof(s->saf_tree_uri), uri);
          s->saf_selected = 1;
          copy_str(s->d_drive_label, sizeof(s->d_drive_label),
                   "D: PHONE STORAGE (SAF)");
        }
      }
      continue;
    }
    if (std::strcmp(key, "id") == 0) {
      decode_value(val, cur.id, sizeof(cur.id));
    } else if (std::strcmp(key, "name") == 0) {
      decode_value(val, cur.name, sizeof(cur.name));
    } else if (std::strcmp(key, "uri") == 0) {
      decode_value(val, cur.source_uri, sizeof(cur.source_uri));
    } else if (std::strcmp(key, "state") == 0) {
      int a = 1, b = 0, c = 0, d = 0;
      if (std::sscanf(val, "%d,%d,%d,%d", &a, &b, &c, &d) == 4) {
        cur.imported = a;
        cur.safe_mode = b;
        cur.crash_count = c;
        cur.has_last_good = d;
      }
    } else if (std::strcmp(key, "profile") == 0) {
      parse_profile(val, &cur.profile);
    } else if (std::strcmp(key, "lastgood") == 0) {
      parse_profile(val, &cur.last_good);
    } else if (std::strcmp(key, "hint") == 0) {
      decode_value(val, cur.compat_hint, sizeof(cur.compat_hint));
    } else if (std::strcmp(key, "saves") == 0) {
      parse_backup(val, &cur.saves);
    } else if (std::strcmp(key, "prefix") == 0) {
      parse_backup(val, &cur.prefix);
    } else if (std::strcmp(key, "status") == 0) {
      decode_value(val, cur.status, sizeof(cur.status));
    }
  }
  std::fclose(f);
  if (ok) commit();
  if (!ok || !have_header) {
    *s = backup;
    return -1;
  }
  return 0;
}

int pocketnt_ui_state_save(const PocketntUiState* s) {
  if (!s) return -1;
  if (!safe_path(s->data_dir)) return -1;
  if (!ensure_dir_tree(s->data_dir)) return -1;
  char path[kFsPath], tmp[kFsPath];
  if (!make_path(s->data_dir, "ui-state.cfg", path, sizeof(path)) ||
      !make_path(s->data_dir, "ui-state.cfg.tmp", tmp, sizeof(tmp))) {
    return -1;
  }
  FILE* f = std::fopen(tmp, "wb");
  if (!f) return -1;
  std::fprintf(f, "pocketnt-ui-state 1\n");
  std::fprintf(f, "setup=%d,%d,%d\n", s->setup.autocheck, s->setup.channel,
               s->setup.theme);
  std::fprintf(f, "scale=%d\n", s->setup.display_scale_pct);
  write_kv(f, "rollback", s->setup.rollback_status);
  write_kv(f, "saf", s->saf_selected ? s->saf_tree_uri : "");
  for (int i = 0; i < s->game_count && i < POCKETNT_UI_MAX_GAMES; ++i) {
    const PocketntUiGame& g = s->games[i];
    std::fprintf(f, "game\n");
    write_kv(f, "id", g.id);
    write_kv(f, "name", g.name);
    write_kv(f, "uri", g.source_uri);
    std::fprintf(f, "state=%d,%d,%d,%d\n", g.imported, g.safe_mode,
                 g.crash_count, g.has_last_good);
    write_profile(f, "profile", &g.profile);
    write_profile(f, "lastgood", &g.last_good);
    write_kv(f, "hint", g.compat_hint);
    write_backup(f, "saves", &g.saves);
    write_backup(f, "prefix", &g.prefix);
    write_kv(f, "status", g.status);
  }
  bool ok = std::ferror(f) == 0;
  if (std::fclose(f) != 0) ok = false;
  if (!ok || std::rename(tmp, path) != 0) {
    unlink(tmp);
    return -1;
  }
  return 0;
}

int pocketnt_ui_game_import(PocketntUiState* s, const char* name,
                            const char* source_uri, int* out_index) {
  if (!s || !name || !name[0] || !source_uri || !source_uri[0]) return -1;
  if (s->game_count >= POCKETNT_UI_MAX_GAMES) return -2;
  if (is_shared_uri(source_uri)) return -3;
  if (std::strchr(name, '\n') || std::strchr(source_uri, '\n')) return -1;
  bool uri_ok = std::strncmp(source_uri, "content://", 10) == 0 ||
                safe_path(source_uri);
  if (!uri_ok) return -3;
  PocketntUiGame g{};
  copy_str(g.name, sizeof(g.name), name);
  copy_str(g.source_uri, sizeof(g.source_uri), source_uri);
  g.imported = 1;
  char base[32];
  size_t o = 0;
  for (const char* p = name; *p && o + 1 < sizeof(base); ++p) {
    char c = *p;
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
      base[o++] = c;
    } else if (o > 0 && base[o - 1] != '-') {
      base[o++] = '-';
    }
  }
  while (o > 0 && base[o - 1] == '-') --o;
  base[o] = '\0';
  if (o == 0) copy_str(base, sizeof(base), "game");
  char id[40];
  copy_str(id, sizeof(id), base);
  int suffix = 1;
  while (true) {
    bool dup = false;
    for (int i = 0; i < s->game_count; ++i) {
      if (std::strcmp(s->games[i].id, id) == 0) dup = true;
    }
    if (!dup) break;
    ++suffix;
    std::snprintf(id, sizeof(id), "%s-%d", base, suffix);
  }
  copy_str(g.id, sizeof(g.id), id);
  char summary[POCKETNT_UI_MSG_MAX];
  pocketnt_ui_autotune(&s->device, &g.profile, summary, sizeof(summary));
  g.last_good = g.profile;
  g.has_last_good = 0;
  copy_str(g.compat_hint, sizeof(g.compat_hint), summary);
  copy_str(g.saves.label, sizeof(g.saves.label), "SLOT 1");
  copy_str(g.prefix.label, sizeof(g.prefix.label), "SLOT 1");
  copy_str(g.saves.note, sizeof(g.saves.note), "NO BACKUP");
  copy_str(g.prefix.note, sizeof(g.prefix.note), "NO BACKUP");
  copy_str(g.status, sizeof(g.status),
           "M3 RUNTIME NOT INSTALLED - PROFILE ONLY");
  int idx = s->game_count;
  s->games[s->game_count++] = g;
  if (out_index) *out_index = idx;
  set_notice(s, "GAME METADATA ADDED APP-PRIVATE - RUNTIME PENDING M3");
  return 0;
}

int pocketnt_ui_cycle_setting(PocketntUiState* s, int game_index,
                              int setting) {
  if (!s || game_index < 0 || game_index >= s->game_count) return 0;
  PocketntUiGame* g = &s->games[game_index];
  char msg[POCKETNT_UI_MSG_MAX];
  PocketntUiProfile* p = &g->profile;
  switch (setting) {
    case POCKETNT_UI_SET_TRANSLATOR:
      if (p->translator == POCKETNT_TRANSLATOR_BOX64) {
        if (s->device.page_size == 4096 && s->device.cpu_gate_ok &&
            s->device.is_arm64) {
          p->translator = POCKETNT_TRANSLATOR_FEX;
          std::snprintf(msg, sizeof(msg), "TRANSLATOR: %s",
                        pocketnt_ui_translator_name(p->translator));
        } else {
          set_notice(s, "FEX NEEDS 4 KB KERNEL + PASSING CPU GATE - KEPT BOX64");
          return 0;
        }
      } else {
        p->translator = POCKETNT_TRANSLATOR_BOX64;
        std::snprintf(msg, sizeof(msg), "TRANSLATOR: %s",
                      pocketnt_ui_translator_name(p->translator));
      }
      break;
    case POCKETNT_UI_SET_DRIVER:
      p->driver = (p->driver + 1) % 4;
      std::snprintf(msg, sizeof(msg), "DRIVER: %s",
                    pocketnt_ui_driver_name(p->driver));
      break;
    case POCKETNT_UI_SET_RESOLUTION:
      p->resolution = (p->resolution + 1) % 4;
      std::snprintf(msg, sizeof(msg), "RESOLUTION: %s",
                    pocketnt_ui_resolution_name(p->resolution));
      break;
    case POCKETNT_UI_SET_FPS: {
      static const int kFps[] = {30, 45, 60, 120};
      int next = 30;
      for (int i = 0; i < 4; ++i) {
        if (kFps[i] == p->fps_cap) next = kFps[(i + 1) % 4];
      }
      p->fps_cap = next;
      std::snprintf(msg, sizeof(msg), "FPS CAP: %d", p->fps_cap);
      break;
    }
    case POCKETNT_UI_SET_UPSCALE:
      p->upscaling = p->upscaling == POCKETNT_UPSCALE_OFF
                         ? POCKETNT_UPSCALE_FSR
                         : POCKETNT_UPSCALE_OFF;
      std::snprintf(msg, sizeof(msg), "UPSCALING: %s",
                    pocketnt_ui_upscaling_name(p->upscaling));
      break;
    case POCKETNT_UI_SET_CONTROLLER:
      p->controller_layout =
          (p->controller_layout + 1) % 5;
      std::snprintf(msg, sizeof(msg), "LAYOUT: %s",
                    pocketnt_ui_controller_name(p->controller_layout));
      break;
    default:
      return 0;
  }
  sanitize_profile(p);
  set_notice(s, msg);
  return 1;
}

int pocketnt_ui_mark_last_good(PocketntUiState* s, int game_index) {
  if (!s || game_index < 0 || game_index >= s->game_count) return -1;
  PocketntUiGame* g = &s->games[game_index];
  g->last_good = g->profile;
  g->has_last_good = 1;
  g->safe_mode = 0;
  g->crash_count = 0;
  copy_str(g->status, sizeof(g->status), "LAST-KNOWN-GOOD PROFILE SAVED");
  set_notice(s, "LAST-KNOWN-GOOD PROFILE SAVED");
  return 0;
}

int pocketnt_ui_note_crash(PocketntUiState* s, int game_index) {
  if (!s || game_index < 0 || game_index >= s->game_count) return -1;
  PocketntUiGame* g = &s->games[game_index];
  ++g->crash_count;
  if (g->crash_count >= 2) {
    int layout = g->profile.controller_layout;
    pocketnt_ui_safe_profile(&g->profile);
    g->profile.controller_layout = layout;
    g->safe_mode = 1;
    copy_str(g->status, sizeof(g->status),
             "SAFE MODE: SYSTEM VULKAN + SOFTWARE BCN + 720P");
    set_notice(s, "SAFE MODE ENABLED AFTER 2 CRASHES");
  } else {
    char msg[POCKETNT_UI_MSG_MAX];
    std::snprintf(msg, sizeof(msg),
                  "CRASH RECORDED (%d) - SAFE MODE AT 2", g->crash_count);
    set_notice(s, msg);
    std::snprintf(g->status, sizeof(g->status), "%s", msg);
  }
  return g->safe_mode;
}

int pocketnt_ui_clear_safe_mode(PocketntUiState* s, int game_index) {
  if (!s || game_index < 0 || game_index >= s->game_count) return -1;
  PocketntUiGame* g = &s->games[game_index];
  if (!g->safe_mode && g->crash_count == 0) {
    set_notice(s, "SAFE MODE NOT ACTIVE");
    return 0;
  }
  if (g->has_last_good) {
    g->profile = g->last_good;
    copy_str(g->status, sizeof(g->status),
             "SAFE MODE CLEARED - LAST-KNOWN-GOOD RESTORED");
    set_notice(s, "SAFE MODE CLEARED - LAST-KNOWN-GOOD RESTORED");
  } else {
    char summary[POCKETNT_UI_MSG_MAX];
    pocketnt_ui_autotune(&s->device, &g->profile, summary, sizeof(summary));
    copy_str(g->status, sizeof(g->status), "SAFE MODE CLEARED - STARTER PROFILE");
    set_notice(s, "SAFE MODE CLEARED - STARTER PROFILE");
  }
  g->safe_mode = 0;
  g->crash_count = 0;
  return 0;
}

int pocketnt_ui_backup_save(PocketntUiState* s, int game_index,
                            int prefix_flag) {
  if (!s || game_index < 0 || game_index >= s->game_count) return -1;
  PocketntUiGame* g = &s->games[game_index];
  if (!safe_path(s->data_dir) || !id_ok(g->id)) {
    set_notice(s, "APP-PRIVATE DATA DIR REQUIRED");
    return -1;
  }
  const char* kind = prefix_flag ? "PREFIX" : "SAVES";
  char src[kFsPath], dst[kFsPath];
  std::snprintf(src, sizeof(src), "%s/games/%s/%s", s->data_dir, g->id,
                prefix_flag ? "drive_c" : "saves");
  std::snprintf(dst, sizeof(dst), "%s/backups/%s/%s", s->data_dir, g->id,
                prefix_flag ? "prefix" : "saves");
  if (!safe_path(src) || !safe_path(dst)) {
    set_notice(s, "BLOCKED BACKUP PATH");
    return -1;
  }
  struct stat st {};
  if (lstat(src, &st) != 0 || !S_ISDIR(st.st_mode)) {
    char msg[POCKETNT_UI_MSG_MAX];
    std::snprintf(msg, sizeof(msg),
                  "%s NOT AVAILABLE - NOT INSTALLED YET (M3 BLOCKED)", kind);
    set_notice(s, msg);
    return 1;
  }
  if (!ensure_parent_dir(dst)) {
    set_notice(s, "BACKUP DIR ERROR");
    return -1;
  }
  if (!remove_tree(dst, 0)) {
    set_notice(s, "BACKUP CLEAN ERROR");
    return -1;
  }
  int files = 0;
  unsigned long long bytes = 0;
  if (!copy_tree(src, dst, 0, &files, &bytes)) {
    remove_tree(dst, 0);
    set_notice(s, "BACKUP COPY FAILED");
    return -1;
  }
  PocketntUiBackupSlot* slot = prefix_flag ? &g->prefix : &g->saves;
  slot->has = 1;
  slot->bytes = bytes;
  copy_str(slot->label, sizeof(slot->label), "SLOT 1");
  copy_str(slot->note, sizeof(slot->note), "APP-PRIVATE COPY");
  char msg[POCKETNT_UI_MSG_MAX];
  std::snprintf(msg, sizeof(msg), "%s BACKUP SAVED (%llu BYTES)", kind,
                bytes);
  copy_str(g->status, sizeof(g->status), msg);
  set_notice(s, msg);
  return 0;
}

int pocketnt_ui_backup_restore(PocketntUiState* s, int game_index,
                               int prefix_flag) {
  if (!s || game_index < 0 || game_index >= s->game_count) return -1;
  PocketntUiGame* g = &s->games[game_index];
  if (!safe_path(s->data_dir) || !id_ok(g->id)) {
    set_notice(s, "APP-PRIVATE DATA DIR REQUIRED");
    return -1;
  }
  const char* kind = prefix_flag ? "PREFIX" : "SAVES";
  char src[kFsPath], dst[kFsPath];
  std::snprintf(src, sizeof(src), "%s/games/%s/%s", s->data_dir, g->id,
                prefix_flag ? "drive_c" : "saves");
  std::snprintf(dst, sizeof(dst), "%s/backups/%s/%s", s->data_dir, g->id,
                prefix_flag ? "prefix" : "saves");
  if (!safe_path(src) || !safe_path(dst)) {
    set_notice(s, "BLOCKED BACKUP PATH");
    return -1;
  }
  struct stat st {};
  if (lstat(dst, &st) != 0 || !S_ISDIR(st.st_mode)) {
    char msg[POCKETNT_UI_MSG_MAX];
    std::snprintf(msg, sizeof(msg), "NO %s BACKUP YET - SAVE ONE FIRST",
                  kind);
    set_notice(s, msg);
    return 1;
  }
  if (!ensure_parent_dir(src)) {
    set_notice(s, "RESTORE DIR ERROR");
    return -1;
  }
  remove_tree(src, 0);
  int files = 0;
  unsigned long long bytes = 0;
  if (!copy_tree(dst, src, 0, &files, &bytes)) {
    set_notice(s, "RESTORE COPY FAILED");
    return -1;
  }
  PocketntUiBackupSlot* slot = prefix_flag ? &g->prefix : &g->saves;
  slot->has = 1;
  slot->bytes = bytes;
  copy_str(slot->note, sizeof(slot->note), "RESTORED");
  char msg[POCKETNT_UI_MSG_MAX];
  std::snprintf(msg, sizeof(msg), "%s RESTORED FROM BACKUP (%llu BYTES)",
                kind, bytes);
  copy_str(g->status, sizeof(g->status), msg);
  set_notice(s, msg);
  return 0;
}

void pocketnt_ui_refresh_explorer(PocketntUiState* s) {
  if (!s) return;
  s->explorer_count = 0;
  s->explorer_exists = 0;
  if (!safe_path(s->data_dir)) {
    copy_str(s->explorer_path, sizeof(s->explorer_path),
             "(NO APP-PRIVATE DIR)");
    return;
  }
  char path[kFsPath];
  if (!make_path(s->data_dir, "drive_c", path, sizeof(path))) return;
  copy_str(s->explorer_path, sizeof(s->explorer_path), path);
  DIR* d = opendir(s->explorer_path);
  if (!d) return;
  s->explorer_exists = 1;
  char names[POCKETNT_UI_EXPLORER_MAX][POCKETNT_UI_NAME_MAX];
  int n = 0;
  struct dirent* e = nullptr;
  while ((e = readdir(d)) != nullptr && n < POCKETNT_UI_EXPLORER_MAX) {
    if (std::strcmp(e->d_name, ".") == 0 ||
        std::strcmp(e->d_name, "..") == 0) {
      continue;
    }
    char full[kFsPath];
    if (!make_path(s->explorer_path, e->d_name, full, sizeof(full))) continue;
    struct stat st {};
    if (lstat(full, &st) != 0) continue;
    bool is_dir = S_ISDIR(st.st_mode);
    size_t max_len = is_dir ? POCKETNT_UI_NAME_MAX - 2
                            : POCKETNT_UI_NAME_MAX - 1;
    size_t len = std::strlen(e->d_name);
    if (len > max_len) len = max_len;
    char entry[POCKETNT_UI_NAME_MAX];
    std::memcpy(entry, e->d_name, len);
    if (is_dir) entry[len++] = '/';
    entry[len] = '\0';
    copy_str(names[n], sizeof(names[n]), entry);
    ++n;
  }
  closedir(d);
  for (int i = 0; i < n; ++i) {
    for (int j = i + 1; j < n; ++j) {
      if (std::strcmp(names[j], names[i]) < 0) {
        char tmp[POCKETNT_UI_NAME_MAX];
        std::memcpy(tmp, names[i], sizeof(tmp));
        std::memcpy(names[i], names[j], sizeof(tmp));
        std::memcpy(names[j], tmp, sizeof(tmp));
      }
    }
  }
  s->explorer_count = n;
  for (int i = 0; i < n; ++i) {
    copy_str(s->explorer_entries[i], sizeof(s->explorer_entries[i]),
             names[i]);
  }
}

int pocketnt_ui_export_diagnostics(PocketntUiState* s) {
  if (!s) return -1;
  if (!safe_path(s->data_dir)) {
    set_notice(s, "APP-PRIVATE DATA DIR REQUIRED");
    return -1;
  }
  char* heap = static_cast<char*>(std::malloc(kDiagCap));
  if (!heap) {
    set_notice(s, "DIAGNOSTIC BUFFER ERROR");
    return -1;
  }
  Buffer b{heap, 0, kDiagCap, 0};
  heap[0] = '\0';
  bputs(&b, "{\"schema\":1,\"kind\":\"pocketnt-diagnostic-bundle\",");
  bputs(&b, "\"app_version\":");
  bjson(&b, s->device.app_version[0] ? s->device.app_version : "0.2.0");
  bputs(&b, ",\"milestone3\":\"Blocked\",\"personal_data\":false,");
  bprintf(&b, "\"generated\":\"%02d:%02d\",", s->device.hour & 0xff,
          s->device.minute & 0xff);
  char report[POCKETNT_UI_REPORT_MAX];
  copy_str(report, sizeof(report), s->device_report_json);
  const char* rp = report;
  while (*rp == ' ' || *rp == '\t' || *rp == '\n' || *rp == '\r') ++rp;
  size_t rlen = std::strlen(rp);
  while (rlen > 0 && (rp[rlen - 1] == ' ' || rp[rlen - 1] == '\t' ||
                      rp[rlen - 1] == '\n' || rp[rlen - 1] == '\r')) {
    --rlen;
  }
  bool report_ok = rlen > 2 && rp[0] == '{' && rp[rlen - 1] == '}';
  if (report_ok) {
    bputs(&b, "\"device_report_present\":true,\"device_report\":");
    bputs(&b, rp);
  } else {
    bputs(&b, "\"device_report_present\":false,\"device_report\":null");
  }
  char* crash = static_cast<char*>(std::malloc(kMaxCrashLogBytes + 1));
  bool crash_ok = false;
  if (crash) {
    crash[0] = '\0';
    if (safe_path(s->last_crash_log_path)) {
      FILE* f = std::fopen(s->last_crash_log_path, "rb");
      if (f) {
        if (std::fseek(f, 0, SEEK_END) == 0) {
          long pos = std::ftell(f);
          if (pos > kMaxCrashLogBytes) {
            std::fseek(f, pos - kMaxCrashLogBytes, SEEK_SET);
          } else {
            std::fseek(f, 0, SEEK_SET);
          }
          size_t n = std::fread(crash, 1, kMaxCrashLogBytes, f);
          crash[n] = '\0';
          crash_ok = true;
        }
        std::fclose(f);
      }
    }
  }
  bputs(&b, ",\"last_crash_log_present\":");
  bputs(&b, crash_ok ? "true" : "false");
  bputs(&b, ",\"last_crash_log\":");
  if (crash_ok) {
    bjson(&b, crash);
  } else {
    bputs(&b, "null");
  }
  bputs(&b, ",\"games\":[");
  for (int i = 0; i < s->game_count && i < POCKETNT_UI_MAX_GAMES; ++i) {
    const PocketntUiGame& g = s->games[i];
    if (i > 0) bputs(&b, ",");
    bputs(&b, "{\"name\":");
    bjson(&b, g.name);
    bprintf(&b,
            ",\"safe_mode\":%s,\"crash_count\":%d,\"last_good\":%s,"
            "\"backup_saves\":%s,\"backup_prefix\":%s}",
            g.safe_mode ? "true" : "false", g.crash_count,
            g.has_last_good ? "true" : "false", g.saves.has ? "true" : "false",
            g.prefix.has ? "true" : "false");
  }
  bputs(&b, "],\"components\":[");
  int comp_count = 0;
  const PocketntUiComponent* comps = pocketnt_ui_components(&comp_count);
  for (int i = 0; i < comp_count; ++i) {
    if (i > 0) bputs(&b, ",");
    bputs(&b, "{\"id\":");
    bjson(&b, comps[i].id);
    bputs(&b, ",\"pinned_tag\":");
    bjson(&b, comps[i].pinned_tag);
    bputs(&b, "}");
  }
  bputs(&b, "]}");
  std::free(crash);
  char dir[kFsPath], path[kFsPath], tmp[kFsPath];
  bool ok = !b.overflow &&
            make_path(s->data_dir, "diagnostics", dir, sizeof(dir)) &&
            ensure_dir_tree(dir) &&
            make_path(dir, "pocketnt-diagnostics.json", path, sizeof(path)) &&
            make_path(dir, "pocketnt-diagnostics.json.tmp", tmp, sizeof(tmp));
  if (ok) {
    FILE* f = std::fopen(tmp, "wb");
    if (!f) {
      ok = false;
    } else {
      if (std::fwrite(b.data, 1, b.len, f) != b.len) ok = false;
      if (std::fclose(f) != 0) ok = false;
      if (ok && std::rename(tmp, path) != 0) ok = false;
      if (!ok) unlink(tmp);
    }
  }
  std::free(heap);
  if (!ok) {
    set_notice(s, "DIAGNOSTIC BUNDLE EXPORT FAILED");
    return -1;
  }
  copy_str(s->last_export_path, sizeof(s->last_export_path), path);
  char msg[POCKETNT_UI_MSG_MAX];
  std::snprintf(msg, sizeof(msg),
                "DIAGNOSTIC BUNDLE SAVED: diagnostics/pocketnt-diagnostics.json"
                " (%zu BYTES)",
                b.len);
  set_notice(s, msg);
  return 0;
}

int pocketnt_ui_pack_parse(PocketntUiPack* packs, int max_packs,
                           const char* manifest_text, char* notice,
                           int notice_cap) {
  if (notice && notice_cap > 0) notice[0] = '\0';
  if (!packs || max_packs <= 0 || !manifest_text) {
    if (notice && notice_cap > 0) copy_str(notice, notice_cap, "PACK PARSE: BAD ARG");
    return -1;
  }
  int count = 0;
  int line_no = 0;
  const char* p = manifest_text;
  while (*p) {
    const char* nl = std::strchr(p, '\n');
    size_t len = nl ? static_cast<size_t>(nl - p) : std::strlen(p);
    char line[320];
    if (len >= sizeof(line)) len = sizeof(line) - 1;
    std::memcpy(line, p, len);
    line[len] = '\0';
    p = nl ? nl + 1 : p + len;
    ++line_no;
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == ' ' ||
                       line[len - 1] == '\t')) {
      line[--len] = '\0';
    }
    char* start = line;
    while (*start == ' ' || *start == '\t') ++start;
    if (*start == '\0' || *start == '#') continue;
    if (std::strncmp(start, "pack ", 5) != 0) {
      if (notice && notice_cap > 0)
        std::snprintf(notice, notice_cap, "PACK LINE %d: MISSING PACK PREFIX",
                      line_no);
      return -1;
    }
    char* save = nullptr;
    char* tok = strtok_r(start, " \t", &save);
    (void)tok;
    tok = strtok_r(nullptr, " \t", &save);
    char* id = tok;
    tok = strtok_r(nullptr, " \t", &save);
    char* version = tok;
    tok = strtok_r(nullptr, " \t", &save);
    char* sha = tok;
    tok = strtok_r(nullptr, " \t", &save);
    char* size_s = tok;
    if (!id || !version || !sha || !size_s) {
      if (notice && notice_cap > 0)
        std::snprintf(notice, notice_cap, "PACK LINE %d: MISSING FIELDS",
                      line_no);
      return -1;
    }
    if (std::strlen(id) >= sizeof(packs[0].id) ||
        std::strlen(version) >= sizeof(packs[0].version)) {
      if (notice && notice_cap > 0)
        std::snprintf(notice, notice_cap, "PACK LINE %d: FIELD TOO LONG",
                      line_no);
      return -1;
    }
    if (std::strlen(sha) != 64) {
      if (notice && notice_cap > 0)
        std::snprintf(notice, notice_cap, "PACK LINE %d: SHA-256 MUST BE 64 HEX",
                      line_no);
      return -1;
    }
    for (int i = 0; i < 64; ++i) {
      char c = sha[i];
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
        if (notice && notice_cap > 0)
          std::snprintf(notice, notice_cap,
                        "PACK LINE %d: SHA-256 MUST BE LOWERCASE HEX",
                        line_no);
        return -1;
      }
    }
    char* end = nullptr;
    unsigned long long bytes = std::strtoull(size_s, &end, 10);
    if (!end || *end != '\0' || bytes > 1024ULL * 1024 * 1024) {
      if (notice && notice_cap > 0)
        std::snprintf(notice, notice_cap, "PACK LINE %d: BAD SIZE", line_no);
      return -1;
    }
    if (count >= max_packs) {
      if (notice && notice_cap > 0)
        std::snprintf(notice, notice_cap, "PACK LINE %d: TOO MANY PACKS",
                      line_no);
      return -1;
    }
    PocketntUiPack& pk = packs[count];
    std::memset(&pk, 0, sizeof(pk));
    copy_str(pk.id, sizeof(pk.id), id);
    copy_str(pk.version, sizeof(pk.version), version);
    copy_str(pk.sha256, sizeof(pk.sha256), sha);
    pk.bytes = bytes;
    pk.verified = 0;
    if (save) {
      while (*save == ' ' || *save == '\t') ++save;
      copy_str(pk.note, sizeof(pk.note), save);
    }
    ++count;
  }
  if (notice && notice_cap > 0)
    std::snprintf(notice, notice_cap, "PACK MANIFEST OK: %d PACKS", count);
  return count;
}

int pocketnt_ui_pack_verify_hash(const PocketntUiPack* pack, const void* data,
                                 unsigned long long len) {
  if (!pack || !data || len != pack->bytes) return 0;
  for (int i = 0; i < 64; ++i) {
    char c = pack->sha256[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
  }
  if (pack->sha256[64] != '\0') return 0;
  char hex[65];
  sha256_hex(data, static_cast<size_t>(len), hex);
  return std::strcmp(hex, pack->sha256) == 0 ? 1 : 0;
}

int pocketnt_ui_pack_verify_file(const PocketntUiPack* pack,
                                 const char* file_path) {
  if (!pack || !safe_path(file_path)) return 0;
  struct stat st {};
  if (lstat(file_path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
  if (st.st_size < 0 ||
      static_cast<unsigned long long>(st.st_size) != pack->bytes ||
      pack->bytes > 16ULL * 1024 * 1024) {
    return 0;
  }
  size_t len = static_cast<size_t>(pack->bytes);
  char* buf = len ? static_cast<char*>(std::malloc(len)) : nullptr;
  if (len && !buf) return 0;
  FILE* f = std::fopen(file_path, "rb");
  if (!f) {
    std::free(buf);
    return 0;
  }
  size_t got = len ? std::fread(buf, 1, len, f) : 0;
  std::fclose(f);
  int ok = got == len && pocketnt_ui_pack_verify_hash(pack, buf, len);
  std::free(buf);
  return ok;
}

void pocketnt_ui_refresh_live_checks(PocketntUiState* s) {
  if (!s) return;
  s->live.checked = 1;
  s->live.storage_free_mb = 0;
  s->live.storage_total_mb = 0;
  s->live.storage_known = 0;
  s->live.m3_bundle_present = 0;
  s->live.m3_runtime_present = 0;
  s->live.m3_prefix_present = 0;
  if (safe_path(s->data_dir)) {
    struct statvfs vfs {};
    if (statvfs(s->data_dir, &vfs) == 0 && vfs.f_blocks > 0) {
      unsigned long long block = vfs.f_frsize ? vfs.f_frsize : vfs.f_bsize;
      unsigned long long total =
          static_cast<unsigned long long>(vfs.f_blocks) * block;
      unsigned long long avail =
          static_cast<unsigned long long>(vfs.f_bavail) * block;
      s->live.storage_total_mb = total / (1024ULL * 1024ULL);
      s->live.storage_free_mb = avail / (1024ULL * 1024ULL);
      s->live.storage_known = 1;
    }
    char p[kFsPath];
    if (make_path(s->data_dir, "m3-bundle/proton-11.0-3-arm64ec.wcp", p,
                  sizeof(p))) {
      struct stat st {};
      if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) {
        s->live.m3_bundle_present = 1;
      }
    }
    if (make_path(s->data_dir, "m3/runtime", p, sizeof(p))) {
      struct stat st {};
      if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) {
        s->live.m3_runtime_present = 1;
      }
    }
    if (make_path(s->data_dir, "m3/prefix/m3-box64-wow64.reg", p,
                  sizeof(p))) {
      struct stat st {};
      if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) {
        s->live.m3_prefix_present = 1;
      }
    }
  }
  if (!safe_path(s->data_dir)) {
    copy_str(s->live.m3_status, sizeof(s->live.m3_status),
             "M3 BLOCKED - NO APP-PRIVATE DATA DIR");
  } else if (!s->live.m3_bundle_present) {
    copy_str(s->live.m3_status, sizeof(s->live.m3_status),
             "M3 BUNDLE MISSING - APP-PRIVATE m3-bundle/"
             "proton-11.0-3-arm64ec.wcp");
  } else if (!s->live.m3_runtime_present) {
    copy_str(s->live.m3_status, sizeof(s->live.m3_status),
             "M3 BUNDLE PRESENT - RUNTIME MISSING - RUN M3 BOOTSTRAP");
  } else if (!s->live.m3_prefix_present) {
    copy_str(s->live.m3_status, sizeof(s->live.m3_status),
             "M3 BUNDLE PRESENT - PREFIX/REG MISSING - RUN M3 BOOTSTRAP");
  } else {
    copy_str(s->live.m3_status, sizeof(s->live.m3_status),
             "M3 BUNDLE PRESENT - LAUNCH BLOCKED UNTIL REAL ARM64 PHONE RUN");
  }
}

int pocketnt_ui_saf_validate_tree_uri(const char* uri) {
  if (!uri || !uri[0]) return 0;
  if (std::strlen(uri) >= POCKETNT_UI_URI_MAX) return 0;
  if (std::strncmp(uri, "content://", 10) != 0) return 0;
  for (const char* p = uri; *p; ++p) {
    unsigned char c = static_cast<unsigned char>(*p);
    if (c <= 0x20 || c == 0x7f || c == '\\') return 0;
  }
  if (std::strstr(uri, "..") != nullptr) return 0;
  if (std::strstr(uri, "/sdcard") != nullptr ||
      std::strstr(uri, "/storage/") != nullptr ||
      std::strstr(uri, "file://") != nullptr) {
    return 0;
  }
  static const char kPrefix[] =
      "content://com.android.externalstorage.documents/tree/";
  constexpr size_t kPrefixLen = sizeof(kPrefix) - 1;
  if (std::strncmp(uri, kPrefix, kPrefixLen) != 0) return 0;
  const char* tail = uri + kPrefixLen;
  if (std::strncmp(tail, "primary:", 8) == 0) return 1;
  if (std::strncmp(tail, "primary%3A", 10) == 0 ||
      std::strncmp(tail, "primary%3a", 10) == 0) {
    return 1;
  }
  return 0;
}

int pocketnt_ui_saf_select_tree(PocketntUiState* s, const char* uri) {
  if (!s) return -1;
  if (!pocketnt_ui_saf_validate_tree_uri(uri)) {
    copy_str(s->notice, sizeof(s->notice),
             "SAF URI REJECTED - PICK PHONE STORAGE WITH SYSTEM PICKER");
    return -1;
  }
  copy_str(s->saf_tree_uri, sizeof(s->saf_tree_uri), uri);
  s->saf_selected = 1;
  copy_str(s->d_drive_label, sizeof(s->d_drive_label),
           "D: PHONE STORAGE (SAF)");
  copy_str(s->notice, sizeof(s->notice),
           "SAF TREE SELECTED - EXPOSED AS D: (NO BROAD STORAGE PERMISSION)");
  return 0;
}

void pocketnt_ui_set_display_scale(PocketntUiState* s, int scale_pct) {
  if (!s) return;
  if (scale_pct < POCKETNT_UI_SCALE_MIN) scale_pct = POCKETNT_UI_SCALE_MIN;
  if (scale_pct > POCKETNT_UI_SCALE_MAX) scale_pct = POCKETNT_UI_SCALE_MAX;
  s->setup.display_scale_pct = scale_pct;
}

int pocketnt_ui_display_crisp_icons(int scale_pct) {
  if (scale_pct < POCKETNT_UI_SCALE_MIN) scale_pct = POCKETNT_UI_SCALE_MIN;
  if (scale_pct > POCKETNT_UI_SCALE_MAX) scale_pct = POCKETNT_UI_SCALE_MAX;
  return scale_pct > 250 ? 1 : 0;
}

unsigned int pocketnt_ui_window_flags(const PocketntUiState* s) {
  if (!s) return 0;
  unsigned int flags = POCKETNT_UI_WINDOW_TRANSPARENT_SURFACE;
  if (s->setup.theme == POCKETNT_THEME_DARK) {
    flags |= POCKETNT_UI_WINDOW_DARK_MENU_BAR;
  }
  if (pocketnt_ui_display_crisp_icons(s->setup.display_scale_pct)) {
    flags |= POCKETNT_UI_WINDOW_CRISP_ICONS;
  }
  return flags;
}

const PocketntUiCjkFallback* pocketnt_ui_cjk_fallback(void) {
  static const PocketntUiCjkFallback info = {
      "DejaVu Sans (embedded ASCII bitmap fallback)",
      "Noto Sans CJK SC -> Noto Sans CJK TC -> Noto Sans CJK JP -> "
      "Source Han Sans -> DroidSansFallbackFull",
      "Latin/ASCII rendered by the native 5x7 bitmap font; CJK text uses "
      "the Android system font-fallback chain through JNI when available.",
      "If no CJK font is present, render a visible '?' box; never silently "
      "drop glyphs. Native bitmap labels stay ASCII until runtime text "
      "rendering is wired.",
  };
  return &info;
}

}  // extern "C"
