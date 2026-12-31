#include "cpu_gate.h"

#include <cstdio>
#include <cstring>

#if defined(__aarch64__) && defined(__linux__)
#include <asm/hwcap.h>
#include <sys/auxv.h>
#endif

/* aarch64 AT_HWCAP bits used by the gate. */
#ifndef HWCAP_FP
#define HWCAP_FP (1UL << 0)
#endif
#ifndef HWCAP_CRC32
#define HWCAP_CRC32 (1UL << 7)
#endif

namespace {

void set_status(PocketntCpuGate* out, const char* status) {
  std::snprintf(out->status, sizeof(out->status), "%s", status);
}

}  // namespace

extern "C" int pocketnt_cpu_gate_eval(int is_arm64, unsigned long hwcap,
                                      PocketntCpuGate* out) {
  if (!out) return 1;
  std::memset(out, 0, sizeof(*out));
  out->is_arm64 = is_arm64 ? 1 : 0;
  if (!out->is_arm64) {
    set_status(out, "n/a");
    return 2;
  }

  out->evaluated = 1;
  out->armv8_0 = 1; /* The AArch64 baseline is ARMv8.0-A. */
  out->hwcap = hwcap;
  out->fp = (hwcap & HWCAP_FP) ? 1 : 0;
  out->crc32 = (hwcap & HWCAP_CRC32) ? 1 : 0;
  if (!out->fp && !out->crc32) {
    std::snprintf(out->missing, sizeof(out->missing), "FEAT_FP,FEAT_CRC32");
  } else if (!out->fp) {
    std::snprintf(out->missing, sizeof(out->missing), "FEAT_FP");
  } else if (!out->crc32) {
    std::snprintf(out->missing, sizeof(out->missing), "FEAT_CRC32");
  }
  out->gate_ok = (out->fp && out->crc32) ? 1 : 0;
  set_status(out, out->gate_ok ? "pass" : "blocked");
  return out->gate_ok ? 0 : 1;
}

extern "C" int pocketnt_cpu_gate_query(PocketntCpuGate* out) {
#if defined(__aarch64__) && defined(__linux__)
  return pocketnt_cpu_gate_eval(1, static_cast<unsigned long>(getauxval(AT_HWCAP)), out);
#else
  return pocketnt_cpu_gate_eval(0, 0, out);
#endif
}
