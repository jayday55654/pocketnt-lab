#pragma once
#ifdef POCKETNT_HAVE_VULKAN
#define VK_NO_PROTOTYPES
#if defined(__ANDROID__) && !defined(VK_USE_PLATFORM_ANDROID_KHR)
#define VK_USE_PLATFORM_ANDROID_KHR 1
#endif
#include <vulkan/vulkan.h>

#include "vk_icd_loader.hpp"

namespace pocketnt::vk {

struct Core {
  void* lib = nullptr;
  PFN_vkGetInstanceProcAddr gipa = nullptr;
  VkInstance instance = VK_NULL_HANDLE;
  PFN_vkDestroyInstance destroy_instance = nullptr;
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  VkPhysicalDeviceProperties props{};
  uint32_t queue_family = 0;
  bool system_loader = false;
};

/* Creates instance/physical device. On failure writes a short reason to why. */
int core_create(const Candidate& candidate, Core* core, char* why, int why_cap);
inline int core_create(const Candidate& candidate, Core* core) {
  return core_create(candidate, core, nullptr, 0);
}
void core_destroy(Core* core);

/* Split steps used by the on-screen surface path. */
int core_open_loader(const Candidate& candidate, Core* core, char* why, int why_cap);
int core_create_instance(Core* core, const char* const* instance_exts,
                         int ext_count, char* why, int why_cap);
int core_select_device(Core* core, VkSurfaceKHR surface, char* why, int why_cap);

}  // namespace pocketnt::vk
#endif
