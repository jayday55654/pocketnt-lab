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
}  // namespace

int main(int argc, char** argv) {
  const char* source_dir = argc > 1 ? argv[1] : ".";
  int count = 0;
  const PocketntProgramEntry* catalog = pocketnt_programs_catalog(&count);
  check(catalog != nullptr && count >= 4 && count <= POCKETNT_PROGRAMS_MAX,
        "catalog count in range");
  char notice[POCKETNT_PROGRAMS_MSG_MAX] = {};
  check(pocketnt_programs_validate_catalog(catalog, count, notice,
                                           sizeof(notice)) == 0,
        "catalog validates");

  // Official HTTPS URLs only; no shared-storage or file URLs; no bundled
  // binaries; no GPL-3.0 entries; SHA-256 pins are honest (empty => disabled).
  bool ids_unique = true;
  for (int i = 0; i < count; ++i) {
    const PocketntProgramEntry& e = catalog[i];
    check(e.id[0] && e.name[0] && e.vendor[0], "entry identity");
    check(std::strncmp(e.official_url, "https://", 8) == 0,
          "official URL is HTTPS");
    check(std::strncmp(e.download_url, "https://", 8) == 0,
          "download URL is HTTPS");
    check(std::strstr(e.official_url, "/sdcard") == nullptr &&
              std::strstr(e.official_url, "file://") == nullptr &&
              std::strstr(e.download_url, "/sdcard") == nullptr &&
              std::strstr(e.download_url, "file://") == nullptr,
          "no shared storage URL");
    check(std::strcmp(e.license, "GPL-3.0") != 0 &&
              std::strcmp(e.license, "GPL-3.0-or-later") != 0,
          "no GPL-3.0 catalog entry");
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
      check(false, "no Microsoft download URLs");
    }
    for (int j = i + 1; j < count; ++j) {
      if (std::strcmp(e.id, catalog[j].id) == 0) ids_unique = false;
    }
  }
  check(ids_unique, "catalog ids unique");

  // config/get-programs.json mirrors the catalog metadata.
  std::ifstream in(std::string(source_dir) + "/config/get-programs.json");
  std::stringstream ss;
  ss << in.rdbuf();
  std::string json = ss.str();
  check(!json.empty(), "get-programs manifest exists");
  check(json.find("\"schema\": 1") != std::string::npos,
        "manifest schema");
  for (int i = 0; i < count; ++i) {
    const PocketntProgramEntry& e = catalog[i];
    check(json.find(std::string("\"id\": \"") + e.id + "\"") !=
              std::string::npos,
          "manifest has catalog id");
    check(json.find(e.official_url) != std::string::npos,
          "manifest has official URL");
    check(json.find(e.download_url) != std::string::npos,
          "manifest has download URL");
  }
  check(json.find("http://") == std::string::npos, "manifest has no plain HTTP");

  // Invalid catalog rejection: non-HTTPS URL, bad hash, too many entries.
  PocketntProgramEntry bad_entries[3] = {};
  std::snprintf(bad_entries[0].id, sizeof(bad_entries[0].id), "bad");
  std::snprintf(bad_entries[0].name, sizeof(bad_entries[0].name), "Bad");
  std::snprintf(bad_entries[0].vendor, sizeof(bad_entries[0].vendor), "X");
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
