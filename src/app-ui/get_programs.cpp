#include "get_programs.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "shader_cache.h"

namespace {

/* 27 official programs, grouped in manifest order. Only 7-Zip has a reviewed
 * pinned installer; unpinned entries point at the maker's official download
 * page and can only open the site (no mirror, no bundled binary). */
const PocketntProgramEntry kCatalog[] = {
    {"chrome", "Google Chrome", "Google", "Basics", "Web browser",
     "https://www.google.com/chrome/",
     "https://www.google.com/chrome/?platform=windows", "Proprietary",
     "Official Chrome for Windows download page; user starts the download.",
     "", 0},
    {"firefox", "Mozilla Firefox", "Mozilla", "Basics", "Web browser",
     "https://www.mozilla.org/firefox/", "https://www.mozilla.org/firefox/new/",
     "MPL-2.0", "Official Windows download page; user starts the download.",
     "", 0},
    {"vlc", "VLC media player", "VideoLAN", "Basics", "Media player",
     "https://www.videolan.org/vlc/",
     "https://www.videolan.org/vlc/download-windows.html", "GPL-2.0-or-later",
     "Official VLC for Windows download page.", "", 0},
    {"notepadpp", "Notepad++", "Notepad++ Team", "Basics", "Text editor",
     "https://notepad-plus-plus.org/",
     "https://notepad-plus-plus.org/downloads/", "GPL-3.0-or-later",
     "Official Notepad++ Windows installer downloads.", "", 0},
    {"7zip", "7-Zip", "Igor Pavlov", "Basics", "Archive utility",
     "https://www.7-zip.org/", "https://www.7-zip.org/a/7z2501-x64.exe",
     "LGPL-2.1-or-later",
     "Official 7-Zip 25.01 x64 installer. Pinned SHA-256 and size; user-initiated download only.",
     "78afa2a1c773caf3cf7edf62f857d2a8a5da55fb0fff5da416074c0d28b2b55f",
     1643509},
    {"everything", "Everything", "voidtools", "Everyday Tools",
     "File search utility", "https://www.voidtools.com/",
     "https://www.voidtools.com/downloads/", "Freeware",
     "Official voidtools Everything downloads page.", "", 0},
    {"openssh", "OpenSSH for Windows", "PowerShell Team", "Everyday Tools",
     "SSH client and server", "https://github.com/PowerShell/Win32-OpenSSH",
     "https://github.com/PowerShell/Win32-OpenSSH/releases", "MIT",
     "Official Win32-OpenSSH GitHub releases (MSI and ZIP).", "", 0},
    {"peazip", "PeaZip", "Giorgio Tani", "Everyday Tools", "Archive utility",
     "https://peazip.github.io/", "https://peazip.github.io/peazip-download.html",
     "LGPL-3.0-or-later", "Official PeaZip Windows download page.", "", 0},
    {"qbittorrent", "qBittorrent", "qBittorrent project", "Everyday Tools",
     "BitTorrent client", "https://www.qbittorrent.org/",
     "https://www.qbittorrent.org/download.php", "GPL-2.0-or-later",
     "Official qBittorrent Windows downloads page.", "", 0},
    {"sharex", "ShareX", "ShareX Team", "Everyday Tools",
     "Screen capture and sharing", "https://getsharex.com/",
     "https://getsharex.com/", "GPL-3.0",
     "Official ShareX Windows download page.", "", 0},
    {"steam", "Steam", "Valve", "Gaming", "Game launcher",
     "https://store.steampowered.com/", "https://store.steampowered.com/about/",
     "Proprietary", "Official Steam for Windows installer page.", "", 0},
    {"epic", "Epic Games Launcher", "Epic Games", "Gaming", "Game launcher",
     "https://www.epicgames.com/",
     "https://store.epicgames.com/en-US/download", "Proprietary",
     "Official Epic Games Launcher download.", "", 0},
    {"gog", "GOG Galaxy", "GOG.com", "Gaming", "Game launcher",
     "https://www.gog.com/", "https://www.gog.com/galaxy", "Proprietary",
     "Official GOG Galaxy for Windows download.", "", 0},
    {"heroic", "Heroic Games Launcher", "Heroic Games Team", "Gaming",
     "Game launcher", "https://heroicgameslauncher.com/",
     "https://heroicgameslauncher.com/downloads", "GPL-3.0-or-later",
     "Official Heroic downloads; sign in to Epic, GOG or Amazon in the app.",
     "", 0},
    {"retroarch", "RetroArch", "libretro", "Gaming", "Emulator frontend",
     "https://www.retroarch.com/", "https://www.retroarch.com/?page=platforms",
     "GPL-3.0-or-later", "Official RetroArch platform downloads.", "", 0},
    {"vscode", "Visual Studio Code", "Microsoft", "Dev & Coding",
     "Code editor", "https://code.visualstudio.com/",
     "https://code.visualstudio.com/Download", "MIT",
     "Official Visual Studio Code Windows download page.", "", 0},
    {"git", "Git for Windows", "Git Development Community", "Dev & Coding",
     "Version control", "https://git-scm.com/", "https://git-scm.com/download/win",
     "GPL-2.0", "Official Git for Windows download page.", "", 0},
    {"python", "Python", "Python Software Foundation", "Dev & Coding",
     "Runtime", "https://www.python.org/",
     "https://www.python.org/downloads/windows/", "PSF-2.0",
     "Official Windows installer downloads; no Microsoft Store path.", "", 0},
    {"nodejs", "Node.js", "OpenJS Foundation", "Dev & Coding", "Runtime",
     "https://nodejs.org/", "https://nodejs.org/en/download", "MIT",
     "Official Node.js Windows downloads (LTS and Current).", "", 0},
    {"blender", "Blender", "Blender Foundation", "Media & Creative",
     "3D creation", "https://www.blender.org/",
     "https://www.blender.org/download/", "GPL-3.0-or-later",
     "Official Blender Windows downloads.", "", 0},
    {"gimp", "GIMP", "GIMP Team", "Media & Creative", "Image editor",
     "https://www.gimp.org/", "https://www.gimp.org/downloads/",
     "GPL-3.0-or-later", "Official GIMP downloads via gimp.org.", "", 0},
    {"audacity", "Audacity", "Audacity Team", "Media & Creative",
     "Audio editor", "https://www.audacityteam.org/",
     "https://www.audacityteam.org/download/", "GPL-2.0-or-later",
     "Official Audacity Windows installer page.", "", 0},
    {"paintdotnet", "Paint.NET", "dotPDN LLC", "Media & Creative",
     "Image editor", "https://www.getpaint.net/",
     "https://www.getpaint.net/download.html", "MIT",
     "Official Paint.NET download page.", "", 0},
    {"obs", "OBS Studio", "OBS Project", "Media & Creative",
     "Screen recording and streaming", "https://obsproject.com/",
     "https://obsproject.com/download", "GPL-2.0-or-later",
     "Official OBS Studio Windows installer.", "", 0},
    {"libreoffice", "LibreOffice", "The Document Foundation", "Productivity",
     "Office suite", "https://www.libreoffice.org/",
     "https://www.libreoffice.org/download/download-libreoffice/", "MPL-2.0",
     "Official Windows x86_64 installer download page.", "", 0},
    {"obsidian", "Obsidian", "Obsidian.md", "Productivity",
     "Notes and knowledge base", "https://obsidian.md/",
     "https://obsidian.md/download", "Proprietary",
     "Official Obsidian Windows download.", "", 0},
    {"sumatrapdf", "SumatraPDF", "SumatraPDF authors", "Productivity",
     "PDF reader", "https://www.sumatrapdfreader.org/",
     "https://www.sumatrapdfreader.org/download-free-pdf-viewer.html",
     "GPL-3.0", "Official SumatraPDF download page.", "", 0},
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
    if (!e.group[0]) {
      if (notice && notice_cap > 0) {
        std::snprintf(notice, static_cast<size_t>(notice_cap),
                      "catalog entry %s is missing group", e.id);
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
