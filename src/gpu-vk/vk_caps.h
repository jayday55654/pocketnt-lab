#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Result of the Vulkan capability probe and ICD selection. */
typedef struct PocketntVkCaps {
  int status;                 /* 0 = ready, negative = error */
  char provider[24];          /* adreno, panvk, xclipse, powervr, swiftshader, vendor, system, custom, turnip */
  char path[192];             /* ICD path or libvulkan.so */
  char driver[96];            /* driver name, or ro.hardware.vulkan when unnamed */
  char device[96];            /* VkPhysicalDeviceProperties.deviceName */
  char vendor[32];            /* GPU vendor name from vendorID (qualcomm, arm, ...) */
  char gpu_family[16];        /* adreno, mali, xclipse, powervr, swiftshader, unknown */
  char fallback_reason[160];  /* why the preferred provider was not used, or "none" */
  unsigned int vendor_id;
  unsigned int device_id;
  unsigned int driver_id;
  unsigned int api_major;
  unsigned int api_minor;
  unsigned int api_patch;
  int bcn;                    /* textureCompressionBC (BCn textures) */
  int extmem_fd;              /* VK_KHR_external_memory_fd */
  int dmabuf;                 /* VK_EXT_external_memory_dma_buf */
  int gpl;                    /* VK_EXT_graphics_pipeline_library */
  int graphics_queue;
  int android_surface;        /* VK_KHR_surface + VK_KHR_android_surface */
  int single_process;         /* android_surface && graphics_queue */
  int cross_process;          /* external memory fd + dma_buf (cross-process sharing only) */
  int software;               /* VK_PHYSICAL_DEVICE_TYPE_CPU (SwiftShader/lavapipe) */
  int turnip_installed;       /* user Turnip driver found and passed ELF checks */
  long host_page_bytes;
  int requires_16k_shim;
} PocketntVkCaps;

int pocketnt_vk_probe_caps(PocketntVkCaps* out);
int pocketnt_vk_triangle_run(char* report, int cap);

struct PocketntCpuGate;

/* Builds the shared device report JSON into out. Returns the JSON length,
 * or a negative value when out is too small or a pointer is null. */
int pocketnt_report_json(char* out, int cap, const PocketntVkCaps* caps,
                         const struct PocketntCpuGate* cpu, int abi_bits,
                         unsigned long elf_load_align, int elf16k,
                         const char* triangle_report, int triangle_rc,
                         const char* turnip_report, int turnip_rc,
                         const char* surface_report, int surface_rc);

/* On-screen Vulkan triangle rendered to an Android Surface swapchain.
 * create() sets up a swapchain for the native window and presents one frame.
 * render() presents another frame and recreates the swapchain on resize,
 * VK_ERROR_OUT_OF_DATE_KHR, or VK_SUBOPTIMAL_KHR. Returns 0 on success, -2
 * when the app must destroy and recreate the surface (and fall back to the
 * status screen if that fails), or -1 on another error. */
typedef struct PocketntVkSurface PocketntVkSurface;
PocketntVkSurface* pocketnt_vk_surface_create(void* native_window, char* report,
                                              int cap);
int pocketnt_vk_surface_render(PocketntVkSurface* surface, char* report, int cap);
/* Presents a CPU-rendered UI canvas (0xRRGGBB pixels, top row first) through
 * the existing Vulkan swapchain. Used so the app never calls ANativeWindow_lock
 * on an ANativeWindow owned by Vulkan. Returns 0 on success, -2 when the
 * surface must be destroyed and recreated, or -1 on another error. */
int pocketnt_vk_surface_present_canvas(PocketntVkSurface* surface,
                                       const unsigned int* pixels, int width,
                                       int height, char* report, int cap);
void pocketnt_vk_surface_destroy(PocketntVkSurface* surface);
const char* pocketnt_vk_abi_name(void);
int pocketnt_vk_abi_bits(void);
const char* pocketnt_vk_status_text(int status);

/* App-private data dirs used to install and load user Turnip ZIP drivers. */
void pocketnt_vk_set_data_dirs(const char* internal_dir, const char* external_dir);
/* Optional explicit Turnip ZIP path (probe tests). Empty clears the override. */
void pocketnt_vk_turnip_source(const char* zip_path);
/* Imports/validates the Turnip ZIP. Returns 0 when a driver is ready. */
int pocketnt_vk_turnip_prepare(char* report, int cap);

#ifdef __cplusplus
}
#endif
