#include "turnip_zip.hpp"
#include "elf_check.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef POCKETNT_HAVE_ZLIB
#include <zlib.h>
#endif

namespace pocketnt::vk {
namespace {

constexpr int kMaxZipEntries = 64;
constexpr unsigned long long kMaxEntryBytes = 128ull * 1024ull * 1024ull;
constexpr unsigned long long kMaxTotalBytes = 192ull * 1024ull * 1024ull;
constexpr int kMaxExtractFiles = 8;

struct ZipEntry {
  char base[128];
  unsigned short method;
  unsigned int csize;
  unsigned int usize;
  unsigned int lho;
  unsigned int crc;
};

char g_internal[112] = {};
char g_external[128] = {};
char g_source[160] = {};
bool g_prepared = false;
TurnipDriver g_driver;

void copy_text(char* dst, size_t cap, const char* src) {
  if (dst && cap) std::snprintf(dst, cap, "%s", src ? src : "");
}

unsigned short rd16(const unsigned char* p) {
  return static_cast<unsigned short>(p[0] | (p[1] << 8));
}

unsigned int rd32(const unsigned char* p) {
  return static_cast<unsigned int>(p[0]) | (static_cast<unsigned int>(p[1]) << 8) |
         (static_cast<unsigned int>(p[2]) << 16) |
         (static_cast<unsigned int>(p[3]) << 24);
}

bool ends_with_ci(const char* s, const char* suffix) {
  size_t n = std::strlen(s), m = std::strlen(suffix);
  if (n < m) return false;
  for (size_t i = 0; i < m; ++i) {
    char a = s[n - m + i], b = suffix[i];
    if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
    if (a != b) return false;
  }
  return true;
}

bool contains(const char* s, const char* part) {
  return std::strstr(s, part) != nullptr;
}

bool mkdir_p(const char* path) {
  char tmp[256];
  std::snprintf(tmp, sizeof(tmp), "%s", path);
  size_t len = std::strlen(tmp);
  if (len == 0 || len >= sizeof(tmp)) return false;
  if (tmp[len - 1] == '/') tmp[len - 1] = '\0';
  for (char* p = tmp + 1; *p; ++p) {
    if (*p == '/') {
      *p = '\0';
      if (mkdir(tmp, 0700) != 0 && errno != EEXIST) return false;
      *p = '/';
    }
  }
  return mkdir(tmp, 0700) == 0 || errno == EEXIST;
}

void remove_dir_contents(const char* dir) {
  DIR* dp = opendir(dir);
  if (!dp) return;
  while (dirent* ent = readdir(dp)) {
    if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0)
      continue;
    char path[320];
    std::snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);
    struct stat st{};
    if (lstat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
      remove_dir_contents(path);
      rmdir(path);
    } else {
      unlink(path);
    }
  }
  closedir(dp);
}

bool safe_basename(const char* name, char* out, size_t cap) {
  if (!name || !name[0] || name[0] == '/' || name[0] == '\\') return false;
  if (std::strlen(name) > 512) return false;
  const char* base = name;
  const char* p = name;
  while (*p) {
    if (*p == '\\') return false;
    const char* slash = std::strchr(p, '/');
    size_t len = slash ? static_cast<size_t>(slash - p) : std::strlen(p);
    if (len == 2 && p[0] == '.' && p[1] == '.') return false;
    if (!slash) break;
    base = slash + 1;
    p = slash + 1;
  }
  if (!base[0] || std::strcmp(base, ".") == 0 || std::strcmp(base, "..") == 0)
    return false;
  if (std::strlen(base) >= cap) return false;
  std::snprintf(out, cap, "%s", base);
  return true;
}

bool want_entry(const char* base) {
  return ends_with_ci(base, ".so") || std::strcmp(base, "meta.json") == 0;
}

