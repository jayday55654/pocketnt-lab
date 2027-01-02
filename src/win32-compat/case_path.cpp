#include "case_path.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>
#include <vector>

namespace pocketnt::win32compat {

namespace fs = std::filesystem;

namespace {

bool is_drive_prefix(const std::string& p) {
  return p.size() >= 2 && std::isalpha(static_cast<unsigned char>(p[0])) &&
         p[1] == ':';
}

char lower_ascii(char c) {
  if (c >= 'A' && c <= 'Z') return static_cast<char>(c - 'A' + 'a');
  return c;
}

std::string lower_str(const std::string& s) {
  std::string out = s;
  for (char& c : out) c = lower_ascii(c);
  return out;
}

}  // namespace

bool win_name_equals_ci(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (lower_ascii(a[i]) != lower_ascii(b[i])) return false;
  }
  return true;
}

bool win_path_is_absolute(const std::string& win_path) {
  if (win_path.empty()) return false;
  if (win_path[0] == '\\' || win_path[0] == '/') return true;
  return is_drive_prefix(win_path);
}

bool win_path_to_posix(const std::string& win_path, std::string* out) {
  if (!out) return false;
  out->clear();
  if (win_path.empty()) return false;
  if (win_path.find('\0') != std::string::npos) return false;

  std::string p = win_path;
  for (char& c : p) {
    if (c == '\\') c = '/';
  }
  bool absolute = false;
  if (is_drive_prefix(p)) {
    absolute = true;
    p.erase(0, 2);
  } else if (!p.empty() && p[0] == '/') {
    absolute = true;
  }

  std::vector<std::string> parts;
  size_t i = 0;
  while (i <= p.size()) {
    size_t slash = p.find('/', i);
    if (slash == std::string::npos) slash = p.size();
    std::string comp = p.substr(i, slash - i);
    if (!comp.empty() && comp != ".") {
      if (comp == "..") return false;
      if (comp.find('\0') != std::string::npos) return false;
      parts.push_back(comp);
    }
    if (slash == p.size()) break;
    i = slash + 1;
  }

  std::string result = absolute ? "/" : "";
  for (size_t k = 0; k < parts.size(); ++k) {
    if (k > 0) result.push_back('/');
    result += parts[k];
  }
  *out = result;
  return true;
}

int case_resolve_path(const std::string& root_dir, const std::string& win_path,
                      std::string* out_path, std::string* error) {
  if (out_path) out_path->clear();
  auto set_error = [&](const char* msg) {
    if (error) *error = msg;
  };
  if (root_dir.empty() || win_path.empty() || !out_path) {
    set_error("empty root or path");
    return -1;
  }

  std::string posix;
  if (!win_path_to_posix(win_path, &posix)) {
    set_error("invalid Win32 path");
    return -1;
  }

  fs::path current(root_dir);
  std::error_code ec;
  if (!fs::is_directory(current, ec)) {
    set_error("root directory missing");
    return -1;
  }
  if (posix == "/" || posix.empty()) {
    *out_path = current.string();
    return 0;
  }

  std::vector<std::string> parts;
  size_t i = posix[0] == '/' ? 1 : 0;
  while (i <= posix.size()) {
    size_t slash = posix.find('/', i);
    if (slash == std::string::npos) slash = posix.size();
    if (slash > i) parts.push_back(posix.substr(i, slash - i));
    if (slash == posix.size()) break;
    i = slash + 1;
  }

  for (size_t idx = 0; idx < parts.size(); ++idx) {
    const std::string& part = parts[idx];
    bool last = (idx + 1 == parts.size());
    fs::path exact = current / part;
    std::error_code e;
    fs::file_status st = fs::status(exact, e);
    if (!e && fs::exists(st) &&
        (last ? true : fs::is_directory(st))) {
      current = exact;
      continue;
    }

    std::vector<std::string> matches;
    fs::directory_iterator it(current, fs::directory_options::skip_permission_denied, e);
    if (e) {
      set_error("cannot list directory");
      return 1;
    }
    for (const auto& entry : it) {
      std::string name = entry.path().filename().string();
      if (!win_name_equals_ci(name, part)) continue;
      if (!last && !entry.is_directory(e)) continue;
      matches.push_back(name);
    }
    if (matches.empty()) {
      if (error) *error = "not found: " + part;
      return 1;
    }
    std::sort(matches.begin(), matches.end(),
              [](const std::string& a, const std::string& b) {
                return lower_str(a) < lower_str(b) ||
                       (lower_str(a) == lower_str(b) && a < b);
              });
    // Prefer an exact-case match even if the directory iteration order hid it.
    auto exact_it = std::find(matches.begin(), matches.end(), part);
    current = current / (exact_it != matches.end() ? *exact_it : matches.front());
  }

  *out_path = current.string();
  return 0;
}

}  // namespace pocketnt::win32compat
