#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pocketnt::m4 {

/* Item 4: runtime loader/config hooks for DXVK (D3D9-11) and VKD3D-Proton
 * (D3D12) plus Vulkan ICD discovery.
 *
 * No graphics DLL or ICD is bundled or executed here. The hooks scan the
 * app-private prefix system32 directory for DXVK/VKD3D-Proton DLL names,
 * build the WINEDLLOVERRIDES and DXVK_CONFIG strings, and find a readable
 * non-empty Vulkan ICD JSON file for VK_ICD_FILENAMES. Shared-storage paths
 * are rejected for ICD files. */

struct GfxDllSet {
  bool dxgi = false;
  bool d3d8 = false;
  bool d3d9 = false;
  bool d3d10core = false;
  bool d3d11 = false;
  bool d3d12 = false;
  int dxvk_present = 0;   /* dxgi + at least one D3D8-11 DLL */
  int vkd3d_present = 0;  /* d3d12 present */
};

struct GfxRuntimeConfig {
  GfxDllSet dlls;
  int dxvk_hook = 0;
  int vkd3d_hook = 0;
  std::string dll_overrides; /* WINEDLLOVERRIDES addition; empty when off */
  std::string dxvk_config;   /* DXVK_CONFIG caps/frame pacing string */
};

/* Scans a system32-like directory (case-insensitive DLL names) for DXVK and
 * VKD3D-Proton DLLs. A missing directory returns an empty set. */
GfxDllSet scan_gfx_dlls(const std::string& system32_dir);

/* Builds loader hooks from found DLLs, Safe Mode, VRAM cap, and D3D9 frame
 * pacing target. Safe Mode disables all hooks and DLL overrides. */
GfxRuntimeConfig build_gfx_runtime(const GfxDllSet& dlls, int safe_mode,
                                   uint64_t vram_cap_mb,
                                   int d3d9_frame_pacing_fps);

struct IcdProbeResult {
  int found = 0;
  std::string path;               /* first valid ICD JSON file */
  std::vector<std::string> candidates;
  std::vector<std::string> valid;
  std::vector<std::string> invalid;
  std::string env_value;          /* VK_ICD_FILENAMES value for the child */
};

/* True when path is an absolute, safe, non-shared-storage *.json path. */
bool icd_path_allowed(const std::string& path);

/* Finds a usable Vulkan ICD JSON. A valid VK_ICD_FILENAMES (or
 * VK_DRIVER_FILES) entry wins; otherwise explicit_dirs are scanned in order
 * for readable non-empty *.json files. Shared-storage paths are rejected. */
IcdProbeResult discover_vulkan_icd(const std::vector<std::string>& explicit_dirs,
                                   const char* env_icd_filenames,
                                   const char* env_driver_files);

}  // namespace pocketnt::m4
