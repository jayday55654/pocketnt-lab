#pragma once
#include <cstdint>

namespace pocketnt::m4 {

/* Shared RAM / VRAM budget heuristic for the future DXVK/M3 runtime. It gives
 * memory caps that scale from 6-8 GB budget phones to 12-16 GB flagships. It
 * does not allocate memory and does not require Wine. */
struct RamVramBudget {
  uint64_t total_ram_mb;
  uint64_t available_ram_mb;
  uint64_t guest_ram_cap_mb;    /* cap for guest/Windows working set */
  uint64_t vram_cap_mb;         /* cap for shared GPU memory (textures etc.) */
  uint64_t shader_cache_cap_mb; /* cap for the persistent shader cache */
  const char* tier;             /* budget, mid, high, flagship */
};

/* Heuristic:
 *   guest  = clamp(round256((total - 2048) / 2), 1536, 8192) MB
 *   vram   = clamp(round256(total / 4), 768, 4096) MB
 *   shader = clamp(vram / 8, 128, 512) MB
 * When available_ram_mb > 0, guest is also capped at max(1024,
 * round256(available * 3 / 4)) and vram at max(512, round256(available / 4)).
 * Totals below 4096 MB use the conservative floor (1536 / 768 / 128). */
RamVramBudget compute_ram_vram_budget(uint64_t total_ram_mb,
                                      uint64_t available_ram_mb);

}  // namespace pocketnt::m4
