#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "vk_caps.h"
#include "elf_check.hpp"
#include "turnip_zip.hpp"
#include "vk_icd_loader.hpp"
#include "../kernel-shim/page_guard.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <sys/stat.h>

#ifdef POCKETNT_HAVE_VULKAN
#include <sys/system_properties.h>
#include "vk_internal.hpp"
#endif
#ifdef POCKETNT_HAVE_ADRENOTOOLS
#include <adrenotools/driver.h>
#endif

extern "C" int pocketnt_vk_can_load_icd(const char* icd_path);

namespace {

void copy_str(char* dst, size_t cap, const char* src) {
  if (dst && cap) std::snprintf(dst, cap, "%s", src ? src : "");
}

void fill_page_info(PocketntVkCaps* out) {
  auto page = pocketnt::shim::query_page_info();
  out->host_page_bytes = page.host_page_bytes;
  out->requires_16k_shim = page.requires_16k_translation ? 1 : 0;
}

#ifdef POCKETNT_HAVE_VULKAN

using namespace pocketnt::vk;

const char* kDriverPropsExt = "VK_KHR_driver_properties";
const char* kExtMemFdExt = "VK_KHR_external_memory_fd";
const char* kDmaBufExt = "VK_EXT_external_memory_dma_buf";
const char* kGplExt = "VK_EXT_graphics_pipeline_library";

const char* vendor_name(unsigned int id) {
  switch (id) {
    case 0x5143: return "qualcomm";
    case 0x13B5: return "arm";
    case 0x1010: return "imagination";
    case 0x144D: return "samsung";
    case 0x10DE: return "nvidia";
    case 0x1002: return "amd";
    case 0x8086: return "intel";
    case 0x1AE0: return "google";
    case 0x10005: return "mesa";
    default: return "unknown";
  }
}

void append_reason(char* buf, size_t cap, const char* provider, const char* why) {
  if (!buf || cap == 0) return;
  size_t used = std::strlen(buf);
  if (used + 1 >= cap) return;
  std::snprintf(buf + used, cap - used, "%s%s=%s", used ? "; " : "",
                provider, why && why[0] ? why : "unusable");
}

template <typename T>
T load_proc(PFN_vkGetInstanceProcAddr gipa, VkInstance instance,
            const char* name) {
  return reinterpret_cast<T>(gipa(instance, name));
}

bool has_instance_ext(PFN_vkGetInstanceProcAddr gipa, const char* wanted) {
  auto enumerate = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
      gipa(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties"));
  if (!enumerate) return false;
  uint32_t count = 0;
  if (enumerate(nullptr, &count, nullptr) != VK_SUCCESS || count == 0) return false;
  VkExtensionProperties props[64];
  uint32_t take = count < 64 ? count : 64;
  if (enumerate(nullptr, &take, props) != VK_SUCCESS) return false;
  for (uint32_t i = 0; i < take; ++i) {
    if (std::strcmp(props[i].extensionName, wanted) == 0) return true;
  }
  return false;
}

int probe_one(const Candidate& candidate, const Core& core, PocketntVkCaps* out) {
  auto gipa = core.gipa;
  VkInstance inst = core.instance;
  const uint32_t api = core.props.apiVersion;

  bool has_driver_ext = false, has_fd_ext = false, has_dmabuf_ext = false,
       has_gpl_ext = false;
  auto enum_ext = load_proc<PFN_vkEnumerateDeviceExtensionProperties>(
      gipa, inst, "vkEnumerateDeviceExtensionProperties");
  if (enum_ext) {
    uint32_t count = 0;
    if (enum_ext(core.phys, nullptr, &count, nullptr) == VK_SUCCESS && count) {
      VkExtensionProperties exts[128];
      uint32_t take = count < 128 ? count : 128;
      if (enum_ext(core.phys, nullptr, &take, exts) == VK_SUCCESS) {
        for (uint32_t i = 0; i < take; ++i) {
          if (std::strcmp(exts[i].extensionName, kDriverPropsExt) == 0)
            has_driver_ext = true;
          if (std::strcmp(exts[i].extensionName, kExtMemFdExt) == 0)
            has_fd_ext = true;
          if (std::strcmp(exts[i].extensionName, kDmaBufExt) == 0)
            has_dmabuf_ext = true;
          if (std::strcmp(exts[i].extensionName, kGplExt) == 0)
            has_gpl_ext = true;
        }
      }
    }
  }

  char driver[96] = {};
  VkPhysicalDeviceDriverProperties dp{};
  dp.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
  auto props2 = load_proc<PFN_vkGetPhysicalDeviceProperties2>(
      gipa, inst, "vkGetPhysicalDeviceProperties2");
  if (props2 && (api >= VK_API_VERSION_1_2 || has_driver_ext)) {
    VkPhysicalDeviceProperties2 p2{};
    p2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    p2.pNext = &dp;
    props2(core.phys, &p2);
    if (dp.driverName[0]) std::snprintf(driver, sizeof(driver), "%s", dp.driverName);
  }
  if (!driver[0]) {
    char prop[PROP_VALUE_MAX] = {};
    __system_property_get("ro.hardware.vulkan", prop);
    std::snprintf(driver, sizeof(driver), "%s", prop[0] ? prop : "unknown");
  }

  bool bcn = false;
  auto get_features = load_proc<PFN_vkGetPhysicalDeviceFeatures>(
      gipa, inst, "vkGetPhysicalDeviceFeatures");
  if (get_features) {
    VkPhysicalDeviceFeatures features{};
    get_features(core.phys, &features);
    bcn = features.textureCompressionBC == VK_TRUE;
  }

  bool gpl = false;
  if (has_gpl_ext) {
    auto get_features2 = load_proc<PFN_vkGetPhysicalDeviceFeatures2>(
        gipa, inst, "vkGetPhysicalDeviceFeatures2");
    if (get_features2 && api >= VK_API_VERSION_1_1) {
      VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT gf{};
      gf.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT;
      VkPhysicalDeviceFeatures2 f2{};
      f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
      f2.pNext = &gf;
      get_features2(core.phys, &f2);
      gpl = gf.graphicsPipelineLibrary == VK_TRUE;
    } else {
      gpl = true;
    }
  }

  bool surface_ext = has_instance_ext(gipa, "VK_KHR_surface");
  bool android_ext = has_instance_ext(gipa, "VK_KHR_android_surface");

  std::snprintf(out->provider, sizeof(out->provider), "%s", candidate.provider);
  if (candidate.turnip) {
    std::snprintf(out->path, sizeof(out->path), "%s%s", candidate.path,
                  candidate.driver_name);
  } else {
    std::snprintf(out->path, sizeof(out->path), "%s", candidate.path);
  }
  std::snprintf(out->driver, sizeof(out->driver), "%s", driver);
  std::snprintf(out->device, sizeof(out->device), "%s", core.props.deviceName);
  out->api_major = VK_API_VERSION_MAJOR(api);
  out->api_minor = VK_API_VERSION_MINOR(api);
  out->api_patch = VK_API_VERSION_PATCH(api);
  out->vendor_id = core.props.vendorID;
  out->device_id = core.props.deviceID;
  out->driver_id = dp.driverID;
  std::snprintf(out->vendor, sizeof(out->vendor), "%s",
                vendor_name(core.props.vendorID));
  out->bcn = bcn ? 1 : 0;
  out->extmem_fd = has_fd_ext ? 1 : 0;
  out->dmabuf = (has_fd_ext && has_dmabuf_ext) ? 1 : 0;
  out->gpl = gpl ? 1 : 0;
  out->graphics_queue = core.queue_family != UINT32_MAX ? 1 : 0;
  out->software = core.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 1 : 0;
  out->android_surface = (surface_ext && android_ext) ? 1 : 0;
  out->single_process = (out->android_surface && out->graphics_queue) ? 1 : 0;
  out->cross_process = (out->extmem_fd && out->dmabuf) ? 1 : 0;
  out->status = 0;
  return 0;
}

#else

int probe_capabilities_unavailable(PocketntVkCaps* out) {
  out->status = -1;
  return -1;
}

#endif

int probe_capabilities(PocketntVkCaps* out) {
  if (!out) return -2;
  std::memset(out, 0, sizeof(*out));
  fill_page_info(out);
  out->status = -1;
#ifdef POCKETNT_HAVE_VULKAN
  GpuFamily family = detect_gpu_family();
  copy_str(out->gpu_family, sizeof(out->gpu_family), gpu_family_name(family));
  const TurnipDriver& turnip = turnip_get();
  out->turnip_installed = turnip.ok ? 1 : 0;
  CandidateList list;
  discover_candidates(&list);
  char reasons[160] = {};
  for (int i = 0; i < list.count; ++i) {
    char why[64] = {};
    Core core;
    int crc = core_create(list.items[i], &core, why,
                          static_cast<int>(sizeof(why)));
    if (crc != 0) {
      append_reason(reasons, sizeof(reasons), list.items[i].provider, why);
      continue;
    }
    int rc = probe_one(list.items[i], core, out);
    core_destroy(&core);
    if (rc == 0) {
      copy_str(out->fallback_reason, sizeof(out->fallback_reason),
               reasons[0] ? reasons : "none");
      return 0;
    }
    append_reason(reasons, sizeof(reasons), list.items[i].provider, "probe failed");
  }
  fill_page_info(out);
  copy_str(out->gpu_family, sizeof(out->gpu_family), gpu_family_name(family));
  out->status = -1;
  copy_str(out->fallback_reason, sizeof(out->fallback_reason),
           reasons[0] ? reasons : "no usable Vulkan driver");
  return -1;
#else
  copy_str(out->gpu_family, sizeof(out->gpu_family), "unknown");
  copy_str(out->fallback_reason, sizeof(out->fallback_reason),
           "no Vulkan in host build");
  return probe_capabilities_unavailable(out);
#endif
}

}  // namespace

#ifdef POCKETNT_HAVE_VULKAN
namespace pocketnt::vk {
namespace {

#ifdef POCKETNT_HAVE_ADRENOTOOLS
bool regular_file(const char* path) {
  struct stat st{};
  return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool find_hook_dir(char* out, size_t cap) {
  const char* env = std::getenv("POCKETNT_HOOK_DIR");
  if (env && env[0]) {
    copy_str(out, cap, env);
    return true;
  }
  Dl_info info{};
  if (dladdr(reinterpret_cast<void*>(&pocketnt_vk_probe_caps), &info) &&
      info.dli_fname) {
    const char* slash = std::strrchr(info.dli_fname, '/');
    if (slash) {
      size_t n = static_cast<size_t>(slash - info.dli_fname);
      if (n > 0 && n < cap) {
        std::memcpy(out, info.dli_fname, n);
        out[n] = '\0';
        return true;
      }
    }
  }
  return false;
}
#endif

}  // namespace

int core_open_loader(const Candidate& candidate, Core* core, char* why,
                     int why_cap) {
  core->system_loader = candidate.system_loader;
  auto fail = [&](int rc, const char* text) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return rc;
  };
  const long page = pocketnt::shim::query_page_info().host_page_bytes;
  if (candidate.turnip) {
#ifdef POCKETNT_HAVE_ADRENOTOOLS
    char lib_path[320];
    std::snprintf(lib_path, sizeof(lib_path), "%s%s", candidate.path,
                  candidate.driver_name);
    if (is_blocked_load_path(lib_path)) return fail(-5, "blocked shared-storage path");
    ElfCheck ec = check_elf_load_alignment(lib_path, 16384);
    if (ec != ElfCheck::Ok) return fail(-4, elf_check_text(ec));
    char hooks[192];
    if (!find_hook_dir(hooks, sizeof(hooks))) return fail(-6, "hook dir not found");
    char hook_lib[256];
    std::snprintf(hook_lib, sizeof(hook_lib), "%s/libhook_impl.so", hooks);
    if (!regular_file(hook_lib)) return fail(-6, "adrenotools hooks missing");
    std::snprintf(hook_lib, sizeof(hook_lib), "%s/libmain_hook.so", hooks);
    if (!regular_file(hook_lib)) return fail(-6, "adrenotools hooks missing");
    void* handle = adrenotools_open_libvulkan(
        RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, nullptr, hooks, candidate.path,
        candidate.driver_name, nullptr, nullptr);
    if (!handle) return fail(-6, "adrenotools load failed");
    core->lib = handle;
    core->gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(handle, "vkGetInstanceProcAddr"));
    if (!core->gipa) {
      dlclose(handle);
      *core = Core{};
      return fail(-3, "missing ICD entry point");
    }
    core->system_loader = true;
#else
    (void)page;
    return fail(-6, "turnip needs arm64 adrenotools build");
#endif
  } else if (candidate.system_loader) {
    core->lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!core->lib) core->lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!core->lib) return fail(-2, "system libvulkan load failed");
    core->gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(core->lib, "vkGetInstanceProcAddr"));
    if (!core->gipa) {
      dlclose(core->lib);
      *core = Core{};
      return fail(-3, "missing system entry point");
    }
  } else {
    if (is_blocked_load_path(candidate.path)) return fail(-5, "blocked shared-storage path");
    unsigned long min_align =
        candidate.user_supplied ? 16384ul
                                : (page >= 4096 ? static_cast<unsigned long>(page) : 4096ul);
    ElfCheck ec = check_elf_load_alignment(candidate.path, min_align);
    if (ec != ElfCheck::Ok) {
      if (candidate.user_supplied && ec == ElfCheck::BadAlignment)
        return fail(-4, "bad 16K ELF alignment");
      return fail(-4, elf_check_text(ec));
    }
    core->lib = dlopen(candidate.path, RTLD_NOW | RTLD_LOCAL);
    if (!core->lib) return fail(-2, "dlopen failed");
    using NegotiateFn = VkResult (*)(uint32_t*);
    auto negotiate = reinterpret_cast<NegotiateFn>(
        dlsym(core->lib, "vk_icdNegotiateLoaderICDInterfaceVersion"));
    if (negotiate) {
      uint32_t version = 5;
      VkResult nr = negotiate(&version);
      if (nr != VK_SUCCESS) {
        dlclose(core->lib);
        *core = Core{};
        return fail(-3, "ICD interface negotiation failed");
      }
    }
    core->gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(core->lib, "vk_icdGetInstanceProcAddr"));
    if (!core->gipa) {
      dlclose(core->lib);
      *core = Core{};
      return fail(-3, "missing ICD entry point");
    }
  }

  return 0;
}

