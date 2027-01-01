#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Portable UI model for the PocketNT Lab app screens: Home / Library,
 * Setup & Updates, and the original Windows 11-style desktop shell.
 *
 * This module is model + app-private persistence only. It never executes a
 * game, never runs a Windows .exe, and never reads or writes shared storage.
 * Milestone 3 stays Blocked until a real .exe runs on an ARM64 phone. */

#define POCKETNT_UI_MAX_GAMES 8
#define POCKETNT_UI_PATH_MAX 320
#define POCKETNT_UI_NAME_MAX 64
#define POCKETNT_UI_MSG_MAX 192
#define POCKETNT_UI_HINT_MAX 96
#define POCKETNT_UI_URI_MAX 192
#define POCKETNT_UI_EXPLORER_MAX 24
#define POCKETNT_UI_PACK_MAX 8
#define POCKETNT_UI_REPORT_MAX 2048
#define POCKETNT_UI_SCALE_MIN 100
#define POCKETNT_UI_SCALE_MAX 350
#define POCKETNT_UI_D_STORE_LABEL_MAX 48

enum {
  POCKETNT_UI_WINDOW_DARK_MENU_BAR = 1u << 0,
  POCKETNT_UI_WINDOW_TRANSPARENT_SURFACE = 1u << 1,
  POCKETNT_UI_WINDOW_CRISP_ICONS = 1u << 2,
};

enum {
  POCKETNT_TRANSLATOR_BOX64 = 0,
  POCKETNT_TRANSLATOR_FEX = 1,
};

enum {
  POCKETNT_DRIVER_AUTO = 0,
  POCKETNT_DRIVER_TURNIP = 1,
  POCKETNT_DRIVER_PANVK = 2,
  POCKETNT_DRIVER_SYSTEM = 3,
};

enum {
  POCKETNT_RES_720P = 0,
  POCKETNT_RES_1080P = 1,
  POCKETNT_RES_1440P = 2,
  POCKETNT_RES_NATIVE = 3,
};

enum {
  POCKETNT_UPSCALE_OFF = 0,
  POCKETNT_UPSCALE_FSR = 1,
};

enum {
  POCKETNT_CONTROLLER_TOUCH = 0,
  POCKETNT_CONTROLLER_XBOX = 1,
  POCKETNT_CONTROLLER_PLAYSTATION = 2,
  POCKETNT_CONTROLLER_BACKBONE = 3,
  POCKETNT_CONTROLLER_8BITDO = 4,
};

enum {
  POCKETNT_AUTOCHECK_LAUNCH = 0,
  POCKETNT_AUTOCHECK_WIFI_DAILY = 1,
  POCKETNT_AUTOCHECK_MANUAL = 2,
};

enum {
  POCKETNT_CHANNEL_STABLE = 0,
  POCKETNT_CHANNEL_PREVIEW = 1,
};

enum {
  POCKETNT_THEME_DARK = 0,
  POCKETNT_THEME_LIGHT = 1,
};

enum {
  POCKETNT_UI_SCREEN_HOME = 0,
  POCKETNT_UI_SCREEN_SETUP = 1,
  POCKETNT_UI_SCREEN_DESKTOP = 2,
};

enum {
  POCKETNT_UI_SET_TRANSLATOR = 0,
  POCKETNT_UI_SET_DRIVER = 1,
  POCKETNT_UI_SET_RESOLUTION = 2,
  POCKETNT_UI_SET_FPS = 3,
  POCKETNT_UI_SET_UPSCALE = 4,
  POCKETNT_UI_SET_CONTROLLER = 5,
};

typedef struct PocketntUiProfile {
  int translator;
  int driver;
  int resolution;
  int fps_cap;           /* 30, 45, 60, or 120 */
  int upscaling;
  int software_bcn;      /* 1 when BCn textures must use the software decoder */
  int controller_layout;
  char translator_flags[24]; /* "default" or "safe" */
} PocketntUiProfile;

typedef struct PocketntUiBackupSlot {
  int has;
  unsigned long long bytes;
  char label[24];
  char note[64];
} PocketntUiBackupSlot;

typedef struct PocketntUiGame {
  char id[40];
  char name[POCKETNT_UI_NAME_MAX];
  char source_uri[POCKETNT_UI_URI_MAX]; /* SAF URI metadata; never executed */
  int imported;
  int safe_mode;
  int crash_count;
  int has_last_good;
  PocketntUiProfile profile;
  PocketntUiProfile last_good;
  char compat_hint[POCKETNT_UI_HINT_MAX];
  PocketntUiBackupSlot saves;
  PocketntUiBackupSlot prefix;
  char status[POCKETNT_UI_MSG_MAX];
} PocketntUiGame;

