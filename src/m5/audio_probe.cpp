#include "audio_probe.h"

#include <cstdio>
#include <cstring>

#if defined(__linux__) || defined(__ANDROID__)
#include <dlfcn.h>
#endif

namespace {

void copy_str(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  std::snprintf(dst, cap, "%s", src ? src : "");
}

int lib_present(const char* name) {
#if defined(__linux__) || defined(__ANDROID__)
  void* handle = dlopen(name, RTLD_NOW | RTLD_LOCAL);
  if (!handle) return 0;
  dlclose(handle);
  return 1;
#else
  (void)name;
  return 0;
#endif
}

}  // namespace

extern "C" void pocketnt_audio_probe_eval(int aaudio, int opensles, int sdl3,
                                           PocketntAudioProbe* out) {
  if (!out) return;
  std::memset(out, 0, sizeof(*out));
  out->checked = 1;
  out->aaudio = aaudio ? 1 : 0;
  out->opensles = opensles ? 1 : 0;
  out->sdl3 = sdl3 ? 1 : 0;
  out->integration = 0;
  const char* backend = "none";
  const char* summary = "NO PLATFORM AUDIO LIBRARY FOUND - OBOE/SDL3 NOT LINKED";
  if (out->aaudio) {
    backend = "oboe-aaudio";
    summary = "AAUDIO PLATFORM PRESENT - OBOE/SDL3 AUDIO NOT LINKED";
  } else if (out->opensles) {
    backend = "oboe-opensles";
    summary = "OPENSL ES PLATFORM PRESENT - OBOE/SDL3 AUDIO NOT LINKED";
  } else if (out->sdl3) {
    backend = "sdl3";
    summary = "SDL3 PLATFORM PRESENT - OBOE/SDL3 AUDIO NOT LINKED";
  }
  out->platform_ok = (out->aaudio || out->opensles || out->sdl3) ? 1 : 0;
  copy_str(out->backend, sizeof(out->backend), backend);
  copy_str(out->summary, sizeof(out->summary), summary);
}

extern "C" int pocketnt_audio_probe_run(PocketntAudioProbe* out) {
  if (!out) return -1;
  int aaudio = lib_present("libaaudio.so");
  int opensles = lib_present("libOpenSLES.so");
  int sdl3 = lib_present("libSDL3.so");
  pocketnt_audio_probe_eval(aaudio, opensles, sdl3, out);
  return out->platform_ok ? 0 : -1;
}
