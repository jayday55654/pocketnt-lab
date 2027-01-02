#include "m3_bootstrap.h"
#include "path_gate.hpp"

#include <zstd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

void putle16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xff);
  p[1] = static_cast<uint8_t>(v >> 8);
}

void putle32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

void putle64(uint8_t* p, uint64_t v) {
  for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

std::string make_temp_dir() {
  char tmpl[] = "/tmp/pocketnt-m3-test-XXXXXX";
  char* dir = mkdtemp(tmpl);
  if (!dir) {
    std::perror("mkdtemp");
    std::exit(2);
  }
  return dir;
}

bool write_bytes(const std::string& path, const std::vector<uint8_t>& data) {
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0) return false;
  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n <= 0) {
      close(fd);
      return false;
    }
    off += static_cast<size_t>(n);
  }
  close(fd);
  return true;
}

bool write_text(const std::string& path, const std::string& text) {
  return write_bytes(path, std::vector<uint8_t>(text.begin(), text.end()));
}

bool read_bytes(const std::string& path, std::vector<uint8_t>* out) {
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return false;
  out->clear();
  uint8_t buf[8192];
  for (;;) {
    ssize_t n = read(fd, buf, sizeof(buf));
    if (n < 0) {
      if (errno == EINTR) continue;
      close(fd);
      return false;
    }
    if (n == 0) break;
    out->insert(out->end(), buf, buf + n);
  }
  close(fd);
  return true;
}

bool path_exists(const std::string& path) {
  struct stat st {};
  return lstat(path.c_str(), &st) == 0;
}

struct TarEntry {
  std::string name;
  char type = '0';
  std::string data;
  std::string link;
  unsigned mode = 0644;
};

void put_octal(uint8_t* field, size_t len, unsigned long long value) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%0*llo", static_cast<int>(len - 1), value);
  std::memcpy(field, buf, len - 1);
  field[len - 1] = '\0';
}

void append_header(std::vector<uint8_t>& out, const std::string& name,
                   char type, unsigned long long size, unsigned mode,
                   const std::string& link) {
  uint8_t h[512] = {};
  std::memcpy(h, name.data(), std::min<size_t>(name.size(), 100));
  put_octal(h + 100, 8, mode & 0777);
  put_octal(h + 108, 8, 0);
  put_octal(h + 116, 8, 0);
  put_octal(h + 124, 12, size);
  put_octal(h + 136, 12, 0);
  std::memset(h + 148, ' ', 8);
  h[156] = static_cast<uint8_t>(type);
  std::memcpy(h + 157, link.data(), std::min<size_t>(link.size(), 100));
  std::memcpy(h + 257, "ustar", 5);
  h[262] = '\0';
  h[263] = '0';
  h[264] = '0';
  unsigned sum = 0;
  for (uint8_t c : h) sum += c;
  char cbuf[8];
  std::snprintf(cbuf, sizeof(cbuf), "%06o", sum & 0777777u);
  std::memcpy(h + 148, cbuf, 6);
  h[154] = '\0';
  h[155] = ' ';
  out.insert(out.end(), h, h + 512);
}

void append_entry(std::vector<uint8_t>& out, const TarEntry& e) {
  append_header(out, e.name, e.type, e.data.size(), e.mode, e.link);
  if (!e.data.empty()) {
    out.insert(out.end(), e.data.begin(), e.data.end());
    size_t pad = (512 - (e.data.size() % 512)) % 512;
    out.insert(out.end(), pad, 0);
  }
}

std::vector<uint8_t> build_tar(const std::vector<TarEntry>& entries) {
  std::vector<uint8_t> out;
  for (const TarEntry& e : entries) append_entry(out, e);
  out.insert(out.end(), 1024, 0);
  return out;
}

std::string pax_record(const std::string& key, const std::string& value) {
  std::string body = " " + key + "=" + value + "\n";
  size_t len = body.size() + 1;
  for (;;) {
    std::string rec = std::to_string(len) + body;
    if (rec.size() == len) return rec;
    len = rec.size();
  }
}

std::vector<uint8_t> zstd_compress(const std::vector<uint8_t>& in) {
  size_t bound = ZSTD_compressBound(in.size());
  std::vector<uint8_t> out(bound);
  size_t n = ZSTD_compress(out.data(), out.size(), in.data(), in.size(), 1);
  if (ZSTD_isError(n)) {
    std::fprintf(stderr, "ZSTD_compress failed: %s\n",
                 ZSTD_getErrorName(n));
    std::exit(2);
  }
  out.resize(n);
  return out;
}

