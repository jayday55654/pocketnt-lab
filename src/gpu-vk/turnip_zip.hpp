#pragma once
#include <cstddef>

namespace pocketnt::vk {

struct TurnipDriver {
  bool ok = false;
  char driver_dir[176] = {};   /* absolute app-private dir, ends with '/' */
  char driver_name[64] = {};   /* soname inside driver_dir */
  char report[192] = {};       /* short status text for logs/UI */
};

/* App-private internal dir and readable external dir for Turnip ZIP import. */
void turnip_set_data_dirs(const char* internal_dir, const char* external_dir);
/* Explicit ZIP source path; empty clears the override. */
void turnip_set_source(const char* zip_path);

/* Returns the current Turnip driver; prepares the ZIP once per process. */
const TurnipDriver& turnip_get();
/* Forces ZIP import/validation now and copies the status text to report. */
int turnip_prepare(char* report, int cap);

}
