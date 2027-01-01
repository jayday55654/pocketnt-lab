#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Curated "Get programs" metadata and user-initiated download state machine.
 * Official HTTPS project URLs only; no binary is bundled, mirrored, or
 * auto-downloaded. Every download needs an explicitly pinned 64-hex SHA-256
 * in the manifest and an explicit user request before verification. Entries
 * are grouped for the grouped Get Programs catalog (Basics, Everyday Tools,
 * Gaming, Dev & Coding, Media & Creative, Productivity). */

#include <stddef.h>

#define POCKETNT_PROGRAMS_MAX 40
#define POCKETNT_PROGRAMS_MSG_MAX 192
#define POCKETNT_PROGRAMS_URL_MAX 192
#define POCKETNT_PROGRAMS_PIN_MAX 65

enum {
  POCKETNT_PROGRAM_IDLE = 0,
  POCKETNT_PROGRAM_REQUESTED = 1,
  POCKETNT_PROGRAM_DOWNLOADING = 2,
  POCKETNT_PROGRAM_VERIFIED = 3,
  POCKETNT_PROGRAM_REJECTED = 4,
  POCKETNT_PROGRAM_FAILED = 5,
};

typedef struct PocketntProgramEntry {
  char id[32];
  char name[48];
  char vendor[32];
  char group[32];
  char category[32];
  char official_url[POCKETNT_PROGRAMS_URL_MAX];
  char download_url[POCKETNT_PROGRAMS_URL_MAX];
  char license[32];
  char notes[128];
  char sha256[POCKETNT_PROGRAMS_PIN_MAX];
  unsigned long long size_bytes;
} PocketntProgramEntry;

typedef struct PocketntProgramDownload {
  int state;
  int user_initiated;
  char entry_id[32];
  char pinned_sha256[POCKETNT_PROGRAMS_PIN_MAX];
  char computed_sha256[POCKETNT_PROGRAMS_PIN_MAX];
  unsigned long long received_bytes;
  char status[POCKETNT_PROGRAMS_MSG_MAX];
} PocketntProgramDownload;

const PocketntProgramEntry* pocketnt_programs_catalog(int* count);
int pocketnt_programs_validate_catalog(const PocketntProgramEntry* entries,
                                       int count, char* notice,
                                       int notice_cap);
int pocketnt_programs_valid_sha256(const char* hex);
const char* pocketnt_programs_state_name(int state);

/* State machine: IDLE -> REQUESTED (explicit user action, pinned SHA-256
 * required) -> DOWNLOADING -> VERIFIED or REJECTED. Calls never fetch bytes
 * or install anything. */
void pocketnt_programs_download_init(PocketntProgramDownload* dl);
int pocketnt_programs_request_download(PocketntProgramDownload* dl,
                                       const PocketntProgramEntry* entry);
int pocketnt_programs_begin_download(PocketntProgramDownload* dl,
                                     const PocketntProgramEntry* entry);
int pocketnt_programs_finish_download(PocketntProgramDownload* dl,
                                      const PocketntProgramEntry* entry,
                                      const void* data, size_t len);
int pocketnt_programs_cancel_download(PocketntProgramDownload* dl);

#ifdef __cplusplus
}
#endif
