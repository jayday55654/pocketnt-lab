#include "device_report.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

/* Emits one synthetic device report (index 0..5) built with the same JSON
 * builder that tests/device_probe.cpp and the app use on a device. */

namespace {

constexpr unsigned long kFp = 1UL << 0;
constexpr unsigned long kCrc32 = 1UL << 7;

std::string report_adreno_pass() {
  PocketntCpuGate cpu{};
  pocketnt_cpu_gate_eval(1, kFp | kCrc32, &cpu);
  PocketntVkCaps caps{};
  caps.status = 0;
  std::snprintf(caps.provider, sizeof(caps.provider), "system");
  std::snprintf(caps.path, sizeof(caps.path), "libvulkan.so");
  std::snprintf(caps.driver, sizeof(caps.driver), "Qualcomm Adreno (TM) 840");
  std::snprintf(caps.device, sizeof(caps.device), "Adreno (TM) 840");
  std::snprintf(caps.vendor, sizeof(caps.vendor), "qualcomm");
  std::snprintf(caps.gpu_family, sizeof(caps.gpu_family), "adreno");
  caps.vendor_id = 0x5143;
  caps.device_id = 0x44010000u;
  caps.driver_id = 1;
  caps.api_major = 1;
  caps.api_minor = 3;
  caps.api_patch = 0;
  caps.bcn = 1;
  caps.extmem_fd = 1;
  caps.dmabuf = 1;
  caps.gpl = 1;
  caps.graphics_queue = 1;
  caps.android_surface = 1;
  caps.single_process = 1;
  caps.cross_process = 1;
  caps.host_page_bytes = 16384;
  caps.requires_16k_shim = 1;
  std::snprintf(caps.fallback_reason, sizeof(caps.fallback_reason), "none");
  return pocketnt_report::build_json(
      caps, cpu, 64, 16384, 1, "PASS system 256x256 colored=13778", 0,
      "no Turnip ZIP installed", -1,
      "PASS provider=system device=\"Adreno (TM) 840\" size=1080x2400 "
      "format=37 present=fifo images=3 frame=1",
      0);
}

std::string report_swiftshader() {
  PocketntCpuGate cpu{};
  pocketnt_cpu_gate_eval(0, 0, &cpu);
  PocketntVkCaps caps{};
  caps.status = 0;
  std::snprintf(caps.provider, sizeof(caps.provider), "system");
  std::snprintf(caps.path, sizeof(caps.path), "libvulkan.so");
  std::snprintf(caps.driver, sizeof(caps.driver), "SwiftShader driver");
  std::snprintf(caps.device, sizeof(caps.device),
                "SwiftShader Device (Subzero)");
  std::snprintf(caps.vendor, sizeof(caps.vendor), "google");
  std::snprintf(caps.gpu_family, sizeof(caps.gpu_family), "swiftshader");
  caps.vendor_id = 0x1AE0;
  caps.api_major = 1;
  caps.api_minor = 3;
  caps.api_patch = 0;
  caps.bcn = 1;
  caps.graphics_queue = 1;
  caps.android_surface = 1;
  caps.single_process = 1;
  caps.software = 1;
  caps.host_page_bytes = 16384;
  caps.requires_16k_shim = 1;
  std::snprintf(caps.fallback_reason, sizeof(caps.fallback_reason),
                "swiftshader=dlopen failed");
  return pocketnt_report::build_json(
      caps, cpu, 64, 16384, 1, "PASS system 256x256 colored=13778", 0,
      "no Turnip ZIP installed", -1, nullptr, -1);
}

std::string report_arm64_blocked_no_vulkan() {
  PocketntCpuGate cpu{};
  pocketnt_cpu_gate_eval(1, kFp, &cpu);
  PocketntVkCaps caps{};
  caps.status = -1;
  std::snprintf(caps.gpu_family, sizeof(caps.gpu_family), "unknown");
  caps.host_page_bytes = 16384;
  caps.requires_16k_shim = 1;
  std::snprintf(caps.fallback_reason, sizeof(caps.fallback_reason),
                "no usable Vulkan driver");
  return pocketnt_report::build_json(caps, cpu, 64, 16384, 1,
                                     "SKIP no Vulkan backend", -1,
                                     "no Turnip ZIP installed", -1, nullptr, -1);
}

std::string report_arm64_four_k_pages_no_vulkan() {
  PocketntCpuGate cpu{};
  pocketnt_cpu_gate_eval(1, kFp | kCrc32, &cpu);
  PocketntVkCaps caps{};
  caps.status = -1;
  std::snprintf(caps.gpu_family, sizeof(caps.gpu_family), "adreno");
  caps.host_page_bytes = 4096;
  caps.requires_16k_shim = 0;
  std::snprintf(caps.fallback_reason, sizeof(caps.fallback_reason),
                "no usable Vulkan driver");
  return pocketnt_report::build_json(caps, cpu, 64, 4096, 0,
                                     "SKIP no Vulkan backend", -1,
                                     "no Turnip ZIP installed", -1, nullptr, -1);
}

std::string report_escaped_strings() {
  PocketntCpuGate cpu{};
  pocketnt_cpu_gate_eval(1, kFp | kCrc32, &cpu);
  PocketntVkCaps caps{};
  caps.status = 0;
  std::snprintf(caps.provider, sizeof(caps.provider), "custom");
  std::snprintf(caps.path, sizeof(caps.path), "/data/local/tmp/driver.so");
  std::snprintf(caps.driver, sizeof(caps.driver), "Driver \"quoted\" \\ test");
  std::snprintf(caps.device, sizeof(caps.device), "GPU\t\"name\"");
  std::snprintf(caps.vendor, sizeof(caps.vendor), "unknown");
  std::snprintf(caps.gpu_family, sizeof(caps.gpu_family), "unknown");
  caps.api_major = 1;
  caps.api_minor = 1;
  caps.api_patch = 0;
  caps.android_surface = 1;
  caps.graphics_queue = 1;
  caps.single_process = 1;
  caps.host_page_bytes = 4096;
  caps.requires_16k_shim = 0;
  std::snprintf(caps.fallback_reason, sizeof(caps.fallback_reason), "none");
  return pocketnt_report::build_json(
      caps, cpu, 64, 16384, 1, "FAIL custom 256x256 colored=0", -1,
      "turnip: bad zip \"x\"", -1,
      "FAIL vkCreateSwapchainKHR failed: VK_ERROR_OUT_OF_DATE_KHR(-1000001004)",
      -4);
}

std::string report_app_surface_skip() {
  PocketntCpuGate cpu{};
  pocketnt_cpu_gate_eval(0, 0, &cpu);
  PocketntVkCaps caps{};
  caps.status = 0;
  std::snprintf(caps.provider, sizeof(caps.provider), "system");
  std::snprintf(caps.path, sizeof(caps.path), "libvulkan.so");
  std::snprintf(caps.driver, sizeof(caps.driver), "SwiftShader driver");
  std::snprintf(caps.device, sizeof(caps.device),
                "SwiftShader Device (Subzero)");
  std::snprintf(caps.vendor, sizeof(caps.vendor), "google");
  std::snprintf(caps.gpu_family, sizeof(caps.gpu_family), "swiftshader");
  caps.vendor_id = 0x1AE0;
  caps.api_major = 1;
  caps.api_minor = 3;
  caps.api_patch = 0;
  caps.bcn = 1;
  caps.graphics_queue = 1;
  caps.android_surface = 1;
  caps.single_process = 1;
  caps.software = 1;
  caps.host_page_bytes = 16384;
  caps.requires_16k_shim = 1;
  std::snprintf(caps.fallback_reason, sizeof(caps.fallback_reason), "none");
  return pocketnt_report::build_json(
      caps, cpu, 64, 16384, 1, "SKIP app does not run offscreen triangle", -1,
      "not checked by app", -1,
      "PASS provider=system device=\"SwiftShader Device (Subzero)\" "
      "size=1080x2400 format=37 present=fifo images=4 frame=1",
      0);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: %s <0|1|2|3|4|5>\n", argv[0]);
    return 2;
  }
  const int index = std::atoi(argv[1]);
  std::string report;
  switch (index) {
    case 0: report = report_adreno_pass(); break;
    case 1: report = report_swiftshader(); break;
    case 2: report = report_arm64_blocked_no_vulkan(); break;
    case 3: report = report_arm64_four_k_pages_no_vulkan(); break;
    case 4: report = report_escaped_strings(); break;
    case 5: report = report_app_surface_skip(); break;
    default:
      std::fprintf(stderr, "invalid report index: %d\n", index);
      return 2;
  }
  std::printf("%s\n", report.c_str());
  return 0;
}
