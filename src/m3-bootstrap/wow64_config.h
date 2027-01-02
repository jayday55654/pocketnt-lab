#pragma once
#include <cstdint>
#include <string>

namespace pocketnt::wow64 {

/* Item 6: WOW64 / 32-bit x86 translation plan.
 *
 * x64 and ARM64EC PE images use the Wow64\amd64 translator; 32-bit x86
 * legacy launchers and installers use the Wow64\x86 translator. The primary
 * 16 KB-capable backend is Box64 (box64ec.dll + wowbox64.dll). FEX PE DLLs
 * (libarm64ecfex.dll + libwow64fex.dll) are a secondary 4 KB-kernel-only
 * option. HODLL64 is never emitted; the explicit i386 fallback emits HODLL
 * only for an x86 target. */

enum PeClass {
  kPeUnknown = 0,
  kPeX64 = 1,      /* machine 0x8664 */
  kPeI386 = 2,     /* machine 0x014C */
  kPeArm64 = 3,    /* machine 0xAA64 */
  kPeArm64Ec = 4,  /* machine 0xA641 / 0xA64E */
};

enum TranslatorBackend {
  kBackendBox64 = 0, /* 16 KB and 4 KB hosts, default */
  kBackendFex = 1,   /* 4 KB hosts only */
};

struct Wow64Config {
  TranslatorBackend backend = kBackendBox64;
  int host_page_bytes = 0;
  int is_32bit_x86 = 0;
  int ready = 0;
  std::string amd64_translator; /* Wow64\amd64 default */
  std::string x86_translator;   /* Wow64\x86 default */
  std::string hodll_env;        /* i386 fallback only; never HODLL64 */
  std::string reg_text;         /* strict .reg with CRLF, or empty */
  std::string status;
};

PeClass classify_pe_machine(uint16_t machine);
bool is_32bit_x86_machine(uint16_t machine);

const char* backend_amd64_dll(TranslatorBackend backend);
const char* backend_x86_dll(TranslatorBackend backend);

/* Builds the WOW64 translator plan and registry text. FEX is rejected on
 * 16 KB host pages. x64/ARM64EC targets need the amd64 translator DLL; i386
 * targets need the x86 translator DLL. i386_hodll_fallback is ignored for
 * non-x86 targets and never produces HODLL64. */
Wow64Config build_wow64_config(PeClass target, TranslatorBackend backend,
                               int host_page_bytes, int has_amd64_dll,
                               int has_x86_dll, int i386_hodll_fallback);

/* Strict .reg text with CRLF for Wow64\amd64 and Wow64\x86. Returns an empty
 * string when a translator name is empty, contains quotes/newlines, or
 * mentions HODLL64. */
std::string build_wow64_reg(const std::string& amd64_translator,
                            const std::string& x86_translator);

}  // namespace pocketnt::wow64
