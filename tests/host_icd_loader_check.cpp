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
  CandidateList all;
  build_candidates(dirs, 1, nullptr, Provider::Auto, &all);
  const char* expect_order[] = {
      "adreno", "adreno", "panvk", "xclipse", "powervr", "swiftshader", "vendor", "system"};
  int fail = 0;
  if (all.count != 8) {
    std::fprintf(stderr, "FAIL auto count=%d (expect 8)\n", all.count);
    fail = 1;
  } else {
    for (int i = 0; i < 8; ++i) {
      if (std::strcmp(all.items[i].provider, expect_order[i]) != 0) {
        std::fprintf(stderr, "FAIL auto[%d].provider=%s (expect %s)\n", i,
                     all.items[i].provider, expect_order[i]);
        fail = 1;
      }
    }
    if (!all.items[7].system_loader) {
      std::fprintf(stderr, "FAIL last candidate is not system loader\n");
      fail = 1;
    }
    // Both adreno filenames must be present, sorted by path.
    if (std::string(all.items[0].path) > std::string(all.items[1].path)) {
      std::fprintf(stderr, "FAIL adreno candidates not sorted\n");
      fail = 1;
    }
  }

  CandidateList panvk;
  build_candidates(dirs, 1, nullptr, Provider::PanVk, &panvk);
  if (panvk.count != 2 || std::strcmp(panvk.items[0].provider, "panvk") != 0 ||
      std::strcmp(panvk.items[1].provider, "system") != 0) {
    std::fprintf(stderr, "FAIL panvk filter count=%d\n", panvk.count);
    fail = 1;
  }

  CandidateList system;
  build_candidates(dirs, 1, "/tmp/custom-icd.so", Provider::System, &system);
  if (system.count != 2 || std::strcmp(system.items[0].provider, "custom") != 0 ||
      std::strcmp(system.items[1].provider, "system") != 0) {
    std::fprintf(stderr, "FAIL system filter count=%d\n", system.count);
    fail = 1;
  }

  CandidateList explicit_only;
  build_candidates(dirs, 1, "/tmp/custom-icd.so", Provider::Auto, &explicit_only);
  if (explicit_only.count < 1 || std::strcmp(explicit_only.items[0].provider, "custom") != 0) {
    std::fprintf(stderr, "FAIL explicit path not first\n");
    fail = 1;
  }

  if (parse_provider("turnip") != Provider::Adreno ||
      parse_provider("mali") != Provider::PanVk ||
      parse_provider("system") != Provider::System ||
      parse_provider("") != Provider::Auto) {
    std::fprintf(stderr, "FAIL provider parsing\n");
    fail = 1;
  }
  if (std::strcmp(classify_hal_name("vulkan.mali.so"), "panvk") != 0 ||
      std::strcmp(classify_hal_name("vulkan.adreno.so"), "adreno") != 0 ||
      std::strcmp(classify_hal_name("vulkan.pvr.so"), "powervr") != 0) {
    std::fprintf(stderr, "FAIL provider classification\n");
    fail = 1;
  }

  for (const char* name : names) {
    std::string p = std::string(dir) + "/" + name;
    unlink(p.c_str());
  }
  rmdir(dir);

  PocketntVkCaps caps{};
  int prc = pocketnt_vk_probe_caps(&caps);
  if (prc != -1 || caps.status != -1 || caps.host_page_bytes <= 0) {
    std::fprintf(stderr, "FAIL host probe fallback rc=%d status=%d page=%ld\n", prc,
                 caps.status, caps.host_page_bytes);
    fail = 1;
  }
  char report[128] = {};
  int trc = pocketnt_vk_triangle_run(report, sizeof(report));
  if (trc == 0 || std::strncmp(report, "SKIP", 4) != 0) {
    std::fprintf(stderr, "FAIL host triangle fallback rc=%d report=%s\n", trc, report);
    fail = 1;
  }
  if (std::strcmp(pocketnt_vk_status_text(0), "OK") != 0 ||
      !pocketnt_vk_abi_name()[0] || pocketnt_vk_abi_bits() != 64) {
    std::fprintf(stderr, "FAIL ABI/status helpers\n");
    fail = 1;
  }

  std::printf("icd loader check %s: auto=%d panvk=%d system=%d host_probe=%d\n",
              fail ? "FAILED" : "ok", all.count, panvk.count, system.count, prc);
  return fail;
}