bool file_exists(const char* path) {
  struct stat st{};
  return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool read_stamp(const char* stamp_path, unsigned long long* size,
                unsigned long long* mtime, char* name, size_t name_cap) {
  FILE* f = std::fopen(stamp_path, "rb");
  if (!f) return false;
  char line[160] = {};
  size_t got = std::fread(line, 1, sizeof(line) - 1, f);
  std::fclose(f);
  if (got == 0) return false;
  line[got] = '\0';
  unsigned long long s = 0, m = 0;
  char n[64] = {};
  if (std::sscanf(line, "%llu %llu %63s", &s, &m, n) != 3) return false;
  if (!n[0]) return false;
  *size = s;
  *mtime = m;
  copy_text(name, name_cap, n);
  return true;
}

void write_stamp(const char* stamp_path, unsigned long long size,
                 unsigned long long mtime, const char* name) {
  FILE* f = std::fopen(stamp_path, "wb");
  if (!f) return;
  std::fprintf(f, "%llu %llu %s\n", size, mtime, name);
  std::fclose(f);
}

bool zip_info(const char* zip_path, unsigned long long* size,
              unsigned long long* mtime) {
  struct stat st{};
  if (stat(zip_path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
  *size = static_cast<unsigned long long>(st.st_size);
  *mtime = static_cast<unsigned long long>(st.st_mtime);
  return true;
}

bool parse_zip(FILE* f, unsigned long long fsize, ZipEntry* entries, int* count,
               char* err, size_t err_cap) {
  if (fsize < 22) {
    copy_text(err, err_cap, "zip too small");
    return false;
  }
  size_t tail_len = fsize < 65557ull ? static_cast<size_t>(fsize) : 65557u;
  auto* tail = static_cast<unsigned char*>(std::malloc(tail_len));
  if (!tail) {
    copy_text(err, err_cap, "out of memory");
    return false;
  }
  if (fseek(f, static_cast<long>(fsize - tail_len), SEEK_SET) != 0 ||
      std::fread(tail, 1, tail_len, f) != tail_len) {
    std::free(tail);
    copy_text(err, err_cap, "cannot read zip tail");
    return false;
  }
  long eocd = -1;
  for (size_t i = tail_len - 22 + 1; i-- > 0;) {
    if (rd32(tail + i) == 0x06054b50u) {
      eocd = static_cast<long>(i);
      break;
    }
  }
  if (eocd < 0) {
    std::free(tail);
    copy_text(err, err_cap, "not a zip archive");
    return false;
  }
  const unsigned char* e = tail + eocd;
  unsigned cd_count = rd16(e + 10);
  unsigned cd_size = rd32(e + 12);
  unsigned cd_off = rd32(e + 16);
  std::free(tail);
  if (cd_count == 0xFFFFu || cd_size == 0xFFFFFFFFu || cd_off == 0xFFFFFFFFu) {
    copy_text(err, err_cap, "zip64 not supported");
    return false;
  }
  if (cd_count == 0 || cd_count > static_cast<unsigned>(kMaxZipEntries)) {
    copy_text(err, err_cap, "zip entry count out of range");
    return false;
  }
  if (cd_size == 0 || cd_size > 1024u * 1024u ||
      static_cast<unsigned long long>(cd_off) + cd_size > fsize) {
    copy_text(err, err_cap, "bad central directory");
    return false;
  }
  auto* cd = static_cast<unsigned char*>(std::malloc(cd_size));
  if (!cd) {
    copy_text(err, err_cap, "out of memory");
    return false;
  }
  if (fseek(f, static_cast<long>(cd_off), SEEK_SET) != 0 ||
      std::fread(cd, 1, cd_size, f) != cd_size) {
    std::free(cd);
    copy_text(err, err_cap, "cannot read central directory");
    return false;
  }
  int kept = 0;
  unsigned long long total = 0;
  size_t pos = 0;
  bool ok = true;
  for (unsigned i = 0; i < cd_count; ++i) {
    if (pos + 46 > cd_size || rd32(cd + pos) != 0x02014b50u) {
      copy_text(err, err_cap, "bad zip entry header");
      ok = false;
      break;
    }
    const unsigned char* p = cd + pos;
    unsigned flags = rd16(p + 8);
    unsigned short method = rd16(p + 10);
    unsigned int crc = rd32(p + 16);
    unsigned int csize = rd32(p + 20);
    unsigned int usize = rd32(p + 24);
    unsigned short nlen = rd16(p + 28);
    unsigned short elen = rd16(p + 30);
    unsigned short clen = rd16(p + 32);
    unsigned int lho = rd32(p + 42);
    if (pos + 46 + nlen + elen + clen > cd_size) {
      copy_text(err, err_cap, "truncated zip directory");
      ok = false;
      break;
    }
    char name[513];
    if (nlen >= sizeof(name)) {
      copy_text(err, err_cap, "zip entry name too long");
      ok = false;
      break;
    }
    std::memcpy(name, p + 46, nlen);
    name[nlen] = '\0';
    pos += 46u + nlen + elen + clen;
    if (flags & 1u) {
      copy_text(err, err_cap, "encrypted zip entry");
      ok = false;
      break;
    }
    if (name[0] && name[std::strlen(name) - 1] == '/') continue;
    char base[128];
    if (!safe_basename(name, base, sizeof(base))) {
      copy_text(err, err_cap, "unsafe path in zip");
      ok = false;
      break;
    }
    if (!want_entry(base)) continue;
    if (csize == 0xFFFFFFFFu || usize == 0xFFFFFFFFu || lho == 0xFFFFFFFFu) {
      copy_text(err, err_cap, "zip64 entry not supported");
      ok = false;
      break;
    }
    if (method != 0 && method != 8) {
      copy_text(err, err_cap, "unsupported zip method");
      ok = false;
      break;
    }
    if (usize > kMaxEntryBytes || total + usize > kMaxTotalBytes ||
        kept >= kMaxExtractFiles) {
      copy_text(err, err_cap, "zip contents too large");
      ok = false;
      break;
    }
    bool duplicate = false;
    for (int j = 0; j < kept; ++j) {
      if (std::strcmp(entries[j].base, base) == 0) duplicate = true;
    }
    if (duplicate) continue;
    ZipEntry& z = entries[kept];
    std::memset(&z, 0, sizeof(z));
    std::snprintf(z.base, sizeof(z.base), "%s", base);
    z.method = method;
    z.crc = crc;
    z.csize = csize;
    z.usize = usize;
    z.lho = lho;
    total += usize;
    ++kept;
  }
  std::free(cd);
  if (!ok) return false;
  if (kept == 0) {
    copy_text(err, err_cap, "no driver library in zip");
    return false;
  }
  *count = kept;
  return true;
}

bool extract_entry(FILE* f, unsigned long long fsize, const ZipEntry& e,
                   const char* out_path, char* err, size_t err_cap) {
  unsigned char lh[30];
  if (fseek(f, static_cast<long>(e.lho), SEEK_SET) != 0 ||
      std::fread(lh, 1, sizeof(lh), f) != sizeof(lh) ||
      rd32(lh) != 0x04034b50u) {
    copy_text(err, err_cap, "bad local zip header");
    return false;
  }
  unsigned short nlen = rd16(lh + 26);
  unsigned short elen = rd16(lh + 28);
  unsigned long long data_off = static_cast<unsigned long long>(e.lho) + 30 + nlen + elen;
  if (data_off + e.csize > fsize) {
    copy_text(err, err_cap, "zip data out of range");
    return false;
  }
  unlink(out_path);
  int fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
  if (fd < 0) {
    copy_text(err, err_cap, "cannot write driver file");
    return false;
  }
  bool ok = true;
  if (e.method == 0) {
    if (e.csize != e.usize) {
      copy_text(err, err_cap, "stored zip size mismatch");
      ok = false;
    } else if (fseek(f, static_cast<long>(data_off), SEEK_SET) != 0) {
      copy_text(err, err_cap, "zip seek failed");
      ok = false;
    } else {
      unsigned char buf[16384];
      unsigned int left = e.csize;
      while (left > 0 && ok) {
        size_t want = left < sizeof(buf) ? left : sizeof(buf);
        size_t got = std::fread(buf, 1, want, f);
        if (got != want) {
          copy_text(err, err_cap, "truncated zip data");
          ok = false;
          break;
        }
        size_t written = 0;
        while (written < got) {
          ssize_t n = write(fd, buf + written, got - written);
          if (n <= 0) {
            copy_text(err, err_cap, "cannot write driver file");
            ok = false;
            break;
          }
          written += static_cast<size_t>(n);
        }
        left -= static_cast<unsigned int>(got);
      }
    }
  } else if (e.method == 8) {
#ifdef POCKETNT_HAVE_ZLIB
    if (fseek(f, static_cast<long>(data_off), SEEK_SET) != 0) {
      copy_text(err, err_cap, "zip seek failed");
      close(fd);
      return false;
    }
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
      copy_text(err, err_cap, "zlib init failed");
      close(fd);
      return false;
    }
    unsigned char in[16384];
    unsigned char out[32768];
    unsigned long long remaining = e.csize;
    unsigned long long produced = 0;
    int zret = Z_OK;
    while (ok) {
      if (zs.avail_in == 0 && remaining > 0) {
        size_t want = remaining < sizeof(in) ? static_cast<size_t>(remaining) : sizeof(in);
        size_t got = std::fread(in, 1, want, f);
        if (got == 0) {
          copy_text(err, err_cap, "truncated deflate data");
          ok = false;
          break;
        }
        remaining -= got;
        zs.next_in = in;
        zs.avail_in = static_cast<uInt>(got);
      }
      zs.next_out = out;
      zs.avail_out = sizeof(out);
      zret = inflate(&zs, Z_NO_FLUSH);
      if (zret != Z_OK && zret != Z_STREAM_END) {
        copy_text(err, err_cap, "bad deflate data");
        ok = false;
        break;
      }
      size_t have = sizeof(out) - zs.avail_out;
      if (produced + have > e.usize) {
        copy_text(err, err_cap, "uncompressed size mismatch");
        ok = false;
        break;
      }
      size_t written = 0;
      while (written < have) {
        ssize_t n = write(fd, out + written, have - written);
        if (n <= 0) {
          copy_text(err, err_cap, "cannot write driver file");
          ok = false;
          break;
        }
        written += static_cast<size_t>(n);
      }
      produced += have;
      if (!ok) break;
      if (zret == Z_STREAM_END) break;
      if (zs.avail_in == 0 && remaining == 0) {
        copy_text(err, err_cap, "truncated deflate data");
        ok = false;
        break;
      }
    }
    inflateEnd(&zs);
    if (ok && produced != e.usize) {
      copy_text(err, err_cap, "uncompressed size mismatch");
      ok = false;
    }
#else
    copy_text(err, err_cap, "deflate unsupported in host build");
    ok = false;
#endif
  } else {
    copy_text(err, err_cap, "unsupported zip method");
    ok = false;
  }
  close(fd);
  if (!ok) unlink(out_path);
  return ok;
}

bool read_meta_library(const char* meta_path, char* out, size_t cap) {
  FILE* f = std::fopen(meta_path, "rb");
  if (!f) return false;
  char buf[8193] = {};
  size_t got = std::fread(buf, 1, sizeof(buf) - 1, f);
  std::fclose(f);
  if (got == 0) return false;
  buf[got] = '\0';
  const char* key = std::strstr(buf, "\"libraryName\"");
  if (!key) key = std::strstr(buf, "\"driverName\"");
  if (!key) return false;
  const char* colon = std::strchr(key, ':');
  if (!colon) return false;
  const char* q1 = std::strchr(colon, '"');
  if (!q1) return false;
  const char* q2 = std::strchr(q1 + 1, '"');
  if (!q2) return false;
  size_t n = static_cast<size_t>(q2 - q1 - 1);
  if (n == 0 || n >= cap) return false;
  std::memcpy(out, q1 + 1, n);
  out[n] = '\0';
  return true;
}

bool choose_driver(const char* dir, const char* meta_path, char* name,
                   size_t name_cap) {
  char meta_name[128] = {};
  if (read_meta_library(meta_path, meta_name, sizeof(meta_name))) {
    char base[128];
    if (safe_basename(meta_name, base, sizeof(base)) && ends_with_ci(base, ".so")) {
      char path[320];
      std::snprintf(path, sizeof(path), "%s/%s", dir, base);
      if (file_exists(path)) {
        copy_text(name, name_cap, base);
        return true;
      }
    }
  }
  static const char* const kCandidates[] = {
      "libvulkan_freedreno.so", "vulkan.adreno.so", "vulkan.freedreno.so",
      "driver.so"};
  for (const char* cand : kCandidates) {
    char path[320];
    std::snprintf(path, sizeof(path), "%s/%s", dir, cand);
    if (file_exists(path)) {
      copy_text(name, name_cap, cand);
      return true;
    }
  }
  DIR* dp = opendir(dir);
  if (!dp) return false;
  while (dirent* ent = readdir(dp)) {
    if (!ends_with_ci(ent->d_name, ".so")) continue;
    if (!contains(ent->d_name, "freedreno") && !contains(ent->d_name, "adreno") &&
        !contains(ent->d_name, "turnip"))
      continue;
    copy_text(name, name_cap, ent->d_name);
    closedir(dp);
    return true;
  }
  closedir(dp);
  return false;
}

bool validate_driver(const char* dir, const char* name) {
  char path[320];
  std::snprintf(path, sizeof(path), "%s/%s", dir, name);
  return check_elf_load_alignment(path, 16384) == ElfCheck::Ok;
}

void prepare_now() {
  g_driver = TurnipDriver{};
  g_prepared = true;
  char internal[112] = {};
  if (g_internal[0]) {
    copy_text(internal, sizeof(internal), g_internal);
  } else {
    const char* env = std::getenv("POCKETNT_DATA_DIR");
    copy_text(internal, sizeof(internal), env && env[0] ? env : "/data/local/tmp/pocketnt");
  }
  char base[144], target[160], stamp_path[176], meta_path[176];
  std::snprintf(base, sizeof(base), "%s/turnip", internal);
  std::snprintf(target, sizeof(target), "%s/driver", base);
  std::snprintf(stamp_path, sizeof(stamp_path), "%s/stamp", base);
  std::snprintf(meta_path, sizeof(meta_path), "%s/meta.json", target);

  char zip_path[224] = {};
  if (g_source[0]) {
    copy_text(zip_path, sizeof(zip_path), g_source);
  } else if (const char* env = std::getenv("POCKETNT_TURNIP_ZIP"); env && env[0]) {
    copy_text(zip_path, sizeof(zip_path), env);
  } else if (g_external[0]) {
    std::snprintf(zip_path, sizeof(zip_path), "%s/turnip.zip", g_external);
  } else if (const char* env = std::getenv("POCKETNT_DATA_DIR"); env && env[0]) {
    std::snprintf(zip_path, sizeof(zip_path), "%s/turnip.zip", env);
  }

  unsigned long long zip_size = 0, zip_mtime = 0;
  bool have_zip = zip_path[0] && zip_info(zip_path, &zip_size, &zip_mtime);

  unsigned long long stamp_size = 0, stamp_mtime = 0;
  char stamp_name[64] = {};
  bool have_stamp = read_stamp(stamp_path, &stamp_size, &stamp_mtime, stamp_name,
                               sizeof(stamp_name));
  if (have_stamp && have_zip && stamp_size == zip_size && stamp_mtime == zip_mtime &&
      validate_driver(target, stamp_name)) {
    char driver_path[240];
    std::snprintf(driver_path, sizeof(driver_path), "%s/%s", target, stamp_name);
    if (!is_blocked_load_path(driver_path)) {
      g_driver.ok = true;
      std::snprintf(g_driver.driver_dir, sizeof(g_driver.driver_dir), "%s/", target);
      copy_text(g_driver.driver_name, sizeof(g_driver.driver_name), stamp_name);
      std::snprintf(g_driver.report, sizeof(g_driver.report), "ready %s", stamp_name);
      return;
    }
  }
  if (have_stamp && !have_zip && validate_driver(target, stamp_name)) {
    char driver_path[240];
    std::snprintf(driver_path, sizeof(driver_path), "%s/%s", target, stamp_name);
    if (!is_blocked_load_path(driver_path)) {
      g_driver.ok = true;
      std::snprintf(g_driver.driver_dir, sizeof(g_driver.driver_dir), "%s/", target);
      copy_text(g_driver.driver_name, sizeof(g_driver.driver_name), stamp_name);
      std::snprintf(g_driver.report, sizeof(g_driver.report), "ready %s", stamp_name);
      return;
    }
  }
  if (!have_zip) {
    copy_text(g_driver.report, sizeof(g_driver.report), "no Turnip ZIP installed");
    return;
  }

  if (!mkdir_p(base) || !mkdir_p(target)) {
    copy_text(g_driver.report, sizeof(g_driver.report), "cannot create app-private Turnip dir");
    return;
  }
  FILE* f = std::fopen(zip_path, "rb");
  if (!f) {
    copy_text(g_driver.report, sizeof(g_driver.report), "cannot open Turnip ZIP");
    return;
  }
  unsigned long long fsize = zip_size;
  ZipEntry entries[kMaxZipEntries] = {};
  int entry_count = 0;
  char err[96] = {};
  if (!parse_zip(f, fsize, entries, &entry_count, err, sizeof(err))) {
    std::fclose(f);
    copy_text(g_driver.report, sizeof(g_driver.report), err);
    return;
  }
  remove_dir_contents(target);
  unlink(stamp_path);
  remove_dir_contents(base);
  mkdir_p(target);
  bool ok = true;
  for (int i = 0; i < entry_count && ok; ++i) {
    char out_path[320];
    std::snprintf(out_path, sizeof(out_path), "%s/%s", target, entries[i].base);
    if (!extract_entry(f, fsize, entries[i], out_path, err, sizeof(err))) {
      ok = false;
    }
  }
  std::fclose(f);
  if (!ok) {
    remove_dir_contents(target);
    copy_text(g_driver.report, sizeof(g_driver.report), err[0] ? err : "zip extract failed");
    return;
  }
  char driver_name[64] = {};
  if (!choose_driver(target, meta_path, driver_name, sizeof(driver_name))) {
    remove_dir_contents(target);
    copy_text(g_driver.report, sizeof(g_driver.report), "no Turnip driver library in zip");
    return;
  }
  char driver_path[240];
  std::snprintf(driver_path, sizeof(driver_path), "%s/%s", target, driver_name);
  ElfCheck ec = check_elf_load_alignment(driver_path, 16384);
  if (ec != ElfCheck::Ok) {
    remove_dir_contents(target);
    std::snprintf(g_driver.report, sizeof(g_driver.report), "driver rejected: %s",
                  elf_check_text(ec));
    return;
  }
  if (is_blocked_load_path(driver_path)) {
    remove_dir_contents(target);
    copy_text(g_driver.report, sizeof(g_driver.report), "driver path blocked");
    return;
  }
  write_stamp(stamp_path, zip_size, zip_mtime, driver_name);
  g_driver.ok = true;
  std::snprintf(g_driver.driver_dir, sizeof(g_driver.driver_dir), "%s/", target);
  copy_text(g_driver.driver_name, sizeof(g_driver.driver_name), driver_name);
  std::snprintf(g_driver.report, sizeof(g_driver.report), "installed %s", driver_name);
}

}  // namespace

void turnip_set_data_dirs(const char* internal_dir, const char* external_dir) {
  copy_text(g_internal, sizeof(g_internal), internal_dir);
  copy_text(g_external, sizeof(g_external), external_dir);
  g_prepared = false;
}

void turnip_set_source(const char* zip_path) {
  copy_text(g_source, sizeof(g_source), zip_path);
  g_prepared = false;
}

const TurnipDriver& turnip_get() {
  if (!g_prepared) prepare_now();
  return g_driver;
}

int turnip_prepare(char* report, int cap) {
  g_prepared = false;
  prepare_now();
  if (report && cap > 0) {
    std::snprintf(report, cap, "%s", g_driver.report);
  }
  return g_driver.ok ? 0 : -1;
}

}  // namespace pocketnt::vk
