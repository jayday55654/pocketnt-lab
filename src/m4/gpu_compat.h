#pragma once
#include <cstddef>
#include <cstdint>

#include "bcn_decode.h"
#include "mem_budget.h"

namespace pocketnt::m4 {

/* Portable GPU / compatibility metadata for 32-bit DxDiag-style reporting.
 * This module has no Vulkan dependency: callers fill GpuCompatInput from the
 * live capability probe. It wires the software BC1-BC7 decoder and the
 * RAM/VRAM budget helper into the fallback policy. */

enum GpuCompatFlag : uint32_t {
  kGpuCompatOlderVulkanFallback = 1u << 0,
  kGpuCompatSoftwareBcn = 1u << 1,
  kGpuCompat256Color = 1u << 2,
  kGpuCompatD3D8 = 1u << 3,
  kGpuCompatD3D9 = 1u << 4,
  kGpuCompatZeroCopyPresent = 1u << 5,
  kGpuCompatD3D9FramePacing = 1u << 6,
};

struct GpuCompatInput {
  const char* adapter_name = nullptr;
  const char* vendor = nullptr;
  const char* driver = nullptr;
  const char* gpu_family = nullptr;
  uint32_t vendor_id = 0;
  uint32_t device_id = 0;
  uint32_t driver_id = 0;
  uint32_t api_major = 0;
  uint32_t api_minor = 0;
  int bcn_native = 0;
  int vulkan_ready = 0;
  int android_surface = 0;
  int extmem_fd = 0;
  int dmabuf = 0;
  int software = 0;
  uint64_t total_ram_mb = 0;
  uint64_t available_ram_mb = 0;
};

struct GpuCompatInfo {
  char adapter_name[96];
  char vendor[32];
  char driver[96];
  uint32_t vendor_id;
  uint32_t device_id;
  uint32_t driver_id;
  uint64_t vram_tier_mb;
  /* 32-bit / DxDiag-style display memory (clamped to 4095 MB). */
  uint32_t dxdiag_display_memory_mb;
  RamVramBudget memory_budget;
  uint32_t compat_flags;
  int older_vulkan_fallback;
  int needs_software_bcn;
  int compat_256_color;
  int compat_d3d8;
  int compat_d3d9;
  int zero_copy_present;
  int d3d9_frame_pacing_fps; /* 0 when no Vulkan path, else 30 or 60 */
  /* Bit i is set when BCn format enum value i is decodable (software
   * fallback covers BC1..BC7, including Mali/non-BCn GPUs). */
  uint32_t supported_bcn_mask;
  char summary[256];
};

GpuCompatInfo evaluate_gpu_compat(const GpuCompatInput& input);

/* Software BC1-BC7 block decode wired through the compatibility policy.
 * Reserved/unsupported formats return false without touching output. */
bool gpu_compat_decode_bcn(const GpuCompatInfo& info, BcnFormat format,
                           const uint8_t* block, uint8_t* rgba_out);

}  // namespace pocketnt::m4
