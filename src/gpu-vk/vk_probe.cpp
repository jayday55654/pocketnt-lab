#include "vk_caps.h"
#include "vk_icd_loader.hpp"
#include "../kernel-shim/page_guard.hpp"

#include <cstdio>
#include <cstring>
#include <dlfcn.h>

#ifdef POCKETNT_HAVE_VULKAN
#include <sys/system_properties.h>
#include "vk_internal.hpp"
#endif

extern "C" int pocketnt_vk_can_load_icd(const char* icd_path);

namespace {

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

template <typename T>
T load_proc(PFN_vkGetInstanceProcAddr gipa, VkInstance instance,
            const char* name) {
  return reinterpret_cast<T>(gipa(instance, name));
}

int probe_one(const Candidate& candidate, const Core& core,
              PocketntVkCaps* out) {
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
  auto props2 = load_proc<PFN_vkGetPhysicalDeviceProperties2>(
      gipa, inst, "vkGetPhysicalDeviceProperties2");
  if (props2 && (api >= VK_API_VERSION_1_2 || has_driver_ext)) {
    VkPhysicalDeviceDriverProperties dp{};
    dp.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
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

  std::snprintf(out->provider, sizeof(out->provider), "%s", candidate.provider);
  std::snprintf(out->path, sizeof(out->path), "%s", candidate.path);
  std::snprintf(out->driver, sizeof(out->driver), "%s", driver);
  std::snprintf(out->device, sizeof(out->device), "%s", core.props.deviceName);
  out->api_major = VK_API_VERSION_MAJOR(api);
  out->api_minor = VK_API_VERSION_MINOR(api);
  out->api_patch = VK_API_VERSION_PATCH(api);
  out->bcn = bcn ? 1 : 0;
  out->extmem_fd = has_fd_ext ? 1 : 0;
  out->dmabuf = (has_fd_ext && has_dmabuf_ext) ? 1 : 0;
  out->gpl = gpl ? 1 : 0;
  out->graphics_queue = core.queue_family != UINT32_MAX ? 1 : 0;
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
  CandidateList list;
  discover_candidates(&list);
  for (int i = 0; i < list.count; ++i) {
    Core core;
    if (core_create(list.items[i], &core) != 0) continue;
    int rc = probe_one(list.items[i], core, out);
    core_destroy(&core);
    if (rc == 0) return 0;
  }
  fill_page_info(out);
  out->status = -1;
  return -1;
#else
  return probe_capabilities_unavailable(out);
#endif
}

}  // namespace

#ifdef POCKETNT_HAVE_VULKAN
namespace pocketnt::vk {

int core_create(const Candidate& candidate, Core* core) {
  *core = Core{};
  core->system_loader = candidate.system_loader;
  if (candidate.system_loader) {
    core->lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!core->lib) core->lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!core->lib) return -1;
    core->gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(core->lib, "vkGetInstanceProcAddr"));
  } else {
    core->lib = dlopen(candidate.path, RTLD_NOW | RTLD_LOCAL);
    if (!core->lib) return -2;
    using NegotiateFn = VkResult (*)(uint32_t*);
    auto negotiate = reinterpret_cast<NegotiateFn>(
        dlsym(core->lib, "vk_icdNegotiateLoaderICDInterfaceVersion"));
    if (negotiate) {
      uint32_t version = 5;
      negotiate(&version);
    }
    core->gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(core->lib, "vk_icdGetInstanceProcAddr"));
  }
  if (!core->gipa) {
    dlclose(core->lib);
    *core = Core{};
    return -3;
  }

  auto create_instance = reinterpret_cast<PFN_vkCreateInstance>(
      core->gipa(VK_NULL_HANDLE, "vkCreateInstance"));
  if (!create_instance) {
    dlclose(core->lib);
    *core = Core{};
    return -3;
  }
  VkApplicationInfo app{};
  app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
  app.pApplicationName = "PocketNT";
  app.applicationVersion = 1;
  app.pEngineName = "PocketNT";
  app.engineVersion = 1;
  VkInstanceCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
  ci.pApplicationInfo = &app;

  VkResult res = VK_ERROR_INCOMPATIBLE_DRIVER;
  const uint32_t versions[] = {VK_API_VERSION_1_1, VK_API_VERSION_1_0};
  for (uint32_t version : versions) {
    app.apiVersion = version;
    res = create_instance(&ci, nullptr, &core->instance);
    if (res == VK_SUCCESS) break;
  }
  if (res != VK_SUCCESS || core->instance == VK_NULL_HANDLE) {
    dlclose(core->lib);
    *core = Core{};
    return -4;
  }

  core->destroy_instance = load_proc<PFN_vkDestroyInstance>(
      core->gipa, core->instance, "vkDestroyInstance");
  auto enum_phys = load_proc<PFN_vkEnumeratePhysicalDevices>(
      core->gipa, core->instance, "vkEnumeratePhysicalDevices");
  auto get_queue_props = load_proc<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
      core->gipa, core->instance, "vkGetPhysicalDeviceQueueFamilyProperties");
  auto get_props = load_proc<PFN_vkGetPhysicalDeviceProperties>(
      core->gipa, core->instance, "vkGetPhysicalDeviceProperties");
  if (!core->destroy_instance || !enum_phys || !get_queue_props || !get_props) {
    if (core->destroy_instance) core->destroy_instance(core->instance, nullptr);
    dlclose(core->lib);
    *core = Core{};
    return -4;
  }

  uint32_t count = 0;
  if (enum_phys(core->instance, &count, nullptr) != VK_SUCCESS || count == 0) {
    core_destroy(core);
    return -4;
  }
  VkPhysicalDevice devices[8];
  if (count > 8) count = 8;
  if (enum_phys(core->instance, &count, devices) != VK_SUCCESS) {
    core_destroy(core);
    return -4;
  }
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t qcount = 0;
    get_queue_props(devices[i], &qcount, nullptr);
    if (qcount == 0) continue;
    VkQueueFamilyProperties families[16];
    if (qcount > 16) qcount = 16;
    get_queue_props(devices[i], &qcount, families);
    for (uint32_t q = 0; q < qcount; ++q) {
      if (families[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
        core->phys = devices[i];
        core->queue_family = q;
        get_props(devices[i], &core->props);
        break;
      }
    }
    if (core->phys != VK_NULL_HANDLE) break;
  }
  if (core->phys == VK_NULL_HANDLE) {
    core_destroy(core);
    return -4;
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
