#include "get_programs.h"
#include "shader_cache.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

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

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

bool is_one_of(const char* value, const char* const* allowed, int count) {
  for (int i = 0; i < count; ++i) {
    if (std::strcmp(value, allowed[i]) == 0) return true;
  }
  return false;
}
}  // namespace

int main(int argc, char** argv) {
  const char* source_dir = argc > 1 ? argv[1] : ".";
  int count = 0;
  const PocketntProgramEntry* catalog = pocketnt_programs_catalog(&count);
  check(catalog != nullptr && count >= 24 && count <= POCKETNT_PROGRAMS_MAX,
        "catalog count in range (24+ grouped programs)");
  char notice[POCKETNT_PROGRAMS_MSG_MAX] = {};
  check(pocketnt_programs_validate_catalog(catalog, count, notice,
                                           sizeof(notice)) == 0,
        "catalog validates");

  const char* const kGroups[] = {"Basics", "Everyday Tools", "Gaming",
                                 "Dev & Coding", "Media & Creative",
                                 "Productivity"};
  int group_index = 0;
  bool groups_order_ok = true;
  bool group_non_empty = true;
  // Official HTTPS URLs only; no shared-storage or file URLs; no bundled
  // binaries; SHA-256 pins are honest (empty => disabled). The catalog is
  // metadata for official vendor installers, so GPL-licensed programs may
  // appear as entries; no program code is copied into this repository.
  bool ids_unique = true;
  bool all_https = true;
  bool no_ms_urls = true;
  bool no_shared_urls = true;
  bool licenses_present = true;
  for (int i = 0; i < count; ++i) {
    const PocketntProgramEntry& e = catalog[i];
    check(e.id[0] && e.name[0] && e.vendor[0], "entry identity");
    if (!e.group[0]) group_non_empty = false;
    if (std::strncmp(e.official_url, "https://", 8) != 0 ||
        std::strncmp(e.download_url, "https://", 8) != 0) {
      all_https = false;
    }
    if (!e.license[0]) licenses_present = false;
    if (std::strstr(e.official_url, "/sdcard") != nullptr ||
        std::strstr(e.official_url, "file://") != nullptr ||
        std::strstr(e.download_url, "/sdcard") != nullptr ||
        std::strstr(e.download_url, "file://") != nullptr) {
      no_shared_urls = false;
    }
    if (e.sha256[0] != '\0') {
      check(pocketnt_programs_valid_sha256(e.sha256) == 1 &&
                std::strlen(e.sha256) == 64,
            "pinned SHA-256 is 64 hex chars");
      check(e.size_bytes > 0, "pinned entry has an exact size");
    } else {
      check(e.size_bytes == 0, "unpinned entry has no fake size");
    }
    if (std::strstr(e.official_url, "microsoft.com") != nullptr ||
        std::strstr(e.download_url, "microsoft.com") != nullptr) {
      no_ms_urls = false;
    }
    int g = -1;
    for (int gi = 0; gi < 6; ++gi) {
      if (std::strcmp(e.group, kGroups[gi]) == 0) g = gi;
    }
    if (g < 0) {
      groups_order_ok = false;
    } else if (g < group_index) {
      groups_order_ok = false;
    } else {
      group_index = g;
    }
    for (int j = i + 1; j < count; ++j) {
      if (std::strcmp(e.id, catalog[j].id) == 0) ids_unique = false;
    }
  }
  check(ids_unique, "catalog ids unique");
  check(all_https, "all official and download URLs are HTTPS");
  check(no_ms_urls, "no Microsoft download URLs");
  check(no_shared_urls, "no shared storage or file URLs");
  check(licenses_present, "every catalog entry records a license");
  check(group_non_empty, "every catalog entry has a group");
  check(groups_order_ok, "groups appear once each in manifest order");
  int group_counts[6] = {};
  for (int i = 0; i < count; ++i) {
    for (int gi = 0; gi < 6; ++gi) {
      if (std::strcmp(catalog[i].group, kGroups[gi]) == 0) group_counts[gi]++;
    }
  }
  const int kExpectedGroupCounts[6] = {5, 5, 5, 4, 5, 3};
  for (int gi = 0; gi < 6; ++gi) {
    check(group_counts[gi] == kExpectedGroupCounts[gi],
          "group has expected catalog entries");
  }
  check(count >= 27, "catalog has 27+ official programs");

  // Required programs per group are present (name check, case-sensitive).
  const char* const kRequiredNames[] = {
      "Google Chrome", "Mozilla Firefox", "VLC media player", "Notepad++",
      "7-Zip", "Everything", "OpenSSH for Windows", "PeaZip", "qBittorrent",
      "ShareX", "Steam", "Epic Games Launcher", "GOG Galaxy",
      "Heroic Games Launcher", "RetroArch", "Visual Studio Code",
      "Git for Windows", "Python", "Node.js", "Blender", "GIMP", "Audacity",
      "Paint.NET", "OBS Studio", "LibreOffice", "Obsidian", "SumatraPDF"};
  for (const char* name : kRequiredNames) {
    bool found = false;
    for (int i = 0; i < count; ++i) {
      if (std::strcmp(catalog[i].name, name) == 0) found = true;
    }
    check(found, name);
  }

  // 7-Zip remains pinned with the reviewed size and SHA-256.
  const PocketntProgramEntry* sevenzip = nullptr;
  for (int i = 0; i < count; ++i) {
    if (std::strcmp(catalog[i].id, "7zip") == 0) sevenzip = &catalog[i];
  }
  check(sevenzip != nullptr, "7-Zip entry present");
  if (sevenzip) {
    check(std::strcmp(sevenzip->group, "Basics") == 0,
          "7-Zip is in Basics");
    check(std::strcmp(sevenzip->download_url,
                      "https://www.7-zip.org/a/7z2501-x64.exe") == 0,
          "7-Zip pinned official installer URL");
    check(std::strcmp(sevenzip->sha256,
                      "78afa2a1c773caf3cf7edf62f857d2a8a5da55fb0fff5da416074c0d28b2b55f") == 0,
          "7-Zip pinned SHA-256");
    check(sevenzip->size_bytes == 1643509, "7-Zip pinned size");
  }

  // config/get-programs.json mirrors the catalog metadata.
  std::string json =
      read_file(std::string(source_dir) + "/config/get-programs.json");
  check(!json.empty(), "get-programs manifest exists");
  check(json.find("\"schema\": 1") != std::string::npos, "manifest schema");
  for (int i = 0; i < count; ++i) {
    const PocketntProgramEntry& e = catalog[i];
    check(json.find(std::string("\"id\": \"") + e.id + "\"") !=
              std::string::npos,
          "manifest has catalog id");
    check(json.find(e.official_url) != std::string::npos,
          "manifest has official URL");
    check(json.find(e.download_url) != std::string::npos,
          "manifest has download URL");
    check(json.find(std::string("\"group\": \"") + e.group + "\"") !=
              std::string::npos,
          "manifest has catalog group");
  }
  check(json.find("http://") == std::string::npos,
        "manifest has no plain HTTP");

  // assets/config/get-programs.json is byte-identical to config manifest.
  std::string assets_json =
      read_file(std::string(source_dir) + "/assets/config/get-programs.json");
  check(!assets_json.empty(), "assets get-programs manifest exists");
  check(assets_json == json, "assets manifest matches config manifest");

  // Invalid catalog rejection: non-HTTPS URL, bad hash, missing group, too many.
  PocketntProgramEntry bad_entries[3] = {};
  std::snprintf(bad_entries[0].id, sizeof(bad_entries[0].id), "bad");
  std::snprintf(bad_entries[0].name, sizeof(bad_entries[0].name), "Bad");
  std::snprintf(bad_entries[0].vendor, sizeof(bad_entries[0].vendor), "X");
  std::snprintf(bad_entries[0].group, sizeof(bad_entries[0].group), "Basics");
  std::snprintf(bad_entries[0].official_url,
                sizeof(bad_entries[0].official_url), "http://example.com/");
  std::snprintf(bad_entries[0].download_url,
                sizeof(bad_entries[0].download_url), "https://example.com/");
  check(pocketnt_programs_validate_catalog(bad_entries, 1, notice,
                                           sizeof(notice)) != 0,
        "reject plain HTTP URL");
  std::snprintf(bad_entries[0].official_url,
                sizeof(bad_entries[0].official_url), "https://example.com/");
  std::snprintf(bad_entries[0].sha256, sizeof(bad_entries[0].sha256),
                "not-a-hash");
  check(pocketnt_programs_validate_catalog(bad_entries, 1, notice,
                                           sizeof(notice)) != 0,
        "reject malformed SHA-256 pin");
  bad_entries[0].sha256[0] = '\0';
  bad_entries[0].group[0] = '\0';
  check(pocketnt_programs_validate_catalog(bad_entries, 1, notice,
                                           sizeof(notice)) != 0,
        "reject missing group");
  std::snprintf(bad_entries[0].group, sizeof(bad_entries[0].group), "Basics");
  check(pocketnt_programs_validate_catalog(nullptr, 1, notice,
                                           sizeof(notice)) != 0,
        "reject null catalog");
  check(pocketnt_programs_validate_catalog(catalog, POCKETNT_PROGRAMS_MAX + 1,
                                           notice, sizeof(notice)) != 0,
        "reject too many entries");

  // Unpinned catalog entries: user request must not start a download until
  // a reviewed pin exists. The catalog also carries at least one pinned
  // entry whose SHA-256 and exact size were verified against the vendor.
  const PocketntProgramEntry* unpinned = nullptr;
  int pinned_count = 0;
  for (int i = 0; i < count; ++i) {
    if (catalog[i].sha256[0] == '\0') {
      if (!unpinned) unpinned = &catalog[i];
    } else {
      ++pinned_count;
    }
  }
  check(unpinned != nullptr, "catalog has an unpinned entry");
  check(pinned_count >= 1, "catalog has a pinned entry");
  PocketntProgramDownload dl{};
  pocketnt_programs_download_init(&dl);
  check(dl.state == POCKETNT_PROGRAM_IDLE, "download init idle");
  if (unpinned) {
    int rc = pocketnt_programs_request_download(&dl, unpinned);
    check(rc == 1 && dl.state == POCKETNT_PROGRAM_IDLE,
          "unpinned catalog request blocked");
    check(std::strstr(dl.status, "SHA-256 NOT PINNED") != nullptr,
          "unpinned status message");
    check(pocketnt_programs_begin_download(&dl, unpinned) != 0,
          "unpinned begin blocked");
  }

  // Synthetic pinned entry: full state machine with real SHA-256 verify.
  const char payload[] = "pocketnt-get-programs-test-payload";
  size_t len = sizeof(payload) - 1;
  std::string digest = pocketnt::m4::sha256_hex(payload, len);
  PocketntProgramEntry pinned{};
  std::snprintf(pinned.id, sizeof(pinned.id), "synthetic");
  std::snprintf(pinned.name, sizeof(pinned.name), "Synthetic App");
  std::snprintf(pinned.vendor, sizeof(pinned.vendor), "Test");
  std::snprintf(pinned.group, sizeof(pinned.group), "Basics");
  std::snprintf(pinned.official_url, sizeof(pinned.official_url),
                "https://example.org/");
  std::snprintf(pinned.download_url, sizeof(pinned.download_url),
                "https://example.org/download");
  std::snprintf(pinned.license, sizeof(pinned.license), "MIT");
  std::snprintf(pinned.sha256, sizeof(pinned.sha256), "%s", digest.c_str());
  pinned.size_bytes = len;
  check(pocketnt_programs_valid_sha256(pinned.sha256) == 1,
        "synthetic pin valid");
  check(pocketnt_programs_valid_sha256("ABCDEF") == 0,
        "upper/short pin rejected");
  pocketnt_programs_download_init(&dl);
  check(pocketnt_programs_request_download(&dl, &pinned) == 0 &&
            dl.state == POCKETNT_PROGRAM_REQUESTED && dl.user_initiated == 1,
        "pinned request accepted");
  check(pocketnt_programs_begin_download(&dl, &pinned) == 0 &&
            dl.state == POCKETNT_PROGRAM_DOWNLOADING,
        "download begins only after request");
  check(pocketnt_programs_finish_download(&dl, &pinned, payload, len) == 0 &&
            dl.state == POCKETNT_PROGRAM_VERIFIED,
        "SHA-256 verified finish");
  check(std::strcmp(dl.computed_sha256, digest.c_str()) == 0,
        "computed digest stored");
  check(dl.received_bytes == len, "received bytes tracked");
  check(std::strcmp(pocketnt_programs_state_name(dl.state), "verified") == 0,
        "state name verified");

  // Tampered payload is rejected and not marked installable.
  pocketnt_programs_download_init(&dl);
  pocketnt_programs_request_download(&dl, &pinned);
  pocketnt_programs_begin_download(&dl, &pinned);
  char tampered[sizeof(payload)];
  std::memcpy(tampered, payload, sizeof(payload));
  tampered[0] = 'X';
  check(pocketnt_programs_finish_download(&dl, &pinned, tampered, len) == 1 &&
            dl.state == POCKETNT_PROGRAM_REJECTED,
        "tampered payload rejected");
  check(std::strstr(dl.status, "SHA-256 MISMATCH") != nullptr,
        "mismatch status message");
  // Size mismatch is rejected even if content hash would match.
  pocketnt_programs_download_init(&dl);
  pocketnt_programs_request_download(&dl, &pinned);
  pocketnt_programs_begin_download(&dl, &pinned);
  check(pocketnt_programs_finish_download(&dl, &pinned, payload, len - 1) ==
            1 &&
            dl.state == POCKETNT_PROGRAM_REJECTED,
        "size mismatch rejected");
  check(std::strstr(dl.status, "SIZE MISMATCH") != nullptr,
        "size mismatch status");
  // Begin without a request fails; finishing without active download fails.
  pocketnt_programs_download_init(&dl);
  check(pocketnt_programs_begin_download(&dl, &pinned) != 0,
        "begin requires user request");
  check(pocketnt_programs_finish_download(&dl, &pinned, payload, len) != 0,
        "finish requires active download");
  // Cancel resets to idle.
  pocketnt_programs_download_init(&dl);
  pocketnt_programs_request_download(&dl, &pinned);
  pocketnt_programs_begin_download(&dl, &pinned);
  check(pocketnt_programs_cancel_download(&dl) == 0 &&
            dl.state == POCKETNT_PROGRAM_IDLE,
        "cancel resets idle");
  check(std::strcmp(pocketnt_programs_state_name(POCKETNT_PROGRAM_REJECTED),
                    "rejected") == 0,
        "state name rejected");
  check(pocketnt_programs_request_download(nullptr, &pinned) != 0 &&
            pocketnt_programs_cancel_download(nullptr) != 0,
        "null argument safety");
  check(pocketnt_programs_request_download(&dl, nullptr) != 0,
        "null entry safety");

  std::printf("get_programs_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
