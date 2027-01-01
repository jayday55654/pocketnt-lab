#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* App-private Milestone 3 runtime bootstrap.
 *
 * The module stages the M3 smoke/runtime bundle into app-private storage:
 * extracts the Zstandard-compressed tar (.wcp) layout, copies the Box64 PE
 * translator DLLs into lib/wine/aarch64-windows, and validates/copies
 * m3-box64-wow64.reg into prefix/. It never executes a binary and never reads
 * or writes shared storage (/sdcard, /storage, /mnt, /media, /data/media).
 * Milestone 3 stays Blocked until a real device prints the .exe markers. */

#define POCKETNT_M3_PATH_MAX 320
#define POCKETNT_M3_ERROR_MAX 192
#define POCKETNT_M3_PRELOADER_MAX 24
#define POCKETNT_M3_BUNDLE_WCP "proton-11.0-3-arm64ec.wcp"
#define POCKETNT_M3_BUNDLE_REG "m3-box64-wow64.reg"

enum {
  POCKETNT_M3_OK = 0,
  POCKETNT_M3_SKIPPED = 1,
  POCKETNT_M3_ERR_ARG = -1,
  POCKETNT_M3_ERR_BLOCKED_PATH = -2,
  POCKETNT_M3_ERR_FORMAT = -3,
  POCKETNT_M3_ERR_IO = -4,
  POCKETNT_M3_ERR_UNSAFE_ENTRY = -5,
  POCKETNT_M3_ERR_LIMIT = -6,
  POCKETNT_M3_ERR_MISSING = -7,
  POCKETNT_M3_ERR_BAD_BINARY = -8,
  POCKETNT_M3_ERR_BAD_REG = -9,
};

typedef struct PocketntM3BootstrapReport {
  int ok; /* 1 on success */
  int extracted_entries;
  int extracted_files;
  int extracted_dirs;
  int extracted_symlinks;
  unsigned long long extracted_bytes;
  char runtime_dir[POCKETNT_M3_PATH_MAX];
  char prefix_dir[POCKETNT_M3_PATH_MAX];
  char reg_path[POCKETNT_M3_PATH_MAX];
  char box64ec_path[POCKETNT_M3_PATH_MAX];
  char wowbox64_path[POCKETNT_M3_PATH_MAX];
  /* ok-16k, replaced-16k, bypassed-4k, kept-4k, or absent */
  char preloader_action[POCKETNT_M3_PRELOADER_MAX];
  char error[POCKETNT_M3_ERROR_MAX];
} PocketntM3BootstrapReport;

/* 1 when path is absolute, safe and not shared storage. When root is non-null,
 * path must also be root or inside root. */
int pocketnt_m3_path_is_app_private(const char* root, const char* path);

/* Gate: returns 1 when bootstrap may run. Requires enabled=1, a safe
 * app-private data_dir, cpu_gate_ok=1, and host page size 4096 or 16384. */
int pocketnt_m3_bootstrap_gate(int enabled, const char* data_dir,
                               long host_page_bytes, int cpu_gate_ok,
                               char* reason, int reason_cap);

/* Checks an AArch64 ELF64 executable (ET_EXEC or ET_DYN): every PT_LOAD
 * p_align must be at least 16384 and a multiple of 16384. Returns 1 on pass,
 * 0 on fail. align_out receives the smallest PT_LOAD alignment, or 0. */
int pocketnt_m3_elf_is_16k(const char* path, unsigned long* align_out);

/* Extract a Zstandard-compressed tar (.wcp) into dest_dir. dest_dir must be
 * app-private. Unsafe entries (absolute paths, "..", escaping symlinks,
 * hardlinks, device nodes) are rejected. Never executes anything. */
int pocketnt_m3_wcp_extract(const char* wcp_path, const char* dest_dir,
                            PocketntM3BootstrapReport* report);

/* Stage the runtime from bundle_dir into data_dir/m3 (app-private only):
 * extract the .wcp into runtime/, validate and copy box64ec.dll and
 * wowbox64.dll into runtime/lib/wine/aarch64-windows/, validate and copy
 * m3-box64-wow64.reg into prefix/. On a 16 KB host page size a 4 KB-aligned
 * wine-preloader is replaced by bundle_dir/wine-preloader-16k when that ELF
 * passes the 16 KB check, or bypassed (removed) so Wine falls back to the PIE
 * wine loader. Never executes anything and never reads shared storage. */
int pocketnt_m3_bootstrap_stage(const char* data_dir, const char* bundle_dir,
                                long host_page_bytes,
                                PocketntM3BootstrapReport* report);

/* App entry point: runs stage() only when <data_dir>/m3-bundle/
 * proton-11.0-3-arm64ec.wcp exists, the CPU gate passed, the app-private path
 * is safe, host page size is 4 KB or 16 KB, and POCKETNT_M3_BOOTSTRAP is not
 * "0". Returns POCKETNT_M3_SKIPPED when the gate or bundle presence is off
 * (no logs, no changes). Never executes any binary. */
int pocketnt_m3_bootstrap_auto(const char* data_dir, int cpu_gate_ok,
                               PocketntM3BootstrapReport* report);

const char* pocketnt_m3_result_text(int rc);

#ifdef __cplusplus
}
#endif
