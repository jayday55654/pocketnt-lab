#include "../kernel-shim/page_guard.hpp"
#include <dlfcn.h>
#include <cstdio>
extern "C" int pocketnt_vk_can_load_icd(const char* icd_path) {
  if (!icd_path || icd_path[0] == '\0') return -1;
  const auto page = pocketnt::shim::query_page_info();
  std::fprintf(stderr, "[pocketnt-vk] host_page=%ld requires_16k_shim=%d icd=%s\n",
               page.host_page_bytes, page.requires_16k_translation ? 1 : 0, icd_path);
  void* handle = dlopen(icd_path, RTLD_NOW | RTLD_LOCAL);
  if (!handle) { std::fprintf(stderr, "[pocketnt-vk] dlopen failed: %s\n", dlerror()); return -2; }
  void* sym = dlsym(handle, "vk_icdGetInstanceProcAddr");
  int ok = (sym != nullptr) ? 0 : -3;
  dlclose(handle);
  return ok;
}
