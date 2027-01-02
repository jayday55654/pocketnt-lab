#include "m3_bootstrap.h"
#include "path_gate.hpp"
#include "registry_stub.h"
#include "wow64_config.h"

#include <cerrno>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <elf.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

namespace {

constexpr unsigned long long kMaxDllBytes = 64ULL * 1024ULL * 1024ULL;
constexpr unsigned long long kMaxRegBytes = 65536ULL;
constexpr unsigned long long kMaxPreloaderBytes =
    16ULL * 1024ULL * 1024ULL;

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

void copy_text(char* dst, size_t cap, const std::string& text) {
  if (!dst || cap == 0) return;
  std::snprintf(dst, cap, "%s", text.c_str());
}

bool join_path(const std::string& a, const std::string& b,
               std::string* out) {
  if (a.empty() || b.empty()) return false;
  std::string s = a;
  if (s.back() != '/') s.push_back('/');
  s += b;
  if (s.size() >= POCKETNT_M3_PATH_MAX) return false;
  *out = s;
  return true;
}

bool is_regular_file(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool is_dir_path(const std::string& path) {
  struct stat st {};
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool mkdir_p(const std::string& path) {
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

bool remove_tree(const std::string& path) {
  if (path.empty() || path == "/") return false;
  struct stat st {};
  if (lstat(path.c_str(), &st) != 0) return errno == ENOENT;
  if (!S_ISDIR(st.st_mode)) return unlink(path.c_str()) == 0;
  DIR* dir = opendir(path.c_str());
  if (!dir) return false;
  bool ok = true;
  struct dirent* entry = nullptr;
  while ((entry = readdir(dir)) != nullptr) {
    if (std::strcmp(entry->d_name, ".") == 0 ||
        std::strcmp(entry->d_name, "..") == 0) {
      continue;
    }
    std::string child = path + "/" + entry->d_name;
    if (!remove_tree(child)) ok = false;
  }
  closedir(dir);
  if (rmdir(path.c_str()) != 0) ok = false;
  return ok;
}

bool copy_file(const std::string& src, const std::string& dst, mode_t mode,
               unsigned long long max_bytes, unsigned long long* size_out,
               std::string* err) {
  int in = open(src.c_str(), O_RDONLY | O_CLOEXEC);
  if (in < 0) {
    *err = "cannot open source";
    return false;
  }
  struct stat st {};
  if (fstat(in, &st) != 0 || !S_ISREG(st.st_mode)) {
    close(in);
    *err = "source is not a regular file";
    return false;
  }
  unsigned long long size = static_cast<unsigned long long>(st.st_size);
  if (size > max_bytes) {
    close(in);
    *err = "source file is too large";
    return false;
  }
  int out =
      open(dst.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC,
           0600);
  if (out < 0) {
    close(in);
    *err = "cannot create destination";
    return false;
  }
  bool ok = true;
  char buf[65536];
  for (;;) {
    ssize_t n = read(in, buf, sizeof(buf));
    if (n < 0) {
      if (errno == EINTR) continue;
      *err = "read failed";
      ok = false;
      break;
    }
    if (n == 0) break;
    char* p = buf;
    ssize_t left = n;
    while (left > 0) {
      ssize_t w = write(out, p, static_cast<size_t>(left));
      if (w < 0) {
        if (errno == EINTR) continue;
        *err = "write failed";
        ok = false;
        break;
      }
      p += w;
      left -= w;
    }
    if (!ok) break;
  }
  if (ok && fchmod(out, mode & 0777) != 0) {
    *err = "chmod failed";
    ok = false;
  }
  if (close(out) != 0 && ok) {
    *err = "close failed";
    ok = false;
  }
  close(in);
  if (!ok) {
    unlink(dst.c_str());
    return false;
  }
  if (size_out) *size_out = size;
  return true;
}

uint16_t rd16le(const unsigned char* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t rd32le(const unsigned char* p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t rd64le(const unsigned char* p) {
  return static_cast<uint64_t>(rd32le(p)) |
         (static_cast<uint64_t>(rd32le(p + 4)) << 32);
}

bool check_elf16k(const std::string& path, unsigned long* min_align_out,
                  std::string* why) {
  if (min_align_out) *min_align_out = 0;
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    if (why) *why = "cannot open ELF";
    return false;
  }
  struct stat st {};
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
      st.st_size < static_cast<off_t>(sizeof(Elf64_Ehdr))) {
    close(fd);
    if (why) *why = "file too small for ELF64";
    return false;
  }
  Elf64_Ehdr eh {};
  if (pread(fd, &eh, sizeof(eh), 0) != static_cast<ssize_t>(sizeof(eh))) {
    close(fd);
    if (why) *why = "cannot read ELF header";
    return false;
  }
  if (std::memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 ||
      eh.e_ident[EI_CLASS] != ELFCLASS64 ||
      eh.e_ident[EI_DATA] != ELFDATA2LSB) {
    close(fd);
    if (why) *why = "not an ELF64 little-endian file";
    return false;
  }
  if (eh.e_machine != EM_AARCH64) {
    close(fd);
    if (why) *why = "not an AArch64 ELF";
    return false;
  }
  if (eh.e_type != ET_EXEC && eh.e_type != ET_DYN) {
    close(fd);
    if (why) *why = "not an executable ELF (ET_EXEC/ET_DYN)";
    return false;
  }
  if (eh.e_phentsize != sizeof(Elf64_Phdr) || eh.e_phnum == 0 ||
      eh.e_phnum > 256) {
    close(fd);
    if (why) *why = "invalid program header table";
    return false;
  }
  unsigned long long file_size = static_cast<unsigned long long>(st.st_size);
  if (eh.e_phoff > file_size ||
      static_cast<unsigned long long>(eh.e_phnum) * sizeof(Elf64_Phdr) >
          file_size - eh.e_phoff) {
    close(fd);
    if (why) *why = "program headers beyond end of file";
    return false;
  }
  bool has_load = false;
  bool all16 = true;
  unsigned long min_align = ULONG_MAX;
  for (unsigned i = 0; i < eh.e_phnum; ++i) {
    Elf64_Phdr ph {};
    off_t off = static_cast<off_t>(eh.e_phoff +
                                   static_cast<unsigned long long>(i) *
                                       sizeof(Elf64_Phdr));
    if (pread(fd, &ph, sizeof(ph), off) !=
        static_cast<ssize_t>(sizeof(ph))) {
      close(fd);
      if (why) *why = "cannot read program header";
      return false;
    }
    if (ph.p_type != PT_LOAD) continue;
    has_load = true;
    if (ph.p_align == 0) {
      all16 = false;
      continue;
    }
    if (ph.p_align < min_align) min_align = ph.p_align;
    if (ph.p_align < 16384u || (ph.p_align % 16384u) != 0) all16 = false;
  }
  close(fd);
  if (!has_load) {
    if (why) *why = "no PT_LOAD segments";
    return false;
  }
  if (min_align_out) *min_align_out = min_align;
  if (!all16) {
    if (why) *why = "PT_LOAD alignment below 16384 or not a multiple";
    return false;
  }
  return true;
}

struct PeSection {
  uint32_t va;
  uint32_t vsize;
  uint32_t raw;
  uint32_t raw_size;
};

bool pread_exact(int fd, void* buf, size_t len, unsigned long long off) {
  unsigned char* p = static_cast<unsigned char*>(buf);
  size_t got = 0;
  while (got < len) {
    ssize_t n = pread(fd, p + got, len - got, static_cast<off_t>(off + got));
    if (n < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    if (n == 0) return false;
    got += static_cast<size_t>(n);
  }
  return true;
}

bool pe_rva_to_offset(const std::vector<PeSection>& sections, uint32_t rva,
                      uint32_t len, unsigned long long file_size,
                      unsigned long long* out) {
  for (const PeSection& s : sections) {
    unsigned long long span = s.vsize > s.raw_size ? s.vsize : s.raw_size;
    if (span == 0 || rva < s.va) continue;
    unsigned long long delta = static_cast<unsigned long long>(rva) - s.va;
    if (delta >= span) continue;
    if (delta > s.raw_size || len > s.raw_size - delta) return false;
    unsigned long long off = static_cast<unsigned long long>(s.raw) + delta;
    if (off > file_size || len > file_size - off) return false;
    if (out) *out = off;
    return true;
  }
  return false;
}

bool validate_pe(const std::string& path, std::string* why) {
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    *why = "cannot open file";
    return false;
  }
  struct stat st {};
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
    close(fd);
    *why = "not a regular file";
    return false;
  }
  unsigned long long size = static_cast<unsigned long long>(st.st_size);
  if (size < 512 || size > kMaxDllBytes) {
    close(fd);
    *why = "unexpected DLL size";
    return false;
  }
  unsigned char dos[64];
  if (!pread_exact(fd, dos, sizeof(dos), 0) || dos[0] != 'M' ||
      dos[1] != 'Z') {
    close(fd);
    *why = "missing MZ header";
    return false;
  }
  unsigned int pe_off = rd32le(dos + 0x3c);
  if (pe_off < 64 || static_cast<unsigned long long>(pe_off) + 24 > size) {
    close(fd);
    *why = "invalid PE header offset";
    return false;
  }
  unsigned char coff[24];
  if (!pread_exact(fd, coff, sizeof(coff), pe_off) || coff[0] != 'P' ||
      coff[1] != 'E' || coff[2] != 0 || coff[3] != 0) {
    close(fd);
    *why = "missing PE signature";
    return false;
  }
  unsigned int machine = rd16le(coff + 4);
  unsigned int nsec = rd16le(coff + 6);
  unsigned int opt_size = rd16le(coff + 20);
  if (machine == 0xA641 || machine == 0xA64E || machine == 0xAA64) {
    close(fd);
    return true;
  }
  if (machine != 0x8664) {
    close(fd);
    *why = "PE machine is not ARM64EC/ARM64X/ARM64";
    return false;
  }
  // ARM64EC and ARM64X hybrid images keep PE machine 0x8664 (AMD64) and
  // identify themselves through PE32+ Load Config CHPE metadata. A plain x64
  // DLL has machine 0x8664 but no valid CHPE metadata and must be rejected.
  if (opt_size < 240 || nsec == 0 || nsec > 96) {
    close(fd);
    *why = "x64 PE optional header invalid for ARM64EC";
    return false;
  }
  unsigned long long sec_off =
      static_cast<unsigned long long>(pe_off) + 24 + opt_size;
  if (sec_off > size ||
      static_cast<unsigned long long>(nsec) * 40 > size - sec_off) {
    close(fd);
    *why = "PE section table out of bounds";
    return false;
  }
  unsigned char opt[240];
  if (!pread_exact(fd, opt, sizeof(opt),
                   static_cast<unsigned long long>(pe_off) + 24) ||
      rd16le(opt) != 0x20B) {
    close(fd);
    *why = "x64 PE is not PE32+";
    return false;
  }
  uint32_t num_dirs = rd32le(opt + 108);
  uint64_t image_base = rd64le(opt + 24);
  uint32_t size_of_image = rd32le(opt + 56);
  if (num_dirs < 11 || image_base == 0 || size_of_image == 0) {
    close(fd);
    *why = "x64 PE image header invalid for ARM64EC";
    return false;
  }
  uint32_t lc_rva = rd32le(opt + 192);
  uint32_t lc_size = rd32le(opt + 196);
  if (lc_rva == 0 || lc_size < 208) {
    close(fd);
    *why = "x64 PE Load Config directory missing";
    return false;
  }

  std::vector<PeSection> sections;
  sections.reserve(nsec);
  for (unsigned int i = 0; i < nsec; ++i) {
    unsigned char sh[40];
    if (!pread_exact(fd, sh, sizeof(sh), sec_off + i * 40)) {
      close(fd);
      *why = "PE section table out of bounds";
      return false;
    }
    PeSection s{};
    s.vsize = rd32le(sh + 8);
    s.va = rd32le(sh + 12);
    s.raw_size = rd32le(sh + 16);
    s.raw = rd32le(sh + 20);
    sections.push_back(s);
  }
  unsigned long long lc_off = 0;
  if (!pe_rva_to_offset(sections, lc_rva, 208, size, &lc_off)) {
    close(fd);
    *why = "x64 PE Load Config out of bounds";
    return false;
  }
  unsigned char chpe_ptr_bytes[8];
  if (!pread_exact(fd, chpe_ptr_bytes, sizeof(chpe_ptr_bytes),
                   lc_off + 200)) {
    close(fd);
    *why = "x64 PE Load Config unreadable";
    return false;
  }
  uint64_t chpe_va = rd64le(chpe_ptr_bytes);
  if (chpe_va < image_base) {
    close(fd);
    *why = "x64 PE lacks ARM64EC/ARM64X CHPE metadata";
    return false;
  }
  uint64_t chpe_rva64 = chpe_va - image_base;
  if (chpe_rva64 >= size_of_image || chpe_rva64 > 0xFFFFFFFFULL) {
    close(fd);
    *why = "x64 PE CHPE metadata pointer out of image";
    return false;
  }
  unsigned long long chpe_off = 0;
  if (!pe_rva_to_offset(sections, static_cast<uint32_t>(chpe_rva64), 4, size,
                        &chpe_off)) {
    close(fd);
    *why = "x64 PE CHPE metadata not mapped";
    return false;
  }
  unsigned char version_bytes[4];
  if (!pread_exact(fd, version_bytes, sizeof(version_bytes), chpe_off)) {
    close(fd);
    *why = "x64 PE CHPE metadata unreadable";
    return false;
  }
  uint32_t chpe_version = rd32le(version_bytes);
  close(fd);
  if (chpe_version < 1 || chpe_version > 3) {
    *why = "x64 PE has invalid CHPE metadata version";
    return false;
  }
  return true;
}

std::string trim_ascii(const std::string& in) {
  size_t b = 0;
  size_t e = in.size();
  while (b < e && (in[b] == ' ' || in[b] == '\t' || in[b] == '\r')) ++b;
  while (e > b && (in[e - 1] == ' ' || in[e - 1] == '\t' || in[e - 1] == '\r')) {
    --e;
  }
  return in.substr(b, e - b);
}

std::string lower_ascii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

bool validate_reg(const std::string& path, std::string* why) {
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    *why = "cannot open reg file";
    return false;
  }
  struct stat st {};
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
    close(fd);
    *why = "not a regular file";
    return false;
  }
  if (st.st_size <= 0 ||
      static_cast<unsigned long long>(st.st_size) > kMaxRegBytes) {
    close(fd);
    *why = "unexpected reg file size";
    return false;
  }
  std::string data(static_cast<size_t>(st.st_size), '\0');
  size_t got = 0;
  while (got < data.size()) {
    ssize_t n = read(fd, &data[got], data.size() - got);
    if (n < 0) {
      if (errno == EINTR) continue;
      close(fd);
      *why = "read failed";
      return false;
    }
    if (n == 0) break;
    got += static_cast<size_t>(n);
  }
  close(fd);
  if (got != data.size()) {
    *why = "short read";
    return false;
  }
  if (data.find('\0') != std::string::npos) {
    *why = "reg file contains NUL bytes";
    return false;
  }
  if (data.find("HODLL64") != std::string::npos) {
    *why = "reg file must not contain HODLL64";
    return false;
  }
  bool amd64_section = false;
  bool x86_section = false;
  bool amd64_value = false;
  bool x86_value = false;
  int section = 0;
  size_t pos = 0;
  while (pos <= data.size()) {
    size_t nl = data.find('\n', pos);
    if (nl == std::string::npos) nl = data.size();
    std::string line = trim_ascii(data.substr(pos, nl - pos));
    if (!line.empty()) {
      if (line.front() == '[' && line.back() == ']') {
        std::string low = lower_ascii(line);
        if (low ==
            "[hkey_local_machine\\software\\microsoft\\wow64\\amd64]") {
          section = 1;
          amd64_section = true;
        } else if (low ==
                   "[hkey_local_machine\\software\\microsoft\\wow64\\x86]") {
          section = 2;
          x86_section = true;
        } else {
          section = 0;
        }
      } else if (section == 1 && line == "@=\"box64ec.dll\"") {
        amd64_value = true;
      } else if (section == 2 && line == "@=\"wowbox64.dll\"") {
        x86_value = true;
      }
    }
    if (nl == data.size()) break;
    pos = nl + 1;
  }
  if (!amd64_section || !x86_section) {
    *why = "reg file is missing a Wow64 amd64/x86 key";
    return false;
  }
  if (!amd64_value || !x86_value) {
    *why = "reg file is missing the box64ec.dll/wowbox64.dll default values";
    return false;
  }
  return true;
}

/* Item 8 wiring: parse the strict Wow64 .reg file into the RegistryStub so the
 * bootstrap checks the Wow64 defaults through the same case-insensitive
 * registry store the Win32 compatibility path uses, and can export a JSON
 * snapshot for diagnostics. */
bool load_reg_into_stub(const std::string& path,
                        pocketnt::win32compat::RegistryStub* stub,
                        std::string* why) {
  if (!stub) return false;
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    *why = "cannot open reg file";
    return false;
  }
  struct stat st {};
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
      static_cast<unsigned long long>(st.st_size) > kMaxRegBytes) {
    close(fd);
    *why = "unexpected reg file size";
    return false;
  }
  std::string data(static_cast<size_t>(st.st_size), '\0');
  size_t got = 0;
  while (got < data.size()) {
    ssize_t n = read(fd, &data[got], data.size() - got);
    if (n < 0) {
      if (errno == EINTR) continue;
      close(fd);
      *why = "read failed";
      return false;
    }
    if (n == 0) break;
    got += static_cast<size_t>(n);
  }
  close(fd);
  if (got != data.size() || data.find('\0') != std::string::npos) {
    *why = "invalid reg file contents";
    return false;
  }
  std::string section;
  size_t pos = 0;
  while (pos <= data.size()) {
    size_t nl = data.find('\n', pos);
    if (nl == std::string::npos) nl = data.size();
    std::string line = trim_ascii(data.substr(pos, nl - pos));
    if (!line.empty()) {
      if (line.front() == '[' && line.back() == ']') {
        section = line.substr(1, line.size() - 2);
      } else if (!section.empty() && line.size() >= 4 && line[0] == '@' &&
                 line[1] == '=' && line[2] == '"' && line.back() == '"') {
        if (!stub->set_value(section, "", line.substr(3, line.size() - 4))) {
          *why = "unrecognized registry key: " + section;
          return false;
        }
      }
    }
    if (nl == data.size()) break;
    pos = nl + 1;
  }
  return true;
}

}  // namespace

