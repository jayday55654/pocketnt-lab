#include "cpu_gate.h"

#include <cstdio>
#include <cstring>

namespace {

constexpr unsigned long kFp = 1UL << 0;
constexpr unsigned long kAsimd = 1UL << 1;
constexpr unsigned long kCrc32 = 1UL << 7;
constexpr unsigned long kOther = 1UL << 20;

int failures = 0;

void check(bool ok, const char* name) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

bool str_eq(const char* a, const char* b) {
  return std::strcmp(a, b) == 0;
}

}  // namespace

int main() {
  PocketntCpuGate g{};

  int rc = pocketnt_cpu_gate_eval(1, kFp | kCrc32 | kAsimd | kOther, &g);
  std::printf("arm64_fp_crc32: rc=%d status=%s gate_ok=%d hwcap=0x%lx missing=\"%s\"\n",
              rc, g.status, g.gate_ok, g.hwcap, g.missing);
  check(rc == 0, "arm64 with FEAT_FP and FEAT_CRC32 returns pass");
  check(g.is_arm64 == 1 && g.evaluated == 1 && g.armv8_0 == 1, "arm64 sets baseline flags");
  check(g.fp == 1 && g.crc32 == 1 && g.gate_ok == 1, "arm64 bits parsed");
  check(str_eq(g.status, "pass") && str_eq(g.missing, ""), "pass status and empty missing");
  check(g.hwcap == (kFp | kCrc32 | kAsimd | kOther), "hwcap recorded");

  rc = pocketnt_cpu_gate_eval(1, kFp | kAsimd, &g);
  std::printf("arm64_no_crc32: rc=%d status=%s gate_ok=%d missing=\"%s\"\n",
              rc, g.status, g.gate_ok, g.missing);
  check(rc == 1 && g.gate_ok == 0 && g.fp == 1 && g.crc32 == 0, "missing FEAT_CRC32 blocks");
  check(str_eq(g.status, "blocked") && str_eq(g.missing, "FEAT_CRC32"), "CRC32 missing text");

  rc = pocketnt_cpu_gate_eval(1, kCrc32, &g);
  std::printf("arm64_no_fp: rc=%d status=%s gate_ok=%d missing=\"%s\"\n",
              rc, g.status, g.gate_ok, g.missing);
  check(rc == 1 && g.gate_ok == 0 && g.fp == 0 && g.crc32 == 1, "missing FEAT_FP blocks");
  check(str_eq(g.status, "blocked") && str_eq(g.missing, "FEAT_FP"), "FP missing text");

  rc = pocketnt_cpu_gate_eval(1, 0, &g);
  std::printf("arm64_no_bits: rc=%d status=%s gate_ok=%d missing=\"%s\"\n",
              rc, g.status, g.gate_ok, g.missing);
  check(rc == 1 && g.gate_ok == 0, "empty hwcap blocks");
  check(str_eq(g.status, "blocked") && str_eq(g.missing, "FEAT_FP,FEAT_CRC32"),
        "both missing text");

  rc = pocketnt_cpu_gate_eval(1, kOther, &g);
  check(rc == 1 && g.gate_ok == 0 && str_eq(g.missing, "FEAT_FP,FEAT_CRC32"),
        "other hwcap bits do not satisfy the gate");

  rc = pocketnt_cpu_gate_eval(0, kFp | kCrc32, &g);
  std::printf("not_arm64: rc=%d status=%s gate_ok=%d evaluated=%d missing=\"%s\"\n",
              rc, g.status, g.gate_ok, g.evaluated, g.missing);
  check(rc == 2 && g.is_arm64 == 0 && g.evaluated == 0 && g.gate_ok == 0,
        "non-arm64 is never pass");
  check(str_eq(g.status, "n/a") && str_eq(g.missing, ""), "non-arm64 status is n/a");
  check(g.hwcap == 0, "non-arm64 hwcap is zero");

  PocketntCpuGate q{};
  int qrc = pocketnt_cpu_gate_query(&q);
  std::printf("runtime_query: rc=%d status=%s gate_ok=%d evaluated=%d hwcap=0x%lx "
              "fp=%d crc32=%d missing=\"%s\"\n",
              qrc, q.status, q.gate_ok, q.evaluated, q.hwcap, q.fp, q.crc32, q.missing);
#if defined(__aarch64__) && defined(__linux__)
  check(q.is_arm64 == 1 && q.evaluated == 1, "runtime query evaluates AT_HWCAP on arm64");
  check(qrc == (q.gate_ok ? 0 : 1), "runtime query return code matches result");
#else
  check(q.is_arm64 == 0 && q.evaluated == 0 && q.gate_ok == 0 && qrc == 2,
        "runtime query on non-arm64 is n/a");
  check(str_eq(q.status, "n/a"), "runtime query on non-arm64 reports n/a");
#endif

  if (failures != 0) {
    std::fprintf(stderr, "cpu_gate_check failed: %d checks\n", failures);
    return 1;
  }
  std::printf("cpu_gate_check ok\n");
  return 0;
}
