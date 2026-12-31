#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Result of the Vulkan capability probe and ICD selection. */
typedef struct PocketntVkCaps {
  int status;                 /* 0 = ready, negative = error */
  char provider[24];          /* adreno, panvk, xclipse, powervr, swiftshader, vendor, system, custom */
  char path[192];             /* ICD path or libvulkan.so */
  char driver[96];            /* driver name, or ro.hardware.vulkan when unnamed */
  char device[96];            /* VkPhysicalDeviceProperties.deviceName */
  unsigned int api_major;
  unsigned int api_minor;
  unsigned int api_patch;
  int bcn;                    /* textureCompressionBC (BCn textures) */
  int extmem_fd;              /* VK_KHR_external_memory_fd */
  int dmabuf;                 /* VK_EXT_external_memory_dma_buf */
  int gpl;                    /* VK_EXT_graphics_pipeline_library */
  int graphics_queue;
  long host_page_bytes;
  int requires_16k_shim;
} PocketntVkCaps;

int pocketnt_vk_probe_caps(PocketntVkCaps* out);
int pocketnt_vk_triangle_run(char* report, int cap);
const char* pocketnt_vk_abi_name(void);
int pocketnt_vk_abi_bits(void);
const char* pocketnt_vk_status_text(int status);

#ifdef __cplusplus
}
#endif