int pocketnt_m3_path_is_app_private(const char* root, const char* path) {
  if (!path || !path[0]) return 0;
  if (!pocketnt::path_gate::is_safe_absolute_path(path)) return 0;
  if (root) {
    if (!root[0] || !pocketnt::path_gate::is_safe_absolute_path(root)) {
      return 0;
    }
    if (!pocketnt::path_gate::is_within_root(root, path)) return 0;
  }
  return 1;
}

int pocketnt_m3_bootstrap_gate(int enabled, const char* data_dir,
                               long host_page_bytes, int cpu_gate_ok,
                               char* reason, int reason_cap) {
  auto set_reason = [&](const char* r) {
    if (reason && reason_cap > 0) {
      std::snprintf(reason, static_cast<size_t>(reason_cap), "%s", r);
    }
  };
  if (!enabled) {
    set_reason("disabled");
    return 0;
  }
  if (!data_dir || !data_dir[0]) {
    set_reason("missing-data-dir");
    return 0;
  }
  if (!pocketnt_m3_path_is_app_private(nullptr, data_dir)) {
    set_reason("blocked-data-dir");
    return 0;
  }
  if (!cpu_gate_ok) {
    set_reason("cpu-gate");
    return 0;
  }
  if (host_page_bytes != 4096 && host_page_bytes != 16384) {
    set_reason("unsupported-page-size");
    return 0;
  }
  set_reason("ok");
  return 1;
}

