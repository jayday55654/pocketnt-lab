#include "vk_icd_loader.hpp"
#include "elf_check.hpp"
#include "turnip_zip.hpp"
#include "../kernel-shim/page_guard.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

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
  if (std::strcmp(provider, "custom") == 0) return -3;
  if (std::strcmp(provider, "turnip") == 0) return -2;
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

void append_unique(CandidateList* out, const Candidate& c) {
  if (!out || out->count >= kMaxCandidates || !c.path[0]) return;
  for (int i = 0; i < out->count; ++i) {
    if (std::strcmp(out->items[i].path, c.path) == 0 &&
        std::strcmp(out->items[i].provider, c.provider) == 0) {
      return;
    }
  }
  out->items[out->count++] = c;
}

void add_candidate(CandidateList* out, const char* provider, const char* path,
                   bool system_loader) {
  Candidate c{};
  std::snprintf(c.provider, sizeof(c.provider), "%s", provider);
  std::snprintf(c.path, sizeof(c.path), "%s", path);
  c.system_loader = system_loader;
  append_unique(out, c);
}

void add_system(CandidateList* out) {
  add_candidate(out, "system", "libvulkan.so", true);
}

void insert_sorted(CandidateList* out, const Candidate& c) {
  if (!out || out->count >= kMaxCandidates) return;
  for (int i = 0; i < out->count; ++i) {
    if (std::strcmp(out->items[i].path, c.path) == 0 &&
        std::strcmp(out->items[i].provider, c.provider) == 0) {
      return;
    }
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

GpuFamily detect_gpu_family() {
#ifdef __ANDROID__
  static const char* const kProps[] = {
      "ro.hardware.vulkan", "ro.hardware", "ro.board.platform",
      "ro.soc.manufacturer"};
  char text[512] = {};
  size_t used = 0;
  for (const char* name : kProps) {
    char prop[PROP_VALUE_MAX] = {};
    __system_property_get(name, prop);
    for (size_t i = 0; prop[i] && used + 2 < sizeof(text); ++i) {
      char c = prop[i];
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
      text[used++] = c;
    }
    if (used + 2 < sizeof(text)) text[used++] = ' ';
  }
  text[used] = '\0';
  if (contains(text, "ranchu") || contains(text, "swiftshader") ||
      contains(text, "goldfish"))
    return GpuFamily::SwiftShader;
  if (contains(text, "xclipse")) return GpuFamily::Xclipse;
  if (contains(text, "powervr") || contains(text, " pvr"))
    return GpuFamily::PowerVR;
  if (contains(text, "adreno") || contains(text, "freedreno") ||
      contains(text, "turnip") || contains(text, "qcom") ||
      contains(text, "qualcomm"))
    return GpuFamily::Adreno;
  if (contains(text, "mali") || contains(text, "panvk") ||
      contains(text, "panfrost"))
    return GpuFamily::Mali;
  return GpuFamily::Unknown;
#else
  const char* env = std::getenv("POCKETNT_GPU_FAMILY");
  if (env) {
    if (std::strcmp(env, "adreno") == 0) return GpuFamily::Adreno;
    if (std::strcmp(env, "mali") == 0) return GpuFamily::Mali;
    if (std::strcmp(env, "xclipse") == 0) return GpuFamily::Xclipse;
    if (std::strcmp(env, "powervr") == 0) return GpuFamily::PowerVR;
    if (std::strcmp(env, "swiftshader") == 0) return GpuFamily::SwiftShader;
  }
  return GpuFamily::Unknown;
#endif
}

const char* gpu_family_name(GpuFamily family) {
  switch (family) {
    case GpuFamily::Adreno: return "adreno";
    case GpuFamily::Mali: return "mali";
    case GpuFamily::Xclipse: return "xclipse";
    case GpuFamily::PowerVR: return "powervr";
    case GpuFamily::SwiftShader: return "swiftshader";
    case GpuFamily::Unknown: break;
  }
  return "unknown";
}

void build_candidates(const char* const* dirs, int dir_count,
                      const char* explicit_path, Provider preferred,
                      CandidateList* out) {
  if (!out) return;
  out->count = 0;
  if (explicit_path && explicit_path[0]) {
    Candidate c{};
    std::snprintf(c.provider, sizeof(c.provider), "custom");
    std::snprintf(c.path, sizeof(c.path), "%s", explicit_path);
    c.user_supplied = true;
    insert_sorted(out, c);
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
        std::snprintf(path, sizeof(path), "%.140s/%.40s", dir, name);
        Candidate c{};
        std::snprintf(c.provider, sizeof(c.provider), "%s", provider);
        std::snprintf(c.path, sizeof(c.path), "%s", path);
        insert_sorted(out, c);
      }
      closedir(dp);
    }
  }
  add_system(out);
}