std::vector<uint8_t> make_elf(uint16_t e_type, uint16_t e_machine,
                              const std::vector<uint64_t>& load_aligns) {
  std::vector<uint8_t> elf(64 + 56 * load_aligns.size(), 0);
  elf[0] = 0x7f;
  elf[1] = 'E';
  elf[2] = 'L';
  elf[3] = 'F';
  elf[4] = 2;
  elf[5] = 1;
  elf[6] = 1;
  putle16(elf.data() + 16, e_type);
  putle16(elf.data() + 18, e_machine);
  putle32(elf.data() + 20, 1);
  putle64(elf.data() + 24, 0x400000);
  putle64(elf.data() + 32, 64);
  putle16(elf.data() + 52, 64);
  putle16(elf.data() + 54, 56);
  putle16(elf.data() + 56, static_cast<uint16_t>(load_aligns.size()));
  for (size_t i = 0; i < load_aligns.size(); ++i) {
    uint8_t* ph = elf.data() + 64 + i * 56;
    putle32(ph + 0, 1);
    putle32(ph + 4, 5);
    putle64(ph + 8, 0);
    putle64(ph + 16, 0x400000);
    putle64(ph + 24, 0x400000);
    putle64(ph + 32, 64);
    putle64(ph + 40, 64);
    putle64(ph + 48, load_aligns[i]);
  }
  return elf;
}

std::vector<uint8_t> make_pe(uint16_t machine) {
  std::vector<uint8_t> pe(512, 0);
  pe[0] = 'M';
  pe[1] = 'Z';
  putle32(pe.data() + 0x3c, 0x80);
  pe[0x80] = 'P';
  pe[0x81] = 'E';
  putle16(pe.data() + 0x84, machine);
  return pe;
}

// Mirrors the published box64ec.dll header layout: ARM64EC hybrid uses COFF
// machine 0x8664 (AMD64) plus PE32+ Load Config CHPEMetadataPointer -> CHPE
// metadata version 1, with .hexpthk/.a64xrm sections.
std::vector<uint8_t> make_arm64ec_pe(uint32_t chpe_version, bool with_chpe_ptr,
                                    bool with_load_config) {
  std::vector<uint8_t> pe(0x6000, 0);
  pe[0] = 'M';
  pe[1] = 'Z';
  putle32(pe.data() + 0x3c, 0x78);
  pe[0x78] = 'P';
  pe[0x79] = 'E';
  putle16(pe.data() + 0x7c, 0x8664);
  putle16(pe.data() + 0x7e, 4);
  putle16(pe.data() + 0x8C, 0xF0);
  putle16(pe.data() + 0x8E, 0x2022);
  uint8_t* opt = pe.data() + 0x78 + 24;
  putle16(opt, 0x20B);
  putle64(opt + 24, 0x180000000ULL);
  putle32(opt + 56, 0x5000);
  putle32(opt + 108, 16);
  putle32(opt + 112 + 10 * 8, with_load_config ? 0x2000 : 0);
  putle32(opt + 112 + 10 * 8 + 4, with_load_config ? 0x138 : 0);
  struct Sec { const char* name; uint32_t va, vs, raw, rs; };
  const Sec secs[4] = {{".text", 0x1000, 0x100, 0x400, 0x200},
                       {".rdata", 0x2000, 0x800, 0x600, 0x800},
                       {".hexpthk", 0x3000, 0x100, 0xE00, 0x200},
                       {".a64xrm", 0x4000, 0x80, 0x1000, 0x200}};
  uint8_t* sh = opt + 0xF0;
  for (int i = 0; i < 4; ++i) {
    std::memcpy(sh + i * 40, secs[i].name, std::strlen(secs[i].name));
    putle32(sh + i * 40 + 8, secs[i].vs);
    putle32(sh + i * 40 + 12, secs[i].va);
    putle32(sh + i * 40 + 16, secs[i].rs);
    putle32(sh + i * 40 + 20, secs[i].raw);
  }
  // .rdata raw 0x600 starts at RVA 0x2000 (Load Config).
  putle32(pe.data() + 0x600, 0x138);
  putle64(pe.data() + 0x600 + 200,
          with_chpe_ptr ? 0x180000000ULL + 0x2400 : 0ULL);
  // CHPE metadata at RVA 0x2400 -> raw 0xA00, version 1.
  putle32(pe.data() + 0xA00, chpe_version);
  return pe;
}

const char kRegCustom[] =
    "REGEDIT4\r\n"
    "\r\n"
    "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\r\n"
    "@=\"box64ec.dll\"\r\n"
    "\r\n"
    "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\r\n"
    "@=\"wowbox64.dll\"\r\n";

struct BundleOptions {
  uint64_t preloader_align = 0x1000;
  bool replacement = false;
  bool replacement_16k = true;
  uint16_t box64_machine = 0xA641;
  uint16_t wow_machine = 0xAA64;
  bool box64_arm64ec_chpe = false;
  bool box64_arm64ec_bad_chpe = false;
  bool bad_reg = false;
  bool include_box64 = true;
};

