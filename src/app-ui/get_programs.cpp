#include "get_programs.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "shader_cache.h"

namespace {

const PocketntProgramEntry kCatalog[] = {
    {"7zip", "7-Zip", "Igor Pavlov", "Archive utility",
     "https://www.7-zip.org/", "https://www.7-zip.org/a/7z2501-x64.exe",
     "LGPL-2.1-or-later",
     "Official 7-Zip 25.01 x64 installer. Pinned SHA-256 and size; user-initiated download only.",
     "78afa2a1c773caf3cf7edf62f857d2a8a5da55fb0fff5da416074c0d28b2b55f",
     1643509},
    {"putty", "PuTTY", "Simon Tatham", "SSH and serial client",
     "https://www.putty.org/",
     "https://www.chiark.greenend.org.uk/~sgtatham/putty/latest.html", "MIT",
     "Official signed Windows installer/MSI page.", "", 0},
    {"firefox", "Firefox", "Mozilla", "Web browser",
     "https://www.mozilla.org/firefox/",
     "https://www.mozilla.org/firefox/new/", "MPL-2.0",
     "Official Windows download page; user starts the download.", "", 0},
    {"libreoffice", "LibreOffice", "The Document Foundation", "Office suite",
     "https://www.libreoffice.org/",
     "https://www.libreoffice.org/download/download-libreoffice/", "MPL-2.0",
     "Official Windows x86_64 installer download page.", "", 0},
    {"python", "Python", "Python Software Foundation", "Runtime",
     "https://www.python.org/", "https://www.python.org/downloads/windows/",
     "PSF-2.0", "Official Windows installer downloads; no Microsoft Store path.",
     "", 0},
};

bool valid_url(const char* url) {
  if (!url || !url[0]) return false;
  if (std::strlen(url) >= POCKETNT_PROGRAMS_URL_MAX) return false;
  if (std::strncmp(url, "https://", 8) != 0) return false;
  for (const char* p = url; *p; ++p) {
    unsigned char c = static_cast<unsigned char>(*p);
    if (c <= 0x20 || c == 0x7f) return false;
  }
  return true;
}

int set_status(PocketntProgramDownload* dl, int rc, const char* message) {
  if (dl) {
    std::snprintf(dl->status, sizeof(dl->status), "%s", message);
  }
  return rc;
}

}  // namespace

extern "C" const PocketntProgramEntry* pocketnt_programs_catalog(int* count) {
  if (count) *count = static_cast<int>(sizeof(kCatalog) / sizeof(kCatalog[0]));
  return kCatalog;
}

extern "C" int pocketnt_programs_valid_sha256(const char* hex) {
  if (!hex) return 0;
  size_t len = std::strlen(hex);
  if (len != 64) return 0;
  for (size_t i = 0; i < len; ++i) {
    char c = hex[i];
    bool digit = c >= '0' && c <= '9';
    bool lower = c >= 'a' && c <= 'f';
    if (!digit && !lower) return 0;
  }
  return 1;
}

extern "C" int pocketnt_programs_validate_catalog(
    const PocketntProgramEntry* entries, int count, char* notice,
    int notice_cap) {
  if (notice && notice_cap > 0) notice[0] = '\0';
  if (!entries || count <= 0 || count > POCKETNT_PROGRAMS_MAX) {
    if (notice && notice_cap > 0) {
      std::snprintf(notice, static_cast<size_t>(notice_cap),
                    "invalid Get programs catalog");
    }
    return -1;
  }
  for (int i = 0; i < count; ++i) {
    const PocketntProgramEntry& e = entries[i];
    if (!e.id[0] || !e.name[0] || !e.vendor[0]) {
      if (notice && notice_cap > 0) {
        std::snprintf(notice, static_cast<size_t>(notice_cap),
                      "catalog entry %d is missing id/name/vendor", i);
      }
      return -1;
    }
    if (!valid_url(e.official_url) || !valid_url(e.download_url)) {
      if (notice && notice_cap > 0) {
        std::snprintf(notice, static_cast<size_t>(notice_cap),
                      "catalog entry %s must use official HTTPS URLs", e.id);
      }
      return -1;
    }
    if (std::strstr(e.official_url, "/sdcard") != nullptr ||
        std::strstr(e.download_url, "/sdcard") != nullptr ||
        std::strstr(e.official_url, "file://") != nullptr ||
        std::strstr(e.download_url, "file://") != nullptr) {
      if (notice && notice_cap > 0) {
        std::snprintf(notice, static_cast<size_t>(notice_cap),
                      "catalog entry %s uses a blocked URL", e.id);
      }
      return -1;
    }
    if (e.sha256[0] && !pocketnt_programs_valid_sha256(e.sha256)) {
      if (notice && notice_cap > 0) {
        std::snprintf(notice, static_cast<size_t>(notice_cap),
                      "catalog entry %s has an invalid pinned SHA-256", e.id);
      }
      return -1;
    }
  }
  return 0;
}

