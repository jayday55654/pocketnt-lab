#include "bcn_decode.h"
#include "gpu_compat.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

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
void put16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xff);
  p[1] = static_cast<uint8_t>(v >> 8);
}
bool contains(const char* hay, const char* needle) {
  return hay && needle && std::strstr(hay, needle) != nullptr;
}
}  // namespace

int main() {
  using namespace pocketnt::m4;

  // Flagship: 16 GB RAM, unknown available => 4096 MB VRAM tier. 32-bit
  // DxDiag-style display memory clamps to 4095 MB.
  GpuCompatInput flagship{};
  flagship.adapter_name = "Adreno (TM) 830";
  flagship.vendor = "Qualcomm";
  flagship.driver = "Vulkan 1.3.128";
  flagship.gpu_family = "adreno";
  flagship.vendor_id = 0x5143;
  flagship.device_id = 0x43020500;
  flagship.driver_id = 0x00010001;
  flagship.api_major = 1;
  flagship.api_minor = 3;
  flagship.bcn_native = 1;
  flagship.vulkan_ready = 1;
  flagship.android_surface = 1;
  flagship.dmabuf = 1;
  flagship.total_ram_mb = 16384;
  flagship.available_ram_mb = 0;
  GpuCompatInfo hi = evaluate_gpu_compat(flagship);
  check(std::strcmp(hi.adapter_name, "Adreno (TM) 830") == 0,
        "flagship adapter name");
  check(std::strcmp(hi.vendor, "Qualcomm") == 0, "flagship vendor");
  check(std::strcmp(hi.driver, "Vulkan 1.3.128") == 0, "flagship driver");
  check(hi.vendor_id == 0x5143 && hi.device_id == 0x43020500 &&
            hi.driver_id == 0x00010001,
        "flagship ids");
  check(hi.vram_tier_mb == 4096, "flagship vram tier 4096");
  check(hi.dxdiag_display_memory_mb == 4095,
        "flagship dxdiag 32-bit clamp 4095");
  check(std::strcmp(hi.memory_budget.tier, "flagship") == 0,
        "flagship budget tier");
  check(hi.older_vulkan_fallback == 0, "flagship no older-vulkan fallback");
  check(hi.needs_software_bcn == 0, "flagship native BCn");
  check(hi.compat_256_color == 0, "flagship no 256-color compat");
  check(hi.compat_d3d8 == 1 && hi.compat_d3d9 == 1,
        "flagship D3D8/D3D9 compat on Vulkan");
  check(hi.zero_copy_present == 1, "flagship zero-copy present");
  check(hi.d3d9_frame_pacing_fps == 60, "flagship D3D9 60 fps pacing");
  check(hi.supported_bcn_mask == 0x7f, "BC1-BC7 supported mask");
  check((hi.compat_flags & kGpuCompatD3D8) &&
            (hi.compat_flags & kGpuCompatD3D9) &&
            (hi.compat_flags & kGpuCompatZeroCopyPresent) &&
            (hi.compat_flags & kGpuCompatD3D9FramePacing) &&
            !(hi.compat_flags & kGpuCompatOlderVulkanFallback) &&
            !(hi.compat_flags & kGpuCompatSoftwareBcn) &&
            !(hi.compat_flags & kGpuCompat256Color),
        "flagship compat flag bits");
  check(contains(hi.summary, "ADAPTER=Adreno (TM) 830") &&
            contains(hi.summary, "VENDOR=Qualcomm") &&
            contains(hi.summary, "VRAM=4096MB") &&
            contains(hi.summary, "DXDIAG=4095MB") &&
            contains(hi.summary, "BCN=HARDWARE") &&
            contains(hi.summary, "D3D9=60FPS") &&
            contains(hi.summary, "ZC=YES"),
        "flagship summary metadata");

  // Mid-range Mali: older Vulkan 1.1, no native BCn, 6 GB RAM and 2 GB
  // available => budget helper caps VRAM at 512 MB.
  GpuCompatInput mali{};
  mali.adapter_name = "Mali-G52";
  mali.vendor = "ARM";
  mali.driver = "Vulkan 1.1.0";
  mali.gpu_family = "mali";
  mali.api_major = 1;
  mali.api_minor = 1;
  mali.bcn_native = 0;
  mali.vulkan_ready = 1;
  mali.android_surface = 1;
  mali.total_ram_mb = 6144;
  mali.available_ram_mb = 2048;
  GpuCompatInfo lo = evaluate_gpu_compat(mali);
  check(lo.vram_tier_mb == 512, "mali budget helper vram 512");
  check(lo.dxdiag_display_memory_mb == 512, "mali dxdiag 512");
  check(lo.older_vulkan_fallback == 1, "mali older Vulkan fallback");
  check(lo.needs_software_bcn == 1, "mali software BCn fallback");
  check(lo.compat_256_color == 1, "mali 256-color compat");
  check(lo.compat_d3d8 == 1 && lo.compat_d3d9 == 1,
        "mali D3D8/D3D9 compat");
  check(lo.zero_copy_present == 0, "mali no zero-copy present");
  check(lo.d3d9_frame_pacing_fps == 30, "mali D3D9 30 fps pacing");
  check((lo.compat_flags & kGpuCompatOlderVulkanFallback) &&
            (lo.compat_flags & kGpuCompatSoftwareBcn) &&
            (lo.compat_flags & kGpuCompat256Color) &&
            (lo.compat_flags & kGpuCompatD3D8) &&
            (lo.compat_flags & kGpuCompatD3D9) &&
            (lo.compat_flags & kGpuCompatD3D9FramePacing) &&
            !(lo.compat_flags & kGpuCompatZeroCopyPresent),
        "mali compat flag bits");
  check(contains(lo.summary, "TIER=budget") &&
            contains(lo.summary, "BCN=SOFTWARE") &&
            contains(lo.summary, "D3D9=30FPS") &&
            contains(lo.summary, "ZC=NO"),
        "mali summary metadata");

  // Software SwiftShader path: no Vulkan ready => no D3D mapping or pacing.
  GpuCompatInput sw{};
  sw.adapter_name = "SwiftShader Device";
  sw.vendor = "Google";
  sw.driver = "SwiftShader";
  sw.gpu_family = "swiftshader";
  sw.api_major = 1;
  sw.api_minor = 0;
  sw.software = 1;
  sw.vulkan_ready = 0;
  sw.total_ram_mb = 4096;
  GpuCompatInfo soft = evaluate_gpu_compat(sw);
  check(soft.older_vulkan_fallback == 1, "swiftshader older fallback");
  check(soft.needs_software_bcn == 1, "swiftshader software BCn");
  check(soft.compat_256_color == 1, "swiftshader 256-color");
  check(soft.compat_d3d8 == 0 && soft.compat_d3d9 == 0,
        "swiftshader no D3D without Vulkan");
  check(soft.d3d9_frame_pacing_fps == 0, "swiftshader no frame pacing");
  check(soft.zero_copy_present == 0, "swiftshader no zero-copy");
  check((soft.compat_flags & kGpuCompatD3D9FramePacing) == 0,
        "swiftshader no pacing flag");

  // Missing metadata falls back to safe strings, never null or faked.
  GpuCompatInput empty{};
  empty.total_ram_mb = 12288;
  empty.api_major = 1;
  empty.api_minor = 3;
  empty.vulkan_ready = 1;
  GpuCompatInfo unk = evaluate_gpu_compat(empty);
  check(std::strcmp(unk.adapter_name, "unknown") == 0 &&
            std::strcmp(unk.vendor, "unknown") == 0 &&
            std::strcmp(unk.driver, "unknown") == 0,
        "missing metadata unknown strings");
  check(unk.vram_tier_mb == 3072 && unk.dxdiag_display_memory_mb == 3072,
        "12 GB vram tier 3072");
  check(unk.older_vulkan_fallback == 0 && unk.needs_software_bcn == 1,
        "non-BCn software fallback without older Vulkan");
  check(unk.compat_256_color == 0, "12 GB no 256-color");
  check(unk.compat_d3d8 == 1 && unk.compat_d3d9 == 1,
        "Vulkan ready enables D3D compat");
  check(unk.d3d9_frame_pacing_fps == 60, "12 GB D3D9 60 fps pacing");
  GpuCompatInput no_vk{};
  no_vk.total_ram_mb = 12288;
  GpuCompatInfo no_vk_info = evaluate_gpu_compat(no_vk);
  check(no_vk_info.compat_d3d8 == 0 && no_vk_info.compat_d3d9 == 0 &&
            no_vk_info.d3d9_frame_pacing_fps == 0,
        "no vulkan_ready no D3D or pacing");

  // BC1 red block decoded through the GPU compatibility policy.
  uint8_t bc1[8] = {};
  put16(bc1, 0xF800);
  put16(bc1 + 2, 0x001F);
  const uint8_t repeat[4] = {0xE4, 0xE4, 0xE4, 0xE4};
  std::memcpy(bc1 + 4, repeat, 4);
  uint8_t rgba[16 * 4] = {};
  check(gpu_compat_decode_bcn(lo, BcnFormat::BC1, bc1, rgba),
        "mali policy BC1 software decode");
  check(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255,
        "mali policy BC1 red pixel");
  check(gpu_compat_decode_bcn(hi, BcnFormat::BC1, bc1, rgba),
        "native policy BC1 fallback decode");
  // Every BC1..BC7 format is accepted through the policy and produces bytes.
  const BcnFormat kFormats[] = {
      BcnFormat::BC1, BcnFormat::BC2, BcnFormat::BC3, BcnFormat::BC4,
      BcnFormat::BC5, BcnFormat::BC6H, BcnFormat::BC7};
  uint8_t block[16] = {};
  for (BcnFormat f : kFormats) {
    std::memset(rgba, 0xAB, sizeof(rgba));
    bool ok = gpu_compat_decode_bcn(lo, f, block, rgba);
    check(ok, "policy decodes BCn format");
  }
  check(lo.supported_bcn_mask == 0x7f && bcn_supported(BcnFormat::BC7),
        "policy mask covers BC1-BC7");

  // Unsupported format index is rejected without touching output.
  std::memset(rgba, 0x5A, 16);
  uint8_t before[16];
  std::memcpy(before, rgba, 16);
  check(!gpu_compat_decode_bcn(lo, static_cast<BcnFormat>(7), block, rgba),
        "unsupported BCn format rejected");
  check(std::memcmp(before, rgba, 16) == 0,
        "unsupported BCn format leaves output untouched");
  check(!gpu_compat_decode_bcn(lo, BcnFormat::BC7, nullptr, rgba),
        "null block rejected");

  std::printf("gpu_compat_check: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
