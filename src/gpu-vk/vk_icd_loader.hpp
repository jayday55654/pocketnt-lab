#pragma once
#include <cstddef>

namespace pocketnt::vk {

enum class Provider { Auto, Adreno, PanVk, Xclipse, PowerVR, System };
enum class GpuFamily { Adreno, Mali, Xclipse, PowerVR, SwiftShader, Unknown };

constexpr int kMaxCandidates = 24;

struct Candidate {
  char provider[24];
  char path[192];
  char driver_name[64];
  bool system_loader = false;
  bool turnip = false;        /* load via adrenotools/linkernsbypass */
  bool user_supplied = false; /* strict 16 KB ELF + path checks */
};

struct CandidateList {
  Candidate items[kMaxCandidates];
  int count = 0;
};

const char* provider_name(Provider p);
Provider parse_provider(const char* text);

/* Maps a Vulkan HAL file name to a provider slot. */
const char* classify_hal_name(const char* file_name);

/* Runtime GPU family from system properties (never a phone model). */
GpuFamily detect_gpu_family();
const char* gpu_family_name(GpuFamily family);

/* Old scan helper kept for tests: explicit custom, matching HALs, system. */
void build_candidates(const char* const* dirs, int dir_count,
                      const char* explicit_path, Provider preferred,
                      CandidateList* out);

/* Device policy: explicit custom first. Adreno tries optional Turnip then
 * system Vulkan. Mali/Xclipse/PowerVR/unknown default to system Vulkan.
 * PanVK is opt-in only (POCKETNT_VK_PROVIDER=panvk). */
void build_device_candidates(GpuFamily family, Provider preferred,
                             const char* const* dirs, int dir_count,
                             const char* explicit_path,
                             const Candidate* turnip, CandidateList* out);

/* Android discovery: HAL dirs, POCKETNT_VK_ICD, POCKETNT_VK_PROVIDER. */
void discover_candidates(CandidateList* out);

int can_load_icd(const char* icd_path);

}