std::vector<uint8_t> make_wcp(const BundleOptions& opts) {
  std::vector<TarEntry> entries;
  entries.push_back({"bin/", '5', "", "", 0755});
  entries.push_back({"lib/", '5', "", "", 0755});
  entries.push_back({"lib/wine/", '5', "", "", 0755});
  entries.push_back({"lib/wine/aarch64-unix/", '5', "", "", 0755});
  entries.push_back({"lib/wine/aarch64-windows/", '5', "", "", 0755});
  entries.push_back({"profile.json", '0',
                     "{\"versionName\":\"11.0-3-arm64ec\"}", "", 0644});
  entries.push_back({"bin/wineserver", '0', "wineserver-bytes", "", 0755});
  entries.push_back(
      {"bin/wine", '2', "", "../lib/wine/aarch64-unix/wine", 0777});
  entries.push_back({"bin/wine-preloader", '2', "",
                     "../lib/wine/aarch64-unix/wine-preloader", 0777});
  entries.push_back(
      {"lib/wine/aarch64-unix/ntdll.so", '0', "ntdll-bytes", "", 0755});
  std::vector<uint8_t> pre =
      make_elf(2, 183, {opts.preloader_align, opts.preloader_align});
  entries.push_back({"lib/wine/aarch64-unix/wine-preloader", '0',
                     std::string(pre.begin(), pre.end()), "", 0755});
  entries.push_back(
      {"lib/wine/aarch64-windows/ntdll.dll", '0', "ntdll-pe", "", 0644});
  return zstd_compress(build_tar(entries));
}

void make_bundle(const std::string& dir, const BundleOptions& opts) {
  std::filesystem::create_directories(dir);
  write_bytes(dir + "/proton-11.0-3-arm64ec.wcp", make_wcp(opts));
  if (opts.include_box64) {
    if (opts.box64_arm64ec_chpe) {
      write_bytes(dir + "/box64ec.dll", make_arm64ec_pe(1, true, true));
    } else if (opts.box64_arm64ec_bad_chpe) {
      write_bytes(dir + "/box64ec.dll", make_arm64ec_pe(0, false, true));
    } else {
      write_bytes(dir + "/box64ec.dll", make_pe(opts.box64_machine));
    }
  }
  write_bytes(dir + "/wowbox64.dll", make_pe(opts.wow_machine));
  write_text(dir + "/m3-box64-wow64.reg",
             opts.bad_reg
                 ? std::string("REGEDIT4\n[HKEY_LOCAL_MACHINE\\Software\\"
                               "Microsoft\\Wow64\\amd64]\n@=\"box64ec.dll\"\n"
                               "HODLL64=x\n")
                 : std::string(kRegCustom));
  if (opts.replacement) {
    std::vector<uint8_t> repl =
        opts.replacement_16k
            ? make_elf(2, 183, {0x4000, 0x4000})
            : make_elf(2, 183, {0x1000, 0x1000});
    write_bytes(dir + "/wine-preloader-16k", repl);
  }
}

void test_path_and_gate(const std::string& tmp) {
  using pocketnt::path_gate::is_blocked_shared_path;
  using pocketnt::path_gate::is_safe_absolute_path;
  using pocketnt::path_gate::is_within_root;
  check(is_blocked_shared_path("/sdcard/x"), "path: /sdcard blocked");
  check(is_blocked_shared_path("/storage/emulated/0/x"),
        "path: /storage blocked");
  check(is_blocked_shared_path("/mnt/x"), "path: /mnt blocked");
  check(is_blocked_shared_path("/media/x"), "path: /media blocked");
  check(is_blocked_shared_path("/data/media/0/x"),
        "path: /data/media blocked");
  check(is_blocked_shared_path("/data/user/0/app/../x"),
        "path: dotdot blocked");
  check(!is_blocked_shared_path("/data/user/0/com.pocketnt.lab/files"),
        "path: app-private dir allowed");
  check(is_safe_absolute_path("/data/user/0/com.pocketnt.lab/files"),
        "path: absolute safe app path");
  check(!is_safe_absolute_path("relative/path"), "path: relative rejected");
  check(is_within_root("/data/user/0/app/files",
                       "/data/user/0/app/files/m3/runtime"),
        "path: within root");
  check(!is_within_root("/data/user/0/app/files",
                        "/data/user/0/app/files2/m3"),
        "path: sibling prefix rejected");
  check(pocketnt_m3_path_is_app_private(nullptr,
                                        "/data/user/0/app/files") == 1,
        "path: app-private check accepts app path");
  check(pocketnt_m3_path_is_app_private("/sdcard", "/sdcard/x") == 0,
        "path: app-private rejects shared root");
  check(pocketnt_m3_path_is_app_private((tmp + "/root").c_str(),
                                        (tmp + "/root/child").c_str()) == 1,
        "path: temp root child accepted");
  check(pocketnt_m3_path_is_app_private((tmp + "/root").c_str(),
                                        (tmp + "/other").c_str()) == 0,
        "path: temp outside root rejected");

  char reason[32] = {};
  check(pocketnt_m3_bootstrap_gate(0, (tmp + "/data").c_str(), 4096, 1,
                                   reason, sizeof(reason)) == 0 &&
            std::strcmp(reason, "disabled") == 0,
        "gate: disabled");
  check(pocketnt_m3_bootstrap_gate(1, (tmp + "/data").c_str(), 4096, 0,
                                   reason, sizeof(reason)) == 0 &&
            std::strcmp(reason, "cpu-gate") == 0,
        "gate: cpu gate off");
  check(pocketnt_m3_bootstrap_gate(1, "/sdcard/data", 4096, 1, reason,
                                   sizeof(reason)) == 0 &&
            std::strcmp(reason, "blocked-data-dir") == 0,
        "gate: blocked data dir");
  check(pocketnt_m3_bootstrap_gate(1, (tmp + "/data").c_str(), 8192, 1,
                                   reason, sizeof(reason)) == 0 &&
            std::strcmp(reason, "unsupported-page-size") == 0,
        "gate: unsupported page size");
  check(pocketnt_m3_bootstrap_gate(1, (tmp + "/data").c_str(), 4096, 1,
                                   reason, sizeof(reason)) == 1 &&
            std::strcmp(reason, "ok") == 0,
        "gate: ok 4 KB");
  check(pocketnt_m3_bootstrap_gate(1, (tmp + "/data").c_str(), 16384, 1,
                                   reason, sizeof(reason)) == 1,
        "gate: ok 16 KB");
}