void build_device_candidates(GpuFamily family, Provider preferred,
                             const char* const* dirs, int dir_count,
                             const char* explicit_path, const Candidate* turnip,
                             CandidateList* out) {
  if (!out) return;
  out->count = 0;
  auto add = [&](const Candidate& c) { append_unique(out, c); };

  if (explicit_path && explicit_path[0]) {
    Candidate c{};
    std::snprintf(c.provider, sizeof(c.provider), "custom");
    std::snprintf(c.path, sizeof(c.path), "%s", explicit_path);
    c.user_supplied = true;
    add(c);
  }
  bool enable_turnip = turnip && turnip->turnip &&
                       (preferred == Provider::Adreno ||
                        (preferred == Provider::Auto && family == GpuFamily::Adreno));
  if (enable_turnip) add(*turnip);

  auto scan = [&](const char* only) {
    CandidateList group;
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
        if (only) {
          if (std::strcmp(provider, only) != 0) continue;
        } else if (std::strcmp(provider, "panvk") == 0) {
          continue; /* PanVK is opt-in only */
        }
        Candidate c{};
        std::snprintf(c.provider, sizeof(c.provider), "%s", provider);
        std::snprintf(c.path, sizeof(c.path), "%.140s/%.40s", dir, name);
        insert_sorted(&group, c);
      }
      closedir(dp);
    }
    for (int i = 0; i < group.count; ++i) add(group.items[i]);
  };

  switch (preferred) {
    case Provider::System:
      break;
    case Provider::Adreno:
      add_system(out);
      scan(nullptr);
      break;
    case Provider::PanVk:
      scan("panvk");
      break;
    case Provider::Xclipse:
      scan("xclipse");
      break;
    case Provider::PowerVR:
      scan("powervr");
      break;
    case Provider::Auto:
      if (family == GpuFamily::SwiftShader) {
        scan("swiftshader");
      } else {
        add_system(out);
        scan(nullptr);
      }
      break;
  }
  add_system(out);
}

void discover_candidates(CandidateList* out) {
  static const char* const kDirs[] = {
      "/vendor/lib64/hw", "/system/lib64/hw", "/vendor/lib64",
      "/odm/lib64/hw", "/product/lib64/hw", "/data/local/tmp/pocketnt/icd",
  };
  const char* preferred_env = std::getenv("POCKETNT_VK_PROVIDER");
  Provider preferred = parse_provider(preferred_env);
  const char* explicit_path = std::getenv("POCKETNT_VK_ICD");
  GpuFamily family = detect_gpu_family();
  const TurnipDriver& t = turnip_get();
  Candidate tc{};
  const Candidate* turnip = nullptr;
  if (t.ok) {
    std::snprintf(tc.provider, sizeof(tc.provider), "turnip");
    std::snprintf(tc.path, sizeof(tc.path), "%s", t.driver_dir);
    std::snprintf(tc.driver_name, sizeof(tc.driver_name), "%s", t.driver_name);
    tc.turnip = true;
    tc.user_supplied = true;
    turnip = &tc;
  }
  build_device_candidates(family, preferred, kDirs,
                          static_cast<int>(sizeof(kDirs) / sizeof(kDirs[0])),
                          explicit_path, turnip, out);
}

int can_load_icd(const char* icd_path) {
  if (!icd_path || icd_path[0] == '\0') return -1;
  const auto page = pocketnt::shim::query_page_info();
  std::fprintf(stderr,
               "[pocketnt-vk] host_page=%ld requires_16k_shim=%d icd=%s\n",
               page.host_page_bytes, page.requires_16k_translation ? 1 : 0,
               icd_path);
  if (is_blocked_load_path(icd_path)) {
    std::fprintf(stderr, "[pocketnt-vk] rejected shared-storage ICD path: %s\n",
                 icd_path);
    return -5;
  }
  ElfCheck ec = check_elf_load_alignment(icd_path, 16384);
  if (ec == ElfCheck::Missing) {
    std::fprintf(stderr, "[pocketnt-vk] custom ICD not found: %s\n", icd_path);
    return -2;
  }
  if (ec != ElfCheck::Ok) {
    std::fprintf(stderr, "[pocketnt-vk] custom ICD rejected (%s): %s\n",
                 elf_check_text(ec), icd_path);
    return -4;
  }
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
