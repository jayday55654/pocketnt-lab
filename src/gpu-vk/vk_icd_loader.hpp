#pragma once
#include <cstddef>

namespace pocketnt::vk {

enum class Provider { Auto, Adreno, PanVk, Xclipse, PowerVR, System };

constexpr int kMaxCandidates = 24;

struct Candidate {
  char provider[24];
  char path[192];
  bool system_loader;
};

struct CandidateList {
  Candidate items[kMaxCandidates];
  int count = 0;
};

const char* provider_name(Provider p);
Provider parse_provider(const char* text);

/* Maps a Vulkan HAL file name to a provider slot. */
const char* classify_hal_name(const char* file_name);

/* Builds an ordered candidate list: explicit path, matching HAL files, system loader. */
void build_candidates(const char* const* dirs, int dir_count,
                      const char* explicit_path, Provider preferred,
                      CandidateList* out);

/* Android discovery: HAL dirs, POCKETNT_VK_ICD, POCKETNT_VK_PROVIDER. */
void discover_candidates(CandidateList* out);

int can_load_icd(const char* icd_path);

}
