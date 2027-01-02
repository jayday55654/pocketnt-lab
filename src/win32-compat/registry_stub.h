#pragma once
#include <map>
#include <string>
#include <vector>

namespace pocketnt::win32compat {

/* Item 8: minimal Win32 registry key/value stub storage. Keys and value names
 * are case-insensitive (ASCII), hive aliases (HKLM, HKCU, ...) are expanded,
 * and the store persists as a small JSON document. Values are REG_SZ text. */

struct RegistryValue {
  std::string key;   /* canonical key path, for example HKEY_LOCAL_MACHINE\Software\X */
  std::string name;  /* "" is the default (@) value */
  std::string data;
  std::string type;  /* REG_SZ by default */
};

class RegistryStub {
 public:
  /* Canonicalizes a key path; returns false for an empty key, an unknown
   * hive root, or "." / ".." components. */
  static bool normalize_key(const std::string& key, std::string* out);

  bool set_value(const std::string& key, const std::string& name,
                 const std::string& data, const std::string& type = "REG_SZ");
  bool get_value(const std::string& key, const std::string& name,
                 std::string* data_out) const;
  bool delete_value(const std::string& key, const std::string& name);
  /* Deletes a key and its subkeys. Returns the number of values removed, or
   * -1 for an invalid key. */
  int delete_key(const std::string& key);
  bool key_exists(const std::string& key) const;

  /* Sorted by case-insensitive key then value name. */
  std::vector<RegistryValue> values() const;
  void clear();

  std::string to_json() const;
  bool from_json(const std::string& json, std::string* error = nullptr);
  bool save_json(const std::string& path) const;
  bool load_json(const std::string& path, std::string* error = nullptr);

  size_t size() const { return store_.size(); }

 private:
  static std::string slot_key(const std::string& canonical_key,
                              const std::string& name);
  std::map<std::string, RegistryValue> store_;
};

}  // namespace pocketnt::win32compat