int core_create_instance(Core* core, const char* const* instance_exts,
                         int ext_count, char* why, int why_cap) {
  auto fail = [&](int rc, const char* text) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return rc;
  };
  auto create_instance = reinterpret_cast<PFN_vkCreateInstance>(
      core->gipa(VK_NULL_HANDLE, "vkCreateInstance"));
  if (!create_instance) return fail(-3, "missing ICD entry point");
  VkApplicationInfo app{};
  app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
  app.pApplicationName = "PocketNT";
  app.applicationVersion = 1;
  app.pEngineName = "PocketNT";
  app.engineVersion = 1;
  VkInstanceCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
  ci.pApplicationInfo = &app;
  ci.enabledExtensionCount = static_cast<uint32_t>(ext_count);
  ci.ppEnabledExtensionNames = instance_exts;

  VkResult res = VK_ERROR_INCOMPATIBLE_DRIVER;
  const uint32_t versions[] = {VK_API_VERSION_1_1, VK_API_VERSION_1_0};
  for (uint32_t version : versions) {
    app.apiVersion = version;
    res = create_instance(&ci, nullptr, &core->instance);
    if (res == VK_SUCCESS) break;
  }
  if (res != VK_SUCCESS || core->instance == VK_NULL_HANDLE) {
    core->instance = VK_NULL_HANDLE;
    char rb[64];
    format_vk_result(rb, sizeof(rb), res);
    char text[128];
    std::snprintf(text, sizeof(text), "instance create failed: %s", rb);
    return fail(-4, text);
  }
  core->destroy_instance = load_proc<PFN_vkDestroyInstance>(
      core->gipa, core->instance, "vkDestroyInstance");
  return 0;
}