int pocketnt_m3_elf_is_16k(const char* path, unsigned long* align_out) {
  if (align_out) *align_out = 0;
  if (!path || !path[0]) return 0;
  unsigned long align = 0;
  std::string why;
  bool ok = check_elf16k(path, &align, &why);
  if (align_out) *align_out = align;
  return ok ? 1 : 0;
}

namespace {

/* Best-effort prefix staging for Wine, matching scripts/run-m3-device-smoke.sh:
 * DOS device links plus the core PE files and Box64 translator DLLs in
 * system32/syswow64. Missing optional files are skipped so a minimal bundle
 * still stages. This function copies files only; it never executes anything. */
void stage_prefix_pe(const std::string& runtime_dir,
                     const std::string& prefix_dir, const std::string& box64,
                     const std::string& wow) {
  const std::string dosdev = prefix_dir + "/dosdevices";
  const std::string sys32 = prefix_dir + "/drive_c/windows/system32";
  const std::string syswow = prefix_dir + "/drive_c/windows/syswow64";
  mkdir_p(dosdev);
  mkdir_p(sys32);
  mkdir_p(syswow);
  auto link_dev = [&](const char* name, const char* target) {
    std::string p = dosdev + "/" + name;
    struct stat lst {};
    if (lstat(p.c_str(), &lst) == 0) {
      if (S_ISLNK(lst.st_mode)) {
        char buf[128] = {};
        ssize_t n = readlink(p.c_str(), buf, sizeof(buf) - 1);
        if (n > 0 && std::string(buf, static_cast<size_t>(n)) == target) {
          return;
        }
      }
      remove_tree(p);
    }
    if (symlink(target, p.c_str()) != 0) {
      /* best effort */
    }
  };
  link_dev("c:", "../drive_c");
  link_dev("z:", "/");
  std::string err;
  auto copy_opt = [&](const std::string& src, const std::string& dst) {
    if (!is_regular_file(src)) return;
    copy_file(src, dst, 0644, kMaxDllBytes, nullptr, &err);
  };
  const std::string win_arch = runtime_dir + "/lib/wine/aarch64-windows/";
  const std::string i386_arch = runtime_dir + "/lib/wine/i386-windows/";
  copy_opt(box64, sys32 + "/box64ec.dll");
  copy_opt(wow, sys32 + "/wowbox64.dll");
  const char* core[] = {"ntdll.dll", "reg.exe", "wow64.dll", "wow64win.dll"};
  for (const char* name : core) {
    copy_opt(win_arch + name, sys32 + "/" + name);
  }
  copy_opt(i386_arch + "ntdll.dll", syswow + "/ntdll.dll");
}

}  // namespace

