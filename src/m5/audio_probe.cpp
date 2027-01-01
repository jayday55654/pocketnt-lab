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

int clamp_int(int value, int lo, int hi) {
  if (value < lo) return lo;
  if (value > hi) return hi;
  return value;
}

int buffer_ms_for(int sample_rate, int buffer_frames) {
  if (sample_rate <= 0 || buffer_frames <= 0) return 0;
  return (buffer_frames * 1000 + sample_rate - 1) / sample_rate;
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
  out->sample_rate = POCKETNT_AUDIO_DEFAULT_SAMPLE_RATE;
  out->buffer_frames = POCKETNT_AUDIO_DEFAULT_BUFFER_FRAMES;
  out->buffer_ms = buffer_ms_for(out->sample_rate, out->buffer_frames);
  out->underruns = 0;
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

extern "C" int pocketnt_audio_stub_init(PocketntAudioSession* out,
                                         const char* backend, int sample_rate,
                                         int buffer_frames) {
  if (!out) return -1;
  std::memset(out, 0, sizeof(*out));
  out->integration = 0;
  out->sample_rate = sample_rate > 0
                         ? clamp_int(sample_rate,
                                     POCKETNT_AUDIO_MIN_SAMPLE_RATE,
                                     POCKETNT_AUDIO_MAX_SAMPLE_RATE)
                         : POCKETNT_AUDIO_DEFAULT_SAMPLE_RATE;
  out->buffer_frames = buffer_frames > 0
                           ? clamp_int(buffer_frames,
                                       POCKETNT_AUDIO_MIN_BUFFER_FRAMES,
                                       POCKETNT_AUDIO_MAX_BUFFER_FRAMES)
                           : POCKETNT_AUDIO_DEFAULT_BUFFER_FRAMES;
  out->buffer_ms = buffer_ms_for(out->sample_rate, out->buffer_frames);
  out->channels = 2;
  out->initialized = 1;
  out->teardown_ok = 0;
  copy_str(out->backend, sizeof(out->backend),
           backend && backend[0] ? backend : "none");
  return 0;
}

extern "C" void pocketnt_audio_stub_underrun(PocketntAudioSession* out,
                                              int frames) {
  if (!out || !out->initialized || frames <= 0) return;
  ++out->underruns;
  out->underrun_frames += frames;
}

extern "C" void pocketnt_audio_stub_render(PocketntAudioSession* out,
                                            int frames) {
  if (!out || !out->initialized || frames <= 0) return;
  out->frames_rendered += static_cast<unsigned long long>(frames);
}

extern "C" int pocketnt_audio_stub_teardown(PocketntAudioSession* out) {
  if (!out) return -1;
  out->initialized = 0;
  out->teardown_ok = 1;
  out->integration = 0;
  return 0;
}