void test_elf_check(const std::string& tmp) {
  std::string base = tmp + "/pre-4k";
  std::string fixed = tmp + "/pre-16k";
  std::string wrong = tmp + "/pre-wrong";
  std::string rel = tmp + "/pre-rel";
  write_bytes(base, make_elf(2, 183, {0x1000, 0x1000}));
  write_bytes(fixed, make_elf(2, 183, {0x4000, 0x4000}));
  write_bytes(wrong, make_elf(2, 62, {0x4000}));
  write_bytes(rel, make_elf(1, 183, {0x4000}));
  unsigned long align = 0;
  check(pocketnt_m3_elf_is_16k(base.c_str(), &align) == 0 && align == 0x1000,
        "elf: 4 KB preloader rejected, align recorded");
  check(pocketnt_m3_elf_is_16k(fixed.c_str(), &align) == 1 && align == 0x4000,
        "elf: 16 KB preloader accepted");
  check(pocketnt_m3_elf_is_16k(wrong.c_str(), &align) == 0,
        "elf: wrong machine rejected");
  check(pocketnt_m3_elf_is_16k(rel.c_str(), &align) == 0,
        "elf: ET_REL rejected");
  check(pocketnt_m3_elf_is_16k((tmp + "/missing").c_str(), nullptr) == 0,
        "elf: missing file rejected");
}

void test_extract(const std::string& tmp) {
  std::string dest = tmp + "/extract";
  std::string long_name = "dir/";
  for (int i = 0; i < 15; ++i) long_name += "nested/";
  long_name += "leaf.txt";
  std::vector<TarEntry> entries;
  entries.push_back({"dir/", '5', "", "", 0755});
  entries.push_back({"dir/a.txt", '0', "hello", "", 0640});
  entries.push_back({"dir/run.sh", '0', "#!/bin/sh\n", "", 0755});
  entries.push_back({"dir/link", '2', "", "a.txt", 0777});
  entries.push_back({"PaxHeaders/leaf", 'x', pax_record("path", long_name),
                     "", 0644});
  entries.push_back({"leaf.txt", '0', "deep", "", 0644});
  std::string wcp = tmp + "/good.wcp";
  write_bytes(wcp, zstd_compress(build_tar(entries)));
  PocketntM3BootstrapReport report{};
  int rc = pocketnt_m3_wcp_extract(wcp.c_str(), dest.c_str(), &report);
  check(rc == POCKETNT_M3_OK && report.ok == 1, "extract: good wcp succeeds");
  check(report.extracted_files == 3, "extract: file count");
  check(report.extracted_dirs == 1, "extract: dir count");
  check(report.extracted_symlinks == 1, "extract: symlink count");
  check(report.extracted_bytes == 5 + 10 + 4, "extract: byte count");
  std::vector<uint8_t> data;
  check(read_bytes(dest + "/dir/a.txt", &data) &&
            std::string(data.begin(), data.end()) == "hello",
        "extract: file content");
  check(read_bytes(dest + "/" + long_name, &data) &&
            std::string(data.begin(), data.end()) == "deep",
        "extract: pax long path content");
  struct stat st {};
  check(stat((dest + "/dir/a.txt").c_str(), &st) == 0 &&
            (st.st_mode & 0777) == 0640,
        "extract: file mode preserved");
  check(stat((dest + "/dir/run.sh").c_str(), &st) == 0 &&
            (st.st_mode & 0111) != 0,
        "extract: executable bit preserved");
  char link_target[64] = {};
  ssize_t n = readlink((dest + "/dir/link").c_str(), link_target,
                       sizeof(link_target) - 1);
  check(n > 0 && std::string(link_target, static_cast<size_t>(n)) == "a.txt",
        "extract: symlink target");
}

