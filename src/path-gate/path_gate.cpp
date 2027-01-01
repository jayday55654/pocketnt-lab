#include "path_gate.hpp"

#include <climits>
#include <cstdlib>
#include <cstring>
#include <string>

namespace pocketnt::path_gate {
namespace {

const char* const kBlocked[] = {"/sdcard", "/storage", "/mnt", "/media",
                                "/data/media"};

bool blocked_prefix(const char* path) {
  for (const char* prefix : kBlocked) {
    size_t n = std::strlen(prefix);
    if (std::strncmp(path, prefix, n) == 0 &&
        (path[n] == '\0' || path[n] == '/')) {
      return true;
    }
  }
  return false;
}

bool has_dotdot(const char* path) {
  const char* p = path;
  while (*p) {
    while (*p == '/') ++p;
    const char* start = p;
    while (*p && *p != '/') ++p;
    size_t len = static_cast<size_t>(p - start);
    if (len == 2 && start[0] == '.' && start[1] == '.') return true;
  }
  return false;
}

bool has_control(const char* path) {
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(path);
       *p; ++p) {
    if (*p < 0x20 || *p == 0x7f) return true;
  }
  return false;
}

std::string normalized(const char* path) {
  bool absolute = path[0] == '/';
  std::string out;
  const char* p = path;
  while (*p) {
    while (*p == '/') ++p;
    const char* start = p;
    while (*p && *p != '/') ++p;
    size_t len = static_cast<size_t>(p - start);
    if (len == 0 || (len == 1 && start[0] == '.')) continue;
    if (!out.empty()) out.push_back('/');
    out.append(start, len);
  }
  if (absolute) out.insert(out.begin(), '/');
  if (out.empty()) out = "/";
  return out;
}

}  // namespace

bool is_blocked_shared_prefix(const char* path) {
  return path && path[0] && blocked_prefix(path);
}

bool is_blocked_shared_path(const char* path) {
  if (!path || !path[0]) return true;
  if (blocked_prefix(path)) return true;
  if (has_dotdot(path)) return true;
  char resolved[PATH_MAX];
  if (realpath(path, resolved) && blocked_prefix(resolved)) return true;
  return false;
}

bool is_safe_absolute_path(const char* path) {
  if (!path || path[0] != '/') return false;
  if (has_control(path)) return false;
  if (blocked_prefix(path)) return false;
  if (has_dotdot(path)) return false;
  char resolved[PATH_MAX];
  if (realpath(path, resolved) && blocked_prefix(resolved)) return false;
  return true;
}

bool is_within_root(const char* root, const char* path) {
  if (!root || !path || root[0] != '/' || path[0] != '/') return false;
  if (has_dotdot(root) || has_dotdot(path)) return false;
  std::string r = normalized(root);
  std::string p = normalized(path);
  if (r == "/") return true;
  if (p == r) return true;
  if (p.size() > r.size() && p.compare(0, r.size(), r) == 0 &&
      p[r.size()] == '/') {
    return true;
  }
  return false;
}

}  // namespace pocketnt::path_gate