int pocketnt_m3_bootstrap_stage(const char* data_dir, const char* bundle_dir,
                                long host_page_bytes,
                                PocketntM3BootstrapReport* report) {
  if (report) std::memset(report, 0, sizeof(*report));
  if (!data_dir || !data_dir[0] || !bundle_dir || !bundle_dir[0] || !report) {
    return POCKETNT_M3_ERR_ARG;
  }
  if (!pocketnt_m3_path_is_app_private(nullptr, data_dir)) {
    return set_error(report, POCKETNT_M3_ERR_BLOCKED_PATH,
                     "data_dir is not an app-private path");
  }
  if (!pocketnt_m3_path_is_app_private(nullptr, bundle_dir)) {
    return set_error(report, POCKETNT_M3_ERR_BLOCKED_PATH,
                     "bundle_dir is not an app-private path");
  }
  if (host_page_bytes != 4096 && host_page_bytes != 16384) {
    return set_error(report, POCKETNT_M3_ERR_ARG,
                     "unsupported host page size: %ld", host_page_bytes);
  }

  std::string wcp;
  std::string box64;
  std::string wow;
  std::string reg;
  if (!join_path(bundle_dir, POCKETNT_M3_BUNDLE_WCP, &wcp) ||
      !join_path(bundle_dir, "box64ec.dll", &box64) ||
      !join_path(bundle_dir, "wowbox64.dll", &wow) ||
      !join_path(bundle_dir, POCKETNT_M3_BUNDLE_REG, &reg)) {
    return set_error(report, POCKETNT_M3_ERR_ARG, "bundle path is too long");
  }
  struct RequiredFile {
    const char* name;
    const std::string* path;
  };
  const RequiredFile required[] = {
      {POCKETNT_M3_BUNDLE_WCP, &wcp},
      {"box64ec.dll", &box64},
      {"wowbox64.dll", &wow},
      {POCKETNT_M3_BUNDLE_REG, &reg},
  };
  for (const RequiredFile& item : required) {
    if (!is_regular_file(*item.path)) {
      return set_error(report, POCKETNT_M3_ERR_MISSING,
                       "bundle file missing: %s", item.name);
    }
  }

  std::string m3_dir;
  std::string runtime_dir;
  std::string prefix_dir;
  if (!join_path(data_dir, "m3", &m3_dir) ||
      !join_path(m3_dir, "runtime", &runtime_dir) ||
      !join_path(m3_dir, "prefix", &prefix_dir)) {
    return set_error(report, POCKETNT_M3_ERR_ARG, "staging path is too long");
  }
  char pid_buf[32];
  std::snprintf(pid_buf, sizeof(pid_buf), "%ld", static_cast<long>(getpid()));
  const std::string suffix = std::string("-") + pid_buf;
  std::string staging_dir;
  std::string old_dir;
  std::string reg_tmp;
  if (!join_path(m3_dir, ".runtime.staging" + suffix, &staging_dir) ||
      !join_path(m3_dir, ".runtime.old" + suffix, &old_dir) ||
      !join_path(m3_dir, ".reg.staging" + suffix, &reg_tmp)) {
    return set_error(report, POCKETNT_M3_ERR_ARG, "staging path is too long");
  }
  if (!mkdir_p(m3_dir)) {
    return set_error(report, POCKETNT_M3_ERR_IO,
                     "cannot create app-private m3 directory");
  }
  remove_tree(staging_dir);
  remove_tree(old_dir);

  int rc = pocketnt_m3_wcp_extract(wcp.c_str(), staging_dir.c_str(), report);
  if (rc != POCKETNT_M3_OK) {
    remove_tree(staging_dir);
    return rc;
  }

  auto fail_stage = [&](int code, const std::string& message) -> int {
    remove_tree(staging_dir);
    unlink(reg_tmp.c_str());
    return set_error(report, code, "%s", message.c_str());
  };

  if (!is_regular_file(staging_dir + "/profile.json")) {
    return fail_stage(POCKETNT_M3_ERR_FORMAT,
                      "wcp layout missing profile.json");
  }
  if (!is_regular_file(staging_dir + "/lib/wine/aarch64-unix/ntdll.so")) {
    return fail_stage(POCKETNT_M3_ERR_FORMAT,
                      "wcp layout missing lib/wine/aarch64-unix/ntdll.so");
  }

  std::string preloader_action = "absent";
  const std::string preloader_path =
      staging_dir + "/lib/wine/aarch64-unix/wine-preloader";
  if (is_regular_file(preloader_path)) {
    unsigned long align = 0;
    bool pre16 =
        pocketnt_m3_elf_is_16k(preloader_path.c_str(), &align) == 1;
    if (host_page_bytes == 16384 && !pre16) {
      bool replaced = false;
      std::string replacement;
      unsigned long ralign = 0;
      if (join_path(bundle_dir, "wine-preloader-16k", &replacement) &&
          is_regular_file(replacement) &&
          pocketnt_m3_elf_is_16k(replacement.c_str(), &ralign) == 1) {
        std::string copy_err;
        if (!copy_file(replacement, preloader_path, 0755,
                       kMaxPreloaderBytes, nullptr, &copy_err)) {
          return fail_stage(POCKETNT_M3_ERR_IO,
                            "cannot install wine-preloader-16k: " + copy_err);
        }
        replaced = true;
      }
      if (replaced) {
        preloader_action = "replaced-16k";
      } else {
        unlink(preloader_path.c_str());
        std::string bin_preloader = staging_dir + "/bin/wine-preloader";
        struct stat lst {};
        if (lstat(bin_preloader.c_str(), &lst) == 0) {
          unlink(bin_preloader.c_str());
        }
        preloader_action = "bypassed-4k";
      }
    } else if (pre16) {
      preloader_action = "ok-16k";
    } else {
      preloader_action = "kept-4k";
    }
  }

  const std::string win_dir = staging_dir + "/lib/wine/aarch64-windows";
  if (!is_dir_path(win_dir) && !mkdir_p(win_dir)) {
    return fail_stage(POCKETNT_M3_ERR_FORMAT,
                      "wcp layout missing lib/wine/aarch64-windows");
  }
  std::string why;
  if (!validate_pe(box64, &why)) {
    return fail_stage(POCKETNT_M3_ERR_BAD_BINARY,
                      "box64ec.dll rejected: " + why);
  }
  if (!validate_pe(wow, &why)) {
    return fail_stage(POCKETNT_M3_ERR_BAD_BINARY,
                      "wowbox64.dll rejected: " + why);
  }
  if (!copy_file(box64, win_dir + "/box64ec.dll", 0644, kMaxDllBytes, nullptr,
                 &why)) {
    return fail_stage(POCKETNT_M3_ERR_IO,
                      "copy box64ec.dll failed: " + why);
  }
  if (!copy_file(wow, win_dir + "/wowbox64.dll", 0644, kMaxDllBytes, nullptr,
                 &why)) {
    return fail_stage(POCKETNT_M3_ERR_IO,
                      "copy wowbox64.dll failed: " + why);
  }

  if (!validate_reg(reg, &why)) {
    return fail_stage(POCKETNT_M3_ERR_BAD_REG,
                      "m3-box64-wow64.reg rejected: " + why);
  }

  /* Item 6 wiring: derive the WOW64 translator plan for this host page size
   * from the validated Box64 ARM64EC/hybrid DLLs, then require the bundle
   * registry defaults to match the translators the plan selected. */
  const pocketnt::wow64::Wow64Config wcfg =
      pocketnt::wow64::build_wow64_config(
          pocketnt::wow64::kPeX64, pocketnt::wow64::kBackendBox64,
          static_cast<int>(host_page_bytes), 1, 1, 0);
  if (!wcfg.ready || wcfg.amd64_translator != "box64ec.dll" ||
      wcfg.x86_translator != "wowbox64.dll") {
    return fail_stage(POCKETNT_M3_ERR_BAD_BINARY,
                      "wow64 config rejected: " + wcfg.status);
  }

  /* Item 8 wiring: validate the Wow64 registry defaults through RegistryStub
   * and persist a JSON snapshot next to the staged prefix. */
  pocketnt::win32compat::RegistryStub reg_stub;
  if (!load_reg_into_stub(reg, &reg_stub, &why)) {
    return fail_stage(POCKETNT_M3_ERR_BAD_REG,
                      "m3-box64-wow64.reg rejected by registry stub: " + why);
  }
  std::string stub_amd64;
  std::string stub_x86;
  if (!reg_stub.get_value("HKLM\\Software\\Microsoft\\Wow64\\amd64", "",
                          &stub_amd64) ||
      !reg_stub.get_value("HKLM\\Software\\Microsoft\\Wow64\\x86", "",
                          &stub_x86) ||
      stub_amd64 != wcfg.amd64_translator ||
      stub_x86 != wcfg.x86_translator) {
    return fail_stage(POCKETNT_M3_ERR_BAD_REG,
                      "reg file does not match WOW64 translator config");
  }
  if (!mkdir_p(prefix_dir)) {
    return fail_stage(POCKETNT_M3_ERR_IO,
                      "cannot create app-private prefix directory");
  }
  if (!reg_stub.save_json(prefix_dir + "/registry-stub.json")) {
    return fail_stage(POCKETNT_M3_ERR_IO,
                      "cannot write registry stub snapshot");
  }
  if (!copy_file(reg, reg_tmp, 0644, kMaxRegBytes, nullptr, &why)) {
    return fail_stage(POCKETNT_M3_ERR_IO, "copy reg file failed: " + why);
  }

  std::string reg_path;
  std::string reg_old;
  if (!join_path(prefix_dir, POCKETNT_M3_BUNDLE_REG, &reg_path) ||
      !join_path(prefix_dir, ".reg.old" + suffix, &reg_old)) {
    return fail_stage(POCKETNT_M3_ERR_ARG, "reg path is too long");
  }
  remove_tree(reg_old);
  struct stat lst {};
  bool had_runtime = lstat(runtime_dir.c_str(), &lst) == 0;
  if (had_runtime) {
    if (rename(runtime_dir.c_str(), old_dir.c_str()) != 0) {
      return fail_stage(POCKETNT_M3_ERR_IO,
                        "cannot rotate existing runtime directory");
    }
  }
  if (rename(staging_dir.c_str(), runtime_dir.c_str()) != 0) {
    if (had_runtime) rename(old_dir.c_str(), runtime_dir.c_str());
    return fail_stage(POCKETNT_M3_ERR_IO,
                      "cannot install staged runtime directory");
  }

  // Install prefix registry atomically. If the reg swap fails, roll back both
  // the reg backup and the freshly swapped runtime directory.
  auto rollback_runtime = [&]() {
    remove_tree(runtime_dir);
    if (had_runtime) rename(old_dir.c_str(), runtime_dir.c_str());
  };
  struct stat reg_lst {};
  bool had_reg = lstat(reg_path.c_str(), &reg_lst) == 0;
  if (had_reg && rename(reg_path.c_str(), reg_old.c_str()) != 0) {
    rollback_runtime();
    return fail_stage(POCKETNT_M3_ERR_IO,
                      "cannot backup existing reg file");
  }
  if (rename(reg_tmp.c_str(), reg_path.c_str()) != 0) {
    if (had_reg) rename(reg_old.c_str(), reg_path.c_str());
    rollback_runtime();
    return fail_stage(POCKETNT_M3_ERR_IO,
                      "cannot install staged reg file");
  }
  if (had_reg) remove_tree(reg_old);
  if (had_runtime) remove_tree(old_dir);

  // Prefix staging is best effort: never roll back a valid runtime/reg install
  // when an optional prefix file is missing.
  stage_prefix_pe(runtime_dir, prefix_dir, box64, wow);

  copy_text(report->runtime_dir, sizeof(report->runtime_dir), runtime_dir);
  copy_text(report->prefix_dir, sizeof(report->prefix_dir), prefix_dir);
  copy_text(report->reg_path, sizeof(report->reg_path), reg_path);
  copy_text(report->box64ec_path, sizeof(report->box64ec_path),
            runtime_dir + "/lib/wine/aarch64-windows/box64ec.dll");
  copy_text(report->wowbox64_path, sizeof(report->wowbox64_path),
            runtime_dir + "/lib/wine/aarch64-windows/wowbox64.dll");
  copy_text(report->preloader_action, sizeof(report->preloader_action),
            preloader_action);
  report->ok = 1;
  return POCKETNT_M3_OK;
}

