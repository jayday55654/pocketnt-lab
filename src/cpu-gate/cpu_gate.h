#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Runtime CPU feature gate for the x86_64 translator path (Milestone 3).
 * FEX-Emu needs ARMv8.0-A with FEAT_FP and FEAT_CRC32 (upstream Readme.md:12).
 * The gate is independent of FEX. This build has no translator code yet. */
typedef struct PocketntCpuGate {
  int is_arm64;        /* 1 when the running ABI is arm64 */
  int evaluated;       /* 1 when AT_HWCAP was read (arm64 runtime) */
  int armv8_0;         /* 1 when the AArch64 ARMv8.0-A baseline applies */
  int fp;              /* FEAT_FP (HWCAP_FP) */
  int crc32;           /* FEAT_CRC32 (HWCAP_CRC32) */
  int gate_ok;         /* 1 only when is_arm64 && fp && crc32 */
  unsigned long hwcap; /* AT_HWCAP value; 0 when not arm64 */
  char status[16];     /* "pass", "blocked", or "n/a" */
  char missing[48];    /* "", "FEAT_FP", "FEAT_CRC32", or "FEAT_FP,FEAT_CRC32" */
} PocketntCpuGate;

/* Pure decision function (used at runtime and by host tests).
 * Returns 0 = pass, 1 = blocked on arm64, 2 = not applicable (not arm64). */
int pocketnt_cpu_gate_eval(int is_arm64, unsigned long hwcap, PocketntCpuGate* out);

/* Runtime query. Reads AT_HWCAP with getauxval() on arm64 Linux/Android.
 * Non-arm64 builds return "n/a" and never report pass. */
int pocketnt_cpu_gate_query(PocketntCpuGate* out);

#ifdef __cplusplus
}
#endif
