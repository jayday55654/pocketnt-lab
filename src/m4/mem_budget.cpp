#include "mem_budget.h"

namespace pocketnt::m4 {
namespace {

uint64_t round_down_256(uint64_t value) { return (value / 256) * 256; }

uint64_t clamp_u64(uint64_t value, uint64_t low, uint64_t high) {
  if (value < low) return low;
  if (value > high) return high;
  return value;
}

}  // namespace

RamVramBudget compute_ram_vram_budget(uint64_t total_ram_mb,
                                      uint64_t available_ram_mb) {
  RamVramBudget budget{};
  budget.total_ram_mb = total_ram_mb;
  if (available_ram_mb > total_ram_mb && total_ram_mb > 0) {
    available_ram_mb = total_ram_mb;
  }
  budget.available_ram_mb = available_ram_mb;
  if (total_ram_mb < 4096) {
    budget.guest_ram_cap_mb = 1536;
    budget.vram_cap_mb = 768;
    budget.shader_cache_cap_mb = 128;
    budget.tier = "budget";
    return budget;
  }
  uint64_t guest = round_down_256((total_ram_mb - 2048) / 2);
  guest = clamp_u64(guest, 1536, 8192);
  uint64_t vram = clamp_u64(round_down_256(total_ram_mb / 4), 768, 4096);
  if (available_ram_mb > 0) {
    uint64_t guest_avail =
        clamp_u64(round_down_256((available_ram_mb * 3) / 4), 1024, 8192);
    uint64_t vram_avail =
        clamp_u64(round_down_256(available_ram_mb / 4), 512, 4096);
    if (guest_avail < guest) guest = guest_avail;
    if (vram_avail < vram) vram = vram_avail;
  }
  budget.guest_ram_cap_mb = guest;
  budget.vram_cap_mb = vram;
  budget.shader_cache_cap_mb = clamp_u64(vram / 8, 128, 512);
  if (total_ram_mb <= 8192) {
    budget.tier = "budget";
  } else if (total_ram_mb <= 12288) {
    budget.tier = "mid";
  } else if (total_ram_mb < 16384) {
    budget.tier = "high";
  } else {
    budget.tier = "flagship";
  }
  return budget;
}

}  // namespace pocketnt::m4
