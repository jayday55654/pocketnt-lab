#include "gpu_compat.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace pocketnt::m4 {
namespace {

void copy_field(char* dst, size_t cap, const char* src, const char* fallback) {
  if (!dst || cap == 0) return;
  const char* text = (src && src[0]) ? src : fallback;
  std::snprintf(dst, cap, "%s", text ? text : "");
}

std::string lower_ascii(const char* text) {
  std::string out = text ? text : "";
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

}  // namespace

GpuCompatInfo evaluate_gpu_compat(const GpuCompatInput& in) {
  GpuCompatInfo out{};
  copy_field(out.adapter_name, sizeof(out.adapter_name), in.adapter_name,
             "unknown");
  copy_field(out.vendor, sizeof(out.vendor), in.vendor, "unknown");
  copy_field(out.driver, sizeof(out.driver), in.driver, "unknown");
  out.vendor_id = in.vendor_id;
  out.device_id = in.device_id;
  out.driver_id = in.driver_id;

  out.memory_budget = compute_ram_vram_budget(in.total_ram_mb,
                                              in.available_ram_mb);
  out.vram_tier_mb = out.memory_budget.vram_cap_mb;
  uint64_t reported = out.vram_tier_mb;
  if (reported > 4095) reported = 4095;
  out.dxdiag_display_memory_mb = static_cast<uint32_t>(reported);

  std::string family = lower_ascii(in.gpu_family);
  bool older_vk = !(in.api_major > 1 ||
                    (in.api_major == 1 && in.api_minor >= 2));
  older_vk = older_vk || in.software != 0 || family == "swiftshader";
  out.older_vulkan_fallback = older_vk ? 1 : 0;

  bool non_bcn = in.bcn_native == 0 || in.software != 0 ||
                 family == "mali" || family == "swiftshader";
  out.needs_software_bcn = non_bcn ? 1 : 0;
  out.supported_bcn_mask = 0x7fu; /* BC1..BC7 via software fallback */

  out.compat_256_color =
      (out.vram_tier_mb <= 1536 || in.software != 0 || older_vk) ? 1 : 0;
  out.compat_d3d8 = in.vulkan_ready ? 1 : 0;
  out.compat_d3d9 = in.vulkan_ready ? 1 : 0;

  out.zero_copy_present =
      (in.vulkan_ready && in.android_surface &&
       (in.dmabuf != 0 || in.extmem_fd != 0) && in.software == 0)
          ? 1
          : 0;

  int pacing = 0;
  if (in.vulkan_ready) {
    pacing = (out.vram_tier_mb <= 1536 || older_vk) ? 30 : 60;
  }
  out.d3d9_frame_pacing_fps = pacing;

  uint32_t flags = 0;
  if (out.older_vulkan_fallback) flags |= kGpuCompatOlderVulkanFallback;
  if (out.needs_software_bcn) flags |= kGpuCompatSoftwareBcn;
  if (out.compat_256_color) flags |= kGpuCompat256Color;
  if (out.compat_d3d8) flags |= kGpuCompatD3D8;
  if (out.compat_d3d9) flags |= kGpuCompatD3D9;
  if (out.zero_copy_present) flags |= kGpuCompatZeroCopyPresent;
  if (out.d3d9_frame_pacing_fps > 0) flags |= kGpuCompatD3D9FramePacing;
  out.compat_flags = flags;

  std::snprintf(out.summary, sizeof(out.summary),
                "ADAPTER=%s VENDOR=%s DRIVER=%s VRAM=%lluMB DXDIAG=%uMB "
                "TIER=%s BCN=%s FLAGS=0X%X D3D9=%dFPS ZC=%s",
                out.adapter_name, out.vendor, out.driver,
                static_cast<unsigned long long>(out.vram_tier_mb),
                out.dxdiag_display_memory_mb,
                out.memory_budget.tier ? out.memory_budget.tier : "unknown",
                out.needs_software_bcn ? "SOFTWARE" : "HARDWARE",
                out.compat_flags, out.d3d9_frame_pacing_fps,
                out.zero_copy_present ? "YES" : "NO");
  return out;
}

bool gpu_compat_decode_bcn(const GpuCompatInfo& info, BcnFormat format,
                           const uint8_t* block, uint8_t* rgba_out) {
  int idx = static_cast<int>(format);
  if (idx < 0 || idx > 6) return false;
  if ((info.supported_bcn_mask & (1u << idx)) == 0) return false;
  return bcn_decode_block(format, block, rgba_out);
}

}  // namespace pocketnt::m4