extern "C" const char* pocketnt_programs_state_name(int state) {
  switch (state) {
    case POCKETNT_PROGRAM_IDLE: return "idle";
    case POCKETNT_PROGRAM_REQUESTED: return "requested";
    case POCKETNT_PROGRAM_DOWNLOADING: return "downloading";
    case POCKETNT_PROGRAM_VERIFIED: return "verified";
    case POCKETNT_PROGRAM_REJECTED: return "rejected";
    case POCKETNT_PROGRAM_FAILED: return "failed";
  }
  return "unknown";
}

extern "C" void pocketnt_programs_download_init(PocketntProgramDownload* dl) {
  if (!dl) return;
  std::memset(dl, 0, sizeof(*dl));
  dl->state = POCKETNT_PROGRAM_IDLE;
  std::snprintf(dl->status, sizeof(dl->status), "NO DOWNLOAD REQUESTED");
}

extern "C" int pocketnt_programs_request_download(
    PocketntProgramDownload* dl, const PocketntProgramEntry* entry) {
  if (!dl || !entry) return -1;
  pocketnt_programs_download_init(dl);
  if (!valid_url(entry->official_url) || !valid_url(entry->download_url)) {
    dl->state = POCKETNT_PROGRAM_REJECTED;
    return set_status(dl, -1, "OFFICIAL HTTPS URL REQUIRED");
  }
  if (!pocketnt_programs_valid_sha256(entry->sha256)) {
    dl->state = POCKETNT_PROGRAM_IDLE;
    return set_status(
        dl, 1, "SHA-256 NOT PINNED - DOWNLOAD DISABLED UNTIL REVIEWED");
  }
  dl->state = POCKETNT_PROGRAM_REQUESTED;
  dl->user_initiated = 1;
  std::snprintf(dl->entry_id, sizeof(dl->entry_id), "%s", entry->id);
  std::snprintf(dl->pinned_sha256, sizeof(dl->pinned_sha256), "%s",
                entry->sha256);
  std::snprintf(dl->status, sizeof(dl->status),
                "USER REQUESTED: %s - READY TO DOWNLOAD", entry->name);
  return 0;
}

extern "C" int pocketnt_programs_begin_download(
    PocketntProgramDownload* dl, const PocketntProgramEntry* entry) {
  if (!dl || !entry) return -1;
  if (dl->state != POCKETNT_PROGRAM_REQUESTED || !dl->user_initiated ||
      std::strcmp(dl->entry_id, entry->id) != 0) {
    return set_status(dl, -1, "USER REQUEST REQUIRED BEFORE DOWNLOAD");
  }
  if (!pocketnt_programs_valid_sha256(dl->pinned_sha256)) {
    return set_status(dl, -1, "SHA-256 NOT PINNED");
  }
  dl->state = POCKETNT_PROGRAM_DOWNLOADING;
  dl->received_bytes = 0;
  dl->computed_sha256[0] = '\0';
  std::snprintf(dl->status, sizeof(dl->status), "DOWNLOADING: %s", entry->name);
  return 0;
}

extern "C" int pocketnt_programs_finish_download(
    PocketntProgramDownload* dl, const PocketntProgramEntry* entry,
    const void* data, size_t len) {
  if (!dl || !entry || (!data && len > 0)) return -1;
  if (dl->state != POCKETNT_PROGRAM_DOWNLOADING ||
      std::strcmp(dl->entry_id, entry->id) != 0) {
    return set_status(dl, -1, "NO ACTIVE DOWNLOAD FOR THIS PROGRAM");
  }
  dl->received_bytes = static_cast<unsigned long long>(len);
  std::string digest = pocketnt::m4::sha256_hex(data, len);
  std::snprintf(dl->computed_sha256, sizeof(dl->computed_sha256), "%s",
                digest.c_str());
  if (entry->size_bytes != 0 &&
      static_cast<unsigned long long>(len) != entry->size_bytes) {
    dl->state = POCKETNT_PROGRAM_REJECTED;
    return set_status(dl, 1, "REJECTED: SIZE MISMATCH - NOT INSTALLED");
  }
  if (std::strcmp(dl->computed_sha256, dl->pinned_sha256) != 0) {
    dl->state = POCKETNT_PROGRAM_REJECTED;
    return set_status(dl, 1, "REJECTED: SHA-256 MISMATCH - NOT INSTALLED");
  }
  dl->state = POCKETNT_PROGRAM_VERIFIED;
  return set_status(dl, 0, "SHA-256 VERIFIED - READY FOR USER INSTALL");
}

extern "C" int pocketnt_programs_cancel_download(PocketntProgramDownload* dl) {
  if (!dl) return -1;
  pocketnt_programs_download_init(dl);
  std::snprintf(dl->status, sizeof(dl->status), "DOWNLOAD CANCELED");
  return 0;
}
