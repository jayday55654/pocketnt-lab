// Item 3: Android platform callbacks for the HWND -> ANativeWindow bridge.
// Compiled only for Android builds. Creates the swapchain surface with
// vkCreateAndroidSurfaceKHR (VK_KHR_android_surface) resolved through
// vkGetInstanceProcAddr, so the app keeps loading libvulkan.so dynamically.
#if defined(__ANDROID__)

#include "hwnd_bridge.h"

#include <android/native_window.h>
#include <dlfcn.h>
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR 1
#endif
#include <vulkan/vulkan.h>

#include <cstdio>
#include <cstring>

static_assert(sizeof(VkSurfaceKHR) == sizeof(void*),
              "VkSurfaceKHR must fit in void* for the HWND bridge");

namespace pocketnt::gpu {

namespace {

struct AndroidVkApi {
  PFN_vkGetInstanceProcAddr get_instance_proc = nullptr;
  PFN_vkCreateAndroidSurfaceKHR create_android_surface = nullptr;
  PFN_vkDestroySurfaceKHR destroy_surface = nullptr;
};

void set_error(char* error, size_t cap, const char* text) {
  if (error && cap > 0) std::snprintf(error, cap, "%s", text);
}

AndroidVkApi resolve_api(VkInstance instance) {
  AndroidVkApi api{};
  void* lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    set_error(nullptr, 0, "");
    return api;
  }
  api.get_instance_proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
      dlsym(lib, "vkGetInstanceProcAddr"));
  if (!api.get_instance_proc) {
    dlclose(lib);
    return api;
  }
  api.create_android_surface =
      reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(
          api.get_instance_proc(instance, "vkCreateAndroidSurfaceKHR"));
  api.destroy_surface = reinterpret_cast<PFN_vkDestroySurfaceKHR>(
      api.get_instance_proc(instance, "vkDestroySurfaceKHR"));
  return api;
}

}  // namespace

bool android_create_android_surface(void* instance, void* native_window,
                                    void** surface_out, char* error,
                                    size_t error_cap) {
  if (surface_out) *surface_out = nullptr;
  if (!instance || !native_window || !surface_out) {
    set_error(error, error_cap, "missing Vulkan instance or ANativeWindow");
    return false;
  }
  AndroidVkApi api = resolve_api(static_cast<VkInstance>(instance));
  if (!api.create_android_surface) {
    set_error(error, error_cap,
              "vkCreateAndroidSurfaceKHR unavailable (VK_KHR_android_surface)");
    return false;
  }
  VkAndroidSurfaceCreateInfoKHR info{};
  info.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
  info.pNext = nullptr;
  info.flags = 0;
  info.window = static_cast<ANativeWindow*>(native_window);
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  VkResult result = api.create_android_surface(
      static_cast<VkInstance>(instance), &info, nullptr, &surface);
  if (result != VK_SUCCESS || surface == VK_NULL_HANDLE) {
    char msg[96];
    std::snprintf(msg, sizeof(msg),
                  "vkCreateAndroidSurfaceKHR failed (%d)", static_cast<int>(result));
    set_error(error, error_cap, msg);
    return false;
  }
  *surface_out = reinterpret_cast<void*>(surface);
  return true;
}

void android_destroy_android_surface(void* instance, void* surface) {
  if (!instance || !surface) return;
  AndroidVkApi api = resolve_api(static_cast<VkInstance>(instance));
  if (!api.destroy_surface) return;
  api.destroy_surface(static_cast<VkInstance>(instance),
                      reinterpret_cast<VkSurfaceKHR>(surface), nullptr);
}

}  // namespace pocketnt::gpu

#endif  // __ANDROID__