int core_select_device(Core* core, VkSurfaceKHR surface, char* why,
                       int why_cap) {
  auto fail = [&](int rc, const char* text) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return rc;
  };
  auto enum_phys = load_proc<PFN_vkEnumeratePhysicalDevices>(
      core->gipa, core->instance, "vkEnumeratePhysicalDevices");
  auto get_queue_props = load_proc<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
      core->gipa, core->instance, "vkGetPhysicalDeviceQueueFamilyProperties");
  auto get_props = load_proc<PFN_vkGetPhysicalDeviceProperties>(
      core->gipa, core->instance, "vkGetPhysicalDeviceProperties");
  if (!core->destroy_instance || !enum_phys || !get_queue_props || !get_props) {
    return fail(-4, "missing Vulkan entry points");
  }
  auto present_support =
      surface != VK_NULL_HANDLE
          ? load_proc<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(
                core->gipa, core->instance,
                "vkGetPhysicalDeviceSurfaceSupportKHR")
          : nullptr;
  if (surface != VK_NULL_HANDLE && !present_support) {
    return fail(-4, "missing surface support query");
  }

  uint32_t count = 0;
  if (enum_phys(core->instance, &count, nullptr) != VK_SUCCESS || count == 0) {
    return fail(-4, "no Vulkan device");
  }
  VkPhysicalDevice devices[8];
  if (count > 8) count = 8;
  if (enum_phys(core->instance, &count, devices) != VK_SUCCESS) {
    return fail(-4, "no Vulkan device");
  }
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t qcount = 0;
    get_queue_props(devices[i], &qcount, nullptr);
    if (qcount == 0) continue;
    VkQueueFamilyProperties families[16];
    if (qcount > 16) qcount = 16;
    get_queue_props(devices[i], &qcount, families);
    for (uint32_t q = 0; q < qcount; ++q) {
      if (!(families[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
      if (surface != VK_NULL_HANDLE) {
        VkBool32 present = VK_FALSE;
        if (present_support(devices[i], q, surface, &present) != VK_SUCCESS ||
            !present) {
          continue;
        }
      }
      core->phys = devices[i];
      core->queue_family = q;
      get_props(devices[i], &core->props);
      break;
    }
    if (core->phys != VK_NULL_HANDLE) break;
  }
  if (core->phys == VK_NULL_HANDLE) {
    return fail(-4, surface != VK_NULL_HANDLE ? "no graphics present queue"
                                              : "no graphics queue");
  }
  return 0;
}

int core_create(const Candidate& candidate, Core* core, char* why, int why_cap) {
  *core = Core{};
  int rc = core_open_loader(candidate, core, why, why_cap);
  if (rc != 0) return rc;
  rc = core_create_instance(core, nullptr, 0, why, why_cap);
  if (rc != 0) {
    if (core->instance != VK_NULL_HANDLE && core->destroy_instance)
      core->destroy_instance(core->instance, nullptr);
    if (core->lib) dlclose(core->lib);
    *core = Core{};
    return rc;
  }
  rc = core_select_device(core, VK_NULL_HANDLE, why, why_cap);
  if (rc != 0) {
    core_destroy(core);
    return rc;
  }
  return 0;
}

void core_destroy(Core* core) {
  if (!core) return;
  if (core->instance != VK_NULL_HANDLE && core->destroy_instance) {
    core->destroy_instance(core->instance, nullptr);
  }
  if (core->lib) dlclose(core->lib);
  *core = Core{};
}

}  // namespace pocketnt::vk
#endif

