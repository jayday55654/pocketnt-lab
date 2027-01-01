#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Minimal audio readiness probe for the planned Oboe/SDL3 audio path.
 * It only detects platform audio libraries. It never starts audio and never
 * claims Oboe/SDL3 integration exists while integration is still 0. */
typedef struct PocketntAudioProbe {
  int checked;
  int aaudio;      /* libaaudio.so present (Oboe AAudio backend) */
  int opensles;    /* libOpenSLES.so present (Oboe OpenSL ES fallback) */
  int sdl3;        /* libSDL3.so present (SDL3 audio option) */
  int platform_ok; /* at least one platform audio library is present */
  int integration; /* always 0: Oboe/SDL3 audio is not linked yet */
  char backend[24]; /* oboe-aaudio, oboe-opensles, sdl3, or none */
  char summary[192];
} PocketntAudioProbe;

/* Pure evaluation from library availability bits (for host tests). */
void pocketnt_audio_probe_eval(int aaudio, int opensles, int sdl3,
                               PocketntAudioProbe* out);
/* Runtime dlopen detection. Returns 0 when a platform audio library exists. */
int pocketnt_audio_probe_run(PocketntAudioProbe* out);

#ifdef __cplusplus
}
#endif
