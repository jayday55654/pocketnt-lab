#pragma once
#ifdef __cplusplus
extern "C" {
#endif

#include "ui_model.h"

/* Portable software renderer for the three UI screens. Pixels are
 * 0xAARRGGBB. The Android app blits them into the ANativeWindow buffer. */
typedef struct PocketntUiCanvas {
  int width;
  int height;
  unsigned int* pixels;
} PocketntUiCanvas;

int pocketnt_ui_render(PocketntUiState* state, PocketntUiCanvas* canvas);
/* Handles one tap. Returns 1 when the state changed and needs redraw. */
int pocketnt_ui_tap(PocketntUiState* state, int width, int height, int x,
                    int y);

#ifdef __cplusplus
}
#endif