int pocketnt_m3_bootstrap_auto(const char* data_dir, int cpu_gate_ok,
                               PocketntM3BootstrapReport* report) {
  if (report) std::memset(report, 0, sizeof(*report));
  if (!report) return POCKETNT_M3_ERR_ARG;
  const char* env = std::getenv("POCKETNT_M3_BOOTSTRAP");
  if (env && std::strcmp(env, "0") == 0) return POCKETNT_M3_SKIPPED;
  long page = sysconf(_SC_PAGESIZE);
  char reason[32] = {};
  if (!pocketnt_m3_bootstrap_gate(1, data_dir, page, cpu_gate_ok, reason,
                                  static_cast<int>(sizeof(reason)))) {
    return POCKETNT_M3_SKIPPED;
  }
  std::string bundle_dir;
  std::string wcp;
  if (!join_path(data_dir, "m3-bundle", &bundle_dir) ||
      !join_path(bundle_dir, POCKETNT_M3_BUNDLE_WCP, &wcp)) {
    return POCKETNT_M3_SKIPPED;
  }
  struct stat st {};
  if (stat(wcp.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
    return POCKETNT_M3_SKIPPED;
  }
  return pocketnt_m3_bootstrap_stage(data_dir, bundle_dir.c_str(), page,
                                     report);
}

const char* pocketnt_m3_result_text(int rc) {
  switch (rc) {
    case POCKETNT_M3_OK: return "ok";
    case POCKETNT_M3_SKIPPED: return "skipped";
    case POCKETNT_M3_ERR_ARG: return "bad argument";
    case POCKETNT_M3_ERR_BLOCKED_PATH: return "blocked shared-storage path";
    case POCKETNT_M3_ERR_FORMAT: return "invalid wcp or tar format";
    case POCKETNT_M3_ERR_IO: return "I/O error";
    case POCKETNT_M3_ERR_UNSAFE_ENTRY: return "unsafe tar entry";
    case POCKETNT_M3_ERR_LIMIT: return "limit exceeded";
    case POCKETNT_M3_ERR_MISSING: return "missing bundle file";
    case POCKETNT_M3_ERR_BAD_BINARY: return "invalid translator PE DLL";
    case POCKETNT_M3_ERR_BAD_REG: return "invalid registry file";
  }
  return "unknown error";
}
