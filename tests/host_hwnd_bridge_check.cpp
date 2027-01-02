#include "hwnd_bridge.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using pocketnt::gpu::HwndBinding;
using pocketnt::gpu::HwndBridge;
using pocketnt::gpu::HwndBridgeConfig;
using pocketnt::gpu::HwndBridgeStats;

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

struct MockState {
  int create_calls = 0;
  int destroy_calls = 0;
  void* last_instance = nullptr;
  void* last_window = nullptr;
  void* last_surface = nullptr;
  bool fail_create = false;
  char last_error[160] = {};
};

MockState g_mock;

bool mock_create(void* instance, void* native_window, void** surface_out,
                 char* error, size_t error_cap) {
  ++g_mock.create_calls;
  g_mock.last_instance = instance;
  g_mock.last_window = native_window;
  if (g_mock.fail_create) {
    if (error && error_cap) std::snprintf(error, error_cap, "mock failure");
    return false;
  }
  // Fake non-null VkSurfaceKHR handle.
  void* surface = reinterpret_cast<void*>(static_cast<uintptr_t>(0x5000));
  g_mock.last_surface = surface;
  if (surface_out) *surface_out = surface;
  return true;
}

void mock_destroy(void* instance, void* surface) {
  ++g_mock.destroy_calls;
  g_mock.last_instance = instance;
  g_mock.last_surface = surface;
}

