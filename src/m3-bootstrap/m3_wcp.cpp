#include "m3_bootstrap.h"
#include "path_gate.hpp"

#include <zstd.h>

#include <cerrno>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

namespace {

constexpr unsigned long long kMaxExtractBytes =
    2ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr int kMaxEntries = 12000;
constexpr size_t kMaxPath = 1023;
constexpr size_t kMaxLinkTarget = 1023;
constexpr size_t kMaxPax = 65536;
constexpr size_t kMaxGnuLong = 4096;

int set_error(PocketntM3BootstrapReport* report, int rc, const char* fmt, ...) {
  if (report) {
    report->ok = 0;
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(report->error, sizeof(report->error), fmt, ap);
    va_end(ap);
  }
  return rc;
}

unsigned long long padded_size(unsigned long long size) {
  unsigned long long rem = size % 512ULL;
  return rem == 0 ? 0 : 512ULL - rem;
}

class ZstdReader {
 public:
  explicit ZstdReader(FILE* file) : file_(file) {
    dctx_ = ZSTD_createDCtx();
  }
  ~ZstdReader() {
    if (dctx_) ZSTD_freeDCtx(dctx_);
  }
  ZstdReader(const ZstdReader&) = delete;
  ZstdReader& operator=(const ZstdReader&) = delete;

  bool init(std::string* err) {
    if (!dctx_) {
      *err = "zstd decoder init failed";
      return false;
    }
    unsigned char magic[4];
    if (std::fread(magic, 1, sizeof(magic), file_) != sizeof(magic)) {
      *err = "wcp file is too short";
      return false;
    }
    if (magic[0] != 0x28 || magic[1] != 0xb5 || magic[2] != 0x2f ||
        magic[3] != 0xfd) {
      *err = "wcp magic is not Zstandard (28b52ffd)";
      return false;
    }
    std::memcpy(in_buf_, magic, sizeof(magic));
    in_pos_ = 0;
    in_size_ = sizeof(magic);
    return true;
  }

  bool read_exact(void* dst, size_t len, std::string* err) {
    auto* p = static_cast<unsigned char*>(dst);
    while (len > 0) {
      if (out_pos_ == out_size_ && !pump(err)) return false;
      size_t take = out_size_ - out_pos_;
      if (take > len) take = len;
      std::memcpy(p, out_buf_ + out_pos_, take);
      out_pos_ += take;
      p += take;
      len -= take;
    }
    return true;
  }

  bool skip(unsigned long long len, std::string* err) {
    unsigned char buf[8192];
    while (len > 0) {
      size_t take = len > sizeof(buf) ? sizeof(buf)
                                      : static_cast<size_t>(len);
      if (!read_exact(buf, take, err)) return false;
      len -= take;
    }
    return true;
  }

 private:
  bool pump(std::string* err) {
    out_pos_ = out_size_ = 0;
    for (;;) {
      if (in_pos_ == in_size_) {
        if (eof_) {
          if (last_ret_ != 0) {
            *err = "truncated Zstandard stream";
          } else {
            *err = "unexpected end of wcp stream";
          }
          return false;
        }
        in_size_ = std::fread(in_buf_, 1, sizeof(in_buf_), file_);
        in_pos_ = 0;
        if (in_size_ == 0) {
          if (std::ferror(file_)) {
            *err = "read error on wcp";
            return false;
          }
          eof_ = true;
          if (last_ret_ != 0) {
            *err = "truncated Zstandard stream";
            return false;
          }
          *err = "unexpected end of wcp stream";
          return false;
        }
      }
      ZSTD_inBuffer in{in_buf_, in_size_, in_pos_};
      ZSTD_outBuffer out{out_buf_, sizeof(out_buf_), 0};
      size_t before = in_pos_;
      size_t ret = ZSTD_decompressStream(dctx_, &out, &in);
      in_pos_ = in.pos;
      if (ZSTD_isError(ret)) {
        *err = std::string("zstd: ") + ZSTD_getErrorName(ret);
        return false;
      }
      last_ret_ = ret;
      if (out.pos > 0) {
        out_size_ = out.pos;
        return true;
      }
      if (ret > 0 && in_pos_ == before) {
        *err = "zstd stream stalled";
        return false;
      }
      if (ret > 0 && in_pos_ == in_size_ && eof_) {
        *err = "truncated Zstandard stream";
        return false;
      }
      if (ret == 0 && in_pos_ == in_size_ && eof_) {
        *err = "unexpected end of wcp stream";
        return false;
      }
    }
  }

