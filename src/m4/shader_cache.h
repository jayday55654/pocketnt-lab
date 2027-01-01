#pragma once
#include <cstddef>
#include <string>

namespace pocketnt::m4 {

/* Persistent shader cache path/hash helper. Paths stay inside an explicit
 * app-private data directory; shared storage is rejected. The cache directory
 * is version-keyed by cache format and by the GPU/driver fingerprint, and each
 * entry is keyed by a pipeline key hash. No Wine or Vulkan dependency. */

struct GpuFingerprint {
  std::string driver_name;
  std::string driver_info;
  unsigned int vendor_id = 0;
  unsigned int device_id = 0;
  unsigned int driver_id = 0;
  unsigned int api_major = 0;
  unsigned int api_minor = 0;
  unsigned int api_patch = 0;
  long host_page_bytes = 0;
  unsigned int cache_format_version = 1;
};

/* Lowercase hex SHA-256 of data (64 characters). */
std::string sha256_hex(const void* data, size_t len);

/* SHA-256 hex of the canonical GPU/driver fingerprint string. Changes when the
 * cache format version, driver strings, IDs, API version, or page size change. */
std::string shader_cache_gpu_key(const GpuFingerprint& fp);

/* <app_data_dir>/shader-cache/v<format>/<first 16 hex of gpu key>.
 * Returns an empty string and sets *ok=false for a missing or blocked app data
 * directory or cache_format_version == 0. */
std::string shader_cache_dir(const char* app_data_dir,
                             const GpuFingerprint& fp, bool* ok);

/* <cache dir>/<sha256(pipeline_key)>.bin. Returns an empty string and sets
 * *ok=false for blocked paths, invalid fingerprint, or an empty pipeline key. */
std::string shader_cache_entry_path(const char* app_data_dir,
                                    const GpuFingerprint& fp,
                                    const void* pipeline_key, size_t key_len,
                                    bool* ok);

/* Creates an app-private cache directory tree (components must be real
 * directories; symlink components are rejected). Returns false for shared
 * storage, traversal, or I/O errors. */
bool shader_cache_ensure_dir(const char* cache_dir);

}  // namespace pocketnt::m4
