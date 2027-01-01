#pragma once
#ifdef __cplusplus
extern "C" {
#endif

#include "ui_model.h"

struct ANativeActivity;

/* Fills the live device status fields from Android APIs: RAM from sysinfo(),
 * local clock, battery capacity (BatteryManager), thermal status
 * (PowerManager.getCurrentThermalStatus), and network transport
 * (ConnectivityManager). Unavailable values stay -1; never faked. */
void pocketnt_ui_android_fill_runtime(struct ANativeActivity* activity,
                                      PocketntUiDevice* device);

/* Reads the optional launch intent string extra "screen": ui/home, setup, or
 * desktop. Returns the screen index, or -1 when no screen extra is set. */
int pocketnt_ui_android_requested_screen(struct ANativeActivity* activity);

/* Returns 1 when the launch intent has string extra mode=smoke (legacy Vulkan
 * triangle + JSON report smoke path). Normal launch (0) defaults to Home. */
int pocketnt_ui_android_requested_mode(struct ANativeActivity* activity);

/* Returns 1 and copies an optional "exe" string extra (app-private .exe path)
 * for the M3 launch session. The launch plan rejects shared-storage paths. */
int pocketnt_ui_android_requested_exe(struct ANativeActivity* activity,
                                      char* out, int cap);

/* Reads real status/navigation bar insets from PocketntActivity. */
void pocketnt_ui_android_fill_insets(struct ANativeActivity* activity,
                                     PocketntUiDevice* device);

/* Applies dark menu bar / transparent surface / crisp icon window policy. */
void pocketnt_ui_android_apply_window_flags(struct ANativeActivity* activity,
                                            unsigned int flags);

/* Java plumbing: SAF folder picker, own task card, pinned shortcut. */
void pocketnt_ui_android_start_saf_picker(struct ANativeActivity* activity);
void pocketnt_ui_android_request_own_window(struct ANativeActivity* activity);
void pocketnt_ui_android_request_pin_shortcut(
    struct ANativeActivity* activity);

/* Returns 1 and copies the pending SAF tree URI (empty on cancel). */
int pocketnt_ui_android_take_saf_result(char* out_uri, int cap);

#ifdef __cplusplus
}
#endif