  FILE* file_;
  ZSTD_DCtx* dctx_ = nullptr;
  unsigned char in_buf_[131072];
  size_t in_pos_ = 0;
  size_t in_size_ = 0;
  unsigned char out_buf_[131072];
  size_t out_pos_ = 0;
  size_t out_size_ = 0;
  bool eof_ = false;
  size_t last_ret_ = 0;
};

bool block_is_zero(const unsigned char* block) {
  for (size_t i = 0; i < 512; ++i) {
    if (block[i] != 0) return false;
  }
  return true;
}

std::string field_str(const unsigned char* block, size_t off, size_t len) {
  size_t n = 0;
  while (n < len && block[off + n] != '\0') ++n;
  return std::string(reinterpret_cast<const char*>(block + off), n);
}

bool parse_number(const unsigned char* p, size_t len,
                  unsigned long long* out) {
  if (len == 0) return false;
  if ((p[0] & 0x80) != 0) {
    if ((p[0] & 0x40) != 0) return false; /* negative base-256 */
    unsigned long long v = p[0] & 0x3f;
    for (size_t i = 1; i < len; ++i) {
      if (v > (ULLONG_MAX >> 8)) return false;
      v = (v << 8) | p[i];
    }
    *out = v;
    return true;
  }
  size_t i = 0;
  while (i < len && (p[i] == ' ' || p[i] == '\0')) ++i;
  if (i == len) {
    *out = 0;
    return true;
  }
  unsigned long long v = 0;
  bool any = false;
  while (i < len && p[i] >= '0' && p[i] <= '7') {
    any = true;
    if (v > (ULLONG_MAX >> 3)) return false;
    v = (v << 3) | static_cast<unsigned long long>(p[i] - '0');
    ++i;
  }
  if (!any) return false;
  while (i < len) {
    if (p[i] != ' ' && p[i] != '\0') return false;
    ++i;
  }
  *out = v;
  return true;
}

bool checksum_ok(const unsigned char* block) {
  unsigned long long stored = 0;
  if (!parse_number(block + 148, 8, &stored)) return false;
  unsigned long usum = 0;
  long ssum = 0;
  for (size_t i = 0; i < 512; ++i) {
    unsigned char c = (i >= 148 && i < 156)
                          ? static_cast<unsigned char>(' ')
                          : block[i];
    usum += c;
    ssum += static_cast<signed char>(c);
  }
  if (stored == usum) return true;
  return ssum >= 0 && stored == static_cast<unsigned long long>(ssum);
}

bool normalize_rel_path(const std::string& raw, std::string* out) {
  if (raw.empty() || raw.size() > kMaxPath) return false;
  if (raw[0] == '/') return false;
  std::vector<std::string> parts;
  size_t i = 0;
  while (i < raw.size()) {
    while (i < raw.size() && raw[i] == '/') ++i;
    size_t start = i;
    while (i < raw.size() && raw[i] != '/') ++i;
    if (i == start) break;
    std::string comp = raw.substr(start, i - start);
    if (comp == ".") continue;
    if (comp == "..") return false;
    for (unsigned char c : comp) {
      if (c < 0x20 || c == 0x7f) return false;
    }
    parts.push_back(comp);
  }
  std::string res;
  for (const std::string& part : parts) {
    if (!res.empty()) res.push_back('/');
    res += part;
  }
  *out = res;
  return true;
}

std::vector<std::string> split_parts(const std::string& rel) {
  std::vector<std::string> parts;
  size_t i = 0;
  while (i <= rel.size()) {
    size_t slash = rel.find('/', i);
    if (slash == std::string::npos) slash = rel.size();
    if (slash > i) parts.push_back(rel.substr(i, slash - i));
    if (slash == rel.size()) break;
    i = slash + 1;
  }
  return parts;
}

bool symlink_target_stays_within(const std::string& rel_link,
                                 const std::string& target) {
  if (target.empty() || target.size() > kMaxLinkTarget) return false;
  if (target[0] == '/') return false;
  std::vector<std::string> stack;
  {
    std::vector<std::string> link_parts = split_parts(rel_link);
    if (link_parts.empty()) return false;
    for (size_t i = 0; i + 1 < link_parts.size(); ++i) {
      stack.push_back(link_parts[i]);
    }
  }
  size_t i = 0;
  while (i <= target.size()) {
    size_t slash = target.find('/', i);
    if (slash == std::string::npos) slash = target.size();
    if (slash > i) {
      std::string comp = target.substr(i, slash - i);
      if (comp == ".") {
        /* skip */
      } else if (comp == "..") {
        if (stack.empty()) return false;
        stack.pop_back();
      } else {
        for (unsigned char c : comp) {
          if (c < 0x20 || c == 0x7f) return false;
        }
        stack.push_back(comp);
        if (stack.size() > 64) return false;
      }
    }
    if (slash == target.size()) break;
    i = slash + 1;
  }
  return !stack.empty();
}

bool mkdir_p_simple(const std::string& path) {
  if (path.empty() || path[0] != '/') return false;
  std::string cur;
  size_t i = 0;
  while (i < path.size()) {
    while (i < path.size() && path[i] == '/') ++i;
    size_t start = i;
    while (i < path.size() && path[i] != '/') ++i;
    if (i == start) break;
    cur.push_back('/');
    cur.append(path, start, i - start);
    if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
    struct stat st {};
    if (stat(cur.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return false;
  }
  return true;
}

/* Creates the directory components root/parts[0..count). Existing components
 * must be real directories (not symlinks). */
bool ensure_dirs(const std::string& root,
                 const std::vector<std::string>& parts, size_t count,
                 std::string* final_path, std::string* err) {
  std::string cur = root;
  for (size_t i = 0; i < count; ++i) {
    cur.push_back('/');
    cur += parts[i];
    struct stat st {};
    if (lstat(cur.c_str(), &st) == 0) {
      if (!S_ISDIR(st.st_mode)) {
        *err = "path component is not a directory: " + parts[i];
        return false;
      }
    } else if (errno == ENOENT) {
      if (mkdir(cur.c_str(), 0755) != 0) {
        *err = "cannot create directory: " + parts[i];
        return false;
      }
    } else {
      *err = "cannot stat path component: " + parts[i];
      return false;
    }
  }
  *final_path = cur;
  return true;
}

struct Pending {
  bool has_pax_path = false;
  bool has_pax_link = false;
  bool has_pax_size = false;
  std::string pax_path;
  std::string pax_link;
  unsigned long long pax_size = 0;
  std::string gnu_name;
  std::string gnu_link;
};

void parse_pax(const std::string& data, Pending* pending) {
  size_t pos = 0;
  while (pos < data.size()) {
    size_t sp = data.find(' ', pos);
    if (sp == std::string::npos || sp == pos) break;
    unsigned long long rec_len = 0;
    for (size_t i = pos; i < sp; ++i) {
      if (data[i] < '0' || data[i] > '9') return;
      rec_len = rec_len * 10 + static_cast<unsigned long long>(data[i] - '0');
      if (rec_len > data.size()) return;
    }
    if (rec_len < (sp - pos) + 3) return;
    size_t end = pos + static_cast<size_t>(rec_len);
    if (end > data.size()) return;
    size_t body_start = sp + 1;
    size_t body_end = end;
    if (body_end > body_start && data[body_end - 1] == '\n') --body_end;
    if (body_end >= body_start) {
      std::string kv = data.substr(body_start, body_end - body_start);
      size_t eq = kv.find('=');
      if (eq != std::string::npos) {
        std::string key = kv.substr(0, eq);
        std::string val = kv.substr(eq + 1);
        if (key == "path") {
          pending->has_pax_path = true;
          pending->pax_path = val;
        } else if (key == "linkpath") {
          pending->has_pax_link = true;
          pending->pax_link = val;
        } else if (key == "size") {
          unsigned long long v = 0;
          bool any = !val.empty();
          for (char c : val) {
            if (c < '0' || c > '9') {
              any = false;
              break;
            }
            v = v * 10 + static_cast<unsigned long long>(c - '0');
          }
          if (any) {
            pending->has_pax_size = true;
            pending->pax_size = v;
          }
        }
      }
    }
    pos = end;
  }
}

class TarExtractor {
 public:
  TarExtractor(const std::string& root, ZstdReader* reader,
               PocketntM3BootstrapReport* report)
      : root_(root), reader_(reader), report_(report) {}

  int run() {
    Pending pending;
    unsigned char block[512];
    for (;;) {
      std::string err;
      if (!reader_->read_exact(block, sizeof(block), &err)) {
        return set_error(report_, POCKETNT_M3_ERR_FORMAT, "%s", err.c_str());
      }
      if (block_is_zero(block)) break;
      if (!checksum_ok(block)) {
        return set_error(report_, POCKETNT_M3_ERR_FORMAT,
                         "invalid tar header checksum");
      }
      unsigned long long size = 0;
      if (!parse_number(block + 124, 12, &size)) {
        return set_error(report_, POCKETNT_M3_ERR_FORMAT,
                         "invalid tar entry size");
      }
      char type = static_cast<char>(block[156]);

      if (type == 'x' || type == 'g' || type == 'L' || type == 'K') {
        size_t limit = (type == 'L' || type == 'K') ? kMaxGnuLong : kMaxPax;
        if (size > limit) {
          return set_error(report_, POCKETNT_M3_ERR_LIMIT,
                           "tar metadata entry too large");
        }
        std::string payload(static_cast<size_t>(size), '\0');
        if (size > 0) {
          if (!reader_->read_exact(payload.data(), payload.size(), &err)) {
            return set_error(report_, POCKETNT_M3_ERR_FORMAT, "%s",
                             err.c_str());
          }
        }
        if (!reader_->skip(padded_size(size), &err)) {
          return set_error(report_, POCKETNT_M3_ERR_FORMAT, "%s", err.c_str());
        }
        if (type == 'x') {
          parse_pax(payload, &pending);
        } else if (type == 'L') {
          size_t n = payload.find('\0');
          if (n != std::string::npos) payload.resize(n);
          pending.gnu_name = payload;
        } else if (type == 'K') {
          size_t n = payload.find('\0');
          if (n != std::string::npos) payload.resize(n);
          pending.gnu_link = payload;
        }
        continue;
      }

      std::string name = field_str(block, 0, 100);
      std::string prefix = field_str(block, 345, 155);
      if (!prefix.empty()) name = prefix + "/" + name;
      if (!pending.gnu_name.empty()) name = pending.gnu_name;
      if (pending.has_pax_path) name = pending.pax_path;
      std::string link = field_str(block, 157, 100);
      if (!pending.gnu_link.empty()) link = pending.gnu_link;
      if (pending.has_pax_link) link = pending.pax_link;
      if (pending.has_pax_size) size = pending.pax_size;
      unsigned long long mode_raw = 0;
      if (!parse_number(block + 100, 8, &mode_raw)) mode_raw = 0644;
      mode_t mode = static_cast<mode_t>(mode_raw & 0777);
      pending = Pending{};

      if (type == '0' || type == '\0') {
        if (++report_->extracted_entries > kMaxEntries) {
          return set_error(report_, POCKETNT_M3_ERR_LIMIT,
                           "tar entry count limit exceeded");
        }
        int rc = write_file(name, mode, size, &err);
        if (rc != POCKETNT_M3_OK) {
          return set_error(report_, rc, "%s", err.c_str());
        }
        report_->extracted_files++;
      } else if (type == '5') {
        if (++report_->extracted_entries > kMaxEntries) {
          return set_error(report_, POCKETNT_M3_ERR_LIMIT,
                           "tar entry count limit exceeded");
        }
        int rc = make_dir(name, mode, &err);
        if (rc != POCKETNT_M3_OK) {
          return set_error(report_, rc, "%s", err.c_str());
        }
        report_->extracted_dirs++;
        if (size > 0 && !reader_->skip(size + padded_size(size), &err)) {
          return set_error(report_, POCKETNT_M3_ERR_FORMAT, "%s", err.c_str());
        }
      } else if (type == '2') {
        if (++report_->extracted_entries > kMaxEntries) {
          return set_error(report_, POCKETNT_M3_ERR_LIMIT,
                           "tar entry count limit exceeded");
        }
        int rc = make_symlink(name, link, &err);
        if (rc != POCKETNT_M3_OK) {
          return set_error(report_, rc, "%s", err.c_str());
        }
        report_->extracted_symlinks++;
        if (size > 0 && !reader_->skip(size + padded_size(size), &err)) {
          return set_error(report_, POCKETNT_M3_ERR_FORMAT, "%s", err.c_str());
        }
      } else if (type == '1') {
        return set_error(report_, POCKETNT_M3_ERR_UNSAFE_ENTRY,
                         "hardlink tar entry rejected");
      } else {
        return set_error(report_, POCKETNT_M3_ERR_UNSAFE_ENTRY,
                         "unsupported tar entry type 0x%02x",
                         static_cast<unsigned>(static_cast<unsigned char>(type)));
      }
    }
    report_->ok = 1;
    return POCKETNT_M3_OK;
  }

 private:
  int make_dir(const std::string& raw_name, mode_t mode, std::string* err) {
    std::string rel;
    if (!normalize_rel_path(raw_name, &rel)) {
      *err = "unsafe tar directory path";
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    if (rel.empty()) return POCKETNT_M3_OK; /* archive root "." entry */
    std::vector<std::string> parts = split_parts(rel);
    std::string full;
    if (!ensure_dirs(root_, parts, parts.size(), &full, err)) {
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    if (chmod(full.c_str(), (mode & 0777) | 0700) != 0) {
      *err = "cannot set directory mode";
      return POCKETNT_M3_ERR_IO;
    }
    return POCKETNT_M3_OK;
  }

  int make_symlink(const std::string& raw_name, const std::string& target,
                   std::string* err) {
    std::string rel;
    if (!normalize_rel_path(raw_name, &rel) || rel.empty()) {
      *err = "unsafe tar symlink path";
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    if (!symlink_target_stays_within(rel, target)) {
      *err = "symlink target escapes destination root";
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    std::vector<std::string> parts = split_parts(rel);
    std::string parent;
    if (!ensure_dirs(root_, parts, parts.size() - 1, &parent, err)) {
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    std::string full = parent;
    full.push_back('/');
    full += parts.back();
    struct stat st {};
    if (lstat(full.c_str(), &st) == 0) {
      *err = "duplicate tar entry: " + rel;
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    if (errno != ENOENT) {
      *err = "cannot stat symlink destination";
      return POCKETNT_M3_ERR_IO;
    }
    if (symlink(target.c_str(), full.c_str()) != 0) {
      *err = "cannot create symlink";
      return POCKETNT_M3_ERR_IO;
    }
    return POCKETNT_M3_OK;
  }

  int write_file(const std::string& raw_name, mode_t mode,
                 unsigned long long size, std::string* err) {
    std::string rel;
    if (!normalize_rel_path(raw_name, &rel) || rel.empty()) {
      *err = "unsafe tar file path";
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    if (report_->extracted_bytes + size > kMaxExtractBytes) {
      *err = "extracted size limit exceeded";
      return POCKETNT_M3_ERR_LIMIT;
    }
    std::vector<std::string> parts = split_parts(rel);
    std::string parent;
    if (!ensure_dirs(root_, parts, parts.size() - 1, &parent, err)) {
      return POCKETNT_M3_ERR_UNSAFE_ENTRY;
    }
    std::string full = parent;
    full.push_back('/');
    full += parts.back();
    struct stat st {};
    if (lstat(full.c_str(), &st) == 0) {
      if (!S_ISREG(st.st_mode)) {
        *err = "refusing to overwrite non-regular tar entry: " + rel;
        return POCKETNT_M3_ERR_UNSAFE_ENTRY;
      }
    } else if (errno != ENOENT) {
      *err = "cannot stat tar file destination";
      return POCKETNT_M3_ERR_IO;
    }
    int fd = open(full.c_str(),
                  O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) {
      *err = "cannot create extracted file";
      return errno == ELOOP ? POCKETNT_M3_ERR_UNSAFE_ENTRY : POCKETNT_M3_ERR_IO;
    }
    unsigned char buf[65536];
    unsigned long long left = size;
    int rc = POCKETNT_M3_OK;
    while (left > 0) {
      size_t take = left > sizeof(buf) ? sizeof(buf)
                                       : static_cast<size_t>(left);
      std::string rerr;
      if (!reader_->read_exact(buf, take, &rerr)) {
        *err = rerr;
        rc = POCKETNT_M3_ERR_FORMAT;
        break;
      }
      const unsigned char* p = buf;
      size_t rem = take;
      while (rem > 0) {
        ssize_t w = write(fd, p, rem);
        if (w < 0) {
          if (errno == EINTR) continue;
          *err = "write failed for extracted file";
          rc = POCKETNT_M3_ERR_IO;
          break;
        }
        p += w;
        rem -= static_cast<size_t>(w);
      }
      if (rc != POCKETNT_M3_OK) break;
      left -= take;
    }
    if (rc == POCKETNT_M3_OK && fchmod(fd, mode & 0777) != 0) {
      *err = "cannot set extracted file mode";
      rc = POCKETNT_M3_ERR_IO;
    }
    if (close(fd) != 0 && rc == POCKETNT_M3_OK) {
      *err = "cannot close extracted file";
      rc = POCKETNT_M3_ERR_IO;
    }
    if (rc == POCKETNT_M3_OK && padded_size(size) > 0) {
      std::string skip_err;
      if (!reader_->skip(padded_size(size), &skip_err)) {
        *err = skip_err;
        rc = POCKETNT_M3_ERR_FORMAT;
      }
    }
    if (rc != POCKETNT_M3_OK) {
      unlink(full.c_str());
      return rc;
    }
    report_->extracted_bytes += size;
    return POCKETNT_M3_OK;
  }

  std::string root_;
  ZstdReader* reader_;
  PocketntM3BootstrapReport* report_;
};

}  // namespace

int pocketnt_m3_wcp_extract(const char* wcp_path, const char* dest_dir,
                            PocketntM3BootstrapReport* report) {
  if (report) std::memset(report, 0, sizeof(*report));
  if (!wcp_path || !wcp_path[0] || !dest_dir || !dest_dir[0] || !report) {
    return POCKETNT_M3_ERR_ARG;
  }
  if (pocketnt::path_gate::is_blocked_shared_path(wcp_path)) {
    return set_error(report, POCKETNT_M3_ERR_BLOCKED_PATH,
                     "wcp path is blocked shared storage or traversal");
  }
  if (!pocketnt_m3_path_is_app_private(nullptr, dest_dir)) {
    return set_error(report, POCKETNT_M3_ERR_BLOCKED_PATH,
                     "dest_dir is not an app-private path");
  }
  FILE* file = std::fopen(wcp_path, "rb");
  if (!file) {
    return set_error(report, POCKETNT_M3_ERR_IO, "cannot open wcp file");
  }
  ZstdReader reader(file);
  std::string err;
  if (!reader.init(&err)) {
    std::fclose(file);
    return set_error(report, POCKETNT_M3_ERR_FORMAT, "%s", err.c_str());
  }
  if (!mkdir_p_simple(dest_dir)) {
    std::fclose(file);
    return set_error(report, POCKETNT_M3_ERR_IO,
                     "cannot create extraction directory");
  }
  TarExtractor extractor(dest_dir, &reader, report);
  int rc = extractor.run();
  std::fclose(file);
  if (rc != POCKETNT_M3_OK) report->ok = 0;
  return rc;
}