bool read_file(const std::string& path, std::string* out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  *out = ss.str();
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string src = argc > 1 ? argv[1] : ".";
  const uintptr_t instance_tag = 0x2222;
  const uintptr_t window_tag = 0x1111;
  void* instance = reinterpret_cast<void*>(instance_tag);
  void* window = reinterpret_cast<void*>(window_tag);

  // Android platform source wiring (compiled only in Android builds).
  std::string android_src, header, cmake;
  check(read_file(src + "/src/gpu-vk/hwnd_bridge_android.cpp", &android_src),
        "android bridge source exists");
  check(android_src.find("vkCreateAndroidSurfaceKHR") != std::string::npos &&
            android_src.find("VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR") !=
                std::string::npos &&
            android_src.find("VK_KHR_android_surface") != std::string::npos &&
            android_src.find("ANativeWindow") != std::string::npos &&
            android_src.find("vkGetInstanceProcAddr") != std::string::npos,
        "android bridge calls vkCreateAndroidSurfaceKHR with ANativeWindow");
  check(read_file(src + "/src/gpu-vk/hwnd_bridge.h", &header) &&
            header.find("vkCreateAndroidSurfaceKHR") != std::string::npos &&
            header.find("VK_KHR_android_surface") != std::string::npos,
        "bridge header documents the VK_KHR_android_surface contract");
  check(read_file(src + "/CMakeLists.txt", &cmake) &&
            cmake.find("src/gpu-vk/hwnd_bridge.cpp") != std::string::npos &&
            cmake.find("src/gpu-vk/hwnd_bridge_android.cpp") != std::string::npos,
        "CMakeLists builds portable and Android bridge sources");

  HwndBridgeConfig cfg;
  cfg.max_bindings = 2;
  cfg.require_16k = 1;
  cfg.host_page_bytes = 16384;
  cfg.create_surface = mock_create;
  cfg.destroy_surface = mock_destroy;
  HwndBridge bridge(cfg);

  // Argument and policy checks.
  check(bridge.bind(0, window, instance, 800, 600) ==
            pocketnt::gpu::kHwndErrArg,
        "bind rejects zero HWND");
  check(bridge.bind(0x100, nullptr, instance, 800, 600) ==
            pocketnt::gpu::kHwndErrArg,
        "bind rejects null ANativeWindow");
  check(bridge.bind(0x100, window, nullptr, 800, 600) ==
            pocketnt::gpu::kHwndErrArg,
        "bind rejects null VkInstance");
  check(bridge.bind(0x100, window, instance, 0, 600) ==
            pocketnt::gpu::kHwndErrArg,
        "bind rejects zero width");
  HwndBridgeConfig no_cb = cfg;
  no_cb.create_surface = nullptr;
  HwndBridge no_cb_bridge(no_cb);
  check(no_cb_bridge.bind(0x100, window, instance, 800, 600) ==
            pocketnt::gpu::kHwndErrSurface,
        "bind without bridge callback is rejected");

  HwndBridgeConfig small_page = cfg;
  small_page.host_page_bytes = 4096;
  small_page.require_16k = 1;
  HwndBridge small_bridge(small_page);
  check(small_bridge.bind(0x100, window, instance, 800, 600) ==
            pocketnt::gpu::kHwndErrArg,
        "16 KB requirement rejects a 4 KB host page");
  small_page.require_16k = 0;
  HwndBridge small_ok(small_page);
  check(small_ok.bind(0x100, window, instance, 800, 600) ==
            pocketnt::gpu::kHwndOk,
        "binding works when 16 KB requirement is disabled");

  // Successful bind, present, resize.
  g_mock = MockState{};
  check(bridge.bind(0x100, window, instance, 1920, 1080) ==
            pocketnt::gpu::kHwndOk,
        "bind creates Android surface for HWND");
  check(g_mock.create_calls == 1 && g_mock.last_instance == instance &&
            g_mock.last_window == window &&
            g_mock.last_surface ==
                reinterpret_cast<void*>(static_cast<uintptr_t>(0x5000)),
        "bind forwards VkInstance and ANativeWindow to create callback");
  HwndBinding b;
  check(bridge.find(0x100, &b) && b.hwnd == 0x100 &&
            b.native_window == window && b.instance == instance &&
            b.vk_surface == g_mock.last_surface && b.width == 1920 &&
            b.height == 1080 && b.presented_frames == 0,
        "binding stores HWND, ANativeWindow, instance, surface, and size");
  check(bridge.bind(0x100, window, instance, 800, 600) ==
            pocketnt::gpu::kHwndErrDuplicate,
        "duplicate HWND is rejected");

  check(bridge.present(0x100) == pocketnt::gpu::kHwndOk &&
            bridge.find(0x100, &b) && b.presented_frames == 1 &&
            bridge.stats().present_calls == 1,
        "present records the bound surface call");
  check(bridge.present(0x999) == pocketnt::gpu::kHwndErrNotFound,
        "present on unknown HWND fails");
  check(bridge.resize(0x100, 1280, 720) == pocketnt::gpu::kHwndOk &&
            bridge.find(0x100, &b) && b.width == 1280 && b.height == 720 &&
            b.resize_events == 1,
        "resize updates bound surface size");
  check(bridge.resize(0x100, 0, 720) == pocketnt::gpu::kHwndErrArg &&
            bridge.resize(0x999, 10, 10) == pocketnt::gpu::kHwndErrNotFound,
        "resize validates arguments and HWND");

  // Limit and sorted enumeration.
  check(bridge.bind(0x200, window, instance, 640, 480) ==
            pocketnt::gpu::kHwndOk,
        "second HWND binds");
  check(bridge.bind(0x300, window, instance, 640, 480) ==
            pocketnt::gpu::kHwndErrLimit,
        "binding limit is enforced");
  auto list = bridge.bindings();
  check(list.size() == 2 && list[0].hwnd == 0x100 && list[1].hwnd == 0x200,
        "bindings() lists active HWNDs in order");
  HwndBridgeStats st = bridge.stats();
  check(st.active_bindings == 2 && st.max_bindings == 2 &&
            st.surfaces_created == 2 && st.surfaces_destroyed == 0,
        "bridge stats track active and created surfaces");

  // Create failure leaves no binding.
  g_mock.fail_create = true;
  HwndBridgeConfig fail_cfg = cfg;
  fail_cfg.max_bindings = 4;
  HwndBridge fail_bridge(fail_cfg);
  check(fail_bridge.bind(0x400, window, instance, 800, 600) ==
            pocketnt::gpu::kHwndErrSurface &&
            fail_bridge.stats().active_bindings == 0 &&
            !fail_bridge.find(0x400, &b),
        "surface creation failure leaves no binding");
  g_mock.fail_create = false;

  // Unbind destroys the VkSurfaceKHR once.
  int destroys_before = g_mock.destroy_calls;
  check(bridge.unbind(0x100) == pocketnt::gpu::kHwndOk &&
            g_mock.destroy_calls == destroys_before + 1 &&
            g_mock.last_surface ==
                reinterpret_cast<void*>(static_cast<uintptr_t>(0x5000)) &&
            bridge.stats().active_bindings == 1 &&
            bridge.stats().surfaces_destroyed == 1,
        "unbind destroys the bound VkSurfaceKHR");
  check(bridge.unbind(0x100) == pocketnt::gpu::kHwndErrNotFound &&
            bridge.unbind(0) == pocketnt::gpu::kHwndErrArg,
        "unbind rejects unknown or zero HWND");

  bridge.reset(cfg);
  check(bridge.stats().active_bindings == 0 &&
            bridge.stats().surfaces_created == 0 && bridge.bindings().empty(),
        "reset clears bindings and stats");

  std::printf("hwnd_bridge_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
