#pragma once
#include <string>

namespace pocketnt::win32compat {

/* Item 8: case-insensitive Win32 path resolver for case-sensitive
 * Linux/Android filesystems. Win32 paths ("C:\\Windows\\System32\\Kernel32.dll")
 * are mapped onto a host root directory. Lookup prefers an exact-case match;
 * otherwise a unique case-insensitive match is used. ".." components and
 * malformed paths are rejected so a lookup cannot escape the root. */

/* Converts a Win32 path to POSIX text: backslashes become '/', a leading
 * drive ("C:") is dropped, repeated separators and "." components are
 * removed. Returns false on empty input, NUL bytes, or ".." components.
 * Drive-absolute paths ("C:\foo") become "/foo"; relative paths stay
 * relative. */
bool win_path_to_posix(const std::string& win_path, std::string* out);

/* True for "C:\\...", "C:/...", "\\..." or "/..." style Win32 paths. */
bool win_path_is_absolute(const std::string& win_path);

/* ASCII case-insensitive name/path compare. */
bool win_name_equals_ci(const std::string& a, const std::string& b);

/* Resolves win_path under root_dir on the real filesystem.
 * Returns 0 when found (out_path receives the real host path with the
 * on-disk casing), 1 when a component is missing, or -1 on a bad argument,
 * invalid Win32 path, or ".." escape attempt (error receives a short text
 * when non-null). Drive-absolute paths are resolved relative to root_dir. */
int case_resolve_path(const std::string& root_dir, const std::string& win_path,
                      std::string* out_path, std::string* error);

}  // namespace pocketnt::win32compat
