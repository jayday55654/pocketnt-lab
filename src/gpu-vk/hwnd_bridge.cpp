#include "hwnd_bridge.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace pocketnt::gpu {

HwndBridge::HwndBridge(const HwndBridgeConfig& cfg) { reset(cfg); }

void HwndBridge::reset(const HwndBridgeConfig& cfg) {
  cfg_ = cfg;
  if (cfg_.max_bindings == 0) cfg_.max_bindings = 1;
  bindings_.clear();
  stats_ = HwndBridgeStats{};
  stats_.max_bindings = cfg_.max_bindings;
}

void HwndBridge::set_callbacks(CreateAndroidSurfaceFn create,
                               DestroyAndroidSurfaceFn destroy) {
  cfg_.create_surface = create;
  cfg_.destroy_surface = destroy;
}

int HwndBridge::bind(HwndHandle hwnd, void* native_window, void* instance,
                     uint32_t width, uint32_t height) {
  if (hwnd == 0 || !native_window || !instance || width == 0 || height == 0) {
    return kHwndErrArg;
  }
  if (cfg_.require_16k && cfg_.host_page_bytes < 16384) {
    return kHwndErrArg;
  }
  if (bindings_.count(hwnd)) return kHwndErrDuplicate;
  if (bindings_.size() >= cfg_.max_bindings) return kHwndErrLimit;
  if (!cfg_.create_surface) return kHwndErrSurface;

  void* surface = nullptr;
  char error[160] = {};
  bool ok = cfg_.create_surface(instance, native_window, &surface, error,
                                sizeof(error));
  if (!ok || !surface) return kHwndErrSurface;

  HwndBinding binding;
  binding.hwnd = hwnd;
  binding.native_window = native_window;
  binding.vk_surface = surface;
  binding.instance = instance;
  binding.width = width;
  binding.height = height;
  bindings_[hwnd] = binding;
  stats_.active_bindings = static_cast<uint32_t>(bindings_.size());
  ++stats_.surfaces_created;
  return kHwndOk;
}

int HwndBridge::resize(HwndHandle hwnd, uint32_t width, uint32_t height) {
  if (hwnd == 0 || width == 0 || height == 0) return kHwndErrArg;
  auto it = bindings_.find(hwnd);
  if (it == bindings_.end()) return kHwndErrNotFound;
  it->second.width = width;
  it->second.height = height;
  ++it->second.resize_events;
  return kHwndOk;
}

int HwndBridge::present(HwndHandle hwnd) {
  if (hwnd == 0) return kHwndErrArg;
  auto it = bindings_.find(hwnd);
  if (it == bindings_.end()) return kHwndErrNotFound;
  if (!it->second.vk_surface) return kHwndErrSurface;
  ++it->second.presented_frames;
  ++stats_.present_calls;
  return kHwndOk;
}

int HwndBridge::unbind(HwndHandle hwnd) {
  if (hwnd == 0) return kHwndErrArg;
  auto it = bindings_.find(hwnd);
  if (it == bindings_.end()) return kHwndErrNotFound;
  if (cfg_.destroy_surface && it->second.vk_surface) {
    cfg_.destroy_surface(it->second.instance, it->second.vk_surface);
    ++stats_.surfaces_destroyed;
  }
  bindings_.erase(it);
  stats_.active_bindings = static_cast<uint32_t>(bindings_.size());
  return kHwndOk;
}

bool HwndBridge::find(HwndHandle hwnd, HwndBinding* out) const {
  if (!out) return false;
  auto it = bindings_.find(hwnd);
  if (it == bindings_.end()) return false;
  *out = it->second;
  return true;
}

std::vector<HwndBinding> HwndBridge::bindings() const {
  std::vector<HwndBinding> out;
  out.reserve(bindings_.size());
  for (const auto& kv : bindings_) out.push_back(kv.second);
  std::sort(out.begin(), out.end(), [](const HwndBinding& a,
                                       const HwndBinding& b) {
    return a.hwnd < b.hwnd;
  });
  return out;
}

HwndBridgeStats HwndBridge::stats() const { return stats_; }

}  // namespace pocketnt::gpu
