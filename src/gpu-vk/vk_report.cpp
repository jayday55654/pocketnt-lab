#include "vk_caps.h"

#include "cpu_gate.h"
#include "../../tests/device_report.hpp"

#include <cstdio>
#include <cstring>
#include <string>

extern "C" int pocketnt_report_json(char* out, int cap,
                                    const PocketntVkCaps* caps,
                                    const struct PocketntCpuGate* cpu,
                                    int abi_bits, unsigned long elf_load_align,
                                    int elf16k, const char* triangle_report,
                                    int triangle_rc, const char* turnip_report,
                                    int turnip_rc, const char* surface_report,
                                    int surface_rc) {
  if (!out || cap <= 0 || !caps || !cpu || abi_bits <= 0) return -2;
  std::string json = pocketnt_report::build_json(
      *caps, *cpu, abi_bits, elf_load_align, elf16k, triangle_report,
      triangle_rc, turnip_report, turnip_rc, surface_report, surface_rc);
  if (json.size() + 1 > static_cast<size_t>(cap)) {
    out[0] = '\0';
    return -3;
  }
  std::memcpy(out, json.c_str(), json.size() + 1);
  return static_cast<int>(json.size());
}
