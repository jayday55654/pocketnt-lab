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
 * desktop. Returns the screen index, or -1 for the default Vulkan triangle. */
int pocketnt_ui_android_requested_screen(struct ANativeActivity* activity);

#ifdef __cplusplus
}
#endif
