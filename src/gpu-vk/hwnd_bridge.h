#pragma once
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace pocketnt::gpu {

/* Item 3: bridge Win32 HWND swapchain surfaces to an Android ANativeWindow via
 * VK_KHR_android_surface (vkCreateAndroidSurfaceKHR).
 *
 * HWNDs are opaque guest handle tokens (uintptr_t). Each binding records the
 * ANativeWindow pointer, the VkInstance and the VkSurfaceKHR returned by the
 * platform create callback. The portable core has no Android or Vulkan header
 * dependency and is host-tested with mock callbacks. On Android,
 * hwnd_bridge_android.cpp implements the create/destroy callbacks with
 * vkGetInstanceProcAddr(vkCreateAndroidSurfaceKHR) and a real ANativeWindow.
 * Present calls only advance the bound surface bookkeeping; no frame is
 * faked and no Windows stdout is claimed. */

using HwndHandle = uintptr_t;
using CreateAndroidSurfaceFn = bool (*)(void* instance, void* native_window,
                                        void** surface_out, char* error,
                                        size_t error_cap);
using DestroyAndroidSurfaceFn = void (*)(void* instance, void* surface);

struct HwndBinding {
  HwndHandle hwnd = 0;
  void* native_window = nullptr;
  void* vk_surface = nullptr;
  void* instance = nullptr;
  uint32_t width = 0;
  uint32_t height = 0;
  uint64_t presented_frames = 0;
  uint64_t resize_events = 0;
};

enum HwndBridgeResult {
  kHwndOk = 0,
  kHwndErrArg = -1,
  kHwndErrDuplicate = -2,
  kHwndErrNotFound = -3,
  kHwndErrLimit = -4,
  kHwndErrSurface = -5,
};

struct HwndBridgeStats {
  uint32_t active_bindings = 0;
  uint32_t max_bindings = 0;
  uint64_t surfaces_created = 0;
  uint64_t surfaces_destroyed = 0;
  uint64_t present_calls = 0;
};

struct HwndBridgeConfig {
  uint32_t max_bindings = 16;
  int require_16k = 1; /* binding refuses surfaces when host page size is < 16 KB */
  uint32_t host_page_bytes = 16384;
  CreateAndroidSurfaceFn create_surface = nullptr;
  DestroyAndroidSurfaceFn destroy_surface = nullptr;
};

class HwndBridge {
 public:
  HwndBridge() = default;
  explicit HwndBridge(const HwndBridgeConfig& cfg);
  void reset(const HwndBridgeConfig& cfg);
  void set_callbacks(CreateAndroidSurfaceFn create,
                     DestroyAndroidSurfaceFn destroy);

  /* Creates the VkSurfaceKHR through the Android callback and records the
   * HWND -> ANativeWindow binding. */
  int bind(HwndHandle hwnd, void* native_window, void* instance,
           uint32_t width, uint32_t height);
  int resize(HwndHandle hwnd, uint32_t width, uint32_t height);
  /* Records one present on the bound surface. No frames are synthesized. */
  int present(HwndHandle hwnd);
  int unbind(HwndHandle hwnd);

  bool find(HwndHandle hwnd, HwndBinding* out) const;
  std::vector<HwndBinding> bindings() const;
  HwndBridgeStats stats() const;
  const HwndBridgeConfig& config() const { return cfg_; }

 private:
  HwndBridgeConfig cfg_{};
  std::unordered_map<HwndHandle, HwndBinding> bindings_;
  HwndBridgeStats stats_{};
};

#if defined(__ANDROID__)
/* Real Android callback implementation (hwnd_bridge_android.cpp). Requires a
 * non-null VkInstance and ANativeWindow; returns a VkSurfaceKHR cast to void*
 * created with vkCreateAndroidSurfaceKHR (VK_KHR_android_surface). */
bool android_create_android_surface(void* instance, void* native_window,
                                    void** surface_out, char* error,
                                    size_t error_cap);
void android_destroy_android_surface(void* instance, void* surface);
#endif

}  // namespace pocketnt::gpu
