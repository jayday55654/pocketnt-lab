#include "shader_cache.h"
#include "path_gate.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace pocketnt::m4 {
namespace {

constexpr uint32_t kSha256K[64] = {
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

inline uint32_t rotr(uint32_t value, int bits) {
  return (value >> bits) | (value << (32 - bits));
}

class Sha256 {
 public:
  void update(const uint8_t* data, size_t len) {
    total_len_ += static_cast<uint64_t>(len);
    for (size_t i = 0; i < len; ++i) {
      buffer_[buffer_len_++] = data[i];
      if (buffer_len_ == 64) {
        transform(buffer_);
        buffer_len_ = 0;
      }
    }
  }

  std::string hex() {
    uint64_t bit_len = total_len_ * 8;
    buffer_[buffer_len_++] = 0x80;
    if (buffer_len_ > 56) {
      while (buffer_len_ < 64) buffer_[buffer_len_++] = 0;
      transform(buffer_);
      buffer_len_ = 0;
    }
    while (buffer_len_ < 56) buffer_[buffer_len_++] = 0;
    for (int i = 7; i >= 0; --i) {
      buffer_[buffer_len_++] = static_cast<uint8_t>(bit_len >> (8 * i));
    }
    transform(buffer_);
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (int i = 0; i < 8; ++i) {
      for (int shift = 28; shift >= 0; shift -= 4) {
        out.push_back(kHex[(state_[i] >> shift) & 0x0fu]);
      }
    }
    return out;
  }

 private:
  void transform(const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
             (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
             static_cast<uint32_t>(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      uint32_t s0 =
          rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 =
          rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state_[0];
    uint32_t b = state_[1];
    uint32_t c = state_[2];
    uint32_t d = state_[3];
    uint32_t e = state_[4];
    uint32_t f = state_[5];
    uint32_t g = state_[6];
    uint32_t h = state_[7];
    for (int i = 0; i < 64; ++i) {
      uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      uint32_t ch = (e & f) ^ (~e & g);
      uint32_t temp1 = h + s1 + ch + kSha256K[i] + w[i];
      uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t temp2 = s0 + maj;
      h = g;
      g = f;
      f = e;
      e = d + temp1;
      d = c;
      c = b;
      b = a;
      a = temp1 + temp2;
    }
    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
  }

  uint32_t state_[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
  uint8_t buffer_[64] = {};
  size_t buffer_len_ = 0;
  uint64_t total_len_ = 0;
};

std::string sanitized(const std::string& in) {
  std::string out = in;
  for (char& c : out) {
    unsigned char u = static_cast<unsigned char>(c);
    if (u < 0x20 || u == 0x7f) c = '?';
  }
  return out;
}

void set_report(char* report, int report_cap, const char* text) {
  if (report && report_cap > 0) {
    std::snprintf(report, static_cast<size_t>(report_cap), "%s",
                  text ? text : "");
  }
}

/* Removes one path recursively without following symlinks. */
bool remove_tree_nofollow(const std::string& path) {
  struct stat st {};
  if (lstat(path.c_str(), &st) != 0) {
    return errno == ENOENT;
  }
  if (!S_ISDIR(st.st_mode)) {
    return unlink(path.c_str()) == 0 || errno == ENOENT;
  }
  DIR* dir = opendir(path.c_str());
  if (!dir) return errno == ENOENT;
  bool ok = true;
  struct dirent* ent = nullptr;
  while ((ent = readdir(dir)) != nullptr) {
    if (std::strcmp(ent->d_name, ".") == 0 ||
        std::strcmp(ent->d_name, "..") == 0) {
      continue;
    }
    std::string child = path + "/" + ent->d_name;
    if (!remove_tree_nofollow(child)) ok = false;
  }
  closedir(dir);
  if (rmdir(path.c_str()) != 0 && errno != ENOENT) ok = false;
  return ok;
}

/* Purges the contents of cache_dir but keeps the directory itself. */
bool purge_dir_contents(const std::string& path) {
  DIR* dir = opendir(path.c_str());
  if (!dir) return errno == ENOENT;
  bool ok = true;
  struct dirent* ent = nullptr;
  while ((ent = readdir(dir)) != nullptr) {
    if (std::strcmp(ent->d_name, ".") == 0 ||
        std::strcmp(ent->d_name, "..") == 0) {
      continue;
    }
    if (!remove_tree_nofollow(path + "/" + ent->d_name)) ok = false;
  }
  closedir(dir);
  return ok;
}

}  // namespace

std::string sha256_hex(const void* data, size_t len) {
  Sha256 sha;
  if (data && len > 0) {
    sha.update(static_cast<const uint8_t*>(data), len);
  }
  return sha.hex();
}

std::string shader_cache_gpu_key(const GpuFingerprint& fp) {
  std::string canonical = "pocketnt-shader-cache\n";
  canonical += "format=" + std::to_string(fp.cache_format_version) + "\n";
  canonical += "driver=" + sanitized(fp.driver_name) + "\n";
  canonical += "info=" + sanitized(fp.driver_info) + "\n";
  char buf[160];
  std::snprintf(
      buf, sizeof(buf),
      "vendor=0x%08x\ndevice=0x%08x\ndriver_id=0x%08x\napi=%u.%u.%u\npage=%ld\n",
      fp.vendor_id, fp.device_id, fp.driver_id, fp.api_major, fp.api_minor,
      fp.api_patch, fp.host_page_bytes);
  canonical += buf;
  return sha256_hex(canonical.data(), canonical.size());
}

std::string shader_cache_dir(const char* app_data_dir,
                             const GpuFingerprint& fp, bool* ok) {
  if (ok) *ok = false;
  if (!app_data_dir || !app_data_dir[0]) return "";
  if (!pocketnt::path_gate::is_safe_absolute_path(app_data_dir)) return "";
  if (fp.cache_format_version == 0) return "";
  std::string key = shader_cache_gpu_key(fp);
  if (key.size() < 16) return "";
  std::string dir = std::string(app_data_dir) + "/shader-cache/v" +
                    std::to_string(fp.cache_format_version) + "/" +
                    key.substr(0, 16);
  if (ok) *ok = true;
  return dir;
}

std::string shader_cache_entry_path(const char* app_data_dir,
                                    const GpuFingerprint& fp,
                                    const void* pipeline_key, size_t key_len,
                                    bool* ok) {
  if (ok) *ok = false;
  if (!pipeline_key || key_len == 0) return "";
  bool dir_ok = false;
  std::string dir = shader_cache_dir(app_data_dir, fp, &dir_ok);
  if (!dir_ok || dir.empty()) return "";
  std::string entry = dir + "/" + sha256_hex(pipeline_key, key_len) + ".bin";
  if (ok) *ok = true;
  return entry;
}

bool shader_cache_ensure_dir(const char* cache_dir) {
  if (!cache_dir || !cache_dir[0]) return false;
  if (!pocketnt::path_gate::is_safe_absolute_path(cache_dir)) return false;
  const std::string path(cache_dir);
  std::string cur;
  size_t i = 0;
  while (i < path.size()) {
    while (i < path.size() && path[i] == '/') ++i;
    size_t start = i;
    while (i < path.size() && path[i] != '/') ++i;
    if (i == start) break;
    cur.push_back('/');
    cur.append(path, start, i - start);
    struct stat st {};
    if (lstat(cur.c_str(), &st) == 0) {
      if (!S_ISDIR(st.st_mode)) return false;
    } else if (errno == ENOENT) {
      if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
    } else {
      return false;
    }
  }
  return true;
}

std::string shader_cache_marker_path(const char* app_data_dir) {
  if (!app_data_dir || !app_data_dir[0]) return "";
  if (!pocketnt::path_gate::is_safe_absolute_path(app_data_dir)) return "";
  return std::string(app_data_dir) + "/shader-cache/launch.marker";
}

int shader_cache_launch_begin(const char* app_data_dir, const char* cache_dir,
                              char* report, int report_cap) {
  set_report(report, report_cap, "BLOCKED");
  if (!cache_dir || !cache_dir[0]) return -1;
  if (!pocketnt::path_gate::is_safe_absolute_path(cache_dir)) return -1;
  std::string marker = shader_cache_marker_path(app_data_dir);
  if (marker.empty()) return -1;
  std::string marker_dir = std::string(app_data_dir) + "/shader-cache";
  if (!shader_cache_ensure_dir(marker_dir.c_str())) return -1;

  struct stat mst {};
  bool stale = lstat(marker.c_str(), &mst) == 0;
  int healed = 0;
  if (stale) {
    std::string quarantine = std::string(cache_dir) + ".quarantine";
    remove_tree_nofollow(quarantine);
    struct stat cst {};
    bool cache_exists = lstat(cache_dir, &cst) == 0;
    if (cache_exists) {
      bool safe_dir = S_ISDIR(cst.st_mode);
      if (safe_dir) {
        if (rename(cache_dir, quarantine.c_str()) != 0) {
          /* Quarantine rename unavailable: purge in place instead. */
          if (!purge_dir_contents(cache_dir)) {
            set_report(report, report_cap, "QUARANTINE FAILED");
            return -1;
          }
        }
      } else {
        /* Symlink or stray file: remove it, never follow it. */
        if (unlink(cache_dir) != 0 && errno != ENOENT) {
          set_report(report, report_cap, "QUARANTINE FAILED");
          return -1;
        }
      }
    }
    if (!shader_cache_ensure_dir(cache_dir)) {
      set_report(report, report_cap, "QUARANTINE FAILED");
      return -1;
    }
    healed = 1;
  }

  int fd = open(marker.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) {
    set_report(report, report_cap, "MARKER FAILED");
    return -1;
  }
  const char text[] = "launch-in-progress\n";
  ssize_t written = write(fd, text, sizeof(text) - 1);
  close(fd);
  if (written != static_cast<ssize_t>(sizeof(text) - 1)) {
    set_report(report, report_cap, "MARKER FAILED");
    return -1;
  }
  set_report(report, report_cap, healed ? "QUARANTINED" : "CLEAN");
  return healed;
}

int shader_cache_launch_end(const char* app_data_dir, int clean_exit) {
  std::string marker = shader_cache_marker_path(app_data_dir);
  if (marker.empty()) return -1;
  if (!clean_exit) return 0;
  if (unlink(marker.c_str()) != 0 && errno != ENOENT) return -1;
  return 0;
}

}  // namespace pocketnt::m4
