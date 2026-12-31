#pragma once
#ifdef POCKETNT_HAVE_VULKAN
#define VK_NO_PROTOTYPES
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

}  // namespace pocketnt::vk
#endif
