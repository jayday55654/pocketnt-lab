#include "mem_budget.h"

#include <cstdint>
#include <cstdio>
#include <string>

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

}  // namespace

int main() {
  using pocketnt::m4::compute_ram_vram_budget;
  using pocketnt::m4::RamVramBudget;

  RamVramBudget b6 = compute_ram_vram_budget(6144, 0);
  std::printf("6GB: guest=%llu vram=%llu shader=%llu tier=%s\n",
              static_cast<unsigned long long>(b6.guest_ram_cap_mb),
              static_cast<unsigned long long>(b6.vram_cap_mb),
              static_cast<unsigned long long>(b6.shader_cache_cap_mb),
              b6.tier);
  check(b6.guest_ram_cap_mb == 2048, "6 GB guest cap");
  check(b6.vram_cap_mb == 1536, "6 GB vram cap");
  check(b6.shader_cache_cap_mb == 192, "6 GB shader cache cap");
  check(b6.tier && b6.tier[0] == 'b' && b6.tier[1] == 'u', "6 GB tier budget");

  RamVramBudget b8 = compute_ram_vram_budget(8192, 0);
  std::printf("8GB: guest=%llu vram=%llu shader=%llu tier=%s\n",
              static_cast<unsigned long long>(b8.guest_ram_cap_mb),
              static_cast<unsigned long long>(b8.vram_cap_mb),
              static_cast<unsigned long long>(b8.shader_cache_cap_mb),
              b8.tier);
  check(b8.guest_ram_cap_mb == 3072, "8 GB guest cap");
  check(b8.vram_cap_mb == 2048, "8 GB vram cap");
  check(b8.shader_cache_cap_mb == 256, "8 GB shader cache cap");
  check(std::string(b8.tier) == "budget", "8 GB tier budget");

  RamVramBudget b12 = compute_ram_vram_budget(12288, 0);
  std::printf("12GB: guest=%llu vram=%llu shader=%llu tier=%s\n",
              static_cast<unsigned long long>(b12.guest_ram_cap_mb),
              static_cast<unsigned long long>(b12.vram_cap_mb),
              static_cast<unsigned long long>(b12.shader_cache_cap_mb),
              b12.tier);
  check(b12.guest_ram_cap_mb == 5120, "12 GB guest cap");
  check(b12.vram_cap_mb == 3072, "12 GB vram cap");
  check(b12.shader_cache_cap_mb == 384, "12 GB shader cache cap");
  check(std::string(b12.tier) == "mid", "12 GB tier mid");

  RamVramBudget b16 = compute_ram_vram_budget(16384, 0);
  std::printf("16GB: guest=%llu vram=%llu shader=%llu tier=%s\n",
              static_cast<unsigned long long>(b16.guest_ram_cap_mb),
              static_cast<unsigned long long>(b16.vram_cap_mb),
              static_cast<unsigned long long>(b16.shader_cache_cap_mb),
              b16.tier);
  check(b16.guest_ram_cap_mb == 7168, "16 GB guest cap");
  check(b16.vram_cap_mb == 4096, "16 GB vram cap");
  check(b16.shader_cache_cap_mb == 512, "16 GB shader cache cap");
  check(std::string(b16.tier) == "flagship", "16 GB tier flagship");

  RamVramBudget b24 = compute_ram_vram_budget(24576, 0);
  check(b24.guest_ram_cap_mb == 8192, "24 GB guest cap capped at 8192");
  check(b24.vram_cap_mb == 4096, "24 GB vram cap capped at 4096");
  check(b24.shader_cache_cap_mb == 512, "24 GB shader cache cap capped");

  // Low available RAM reduces the caps.
  RamVramBudget low = compute_ram_vram_budget(8192, 3072);
  std::printf("8GB av=3072: guest=%llu vram=%llu shader=%llu\n",
              static_cast<unsigned long long>(low.guest_ram_cap_mb),
              static_cast<unsigned long long>(low.vram_cap_mb),
              static_cast<unsigned long long>(low.shader_cache_cap_mb));
  check(low.guest_ram_cap_mb == 2304, "low available guest cap");
  check(low.vram_cap_mb == 768, "low available vram cap");
  check(low.shader_cache_cap_mb == 128, "low available shader cache floor");
  check(low.total_ram_mb == 8192 && low.available_ram_mb == 3072,
        "budget echoes inputs");

  // Small/unknown devices use the conservative floor.
  RamVramBudget tiny = compute_ram_vram_budget(2048, 0);
  check(tiny.guest_ram_cap_mb == 1536 && tiny.vram_cap_mb == 768 &&
            tiny.shader_cache_cap_mb == 128,
        "small device floor");

  // Monotonic non-decreasing caps from 4 GB to 24 GB.
  uint64_t prev_guest = 0;
  uint64_t prev_vram = 0;
  bool monotonic = true;
  for (uint64_t gb = 4; gb <= 24; ++gb) {
    RamVramBudget b = compute_ram_vram_budget(gb * 1024, 0);
    if (b.guest_ram_cap_mb < prev_guest || b.vram_cap_mb < prev_vram) {
      monotonic = false;
    }
    if (b.shader_cache_cap_mb < 128 || b.shader_cache_cap_mb > 512) {
      monotonic = false;
    }
    if (b.guest_ram_cap_mb > b.total_ram_mb ||
        b.vram_cap_mb > b.total_ram_mb) {
      monotonic = false;
    }
    prev_guest = b.guest_ram_cap_mb;
    prev_vram = b.vram_cap_mb;
  }
  check(monotonic, "caps are monotonic and bounded 4-24 GB");

  if (failures != 0) {
    std::fprintf(stderr, "mem_budget_check failed: %d of %d checks\n",
                 failures, checks);
    return 1;
  }
  std::printf("mem_budget_check ok: %d checks\n", checks);
  return 0;
}
