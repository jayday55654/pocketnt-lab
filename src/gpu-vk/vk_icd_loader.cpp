#include "vk_icd_loader.hpp"
#include "../kernel-shim/page_guard.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>

namespace pocketnt::vk {
namespace {

bool ends_with(const char* s, const char* suffix) {
  size_t n = std::strlen(s), m = std::strlen(suffix);
  return n >= m && std::strcmp(s + n - m, suffix) == 0;
}

bool contains(const char* s, const char* part) {
  return std::strstr(s, part) != nullptr;
}

int provider_rank(const char* provider) {
  if (std::strcmp(provider, "custom") == 0) return -1;
  if (std::strcmp(provider, "adreno") == 0) return 0;
  if (std::strcmp(provider, "panvk") == 0) return 1;
  if (std::strcmp(provider, "xclipse") == 0) return 2;
  if (std::strcmp(provider, "powervr") == 0) return 3;
  if (std::strcmp(provider, "swiftshader") == 0) return 4;
  if (std::strcmp(provider, "vendor") == 0) return 5;
  if (std::strcmp(provider, "system") == 0) return 6;
  return 7;
}

bool matches_pref(const char* provider, Provider pref) {
  switch (pref) {
    case Provider::Auto: return true;
    case Provider::Adreno: return std::strcmp(provider, "adreno") == 0;
    case Provider::PanVk: return std::strcmp(provider, "panvk") == 0;
    case Provider::Xclipse: return std::strcmp(provider, "xclipse") == 0;
    case Provider::PowerVR: return std::strcmp(provider, "powervr") == 0;
    case Provider::System: return false;
  }
  return false;
}

void add_candidate(CandidateList* out, const char* provider, const char* path,
                   bool system_loader) {
  if (!out || out->count >= kMaxCandidates) return;
  for (int i = 0; i < out->count; ++i) {
    if (std::strcmp(out->items[i].path, path) == 0) return;
  }
  Candidate& c = out->items[out->count++];
  std::snprintf(c.provider, sizeof(c.provider), "%s", provider);
  std::snprintf(c.path, sizeof(c.path), "%s", path);
  c.system_loader = system_loader;
}

void insert_sorted(CandidateList* out, const Candidate& c) {
  if (out->count >= kMaxCandidates) return;
  for (int i = 0; i < out->count; ++i) {
    if (std::strcmp(out->items[i].path, c.path) == 0) return;
  }
  int pos = out->count;
  while (pos > 0) {
    const Candidate& prev = out->items[pos - 1];
    int rp = provider_rank(prev.provider), rc = provider_rank(c.provider);
    if (rp < rc || (rp == rc && std::strcmp(prev.path, c.path) <= 0)) break;
    out->items[pos] = prev;
    --pos;
  }
  out->items[pos] = c;
  out->count++;
}

}  // namespace

const char* provider_name(Provider p) {
  switch (p) {
    case Provider::Adreno: return "adreno";
    case Provider::PanVk: return "panvk";
    case Provider::Xclipse: return "xclipse";
    case Provider::PowerVR: return "powervr";
    case Provider::System: return "system";
    case Provider::Auto: break;
  }
  return "auto";
}

Provider parse_provider(const char* text) {
  if (!text || !text[0]) return Provider::Auto;
  if (std::strcmp(text, "turnip") == 0 || std::strcmp(text, "adreno") == 0)
    return Provider::Adreno;
  if (std::strcmp(text, "panvk") == 0 || std::strcmp(text, "mali") == 0)
    return Provider::PanVk;
  if (std::strcmp(text, "xclipse") == 0) return Provider::Xclipse;
  if (std::strcmp(text, "powervr") == 0 || std::strcmp(text, "pvr") == 0)
    return Provider::PowerVR;
  if (std::strcmp(text, "system") == 0) return Provider::System;
  return Provider::Auto;
}

const char* classify_hal_name(const char* name) {
  if (!name) return "vendor";
  if (contains(name, "adreno") || contains(name, "freedreno") ||
      contains(name, "turnip"))
    return "adreno";
  if (contains(name, "mali") || contains(name, "panvk") ||
      contains(name, "panfrost"))
    return "panvk";
  if (contains(name, "xclipse")) return "xclipse";
  if (contains(name, "pvr") || contains(name, "powervr")) return "powervr";
  if (contains(name, "ranchu") || contains(name, "swiftshader") ||
      contains(name, "goldfish") || contains(name, "lavapipe"))
    return "swiftshader";
  return "vendor";
}

void build_candidates(const char* const* dirs, int dir_count,
                      const char* explicit_path, Provider preferred,
                      CandidateList* out) {
  if (!out) return;
  out->count = 0;
  if (explicit_path && explicit_path[0]) {
    add_candidate(out, "custom", explicit_path, false);
  }
  if (preferred != Provider::System) {
    for (int d = 0; d < dir_count; ++d) {
      const char* dir = dirs ? dirs[d] : nullptr;
      if (!dir || !dir[0]) continue;
      DIR* dp = opendir(dir);
      if (!dp) continue;
      while (dirent* ent = readdir(dp)) {
        const char* name = ent->d_name;
        bool hal = (std::strncmp(name, "vulkan.", 7) == 0 ||
                    std::strncmp(name, "libvulkan_", 10) == 0) &&
                   ends_with(name, ".so");
        if (!hal) continue;
        const char* provider = classify_hal_name(name);
        if (!matches_pref(provider, preferred)) continue;
        char path[192];
        std::snprintf(path, sizeof(path), "%s/%s", dir, name);
        Candidate c{};
        std::snprintf(c.provider, sizeof(c.provider), "%s", provider);
        std::snprintf(c.path, sizeof(c.path), "%s", path);
        c.system_loader = false;
        insert_sorted(out, c);
      }
      closedir(dp);
    }
  }
  add_candidate(out, "system", "libvulkan.so", true);
}

void discover_candidates(CandidateList* out) {
  static const char* kDirs[] = {
      "/vendor/lib64/hw", "/system/lib64/hw", "/vendor/lib64",
      "/odm/lib64/hw", "/product/lib64/hw", "/data/local/tmp/pocketnt/icd",
  };
  const char* preferred_env = std::getenv("POCKETNT_VK_PROVIDER");
  Provider preferred = parse_provider(preferred_env);
  const char* explicit_path = std::getenv("POCKETNT_VK_ICD");
  build_candidates(kDirs, static_cast<int>(sizeof(kDirs) / sizeof(kDirs[0])),
                   explicit_path, preferred, out);
}

int can_load_icd(const char* icd_path) {
  if (!icd_path || icd_path[0] == '\0') return -1;
  const auto page = pocketnt::shim::query_page_info();
  std::fprintf(stderr,
               "[pocketnt-vk] host_page=%ld requires_16k_shim=%d icd=%s\n",
               page.host_page_bytes, page.requires_16k_translation ? 1 : 0,
               icd_path);
  void* handle = dlopen(icd_path, RTLD_NOW | RTLD_LOCAL);
  if (!handle) {
    std::fprintf(stderr, "[pocketnt-vk] dlopen failed: %s\n", dlerror());
    return -2;
  }
  void* sym = dlsym(handle, "vk_icdGetInstanceProcAddr");
  int ok = (sym != nullptr) ? 0 : -3;
  dlclose(handle);
  return ok;
}

}  // namespace pocketnt::vk

extern "C" int pocketnt_vk_can_load_icd(const char* icd_path) {
  return pocketnt::vk::can_load_icd(icd_path);
}
