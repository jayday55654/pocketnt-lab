#include <stdint.h>

/* A loadable ICD that always fails interface negotiation. Used as a negative
 * fixture: the probe must log the failure and fall back to system Vulkan. */
int vk_icdNegotiateLoaderICDInterfaceVersion(uint32_t* version) {
  (void)version;
  return -7; /* VK_ERROR_INCOMPATIBLE_DRIVER */
}

void* vk_icdGetInstanceProcAddr(void* instance, const char* name) {
  (void)instance;
  (void)name;
  return 0;
}