void test_extract_unsafe(const std::string& tmp) {
  auto expect_rc = [&](const std::vector<TarEntry>& entries, int want,
                       const char* label) {
    std::string wcp = tmp + "/unsafe.wcp";
    std::string dest = tmp + "/unsafe-out";
    std::filesystem::remove_all(dest);
    write_bytes(wcp, zstd_compress(build_tar(entries)));
    PocketntM3BootstrapReport report{};
    int rc = pocketnt_m3_wcp_extract(wcp.c_str(), dest.c_str(), &report);
    check(rc == want, label);
  };
  expect_rc({{"../evil.txt", '0', "x", "", 0644}}, POCKETNT_M3_ERR_UNSAFE_ENTRY,
            "extract: dotdot path rejected");
  check(!path_exists(tmp + "/evil.txt"), "extract: dotdot escape not created");
  expect_rc({{"/tmp/pocketnt-abs-evil", '0', "x", "", 0644}},
            POCKETNT_M3_ERR_UNSAFE_ENTRY, "extract: absolute path rejected");
  expect_rc({{"link", '2', "", "../../escape", 0777}},
            POCKETNT_M3_ERR_UNSAFE_ENTRY,
            "extract: escaping symlink rejected");
  expect_rc({{"sub/link", '2', "", "../../escape", 0777}},
            POCKETNT_M3_ERR_UNSAFE_ENTRY,
            "extract: nested escaping symlink rejected");
  expect_rc({{"link", '2', "", "/etc/passwd", 0777}},
            POCKETNT_M3_ERR_UNSAFE_ENTRY,
            "extract: absolute symlink rejected");
  expect_rc({{"s", '2', "", "sub", 0777}, {"s/x", '0', "x", "", 0644}},
            POCKETNT_M3_ERR_UNSAFE_ENTRY,
            "extract: write through symlink rejected");
  expect_rc({{"hard", '1', "", "target", 0644}},
            POCKETNT_M3_ERR_UNSAFE_ENTRY, "extract: hardlink rejected");
  expect_rc({{"dev", '3', "", "", 0644}}, POCKETNT_M3_ERR_UNSAFE_ENTRY,
            "extract: device node rejected");

  std::vector<uint8_t> tar = build_tar({{"a.txt", '0', "hi", "", 0644}});
  std::string plain = tmp + "/plain.wcp";
  write_bytes(plain, tar);
  PocketntM3BootstrapReport report{};
  check(pocketnt_m3_wcp_extract(plain.c_str(), (tmp + "/badmagic").c_str(),
                                &report) == POCKETNT_M3_ERR_FORMAT,
        "extract: non-zstd magic rejected");

  std::vector<uint8_t> z = zstd_compress(tar);
  std::string truncated = tmp + "/trunc.wcp";
  write_bytes(truncated, std::vector<uint8_t>(z.begin(), z.begin() + 4));
  check(pocketnt_m3_wcp_extract(truncated.c_str(), (tmp + "/trunc-out").c_str(),
                                &report) == POCKETNT_M3_ERR_FORMAT,
        "extract: truncated zstd rejected");

  std::vector<uint8_t> bad = tar;
  bad[0] = static_cast<uint8_t>(bad[0] ^ 0x01);
  std::string bad_wcp = tmp + "/badsum.wcp";
  write_bytes(bad_wcp, zstd_compress(bad));
  check(pocketnt_m3_wcp_extract(bad_wcp.c_str(), (tmp + "/badsum-out").c_str(),
                                &report) == POCKETNT_M3_ERR_FORMAT,
        "extract: bad tar checksum rejected");

  check(pocketnt_m3_wcp_extract(plain.c_str(), "/sdcard/pocketnt-dest",
                                &report) == POCKETNT_M3_ERR_BLOCKED_PATH,
        "extract: blocked dest rejected");
  check(pocketnt_m3_wcp_extract("/sdcard/x.wcp", (tmp + "/sdcard-out").c_str(),
                                &report) == POCKETNT_M3_ERR_BLOCKED_PATH,
        "extract: blocked wcp path rejected");
}

