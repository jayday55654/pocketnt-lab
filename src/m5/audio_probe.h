#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Minimal audio readiness probe plus an isolated Oboe/SDL3 session stub.
 * The probe only detects platform audio libraries. The stub validates the
 * requested sample rate / buffer size and tracks underruns without opening a
 * device and without claiming Oboe/SDL3 integration exists (integration=0). */

#define POCKETNT_AUDIO_DEFAULT_SAMPLE_RATE 48000
#define POCKETNT_AUDIO_DEFAULT_BUFFER_FRAMES 192
#define POCKETNT_AUDIO_MIN_SAMPLE_RATE 8000
#define POCKETNT_AUDIO_MAX_SAMPLE_RATE 192000
#define POCKETNT_AUDIO_MIN_BUFFER_FRAMES 16
#define POCKETNT_AUDIO_MAX_BUFFER_FRAMES 4096

typedef struct PocketntAudioProbe {
  int checked;
  int aaudio;      /* libaaudio.so present (Oboe AAudio backend) */
  int opensles;    /* libOpenSLES.so present (Oboe OpenSL ES fallback) */
  int sdl3;        /* libSDL3.so present (SDL3 audio option) */
  int platform_ok; /* at least one platform audio library is present */
  int integration; /* always 0: Oboe/SDL3 audio is not linked yet */
  int sample_rate;    /* preferred rate for the planned low-latency stream */
  int buffer_frames;  /* preferred burst size in frames */
  int buffer_ms;      /* burst duration in ms (rounded up) */
  int underruns;      /* underrun events seen by a readiness stub session */
  char backend[24]; /* oboe-aaudio, oboe-opensles, sdl3, or none */
  char summary[192];
  /* Item 9 wiring: AAudio stream request mapped from the default XAudio2
   * mastering format through the xaudio2_aaudio layer. */
  int aaudio_request_valid;
  int aaudio_encoding;
  int aaudio_channel_mask;
  int aaudio_performance_mode;
  int aaudio_frames_per_burst;
  int aaudio_buffer_frames;
} PocketntAudioProbe;

/* Isolated init/teardown readiness stub for the planned Oboe/SDL3 path.
 * It never opens a device and keeps integration=0. */
typedef struct PocketntAudioSession {
  int initialized;
  int integration; /* always 0 */
  int sample_rate;
  int buffer_frames;
  int buffer_ms;
  int channels;
  int underruns;
  int underrun_frames;
  unsigned long long frames_rendered;
  int teardown_ok;
  char backend[24];
} PocketntAudioSession;

/* Pure evaluation from library availability bits (for host tests). */
void pocketnt_audio_probe_eval(int aaudio, int opensles, int sdl3,
                               PocketntAudioProbe* out);
/* Runtime dlopen detection. Returns 0 when a platform audio library exists. */
int pocketnt_audio_probe_run(PocketntAudioProbe* out);

/* Stub session: normalizes rate and buffer size, returns 0 on success.
 * Rate is clamped to 8000..192000 Hz; buffer to 16..4096 frames. The buffer
 * duration is rounded up in whole milliseconds. */
int pocketnt_audio_stub_init(PocketntAudioSession* out, const char* backend,
                             int sample_rate, int buffer_frames);
/* Records a simulated underrun burst; ignored when not initialized. */
void pocketnt_audio_stub_underrun(PocketntAudioSession* out, int frames);
/* Records rendered frames; ignored when not initialized. */
void pocketnt_audio_stub_render(PocketntAudioSession* out, int frames);
/* Clean teardown; returns 0 when torn down (idempotent), -1 on bad arg. */
int pocketnt_audio_stub_teardown(PocketntAudioSession* out);

#ifdef __cplusplus
}
#endif