typedef struct PocketntUiDevice {
  int ready;
  char abi[16];
  int abi_bits;
  long page_size;
  int requires_16k_shim;
  int is_arm64;
  int cpu_gate_ok;
  char cpu_gate[16];
  char cpu_missing[48];
  int vk_status;
  char vk_status_text[32];
  char provider[24];
  char gpu_family[16];
  char driver[96];
  char device[96];
  char vendor[32];
  unsigned int vendor_id;
  unsigned int api_major;
  unsigned int api_minor;
  unsigned int api_patch;
  int android_surface;
  int single_process;
  int bcn;
  int software;
  int turnip_installed;
  int ram_total_mb;
  int ram_avail_mb;
  int battery_pct;   /* -1 when unavailable */
  int thermal_status; /* -1 unknown, 0..6 Android PowerManager values */
  int network_state; /* -1 unknown, 0 none, 1 wifi, 2 cellular, 3 ethernet, 4 other */
  int hour;
  int minute;
  int status_bar_px;
  int nav_bar_px;
  char app_version[16];
} PocketntUiDevice;

typedef struct PocketntUiSetup {
  int autocheck;
  int channel;
  int theme;
  int display_scale_pct; /* clamped 100..350 */
  char rollback_status[40];
} PocketntUiSetup;

typedef struct PocketntUiLiveChecks {
  int checked;
  unsigned long long storage_free_mb;
  unsigned long long storage_total_mb;
  int storage_known;
  int m3_bundle_present;
  int m3_runtime_present;
  int m3_prefix_present;
  int m3_bootstrap_ran;
  int m3_bootstrap_rc;
  char m3_bootstrap_preloader[24];
  char m3_status[POCKETNT_UI_MSG_MAX];
} PocketntUiLiveChecks;

typedef struct PocketntUiCjkFallback {
  const char* primary_font;
  const char* fallback_chain;
  const char* coverage;
  const char* rendering_note;
} PocketntUiCjkFallback;

typedef struct PocketntUiComponent {
  const char* id;
  const char* name;
  const char* pinned_tag;
  const char* license;
  const char* milestone;
  int sha_pinned;
  int advisory;
  const char* note;
} PocketntUiComponent;

typedef struct PocketntUiGuard {
  int level;      /* 0 normal, 1 advisory, 2 high, 3 critical */
  int fps_cap;    /* advisory cap; 0 means no cap */
  int resolution; /* advisory resolution ceiling */
  char message[POCKETNT_UI_MSG_MAX];
} PocketntUiGuard;

typedef struct PocketntUiPack {
  char id[32];
  char version[24];
  char sha256[65];
  unsigned long long bytes;
  int verified;
  char note[96];
} PocketntUiPack;

typedef struct PocketntUiState {
  PocketntUiDevice device;
  PocketntUiSetup setup;
  int game_count;
  PocketntUiGame games[POCKETNT_UI_MAX_GAMES];
  int screen;
  int sheet_game; /* -1 = closed */
  int start_menu_open;
  int explorer_open;
  int hud_open;
  int exit_requested;
  char data_dir[POCKETNT_UI_PATH_MAX];
  char notice[POCKETNT_UI_MSG_MAX];
  char explorer_path[POCKETNT_UI_PATH_MAX];
  int explorer_exists;
  int explorer_count;
  char explorer_entries[POCKETNT_UI_EXPLORER_MAX][POCKETNT_UI_NAME_MAX];
  char last_export_path[POCKETNT_UI_PATH_MAX];
  char device_report_json[POCKETNT_UI_REPORT_MAX];
  char last_crash_log_path[POCKETNT_UI_PATH_MAX];
  PocketntUiLiveChecks live;
  int smoke_mode; /* transient: --es mode smoke legacy Vulkan view */
  int saf_selected;
  char saf_tree_uri[POCKETNT_UI_URI_MAX];
  char d_drive_label[POCKETNT_UI_D_STORE_LABEL_MAX];
  int saf_picker_request;
  int m3_bootstrap_request;
  int m3_launch_request;
  int own_window_request;
  int pin_shortcut_request;
  char m3_launch_status[POCKETNT_UI_MSG_MAX];
} PocketntUiState;