extern "C" int pocketnt_vk_probe_caps(PocketntVkCaps* out) {
  int rc = probe_capabilities(out);
  if (rc != 0 && out) {
    out->status = rc;
    fill_page_info(out);
  }
  return rc;
}

extern "C" void pocketnt_vk_set_data_dirs(const char* internal_dir,
                                          const char* external_dir) {
  pocketnt::vk::turnip_set_data_dirs(internal_dir, external_dir);
}

extern "C" void pocketnt_vk_turnip_source(const char* zip_path) {
  pocketnt::vk::turnip_set_source(zip_path);
}

extern "C" int pocketnt_vk_turnip_prepare(char* report, int cap) {
  return pocketnt::vk::turnip_prepare(report, cap);
}

extern "C" const char* pocketnt_vk_abi_name(void) {
#if defined(__aarch64__)
  return "ARM64";
#elif defined(__x86_64__) || defined(__i386__)
  return "X86_64";
#else
  return "OTHER";
#endif
}

extern "C" int pocketnt_vk_abi_bits(void) {
  return static_cast<int>(sizeof(void*) * 8);
}

extern "C" const char* pocketnt_vk_status_text(int status) {
  switch (status) {
    case 0: return "OK";
    case -1: return "NO DRIVER";
    case -2: return "BAD ARGS";
    case -3: return "NO LOADER";
    case -4: return "NO DEVICE";
    default: return "ERROR";
  }
}
