#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Clean launch contract between the app UI and the app-private M3
 * runtime/prefix. It validates paths, the Wow64 registry (box64ec.dll /
 * wowbox64.dll defaults and no HODLL64), and named-pipe permission flags.
 * It never executes a Windows .exe by itself: Milestone 3 stays Blocked until
 * real x64/i386 .exe stdout is observed on an ARM64 phone. */

#define POCKETNT_M3_LAUNCH_PATH_MAX 320
#define POCKETNT_M3_LAUNCH_MSG_MAX 192

/* Named-pipe creation flags for guest Wine pipes: duplex byte pipe, reject
 * remote clients, and first-instance ownership. Server sockets stay in an
 * app-private directory with mode 0700. */
#define POCKETNT_M3_PIPE_ACCESS_DUPLEX 0x00000003u
#define POCKETNT_M3_PIPE_REJECT_REMOTE_CLIENTS 0x00000008u
#define POCKETNT_M3_FLAG_FIRST_PIPE_INSTANCE 0x00080000u
#define POCKETNT_M3_NAMED_PIPE_FLAGS                                     \
  (POCKETNT_M3_PIPE_ACCESS_DUPLEX | POCKETNT_M3_PIPE_REJECT_REMOTE_CLIENTS | \
   POCKETNT_M3_FLAG_FIRST_PIPE_INSTANCE)

enum {
  POCKETNT_M3_LAUNCH_OK = 0,
  POCKETNT_M3_LAUNCH_ERR_ARG = -1,
  POCKETNT_M3_LAUNCH_ERR_BLOCKED_PATH = -2,
  POCKETNT_M3_LAUNCH_MISSING_BUNDLE = 1,
  POCKETNT_M3_LAUNCH_MISSING_RUNTIME = 2,
  POCKETNT_M3_LAUNCH_MISSING_PREFIX = 3,
  POCKETNT_M3_LAUNCH_MISSING_WINE = 4,
  POCKETNT_M3_LAUNCH_BAD_REGISTRY = 5,
  POCKETNT_M3_LAUNCH_MISSING_EXE = 6,
  POCKETNT_M3_LAUNCH_BAD_PRELOADER = 7,
};

typedef struct PocketntM3LaunchPlan {
  int ready;              /* runtime, prefix, registry, and paths validated */
  int execution_allowed;  /* always 0: M3 Blocked until real device proof */
  int bundle_present;
  int runtime_present;
  int prefix_present;
  int registry_valid;
  int no_hodll64;
  int pipe_permissions_ok;
  long host_page_bytes;
  unsigned int named_pipe_flags;
  int socket_dir_mode; /* 0700 */
  char data_dir[POCKETNT_M3_LAUNCH_PATH_MAX];
  char bundle_dir[POCKETNT_M3_LAUNCH_PATH_MAX];
  char runtime_dir[POCKETNT_M3_LAUNCH_PATH_MAX];
  char prefix_dir[POCKETNT_M3_LAUNCH_PATH_MAX];
  char wine_path[POCKETNT_M3_LAUNCH_PATH_MAX];
  char wineserver_path[POCKETNT_M3_LAUNCH_PATH_MAX];
  char preloader_path[POCKETNT_M3_LAUNCH_PATH_MAX];
  char prefix_reg_path[POCKETNT_M3_LAUNCH_PATH_MAX];
  char exe_path[POCKETNT_M3_LAUNCH_PATH_MAX];
  char tmp_dir[POCKETNT_M3_LAUNCH_PATH_MAX];
  char run_dir[POCKETNT_M3_LAUNCH_PATH_MAX];
  char wineprefix[POCKETNT_M3_LAUNCH_PATH_MAX];
  char wineserver_env[POCKETNT_M3_LAUNCH_PATH_MAX];
  char wineloader_env[POCKETNT_M3_LAUNCH_PATH_MAX];
  char pipe_flags_env[32];
  char status[POCKETNT_M3_LAUNCH_MSG_MAX];
  char error[POCKETNT_M3_LAUNCH_MSG_MAX];
} PocketntM3LaunchPlan;

/* Builds a validated plan rooted at data_dir (and optional app-private .exe
 * path). Returns POCKETNT_M3_LAUNCH_OK when ready, a positive missing/error
 * code otherwise, or a negative argument/blocked-path code. Never spawns a
 * process and never reads shared storage. */
int pocketnt_m3_launch_plan_build(const char* data_dir, const char* exe_path,
                                  long host_page_bytes,
                                  PocketntM3LaunchPlan* out);

const char* pocketnt_m3_launch_result_text(int rc);

#ifdef __cplusplus
}
#endif
