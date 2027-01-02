#include "wow64_config.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using pocketnt::wow64::Wow64Config;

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

bool has(const std::string& hay, const char* needle) {
  return hay.find(needle) != std::string::npos;
}

bool has_ci(const std::string& hay, const char* needle) {
  std::string low;
  for (char c : hay) {
    low.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
  }
  std::string n;
  for (const char* p = needle; *p; ++p) {
    n.push_back(*p >= 'A' && *p <= 'Z' ? static_cast<char>(*p - 'A' + 'a') : *p);
  }
  return low.find(n) != std::string::npos;
}

}  // namespace

int main() {
  using namespace pocketnt::wow64;

  // PE machine classification.
  check(classify_pe_machine(0x8664) == kPeX64, "0x8664 is x64");
  check(classify_pe_machine(0x014C) == kPeI386 &&
            is_32bit_x86_machine(0x014C) && !is_32bit_x86_machine(0x8664),
        "0x014C is 32-bit x86");
  check(classify_pe_machine(0xAA64) == kPeArm64, "0xAA64 is ARM64");
  check(classify_pe_machine(0xA641) == kPeArm64Ec &&
            classify_pe_machine(0xA64E) == kPeArm64Ec,
        "0xA641 and 0xA64E are ARM64EC/ARM64X");
  check(classify_pe_machine(0x0200) == kPeUnknown, "unknown machine is rejected");

  check(std::string(backend_amd64_dll(kBackendBox64)) == "box64ec.dll" &&
            std::string(backend_x86_dll(kBackendBox64)) == "wowbox64.dll" &&
            std::string(backend_amd64_dll(kBackendFex)) ==
                "libarm64ecfex.dll" &&
            std::string(backend_x86_dll(kBackendFex)) == "libwow64fex.dll",
        "backend DLL names for Box64 and FEX");

  // 16 KB host: Box64 primary path.
  Wow64Config x64 = build_wow64_config(kPeX64, kBackendBox64, 16384, 1, 1, 0);
  check(x64.ready == 1 && x64.is_32bit_x86 == 0 &&
            x64.amd64_translator == "box64ec.dll" &&
            x64.x86_translator == "wowbox64.dll" && x64.hodll_env.empty(),
        "16 KB x64 plan uses Box64 translators without HODLL");
  check(has(x64.reg_text,
            "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\r\n@=\"box64ec.dll\"\r\n") &&
            has(x64.reg_text,
                "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\r\n@=\"wowbox64.dll\"\r\n") &&
            has(x64.reg_text, "Windows Registry Editor Version 5.00\r\n"),
        "Box64 registry text has both Wow64 keys with CRLF defaults");
  check(!has_ci(x64.reg_text, "hodll64") && x64.hodll_env.empty(),
        "x64 plan never emits HODLL64");

  Wow64Config arm64ec =
      build_wow64_config(kPeArm64Ec, kBackendBox64, 16384, 1, 1, 0);
  check(arm64ec.ready == 1 && arm64ec.amd64_translator == "box64ec.dll",
        "ARM64EC image uses the amd64 Box64 translator");

  Wow64Config arm64 =
      build_wow64_config(kPeArm64, kBackendBox64, 16384, 0, 0, 0);
  check(arm64.ready == 1 && has(arm64.status, "native ARM64"),
        "native ARM64 image needs no translator DLL");

  Wow64Config i386 = build_wow64_config(kPeI386, kBackendBox64, 16384, 1, 1, 0);
  check(i386.ready == 1 && i386.is_32bit_x86 == 1 &&
            i386.x86_translator == "wowbox64.dll" && i386.hodll_env.empty() &&
            has(i386.status, "32-bit x86"),
        "16 KB i386 plan uses wowbox64.dll for 32-bit x86");
  Wow64Config i386_fb =
      build_wow64_config(kPeI386, kBackendBox64, 16384, 1, 1, 1);
  check(i386_fb.ready == 1 && i386_fb.hodll_env == "wowbox64.dll" &&
            !has_ci(i386_fb.reg_text, "hodll64"),
        "i386 fallback emits HODLL=wowbox64.dll and never HODLL64");
  Wow64Config x64_fb = build_wow64_config(kPeX64, kBackendBox64, 16384, 1, 1, 1);
  check(x64_fb.ready == 1 && x64_fb.hodll_env.empty(),
        "i386 fallback flag is ignored for x64 targets");

  // Missing DLL gates.
  Wow64Config no_x86 = build_wow64_config(kPeI386, kBackendBox64, 16384, 1, 0, 0);
  check(no_x86.ready == 0 && has(no_x86.status, "wowbox64.dll"),
        "i386 plan fails without wowbox64.dll");
  Wow64Config no_amd = build_wow64_config(kPeX64, kBackendBox64, 16384, 0, 1, 0);
  check(no_amd.ready == 0 && has(no_amd.status, "box64ec.dll"),
        "x64 plan fails without box64ec.dll");
  Wow64Config bad_pages =
      build_wow64_config(kPeX64, kBackendBox64, 8192, 1, 1, 0);
  check(bad_pages.ready == 0 && has(bad_pages.status, "page size"),
        "unsupported host page size is rejected");
  Wow64Config unknown =
      build_wow64_config(kPeUnknown, kBackendBox64, 16384, 1, 1, 0);
  check(unknown.ready == 0, "unknown PE class is rejected");

  // FEX is secondary and 4 KB only.
  Wow64Config fex16 = build_wow64_config(kPeX64, kBackendFex, 16384, 1, 1, 0);
  check(fex16.ready == 0 && has(fex16.status, "4 KB"),
        "FEX backend is rejected on 16 KB host pages");
  Wow64Config fex4 = build_wow64_config(kPeI386, kBackendFex, 4096, 1, 1, 1);
  check(fex4.ready == 1 && fex4.amd64_translator == "libarm64ecfex.dll" &&
            fex4.x86_translator == "libwow64fex.dll" &&
            fex4.hodll_env == "libwow64fex.dll" &&
            has(fex4.reg_text, "@=\"libarm64ecfex.dll\"") &&
            has(fex4.reg_text, "@=\"libwow64fex.dll\"") &&
            !has_ci(fex4.reg_text, "hodll64"),
        "FEX 4 KB i386 plan uses FEX DLL names and HODLL=i386 only");
  Wow64Config fex4_x64 = build_wow64_config(kPeX64, kBackendFex, 4096, 1, 1, 1);
  check(fex4_x64.ready == 1 && fex4_x64.hodll_env.empty(),
        "FEX x64 plan does not set HODLL64 or HODLL");
  Wow64Config fex4_missing =
      build_wow64_config(kPeI386, kBackendFex, 4096, 1, 0, 0);
  check(fex4_missing.ready == 0 && has(fex4_missing.status, "libwow64fex.dll"),
        "FEX i386 plan fails without libwow64fex.dll");

  // Registry text builder guards.
  check(build_wow64_reg("", "wowbox64.dll").empty() &&
            build_wow64_reg("box64ec.dll", "").empty() &&
            build_wow64_reg("HODLL64.dll", "wowbox64.dll").empty() &&
            build_wow64_reg("bad\"name.dll", "wowbox64.dll").empty(),
        "registry builder rejects empty names, HODLL64, quotes");
  check(build_wow64_reg("box64ec.dll", "wowbox64.dll") ==
            "Windows Registry Editor Version 5.00\r\n\r\n"
            "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\r\n"
            "@=\"box64ec.dll\"\r\n\r\n"
            "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\r\n"
            "@=\"wowbox64.dll\"\r\n",
        "registry builder text is exact with CRLF");

  // The emitted registry text persists as a real file.
  namespace fs = std::filesystem;
  char tmpl[] = "/tmp/pocketnt-wow64-XXXXXX";
  char* made = mkdtemp(tmpl);
  if (!made) {
    std::perror("mkdtemp");
    return 2;
  }
  std::string reg_path = std::string(made) + "/m3-box64-wow64.reg";
  {
    std::ofstream out(reg_path, std::ios::binary);
    out << x64.reg_text;
  }
  check(fs::file_size(reg_path) == x64.reg_text.size(),
        "registry text writes to disk byte-for-byte");
  std::error_code ec;
  fs::remove_all(made, ec);

  std::printf("wow64_config_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