void test_stage(const std::string& tmp) {
  BundleOptions defaults;
  std::string bundle = tmp + "/bundle";
  make_bundle(bundle, defaults);

  std::string data = tmp + "/data";
  PocketntM3BootstrapReport report{};
  int rc = pocketnt_m3_bootstrap_stage(
      data.c_str(), bundle.c_str(), 4096, &report);
  check(rc == POCKETNT_M3_OK && report.ok == 1, "stage: 4 KB stage succeeds");
  std::string runtime = data + "/m3/runtime";
  check(std::string(report.runtime_dir) == runtime, "stage: runtime dir path");
  check(std::string(report.reg_path) == data + "/m3/prefix/m3-box64-wow64.reg",
        "stage: reg path");
  check(std::string(report.box64ec_path) ==
            runtime + "/lib/wine/aarch64-windows/box64ec.dll",
        "stage: box64ec path");
  check(std::string(report.wowbox64_path) ==
            runtime + "/lib/wine/aarch64-windows/wowbox64.dll",
        "stage: wowbox64 path");
  check(std::string(report.preloader_action) == "kept-4k",
        "stage: 4 KB host keeps 4 KB preloader");
  check(report.extracted_files == 5 && report.extracted_dirs == 5 &&
            report.extracted_symlinks == 2,
        "stage: extraction counts");
  std::vector<uint8_t> data_bytes;
  check(read_bytes(runtime + "/lib/wine/aarch64-windows/box64ec.dll",
                   &data_bytes) &&
            data_bytes == make_pe(0xA641),
        "stage: box64ec.dll copied and valid");
  check(read_bytes(runtime + "/lib/wine/aarch64-windows/wowbox64.dll",
                   &data_bytes) &&
            data_bytes == make_pe(0xAA64),
        "stage: wowbox64.dll copied and valid");
  check(read_bytes(report.reg_path, &data_bytes) &&
            std::string(data_bytes.begin(), data_bytes.end()) == kRegCustom,
        "stage: reg file copied");
  check(read_bytes(data + "/m3/prefix/registry-stub.json", &data_bytes) &&
            std::string(data_bytes.begin(), data_bytes.end())
                    .find("box64ec.dll") != std::string::npos &&
            std::string(data_bytes.begin(), data_bytes.end())
                    .find("wowbox64.dll") != std::string::npos,
        "stage: registry stub snapshot written with Wow64 defaults");
  struct stat st {};
  check(stat((runtime + "/bin/wineserver").c_str(), &st) == 0 &&
            (st.st_mode & 0111) != 0,
        "stage: wineserver executable");
  check(path_exists(runtime + "/bin/wine-preloader"),
        "stage: 4 KB preloader symlink present");
  char dev_target[64] = {};
  ssize_t dev_n = readlink((data + "/m3/prefix/dosdevices/c:").c_str(),
                           dev_target, sizeof(dev_target) - 1);
  check(dev_n > 0 &&
            std::string(dev_target, static_cast<size_t>(dev_n)) == "../drive_c",
        "stage: prefix dosdevices/c: links to ../drive_c");
  char z_target[64] = {};
  ssize_t z_n = readlink((data + "/m3/prefix/dosdevices/z:").c_str(),
                         z_target, sizeof(z_target) - 1);
  check(z_n > 0 && std::string(z_target, static_cast<size_t>(z_n)) == "/",
        "stage: prefix dosdevices/z: links to /");
  check(read_bytes(data + "/m3/prefix/drive_c/windows/system32/ntdll.dll",
                   &data_bytes) &&
            std::string(data_bytes.begin(), data_bytes.end()) == "ntdll-pe",
        "stage: prefix system32 gets ntdll.dll");
  check(read_bytes(data + "/m3/prefix/drive_c/windows/system32/box64ec.dll",
                   &data_bytes) &&
            data_bytes == make_pe(0xA641),
        "stage: prefix system32 gets box64ec.dll");
  check(read_bytes(data + "/m3/prefix/drive_c/windows/system32/wowbox64.dll",
                   &data_bytes) &&
            data_bytes == make_pe(0xAA64),
        "stage: prefix system32 gets wowbox64.dll");

  // Auto gate: no bundle, CPU gate off, env disable, then staged bundle.
  std::string auto_data = tmp + "/auto-data";
  std::filesystem::create_directories(auto_data);
  PocketntM3BootstrapReport auto_report{};
  check(pocketnt_m3_bootstrap_auto(auto_data.c_str(), 1, &auto_report) ==
            POCKETNT_M3_SKIPPED,
        "auto: no bundle is skipped");
  check(pocketnt_m3_bootstrap_auto(auto_data.c_str(), 0, &auto_report) ==
            POCKETNT_M3_SKIPPED,
        "auto: CPU gate off is skipped");
  std::filesystem::copy(bundle, auto_data + "/m3-bundle",
                        std::filesystem::copy_options::recursive);
  check(pocketnt_m3_bootstrap_auto("/sdcard/data", 1, &auto_report) ==
            POCKETNT_M3_SKIPPED,
        "auto: blocked data dir is skipped");
  setenv("POCKETNT_M3_BOOTSTRAP", "0", 1);
  check(pocketnt_m3_bootstrap_auto(auto_data.c_str(), 1, &auto_report) ==
            POCKETNT_M3_SKIPPED,
        "auto: env disable is skipped");
  unsetenv("POCKETNT_M3_BOOTSTRAP");
  rc = pocketnt_m3_bootstrap_auto(auto_data.c_str(), 1, &auto_report);
  check(rc == POCKETNT_M3_OK && auto_report.ok == 1,
        "auto: bundle present stages on host");
  check(path_exists(auto_data + "/m3/runtime/profile.json"),
        "auto: runtime installed");

  // 16 KB host with a 4 KB preloader: bypass.
  std::string data16 = tmp + "/data16";
  PocketntM3BootstrapReport r16{};
  rc = pocketnt_m3_bootstrap_stage(data16.c_str(), bundle.c_str(), 16384, &r16);
  check(rc == POCKETNT_M3_OK &&
            std::string(r16.preloader_action) == "bypassed-4k",
        "stage: 16 KB host bypasses 4 KB preloader");
  check(!path_exists(data16 + "/m3/runtime/lib/wine/aarch64-unix/wine-preloader"),
        "stage: bypass removes preloader file");
  check(!path_exists(data16 + "/m3/runtime/bin/wine-preloader"),
        "stage: bypass removes preloader symlink");
  check(path_exists(data16 + "/m3/runtime/lib/wine/aarch64-unix/ntdll.so"),
        "stage: bypass keeps runtime files");

  // 16 KB host with a valid replacement preloader.
  BundleOptions repl = defaults;
  repl.replacement = true;
  repl.replacement_16k = true;
  std::string repl_bundle = tmp + "/bundle-repl";
  make_bundle(repl_bundle, repl);
  std::string data_repl = tmp + "/data-repl";
  PocketntM3BootstrapReport rr{};
  rc = pocketnt_m3_bootstrap_stage(data_repl.c_str(), repl_bundle.c_str(),
                                   16384, &rr);
  check(rc == POCKETNT_M3_OK &&
            std::string(rr.preloader_action) == "replaced-16k",
        "stage: 16 KB replacement accepted");
  check(read_bytes(data_repl + "/m3/runtime/lib/wine/aarch64-unix/wine-preloader",
                   &data_bytes) &&
            data_bytes == make_elf(2, 183, {0x4000, 0x4000}),
        "stage: replacement preloader bytes installed");

  // 16 KB host with an invalid replacement preloader: bypass.
  BundleOptions badrepl = defaults;
  badrepl.replacement = true;
  badrepl.replacement_16k = false;
  std::string badrepl_bundle = tmp + "/bundle-badrepl";
  make_bundle(badrepl_bundle, badrepl);
  std::string data_badrepl = tmp + "/data-badrepl";
  PocketntM3BootstrapReport rb{};
  rc = pocketnt_m3_bootstrap_stage(data_badrepl.c_str(),
                                   badrepl_bundle.c_str(), 16384, &rb);
  check(rc == POCKETNT_M3_OK &&
            std::string(rb.preloader_action) == "bypassed-4k",
        "stage: invalid replacement is ignored and bypassed");

  // Already 16 KB preloader in the wcp.
  BundleOptions pre16 = defaults;
  pre16.preloader_align = 0x4000;
  std::string pre16_bundle = tmp + "/bundle-pre16";
  make_bundle(pre16_bundle, pre16);
  std::string data_pre16 = tmp + "/data-pre16";
  PocketntM3BootstrapReport rp{};
  rc = pocketnt_m3_bootstrap_stage(data_pre16.c_str(), pre16_bundle.c_str(),
                                   16384, &rp);
  check(rc == POCKETNT_M3_OK &&
            std::string(rp.preloader_action) == "ok-16k",
        "stage: 16 KB preloader kept");

  // Failure cases leave the previous installed runtime intact.
  std::string fail_data = tmp + "/data-fail";
  PocketntM3BootstrapReport rf{};
  rc = pocketnt_m3_bootstrap_stage(fail_data.c_str(), bundle.c_str(), 4096,
                                   &rf);
  check(rc == POCKETNT_M3_OK, "stage: baseline before failure cases");
  BundleOptions badreg = defaults;
  badreg.bad_reg = true;
  std::string badreg_bundle = tmp + "/bundle-badreg";
  make_bundle(badreg_bundle, badreg);
  rc = pocketnt_m3_bootstrap_stage(fail_data.c_str(), badreg_bundle.c_str(),
                                   4096, &rf);
  check(rc == POCKETNT_M3_ERR_BAD_REG, "stage: reg with HODLL64 rejected");
  check(path_exists(fail_data + "/m3/runtime/lib/wine/aarch64-unix/ntdll.so"),
        "stage: failed restage keeps previous runtime");
  check(read_bytes(fail_data + "/m3/prefix/m3-box64-wow64.reg", &data_bytes) &&
            std::string(data_bytes.begin(), data_bytes.end()) == kRegCustom,
        "stage: failed restage keeps previous reg");

  BundleOptions no_box = defaults;
  no_box.include_box64 = false;
  std::string no_box_bundle = tmp + "/bundle-nobox";
  make_bundle(no_box_bundle, no_box);
  rc = pocketnt_m3_bootstrap_stage(fail_data.c_str(), no_box_bundle.c_str(),
                                   4096, &rf);
  check(rc == POCKETNT_M3_ERR_MISSING, "stage: missing box64ec.dll rejected");

  BundleOptions badmach = defaults;
  badmach.box64_machine = 0x014C;
  std::string badmach_bundle = tmp + "/bundle-badmach";
  make_bundle(badmach_bundle, badmach);
  rc = pocketnt_m3_bootstrap_stage(fail_data.c_str(), badmach_bundle.c_str(),
                                   4096, &rf);
  check(rc == POCKETNT_M3_ERR_BAD_BINARY, "stage: wrong PE machine rejected");

  // Real ARM64EC layout: machine 0x8664 + valid CHPE metadata accepted.
  BundleOptions arm64ec = defaults;
  arm64ec.box64_arm64ec_chpe = true;
  std::string arm64ec_bundle = tmp + "/bundle-arm64ec";
  make_bundle(arm64ec_bundle, arm64ec);
  std::string data_arm64ec = tmp + "/data-arm64ec";
  PocketntM3BootstrapReport ra{};
  rc = pocketnt_m3_bootstrap_stage(data_arm64ec.c_str(),
                                   arm64ec_bundle.c_str(), 4096, &ra);
  if (rc != POCKETNT_M3_OK) {
    std::fprintf(stderr, "debug arm64ec stage rc=%d error=%s\n", rc,
                 ra.error);
  }
  check(rc == POCKETNT_M3_OK && ra.ok == 1,
        "stage: ARM64EC machine 0x8664 with CHPE metadata accepted");
  check(read_bytes(data_arm64ec +
                       "/m3/runtime/lib/wine/aarch64-windows/box64ec.dll",
                   &data_bytes) &&
            data_bytes == make_arm64ec_pe(1, true, true),
        "stage: ARM64EC box64ec.dll bytes installed");

  // Plain x64 (0x8664 without CHPE metadata) and bad CHPE rejected.
  BundleOptions plainx64 = defaults;
  plainx64.box64_machine = 0x8664;
  std::string plainx64_bundle = tmp + "/bundle-plainx64";
  make_bundle(plainx64_bundle, plainx64);
  rc = pocketnt_m3_bootstrap_stage(fail_data.c_str(),
                                   plainx64_bundle.c_str(), 4096, &rf);
  check(rc == POCKETNT_M3_ERR_BAD_BINARY,
        "stage: plain x64 DLL without CHPE metadata rejected");
  BundleOptions badchpe = defaults;
  badchpe.box64_arm64ec_bad_chpe = true;
  std::string badchpe_bundle = tmp + "/bundle-badchpe";
  make_bundle(badchpe_bundle, badchpe);
  rc = pocketnt_m3_bootstrap_stage(fail_data.c_str(), badchpe_bundle.c_str(),
                                   4096, &rf);
  check(rc == POCKETNT_M3_ERR_BAD_BINARY,
        "stage: x64 DLL with missing/invalid CHPE metadata rejected");
  BundleOptions no_lc = defaults;
  no_lc.box64_machine = 0x8664;
  std::string no_lc_bundle = tmp + "/bundle-nolc";
  make_bundle(no_lc_bundle, no_lc);
  check(pocketnt_m3_bootstrap_stage(fail_data.c_str(), no_lc_bundle.c_str(),
                                    4096, &rf) == POCKETNT_M3_ERR_BAD_BINARY,
        "stage: x64 DLL with no Load Config rejected");

  rc = pocketnt_m3_bootstrap_stage("/sdcard/pocketnt", bundle.c_str(), 4096,
                                   &rf);
  check(rc == POCKETNT_M3_ERR_BLOCKED_PATH,
        "stage: blocked data dir rejected");
  rc = pocketnt_m3_bootstrap_stage(fail_data.c_str(), "/sdcard/bundle", 4096,
                                   &rf);
  check(rc == POCKETNT_M3_ERR_BLOCKED_PATH,
        "stage: blocked bundle dir rejected");
}

}  // namespace

int main() {
  std::string tmp = make_temp_dir();
  test_path_and_gate(tmp);
  test_elf_check(tmp);
  test_extract(tmp);
  test_extract_unsafe(tmp);
  test_stage(tmp);
  std::error_code ec;
  std::filesystem::remove_all(tmp, ec);
  if (failures != 0) {
    std::fprintf(stderr, "m3_bootstrap_check failed: %d of %d checks\n",
                 failures, checks);
    return 1;
  }
  std::printf("m3_bootstrap_check ok: %d checks\n", checks);
  return 0;
}
