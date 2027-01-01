#pragma once
#include <cstddef>

namespace pocketnt::path_gate {

/* True when the path starts with a shared-storage prefix at a path-component
 * boundary: /sdcard, /storage, /mnt, /media, /data/media. */
bool is_blocked_shared_prefix(const char* path);

/* True for a null/empty path, a blocked shared-storage prefix, a path with a
 * ".." component, or a path whose realpath resolves to blocked shared storage. */
bool is_blocked_shared_path(const char* path);

/* True when the path is absolute, has no ".." component, has no control
 * characters, and is not blocked shared storage. */
bool is_safe_absolute_path(const char* path);

/* True when both paths are absolute and free of "..", and path equals root or
 * is inside root at a path-component boundary. */
bool is_within_root(const char* root, const char* path);

}
