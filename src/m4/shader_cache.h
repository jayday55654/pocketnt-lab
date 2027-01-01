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

/* Self-healing cache crash marker. A marker file lives next to the cache in
 * <app_data>/shader-cache/launch.marker while a launch is in progress. When a
 * previous launch did not end cleanly (process crash, kill, or non-zero exit),
 * the next launch quarantines the GPU-keyed cache directory and starts fresh,
 * so corrupted shader/runtime cache files cannot repeat the same crash.
 * Only app-private absolute paths are accepted; shared storage and traversal
 * are rejected. */

/* <app_data_dir>/shader-cache/launch.marker, or empty for a blocked path. */
std::string shader_cache_marker_path(const char* app_data_dir);

/* Starts a launch. If the marker already exists, the previous launch failed:
 * the cache directory is quarantined (renamed to <cache_dir>.quarantine after
 * removing an older quarantine) and recreated empty. Writes the marker on
 * success. Returns 1 when a stale cache was quarantined, 0 on a clean start,
 * -1 for blocked paths or I/O errors. report (optional) receives "CLEAN",
 * "QUARANTINED", or "BLOCKED". */
int shader_cache_launch_begin(const char* app_data_dir, const char* cache_dir,
                              char* report, int report_cap);

/* Ends a launch. clean_exit != 0 removes the marker; clean_exit == 0 keeps it
 * so the next shader_cache_launch_begin quarantines the cache. Returns 0 on
 * success, -1 for blocked paths or I/O errors. */
int shader_cache_launch_end(const char* app_data_dir, int clean_exit);

}  // namespace pocketnt::m4