const PocketntUiComponent* pocketnt_ui_components(int* count);
const char* pocketnt_ui_translator_name(int value);
const char* pocketnt_ui_driver_name(int value);
const char* pocketnt_ui_resolution_name(int value);
void pocketnt_ui_resolution_pixels(int value, int* width, int* height);
const char* pocketnt_ui_upscaling_name(int value);
const char* pocketnt_ui_controller_name(int value);
const char* pocketnt_ui_autocheck_name(int value);
const char* pocketnt_ui_channel_name(int value);
const char* pocketnt_ui_theme_name(int value);
const char* pocketnt_ui_network_name(int value);
const char* pocketnt_ui_thermal_name(int value);
const char* pocketnt_ui_fps_name(int value);

void pocketnt_ui_default_profile(PocketntUiProfile* out);
void pocketnt_ui_safe_profile(PocketntUiProfile* out);
int pocketnt_ui_profile_valid(const PocketntUiProfile* profile);

/* Auto-tuned starter profile from the real device snapshot (RAM, GPU family,
 * page size, CPU gate, BCn support). Returns 0 and writes a short summary. */
int pocketnt_ui_autotune(const PocketntUiDevice* device, PocketntUiProfile* out,
                         char* summary, int summary_cap);

int pocketnt_ui_effective_translator(const PocketntUiProfile* profile,
                                     long page_size, int cpu_gate_ok);
int pocketnt_ui_effective_resolution(const PocketntUiProfile* profile,
                                     const PocketntUiGuard* guard);
int pocketnt_ui_resolve_driver(const PocketntUiProfile* profile,
                               const char* gpu_family, int safe_mode);
void pocketnt_ui_thermal_guard(const PocketntUiDevice* device,
                               PocketntUiGuard* out);
void pocketnt_ui_effective_profile(const PocketntUiGame* game,
                                   const PocketntUiDevice* device,
                                   const PocketntUiGuard* guard,
                                   PocketntUiProfile* out);

void pocketnt_ui_state_init(PocketntUiState* state, const char* data_dir);
/* Loads <data_dir>/ui-state.cfg. Returns 0 loaded, 1 absent, -1 corrupt. */
int pocketnt_ui_state_load(PocketntUiState* state);
int pocketnt_ui_state_save(const PocketntUiState* state);
int pocketnt_ui_game_import(PocketntUiState* state, const char* name,
                            const char* source_uri, int* out_index);
int pocketnt_ui_cycle_setting(PocketntUiState* state, int game_index,
                              int setting);
int pocketnt_ui_mark_last_good(PocketntUiState* state, int game_index);
int pocketnt_ui_note_crash(PocketntUiState* state, int game_index);
int pocketnt_ui_clear_safe_mode(PocketntUiState* state, int game_index);
/* App-private backup slots. Returns 0 done, 1 not available (no prefix/saves
 * directory or no backup yet), -1 error. Never touches shared storage. */
int pocketnt_ui_backup_save(PocketntUiState* state, int game_index,
                            int prefix_flag);
int pocketnt_ui_backup_restore(PocketntUiState* state, int game_index,
                               int prefix_flag);
void pocketnt_ui_refresh_explorer(PocketntUiState* state);
int pocketnt_ui_export_diagnostics(PocketntUiState* state);
int pocketnt_ui_pack_parse(PocketntUiPack* packs, int max_packs,
                           const char* manifest_text, char* notice,
                           int notice_cap);
int pocketnt_ui_pack_verify_hash(const PocketntUiPack* pack, const void* data,
                                 unsigned long long len);
int pocketnt_ui_pack_verify_file(const PocketntUiPack* pack,
                                 const char* file_path);

/* Live checks (page size, GPU/Vulkan come from device; storage via statvfs,
 * M3 bundle/runtime/prefix presence via app-private files). */
void pocketnt_ui_refresh_live_checks(PocketntUiState* state);
/* SAF tree URI contract: content:// external-storage tree URIs only, never a
 * raw /sdcard path; maps the selected phone storage to D: metadata. */
int pocketnt_ui_saf_validate_tree_uri(const char* uri);
int pocketnt_ui_saf_select_tree(PocketntUiState* state, const char* uri);
/* Display scaling clamp 100..350%; crisp vector icon scaling above 250%. */
void pocketnt_ui_set_display_scale(PocketntUiState* state, int scale_pct);
int pocketnt_ui_display_crisp_icons(int scale_pct);
unsigned int pocketnt_ui_window_flags(const PocketntUiState* state);
const PocketntUiCjkFallback* pocketnt_ui_cjk_fallback(void);

#ifdef __cplusplus
}
#endif
