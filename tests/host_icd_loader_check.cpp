#include "vk_caps.h"
#include "vk_icd_loader.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace pocketnt::vk;

static bool touch_file(const std::string& path) {
  std::ofstream f(path);
  f << "stub";
  return f.good();
}

static bool is_order(const CandidateList& list, const char* const* want, int count) {
  if (list.count != count) return false;
  for (int i = 0; i < count; ++i) {
    if (std::strcmp(list.items[i].provider, want[i]) != 0) return false;
  }
  return true;
}

int main() {
  char tmpl[] = "/tmp/pocketnt-icd-XXXXXX";
  char* dir = mkdtemp(tmpl);
  if (!dir) {
    std::fprintf(stderr, "mkdtemp failed\n");
    return 1;
  }
  const char* names[] = {"vulkan.adreno.so", "vulkan.mali.so", "vulkan.xclipse.so",
                         "vulkan.pvr.so", "vulkan.ranchu.so", "vulkan.foo.so",
                         "libvulkan_freedreno.so", "notvulkan.so"};
  for (const char* name : names) {
    if (!touch_file(std::string(dir) + "/" + name)) {
      std::fprintf(stderr, "cannot create fixture %s\n", name);
      return 1;
    }
  }
  const char* dirs[] = {dir};
  int fail = 0;

  /* Legacy scan helper keeps its documented slot order. */
  CandidateList legacy;
  build_candidates(dirs, 1, nullptr, Provider::Auto, &legacy);
  const char* legacy_order[] = {"adreno", "adreno", "panvk", "xclipse",
                                "powervr", "swiftshader", "vendor", "system"};
  if (!is_order(legacy, legacy_order, 8) || !legacy.items[7].system_loader) {
    std::fprintf(stderr, "FAIL legacy auto order count=%d\n", legacy.count);
    fail = 1;
  }

  /* Unknown GPU defaults to system Vulkan first; PanVK is never auto. */
  CandidateList unknown;
  build_device_candidates(GpuFamily::Unknown, Provider::Auto, dirs, 1, nullptr,
                          nullptr, &unknown);
  const char* system_first[] = {"system", "adreno", "adreno", "xclipse",
                                "powervr", "swiftshader", "vendor"};
  if (!is_order(unknown, system_first, 7) || !unknown.items[0].system_loader) {
    std::fprintf(stderr, "FAIL unknown auto count=%d first=%s\n", unknown.count,
                 unknown.count ? unknown.items[0].provider : "<none>");
    fail = 1;
  }
  if (std::string(unknown.items[1].path) > std::string(unknown.items[2].path)) {
    std::fprintf(stderr, "FAIL adreno candidates not sorted\n");
    fail = 1;
  }

  /* Mali defaults to system Vulkan; PanVK needs explicit opt-in. */
  CandidateList mali;
  build_device_candidates(GpuFamily::Mali, Provider::Auto, dirs, 1, nullptr,
                          nullptr, &mali);
  if (mali.count != 7 || std::strcmp(mali.items[0].provider, "system") != 0) {
    std::fprintf(stderr, "FAIL mali auto count=%d\n", mali.count);
    fail = 1;
  }
  for (int i = 0; i < mali.count; ++i) {
    if (std::strcmp(mali.items[i].provider, "panvk") == 0) {
      std::fprintf(stderr, "FAIL panvk must not be auto-selected on mali\n");
      fail = 1;
    }
  }

  /* Emulator SwiftShader keeps the SwiftShader HAL before system loader. */
  CandidateList sw;
  build_device_candidates(GpuFamily::SwiftShader, Provider::Auto, dirs, 1,
                          nullptr, nullptr, &sw);
  const char* sw_order[] = {"swiftshader", "system"};
  if (!is_order(sw, sw_order, 2)) {
    std::fprintf(stderr, "FAIL swiftshader auto count=%d\n", sw.count);
    fail = 1;
  }

  /* Adreno: optional Turnip first, then system Vulkan. */
  Candidate turnip{};
  std::snprintf(turnip.provider, sizeof(turnip.provider), "turnip");
  std::snprintf(turnip.path, sizeof(turnip.path), "/data/user/0/app/files/turnip/driver/");
  std::snprintf(turnip.driver_name, sizeof(turnip.driver_name), "libvulkan_freedreno.so");
  turnip.turnip = true;
  turnip.user_supplied = true;
  CandidateList adreno;
  build_device_candidates(GpuFamily::Adreno, Provider::Auto, dirs, 1, nullptr,
                          &turnip, &adreno);
  const char* adreno_order[] = {"turnip", "system", "adreno", "adreno", "xclipse",
                                "powervr", "swiftshader", "vendor"};
  if (!is_order(adreno, adreno_order, 8) ||
      std::strcmp(adreno.items[0].driver_name, "libvulkan_freedreno.so") != 0) {
    std::fprintf(stderr, "FAIL adreno turnip order count=%d\n", adreno.count);
    fail = 1;
  }

  CandidateList adreno_no_turnip;
  build_device_candidates(GpuFamily::Adreno, Provider::Auto, dirs, 1, nullptr,
                          nullptr, &adreno_no_turnip);
  const char* adreno_plain[] = {"system", "adreno", "adreno", "xclipse",
                                "powervr", "swiftshader", "vendor"};
  if (!is_order(adreno_no_turnip, adreno_plain, 7)) {
    std::fprintf(stderr, "FAIL adreno plain order count=%d\n", adreno_no_turnip.count);
    fail = 1;
  }

  /* Explicit Turnip on a non-Adreno device is an opt-in and still tries system. */
  CandidateList turnip_forced;
  build_device_candidates(GpuFamily::Mali, Provider::Adreno, dirs, 1, nullptr,
                          &turnip, &turnip_forced);
  const char* forced_order[] = {"turnip", "system", "adreno", "adreno", "xclipse",
                                "powervr", "swiftshader", "vendor"};
  if (!is_order(turnip_forced, forced_order, 8)) {
    std::fprintf(stderr, "FAIL forced turnip order count=%d\n", turnip_forced.count);
    fail = 1;
  }

  /* Explicit PanVK opt-in. */
  CandidateList panvk;
  build_device_candidates(GpuFamily::Mali, Provider::PanVk, dirs, 1, nullptr,
                          nullptr, &panvk);
  const char* panvk_order[] = {"panvk", "system"};
  if (!is_order(panvk, panvk_order, 2)) {
    std::fprintf(stderr, "FAIL panvk filter count=%d\n", panvk.count);
    fail = 1;
  }

  /* System-only with an explicit custom ICD still tries the custom ICD first. */
  CandidateList system;
  build_device_candidates(GpuFamily::Unknown, Provider::System, dirs, 1,
                          "/tmp/custom-icd.so", nullptr, &system);
  if (system.count != 2 || std::strcmp(system.items[0].provider, "custom") != 0 ||
      !system.items[0].user_supplied || !system.items[1].system_loader) {
    std::fprintf(stderr, "FAIL system filter count=%d\n", system.count);
    fail = 1;
  }

  CandidateList explicit_only;
  build_device_candidates(GpuFamily::Adreno, Provider::Auto, dirs, 1,
                          "/tmp/custom-icd.so", &turnip, &explicit_only);
  if (explicit_only.count != 9 ||
      std::strcmp(explicit_only.items[0].provider, "custom") != 0 ||
      std::strcmp(explicit_only.items[1].provider, "turnip") != 0) {
    std::fprintf(stderr, "FAIL explicit path not first count=%d\n", explicit_only.count);
    fail = 1;
  }

  if (parse_provider("turnip") != Provider::Adreno ||
      parse_provider("mali") != Provider::PanVk ||
      parse_provider("system") != Provider::System ||
      parse_provider("") != Provider::Auto) {
    std::fprintf(stderr, "FAIL provider parsing\n");
    fail = 1;
  }
  if (std::strcmp(gpu_family_name(GpuFamily::Adreno), "adreno") != 0 ||
      std::strcmp(gpu_family_name(GpuFamily::SwiftShader), "swiftshader") != 0 ||
      std::strcmp(gpu_family_name(GpuFamily::Unknown), "unknown") != 0) {
    std::fprintf(stderr, "FAIL gpu family names\n");
    fail = 1;
  }
  if (std::strcmp(classify_hal_name("vulkan.mali.so"), "panvk") != 0 ||
      std::strcmp(classify_hal_name("vulkan.adreno.so"), "adreno") != 0 ||
      std::strcmp(classify_hal_name("vulkan.pvr.so"), "powervr") != 0) {
    std::fprintf(stderr, "FAIL provider classification\n");
    fail = 1;
  }

  /* Corrupt Turnip ZIP must fail cleanly and keep the system fallback. */
  std::string bad_zip = std::string(dir) + "/turnip.zip";
  {
    std::ofstream f(bad_zip);
    f << "not a zip archive";
  }
  pocketnt_vk_set_data_dirs((std::string(dir) + "/data").c_str(), "");
  pocketnt_vk_turnip_source(bad_zip.c_str());
  char treport[192] = {};
  int trc = pocketnt_vk_turnip_prepare(treport, sizeof(treport));
  if (trc == 0 || !std::strstr(treport, "zip")) {
    std::fprintf(stderr, "FAIL corrupt turnip zip accepted rc=%d report=%s\n", trc,
                 treport);
    fail = 1;
  }
  pocketnt_vk_turnip_source("");
  pocketnt_vk_set_data_dirs("", "");
  unlink(bad_zip.c_str());
  rmdir((std::string(dir) + "/data/turnip/driver").c_str());
  rmdir((std::string(dir) + "/data/turnip").c_str());
  rmdir((std::string(dir) + "/data").c_str());

  for (const char* name : names) {
    std::string p = std::string(dir) + "/" + name;
    unlink(p.c_str());
  }
  rmdir(dir);

  PocketntVkCaps caps{};
  int prc = pocketnt_vk_probe_caps(&caps);
  if (prc != -1 || caps.status != -1 || caps.host_page_bytes <= 0 ||
      !caps.fallback_reason[0] || std::strcmp(caps.gpu_family, "unknown") != 0) {
    std::fprintf(stderr,
                 "FAIL host probe fallback rc=%d status=%d page=%ld reason=%s family=%s\n",
                 prc, caps.status, caps.host_page_bytes, caps.fallback_reason,
                 caps.gpu_family);
    fail = 1;
  }
  char report[128] = {};
  int trc2 = pocketnt_vk_triangle_run(report, sizeof(report));
  if (trc2 == 0 || std::strncmp(report, "SKIP", 4) != 0) {
    std::fprintf(stderr, "FAIL host triangle fallback rc=%d report=%s\n", trc2, report);
    fail = 1;
  }
  if (std::strcmp(pocketnt_vk_status_text(0), "OK") != 0 ||
      !pocketnt_vk_abi_name()[0] || pocketnt_vk_abi_bits() != 64) {
    std::fprintf(stderr, "FAIL ABI/status helpers\n");
    fail = 1;
  }

  std::printf("icd loader check %s: legacy=%d unknown=%d mali=%d swiftshader=%d "
              "adreno_turnip=%d panvk=%d system_custom=%d host_probe=%d "
              "turnip_bad_zip=%d(%s)\n",
              fail ? "FAILED" : "ok", legacy.count, unknown.count, mali.count,
              sw.count, adreno.count, panvk.count, system.count, prc, trc,
              treport[0] ? treport : "no report");
  return fail;
}
