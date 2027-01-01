#pragma once
#include <cstdint>

namespace pocketnt::input {

/* Compact input normalization for Android/SDL3 gamepads plus a trackpad mouse
 * mode. The canonical gamepad state is ready for Windows.Gaming.Input-style
 * pass-through into the future M3/M5 runtime; no controller events are faked
 * into a game process. */

enum GamepadButton : uint32_t {
  kButtonA = 1u << 0,
  kButtonB = 1u << 1,
  kButtonX = 1u << 2,
  kButtonY = 1u << 3,
  kButtonBack = 1u << 4,
  kButtonGuide = 1u << 5,
  kButtonStart = 1u << 6,
  kButtonLeftStick = 1u << 7,
  kButtonRightStick = 1u << 8,
  kButtonLeftBumper = 1u << 9,
  kButtonRightBumper = 1u << 10,
  kButtonDpadUp = 1u << 11,
  kButtonDpadDown = 1u << 12,
  kButtonDpadLeft = 1u << 13,
  kButtonDpadRight = 1u << 14,
};

struct GamepadState {
  uint32_t buttons = 0;
  float left_x = 0.0f;
  float left_y = 0.0f;
  float right_x = 0.0f;
  float right_y = 0.0f;
  float left_trigger = 0.0f;
  float right_trigger = 0.0f;
  int connected = 1;
};

/* Android key codes used by gamepad HID events (values match android/keycodes.h
 * and avoid an Android header dependency in host builds). */
enum AndroidGamepadKey {
  kAndroidDpadUp = 19,
  kAndroidDpadDown = 20,
  kAndroidDpadLeft = 21,
  kAndroidDpadRight = 22,
  kAndroidButtonA = 96,
  kAndroidButtonB = 97,
  kAndroidButtonC = 98,
  kAndroidButtonX = 99,
  kAndroidButtonY = 100,
  kAndroidButtonZ = 101,
  kAndroidButtonL1 = 102,
  kAndroidButtonR1 = 103,
  kAndroidButtonL2 = 104,
  kAndroidButtonR2 = 105,
  kAndroidButtonThumbL = 106,
  kAndroidButtonThumbR = 107,
  kAndroidButtonStart = 108,
  kAndroidButtonSelect = 109,
  kAndroidButtonMode = 110,
  kAndroidButton1 = 188,
  kAndroidButton2 = 189,
  kAndroidButton3 = 190,
  kAndroidButton4 = 191,
  kAndroidButton5 = 192,
  kAndroidButton6 = 193,
  kAndroidButton7 = 194,
  kAndroidButton8 = 195,
  kAndroidButton9 = 196,
  kAndroidButton10 = 197,
  kAndroidButton11 = 198,
  kAndroidButton12 = 199,
  kAndroidButton13 = 200,
};

/* SDL3 SDL_GameControllerButton values. */
enum SdlGamepadButton {
  kSdlButtonA = 0,
  kSdlButtonB = 1,
  kSdlButtonX = 2,
  kSdlButtonY = 3,
  kSdlButtonBack = 4,
  kSdlButtonGuide = 5,
  kSdlButtonStart = 6,
  kSdlButtonLeftStick = 7,
  kSdlButtonRightStick = 8,
  kSdlButtonLeftShoulder = 9,
  kSdlButtonRightShoulder = 10,
  kSdlButtonDpadUp = 11,
  kSdlButtonDpadDown = 12,
  kSdlButtonDpadLeft = 13,
  kSdlButtonDpadRight = 14,
  kSdlButtonMisc1 = 15,
};

/* SDL3 SDL_GameControllerAxis values. */
enum SdlGamepadAxis {
  kSdlAxisLeftX = 0,
  kSdlAxisLeftY = 1,
  kSdlAxisRightX = 2,
  kSdlAxisRightY = 3,
  kSdlAxisTriggerLeft = 4,
  kSdlAxisTriggerRight = 5,
};

void gamepad_reset(GamepadState* state);
void gamepad_apply_android_key(GamepadState* state, int keycode, int down);
void gamepad_apply_sdl_button(GamepadState* state, int button, int down);
void gamepad_apply_sdl_axis(GamepadState* state, int axis, float value);

/* Windows.Gaming.Input.GamepadButtons-compatible bit values. */
enum WinGiButton : uint32_t {
  kWinGiNone = 0,
  kWinGiMenu = 1u << 0,
  kWinGiView = 1u << 1,
  kWinGiA = 1u << 2,
  kWinGiB = 1u << 3,
  kWinGiX = 1u << 4,
  kWinGiY = 1u << 5,
  kWinGiDpadUp = 1u << 6,
  kWinGiDpadDown = 1u << 7,
  kWinGiDpadLeft = 1u << 8,
  kWinGiDpadRight = 1u << 9,
  kWinGiLeftShoulder = 1u << 10,
  kWinGiRightShoulder = 1u << 11,
  kWinGiLeftThumbstick = 1u << 12,
  kWinGiRightThumbstick = 1u << 13,
  kWinGiGuide = 1u << 14,
};

struct WinGiGamepadReading {
  uint32_t buttons = 0;
  double left_trigger = 0.0;
  double right_trigger = 0.0;
  double left_x = 0.0;
  double left_y = 0.0;
  double right_x = 0.0;
  double right_y = 0.0;
};

void gamepad_to_win_gi(const GamepadState* state,
                       WinGiGamepadReading* out_reading);

/* Trackpad mouse mode: tap = left click, long-press = right click,
 * one-finger drag = scroll, two-finger pinch = zoom. */
enum TrackpadEventType {
  kTrackpadNone = 0,
  kTrackpadLeftClick = 1,
  kTrackpadRightClick = 2,
  kTrackpadScroll = 3,
  kTrackpadZoom = 4,
};

struct TrackpadEvent {
  int type = kTrackpadNone;
  float dx = 0.0f;
  float dy = 0.0f;
  float zoom = 1.0f;
  float x = 0.0f;
  float y = 0.0f;
};

struct TrackpadState {
  int down = 0;
  int pointers = 0;
  long long down_ms = 0;
  float start_x = 0.0f;
  float start_y = 0.0f;
  float last_x = 0.0f;
  float last_y = 0.0f;
  float previous_distance = 0.0f;
  int moved = 0;
  int long_fired = 0;
  int scrolling = 0;
};

void trackpad_reset(TrackpadState* state);
int trackpad_touch_down(TrackpadState* state, int pointer_count, float x,
                        float y, long long time_ms);
int trackpad_touch_move(TrackpadState* state, int pointer_count, float x,
                        float y, float second_x, float second_y,
                        long long time_ms, TrackpadEvent* out_event);
int trackpad_touch_up(TrackpadState* state, int pointer_count, long long time_ms,
                      TrackpadEvent* out_event);
int trackpad_tick(TrackpadState* state, long long time_ms,
                  TrackpadEvent* out_event);

}  // namespace pocketnt::input
