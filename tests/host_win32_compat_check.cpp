#include "case_path.h"
#include "registry_stub.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using pocketnt::win32compat::RegistryStub;
using pocketnt::win32compat::RegistryValue;

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

void write_file(const std::string& path, const std::string& data) {
  std::filesystem::create_directories(
      std::filesystem::path(path).parent_path());
  std::ofstream out(path, std::ios::binary);
  out << data;
}

}  // namespace

int main() {
  namespace fs = std::filesystem;
  using namespace pocketnt::win32compat;

  // --- Case-insensitive path resolver ---
  std::string out, err;
  check(win_path_to_posix("C:\\Windows\\System32\\Kernel32.DLL", &out) &&
            out == "/Windows/System32/Kernel32.DLL",
        "win path converts backslashes and drive to posix");
  check(win_path_to_posix("c:/Program Files//App/./x.exe", &out) &&
            out == "/Program Files/App/x.exe",
        "win path collapses separators and dot components");
  check(win_path_to_posix("folder\\sub\\file.dll", &out) &&
            out == "folder/sub/file.dll",
        "relative win path stays relative");
  check(!win_path_to_posix("C:\\Windows\\..\\etc", &out),
        "parent traversal is rejected");
  check(!win_path_to_posix("", &out), "empty win path is rejected");
  check(win_path_is_absolute("C:\\x") && win_path_is_absolute("\\\\srv\\x") &&
            win_path_is_absolute("/x") && !win_path_is_absolute("rel\\x"),
        "absolute win path detection");
  check(win_name_equals_ci("Kernel32.DLL", "kernel32.dll") &&
            !win_name_equals_ci("Kernel32.DLL", "kernel32.dl"),
        "ASCII case-insensitive name compare");

  char tmpl[] = "/tmp/pocketnt-win32compat-XXXXXX";
  char* made = mkdtemp(tmpl);
  if (!made) {
    std::perror("mkdtemp");
    return 2;
  }
  std::string root(made);
  write_file(root + "/Windows/System32/kernel32.dll", "stub");
  write_file(root + "/Program Files/Game/Launcher.EXE", "stub");
  write_file(root + "/Windows/win.ini", "stub");

  check(case_resolve_path(root, "C:\\WINDOWS\\system32\\KERNEL32.DLL", &out,
                          &err) == 0 &&
            out == root + "/Windows/System32/kernel32.dll",
        "case resolver finds real on-disk casing for a Win32 path");
  check(case_resolve_path(root, "c:\\program files\\game\\launcher.exe", &out,
                          &err) == 0 &&
            out == root + "/Program Files/Game/Launcher.EXE",
        "case resolver maps nested directories and files");
  check(case_resolve_path(root, "C:\\Windows\\WIN.INI", &out, &err) == 0 &&
            out == root + "/Windows/win.ini",
        "case resolver maps top-level file in a mixed-case folder");
  check(case_resolve_path(root, "C:\\Windows\\System32\\missing.dll", &out,
                          &err) == 1 && !err.empty(),
        "missing path returns not found with reason");
  check(case_resolve_path(root, "C:\\Windows\\..\\etc\\passwd", &out, &err) ==
            -1,
        "traversal attempt is rejected by resolver");
  check(case_resolve_path(root, "", &out, &err) == -1,
        "empty path is rejected by resolver");
  check(case_resolve_path(root + "/nope", "Windows", &out, &err) == -1,
        "missing root is rejected by resolver");
  check(case_resolve_path(root, "C:\\", &out, &err) == 0 && out == root,
        "drive root resolves to the host root");
  check(case_resolve_path(root, "Windows/system32/kernel32.dll", &out, &err) ==
            0 &&
            out == root + "/Windows/System32/kernel32.dll",
        "forward-slash relative win path resolves");

  // Exact-case match wins when two case variants exist.
  write_file(root + "/Case/Foo.txt", "upper");
  write_file(root + "/Case/foo.txt", "lower");
  check(case_resolve_path(root, "case\\Foo.txt", &out, &err) == 0 &&
            out == root + "/Case/Foo.txt",
        "exact-case match preferred");
  check(case_resolve_path(root, "case\\foo.txt", &out, &err) == 0 &&
            out == root + "/Case/foo.txt",
        "exact lower-case match found through mixed-case directory");
  check(case_resolve_path(root, "case\\FOO.txt", &out, &err) == 0 &&
            (out == root + "/Case/Foo.txt" || out == root + "/Case/foo.txt"),
        "ambiguous case request resolves deterministically to a real file");

  // --- Registry stub ---
  RegistryStub reg;
  std::string canon;
  check(RegistryStub::normalize_key("HKLM\\Software\\Test", &canon) &&
            canon == "HKEY_LOCAL_MACHINE\\Software\\Test",
        "HKLM alias expands");
  check(RegistryStub::normalize_key("hkey_current_user\\Software/App", &canon) &&
            canon == "HKEY_CURRENT_USER\\Software\\App",
        "HKCU long hive and slash separators normalize");
  check(!RegistryStub::normalize_key("", &canon) &&
            !RegistryStub::normalize_key("HKXX\\Bad", &canon) &&
            !RegistryStub::normalize_key("HKLM\\..\\Bad", &canon),
        "bad registry keys are rejected");

  check(reg.set_value("HKLM\\Software\\Microsoft\\Wow64\\amd64", "",
                      "box64ec.dll") &&
            reg.set_value("HKLM\\Software\\Microsoft\\Wow64\\x86", "",
                          "wowbox64.dll") &&
            reg.set_value("HKCU\\Software\\PocketNT", "Theme", "dark") &&
            reg.set_value("HKCU\\Software\\PocketNT", "Quote",
                          "a\"b\\c\nd"),
        "registry values store");
  check(reg.get_value("HKEY_LOCAL_MACHINE\\software\\microsoft\\WOW64\\AMD64",
                      "", &out) &&
            out == "box64ec.dll",
        "registry get is case-insensitive across key path");
  check(reg.get_value("HKLM\\Software\\Microsoft\\Wow64\\x86", "", &out) &&
            out == "wowbox64.dll",
        "registry get finds wowbox64 default");
  check(reg.get_value("HKCU\\Software\\PocketNT", "theme", &out) &&
            out == "dark",
        "registry value name lookup is case-insensitive");
  check(reg.get_value("HKCU\\Software\\PocketNT", "Quote", &out) &&
            out == "a\"b\\c\nd",
        "registry preserves quotes, backslashes, and newlines");
  check(!reg.get_value("HKCU\\Software\\PocketNT", "Missing", &out),
        "missing registry value returns false");
  check(reg.key_exists("hkcu\\software\\pocketnt") &&
            reg.key_exists("HKCU\\Software\\PocketNT\\Child") == false,
        "key_exists is case-insensitive");
  check(reg.set_value("HKCU\\Software\\PocketNT\\Child", "V", "1") &&
            reg.key_exists("HKCU\\Software\\PocketNT\\Child") &&
            reg.key_exists("HKCU\\Software\\PocketNT"),
        "subkey counts as part of parent key existence");

  auto vals = reg.values();
  check(vals.size() == 5 && vals[0].key == "HKEY_CURRENT_USER\\Software\\PocketNT",
        "values() returns sorted copy");

  // JSON round trip while all five values are present.
  std::string json = reg.to_json();
  check(json.find("\"version\": 1") != std::string::npos &&
            json.find("box64ec.dll") != std::string::npos &&
            json.find("a\\\"b\\\\c\\nd") != std::string::npos,
        "to_json escapes values and includes version");
  RegistryStub loaded;
  err.clear();
  check(loaded.from_json(json, &err) && loaded.size() == reg.size() &&
            loaded.get_value("HKLM\\Software\\Microsoft\\Wow64\\amd64", "",
                             &out) &&
            out == "box64ec.dll" &&
            loaded.get_value("HKCU\\Software\\PocketNT", "Quote", &out) &&
            out == "a\"b\\c\nd",
        "from_json round-trips all values");

  RegistryStub bad;
  check(bad.set_value("HKLM\\Keep", "V", "1"), "seed registry before bad JSON");
  err.clear();
  check(!bad.from_json("{\"version\": 1, \"values\": [", &err) && !err.empty(),
        "truncated JSON is rejected");
  check(!bad.from_json("{\"version\": 2, \"values\": []}", &err),
        "unsupported JSON version is rejected");
  check(!bad.from_json("not json", &err),
        "non-JSON text is rejected");
  check(!bad.from_json(
            "{\"version\": 1, \"values\": [{\"key\": \"HKLM\", \"data\": \"x\"}]} trailing",
            &err),
        "trailing data after JSON is rejected");
  check(bad.get_value("HKLM\\Keep", "V", &out) && out == "1",
        "failed from_json leaves existing store untouched");
  check(bad.load_json(root + "/missing.json", &err) == false,
        "load_json rejects a missing file");

  std::string reg_path = root + "/store/registry.json";
  check(reg.save_json(reg_path) && fs::exists(reg_path) &&
            !fs::exists(reg_path + ".tmp"),
        "save_json writes atomically without temp file left");
  RegistryStub disk;
  err.clear();
  check(disk.load_json(reg_path, &err) && disk.size() == reg.size() &&
            disk.get_value("HKLM\\Software\\Microsoft\\Wow64\\amd64", "",
                           &out) &&
            out == "box64ec.dll",
        "load_json reads back saved registry");
  check(!reg.save_json(""), "save_json rejects empty path");

  check(reg.delete_value("HKCU\\Software\\PocketNT", "THEME") &&
            !reg.get_value("HKCU\\Software\\PocketNT", "Theme", &out),
        "delete_value is case-insensitive");
  int removed = reg.delete_key("hkcu\\software\\pocketnt");
  check(removed == 2 && !reg.key_exists("HKCU\\Software\\PocketNT") &&
            !reg.key_exists("HKCU\\Software\\PocketNT\\Child"),
        "delete_key removes key, subkeys, and values");
  check(reg.delete_key("HKLM\\Nope") == 0,
        "delete_key on missing key removes nothing");
  check(reg.delete_key("bad") == -1, "delete_key rejects invalid key");

  std::error_code ec;
  fs::remove_all(root, ec);
  std::printf("win32_compat_check: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
