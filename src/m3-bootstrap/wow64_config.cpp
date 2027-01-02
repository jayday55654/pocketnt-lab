#include "wow64_config.h"

#include <cctype>

namespace pocketnt::wow64 {

namespace {

std::string lower_str(const std::string& s) {
  std::string out = s;
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

bool valid_dll_name(const std::string& name) {
  if (name.empty()) return false;
  if (name.find('"') != std::string::npos ||
      name.find('\n') != std::string::npos ||
      name.find('\r') != std::string::npos) {
    return false;
  }
  return lower_str(name).find("hodll64") == std::string::npos;
}

}  // namespace

PeClass classify_pe_machine(uint16_t machine) {
  switch (machine) {
    case 0x8664: return kPeX64;
    case 0x014C: return kPeI386;
    case 0xAA64: return kPeArm64;
    case 0xA641:
    case 0xA64E: return kPeArm64Ec;
    default: return kPeUnknown;
  }
}

bool is_32bit_x86_machine(uint16_t machine) {
  return classify_pe_machine(machine) == kPeI386;
}

const char* backend_amd64_dll(TranslatorBackend backend) {
  return backend == kBackendFex ? "libarm64ecfex.dll" : "box64ec.dll";
}

const char* backend_x86_dll(TranslatorBackend backend) {
  return backend == kBackendFex ? "libwow64fex.dll" : "wowbox64.dll";
}

std::string build_wow64_reg(const std::string& amd64_translator,
                            const std::string& x86_translator) {
  if (!valid_dll_name(amd64_translator) || !valid_dll_name(x86_translator)) {
    return "";
  }
  std::string reg;
  reg += "Windows Registry Editor Version 5.00\r\n\r\n";
  reg += "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\r\n";
  reg += "@=\"" + amd64_translator + "\"\r\n\r\n";
  reg += "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\r\n";
  reg += "@=\"" + x86_translator + "\"\r\n";
  return reg;
}

Wow64Config build_wow64_config(PeClass target, TranslatorBackend backend,
                               int host_page_bytes, int has_amd64_dll,
                               int has_x86_dll, int i386_hodll_fallback) {
  Wow64Config cfg;
  cfg.backend = backend;
  cfg.host_page_bytes = host_page_bytes;
  cfg.is_32bit_x86 = (target == kPeI386) ? 1 : 0;
  cfg.amd64_translator = backend_amd64_dll(backend);
  cfg.x86_translator = backend_x86_dll(backend);

  if (host_page_bytes != 4096 && host_page_bytes != 16384) {
    cfg.status = "invalid host page size (need 4096 or 16384)";
    return cfg;
  }
  if (backend == kBackendFex && host_page_bytes == 16384) {
    cfg.status =
        "FEX PE DLLs require a 4 KB host page; use Box64 on 16 KB hosts";
    return cfg;
  }
  if (target == kPeUnknown) {
    cfg.status = "unsupported PE machine class";
    return cfg;
  }
  if (target == kPeI386) {
    if (!has_x86_dll) {
      cfg.status = std::string("missing 32-bit x86 translator DLL: ") +
                   cfg.x86_translator;
      return cfg;
    }
  } else if (target == kPeX64 || target == kPeArm64Ec) {
    if (!has_amd64_dll) {
      cfg.status = std::string("missing amd64 translator DLL: ") +
                   cfg.amd64_translator;
      return cfg;
    }
  }

  cfg.reg_text = build_wow64_reg(cfg.amd64_translator, cfg.x86_translator);
  if (cfg.reg_text.empty()) {
    cfg.status = "invalid translator DLL name";
    return cfg;
  }
  if (cfg.is_32bit_x86 && i386_hodll_fallback) {
    /* Explicit i386-only fallback supported by the WoW64 patch; HODLL64 is
     * never set. */
    cfg.hodll_env = cfg.x86_translator;
  }
  cfg.ready = 1;
  if (cfg.is_32bit_x86) {
    cfg.status = std::string("ready: 32-bit x86 via ") + cfg.x86_translator +
                 " (Wow64\\x86)";
  } else if (target == kPeArm64) {
    cfg.status = "ready: native ARM64 (no translator needed)";
  } else {
    cfg.status = std::string("ready: amd64 image via ") + cfg.amd64_translator +
                 " (Wow64\\amd64)";
  }
  return cfg;
}

}  // namespace pocketnt::wow64
