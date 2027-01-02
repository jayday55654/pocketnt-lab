#include "registry_stub.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace pocketnt::win32compat {

namespace {

char lower_ascii(char c) {
  if (c >= 'A' && c <= 'Z') return static_cast<char>(c - 'A' + 'a');
  return c;
}

std::string lower_str(const std::string& s) {
  std::string out = s;
  for (char& c : out) c = lower_ascii(c);
  return out;
}

std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

std::string canonical_hive(const std::string& root) {
  std::string low = lower_str(root);
  if (low == "hklm" || low == "hkey_local_machine") return "HKEY_LOCAL_MACHINE";
  if (low == "hkcu" || low == "hkey_current_user") return "HKEY_CURRENT_USER";
  if (low == "hkcr" || low == "hkey_classes_root") return "HKEY_CLASSES_ROOT";
  if (low == "hku" || low == "hkey_users") return "HKEY_USERS";
  if (low == "hkcc" || low == "hkey_current_config") return "HKEY_CURRENT_CONFIG";
  return "";
}

std::string json_escape(const std::string& in) {
  std::string out;
  out.reserve(in.size() + 8);
  for (unsigned char c : in) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  return out;
}

void skip_ws(const std::string& s, size_t& i) {
  while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
}

bool parse_json_string(const std::string& s, size_t& i, std::string* out,
                       std::string* error) {
  skip_ws(s, i);
  if (i >= s.size() || s[i] != '"') {
    if (error) *error = "expected string";
    return false;
  }
  ++i;
  std::string result;
  while (i < s.size()) {
    unsigned char c = static_cast<unsigned char>(s[i++]);
    if (c == '"') {
      *out = result;
      return true;
    }
    if (c < 0x20) {
      if (error) *error = "control character in string";
      return false;
    }
    if (c != '\\') {
      result.push_back(static_cast<char>(c));
      continue;
    }
    if (i >= s.size()) {
      if (error) *error = "truncated escape";
      return false;
    }
    char e = s[i++];
    switch (e) {
      case '"': result.push_back('"'); break;
      case '\\': result.push_back('\\'); break;
      case '/': result.push_back('/'); break;
      case 'b': result.push_back('\b'); break;
      case 'f': result.push_back('\f'); break;
      case 'n': result.push_back('\n'); break;
      case 'r': result.push_back('\r'); break;
      case 't': result.push_back('\t'); break;
      case 'u': {
        if (i + 4 > s.size()) {
          if (error) *error = "truncated unicode escape";
          return false;
        }
        unsigned cp = 0;
        for (int k = 0; k < 4; ++k) {
          char h = s[i + k];
          cp <<= 4;
          if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
          else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
          else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
          else {
            if (error) *error = "bad unicode escape";
            return false;
          }
        }
        i += 4;
        if (cp < 0x80) {
          result.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
          result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
          result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
          result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
          result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
          result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        break;
      }
      default:
        if (error) *error = "bad escape";
        return false;
    }
  }
  if (error) *error = "unterminated string";
  return false;
}

}  // namespace

bool RegistryStub::normalize_key(const std::string& key, std::string* out) {
  if (!out) return false;
  std::string text = trim(key);
  if (text.empty()) return false;
  for (char& c : text) {
    if (c == '/') c = '\\';
  }
  std::vector<std::string> parts;
  size_t i = 0;
  while (i <= text.size()) {
    size_t sep = text.find('\\', i);
    if (sep == std::string::npos) sep = text.size();
    std::string comp = text.substr(i, sep - i);
    if (!comp.empty()) {
      if (comp == "." || comp == "..") return false;
      parts.push_back(comp);
    }
    if (sep == text.size()) break;
    i = sep + 1;
  }
  if (parts.empty()) return false;
  std::string hive = canonical_hive(parts[0]);
  if (hive.empty()) return false;
  std::string result = hive;
  for (size_t k = 1; k < parts.size(); ++k) {
    result += "\\";
    result += parts[k];
  }
  *out = result;
  return true;
}

std::string RegistryStub::slot_key(const std::string& canonical_key,
                                   const std::string& name) {
  return lower_str(canonical_key) + "\x1f" + lower_str(name);
}

bool RegistryStub::set_value(const std::string& key, const std::string& name,
                             const std::string& data, const std::string& type) {
  std::string canon;
  if (!normalize_key(key, &canon)) return false;
  if (name.find('\0') != std::string::npos ||
      data.find('\0') != std::string::npos) {
    return false;
  }
  RegistryValue value;
  value.key = canon;
  value.name = name;
  value.data = data;
  value.type = type.empty() ? "REG_SZ" : type;
  store_[slot_key(canon, name)] = value;
  return true;
}

bool RegistryStub::get_value(const std::string& key, const std::string& name,
                             std::string* data_out) const {
  std::string canon;
  if (!normalize_key(key, &canon)) return false;
  auto it = store_.find(slot_key(canon, name));
  if (it == store_.end()) return false;
  if (data_out) *data_out = it->second.data;
  return true;
}

bool RegistryStub::delete_value(const std::string& key,
                                const std::string& name) {
  std::string canon;
  if (!normalize_key(key, &canon)) return false;
  return store_.erase(slot_key(canon, name)) > 0;
}

int RegistryStub::delete_key(const std::string& key) {
  std::string canon;
  if (!normalize_key(key, &canon)) return -1;
  std::string prefix = lower_str(canon);
  int removed = 0;
  for (auto it = store_.begin(); it != store_.end();) {
    const std::string& low = it->first;
    size_t sep = low.find('\x1f');
    std::string low_key = sep == std::string::npos ? low : low.substr(0, sep);
    bool match = low_key == prefix ||
                 (low_key.size() > prefix.size() &&
                  low_key.compare(0, prefix.size(), prefix) == 0 &&
                  low_key[prefix.size()] == '\\');
    if (match) {
      it = store_.erase(it);
      ++removed;
    } else {
      ++it;
    }
  }
  return removed;
}

bool RegistryStub::key_exists(const std::string& key) const {
  std::string canon;
  if (!normalize_key(key, &canon)) return false;
  std::string prefix = lower_str(canon);
  for (const auto& kv : store_) {
    size_t sep = kv.first.find('\x1f');
    std::string low_key =
        sep == std::string::npos ? kv.first : kv.first.substr(0, sep);
    if (low_key == prefix ||
        (low_key.size() > prefix.size() &&
         low_key.compare(0, prefix.size(), prefix) == 0 &&
         low_key[prefix.size()] == '\\')) {
      return true;
    }
  }
  return false;
}

void RegistryStub::clear() { store_.clear(); }

std::vector<RegistryValue> RegistryStub::values() const {
  std::vector<RegistryValue> out;
  out.reserve(store_.size());
  for (const auto& kv : store_) out.push_back(kv.second);
  std::sort(out.begin(), out.end(), [](const RegistryValue& a,
                                       const RegistryValue& b) {
    std::string ka = lower_str(a.key), kb = lower_str(b.key);
    if (ka != kb) return ka < kb;
    std::string na = lower_str(a.name), nb = lower_str(b.name);
    if (na != nb) return na < nb;
    return a.key < b.key || (a.key == b.key && a.name < b.name);
  });
  return out;
}

std::string RegistryStub::to_json() const {
  std::ostringstream os;
  os << "{\n  \"version\": 1,\n  \"values\": [";
  auto vals = values();
  for (size_t i = 0; i < vals.size(); ++i) {
    const auto& v = vals[i];
    os << (i == 0 ? "\n" : ",\n");
    os << "    {\"key\": \"" << json_escape(v.key) << "\", \"name\": \""
       << json_escape(v.name) << "\", \"data\": \"" << json_escape(v.data)
       << "\", \"type\": \"" << json_escape(v.type) << "\"}";
  }
  os << (vals.empty() ? "]\n}\n" : "\n  ]\n}\n");
  return os.str();
}

bool RegistryStub::from_json(const std::string& json, std::string* error) {
  auto set_error = [&](const char* msg) {
    if (error) *error = msg;
  };
  size_t i = 0;
  skip_ws(json, i);
  if (i >= json.size() || json[i] != '{') {
    set_error("expected object");
    return false;
  }
  ++i;
  bool saw_version = false;
  bool saw_values = false;
  std::map<std::string, RegistryValue> parsed;
  bool ok = true;
  skip_ws(json, i);
  if (i < json.size() && json[i] == '}') {
    set_error("missing version/values");
    return false;
  }
  while (ok && i < json.size()) {
    std::string field;
    if (!parse_json_string(json, i, &field, error)) return false;
    skip_ws(json, i);
    if (i >= json.size() || json[i] != ':') {
      set_error("expected ':'");
      return false;
    }
    ++i;
    skip_ws(json, i);
    if (field == "version") {
      if (i >= json.size() || json[i] != '1') {
        set_error("unsupported version");
        return false;
      }
      ++i;
      saw_version = true;
    } else if (field == "values") {
      if (i >= json.size() || json[i] != '[') {
        set_error("values must be an array");
        return false;
      }
      ++i;
      saw_values = true;
      skip_ws(json, i);
      if (i < json.size() && json[i] == ']') {
        ++i;
      } else {
        while (ok) {
          skip_ws(json, i);
          if (i >= json.size() || json[i] != '{') {
            set_error("expected value object");
            return false;
          }
          ++i;
          RegistryValue v;
          bool has_key = false, has_data = false;
          v.type = "REG_SZ";
          skip_ws(json, i);
          while (i < json.size() && json[i] != '}') {
            std::string k;
            if (!parse_json_string(json, i, &k, error)) return false;
            skip_ws(json, i);
            if (i >= json.size() || json[i] != ':') {
              set_error("expected ':' in value");
              return false;
            }
            ++i;
            std::string val;
            if (k == "key" || k == "name" || k == "data" || k == "type") {
              if (!parse_json_string(json, i, &val, error)) return false;
              if (k == "key") {
                std::string canon;
                if (!normalize_key(val, &canon)) {
                  set_error("bad registry key");
                  return false;
                }
                v.key = canon;
                has_key = true;
              } else if (k == "name") {
                v.name = val;
              } else if (k == "data") {
                v.data = val;
                has_data = true;
              } else {
                v.type = val.empty() ? "REG_SZ" : val;
              }
            } else {
              set_error("unknown value field");
              return false;
            }
            skip_ws(json, i);
            if (i < json.size() && json[i] == ',') {
              ++i;
              skip_ws(json, i);
            } else if (i >= json.size() || json[i] != '}') {
              set_error("expected ',' or '}'");
              return false;
            }
          }
          if (i >= json.size() || json[i] != '}') {
            set_error("unterminated value object");
            return false;
          }
          ++i;
          if (!has_key || !has_data) {
            set_error("value object needs key and data");
            return false;
          }
          parsed[slot_key(v.key, v.name)] = v;
          skip_ws(json, i);
          if (i < json.size() && json[i] == ',') {
            ++i;
            continue;
          }
          if (i < json.size() && json[i] == ']') {
            ++i;
            break;
          }
          set_error("expected ',' or ']'");
          return false;
        }
      }
    } else {
      set_error("unknown top-level field");
      return false;
    }
    skip_ws(json, i);
    if (i < json.size() && json[i] == ',') {
      ++i;
      skip_ws(json, i);
      if (i >= json.size()) {
        set_error("trailing comma");
        return false;
      }
      continue;
    }
    if (i < json.size() && json[i] == '}') {
      ++i;
      break;
    }
    set_error("expected ',' or '}'");
    return false;
  }
  skip_ws(json, i);
  if (i != json.size()) {
    set_error("trailing data after JSON");
    return false;
  }
  if (!saw_version || !saw_values) {
    set_error("missing version or values");
    return false;
  }
  store_ = std::move(parsed);
  return true;
}

bool RegistryStub::save_json(const std::string& path) const {
  namespace fs = std::filesystem;
  if (path.empty()) return false;
  std::error_code ec;
  fs::path parent = fs::path(path).parent_path();
  if (!parent.empty()) fs::create_directories(parent, ec);
  std::string tmp = path + ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << to_json();
    out.flush();
    if (!out) return false;
  }
  fs::rename(tmp, path, ec);
  if (ec) {
    fs::remove(tmp, ec);
    return false;
  }
  return true;
}

bool RegistryStub::load_json(const std::string& path, std::string* error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    if (error) *error = "cannot open registry JSON";
    return false;
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  if (ss.str().size() > 4 * 1024 * 1024) {
    if (error) *error = "registry JSON too large";
    return false;
  }
  return from_json(ss.str(), error);
}

}  // namespace pocketnt::win32compat
