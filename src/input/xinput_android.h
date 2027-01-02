#pragma once
#include <cstdint>

#include "input_layer.h"

namespace pocketnt::input {

/* Item 9: XInput (Windows.Gaming.Input-style) gamepad state routed to Android
 * gamepad key events and to the canonical GamepadState used by the WinGI
 * pass-through path. Host-testable mapping only; no live controller is read
 * here. */

/* XInput XINPUT_GAMEPAD button bits. */
enum XInputButton : uint16_t {
  kXiDpadUp = 0x0001,
  kXiDpadDown = 0x0002,
  kXiDpadLeft = 0x0004,
  kXiDpadRight = 0x0008,
  kXiStart = 0x0010,
  kXiBack = 0x0020,
  kXiLeftThumb = 0x0040,
  kXiRightThumb = 0x0080,
  kXiLeftShoulder = 0x0100,
  kXiRightShoulder = 0x0200,
  kXiA = 0x1000,
  kXiB = 0x2000,
  kXiX = 0x4000,
  kXiY = 0x8000,
};

struct XInputGamepad {
  uint16_t buttons = 0;
  uint8_t left_trigger = 0;
  uint8_t right_trigger = 0;
  int16_t thumb_lx = 0;
  int16_t thumb_ly = 0;
  int16_t thumb_rx = 0;
  int16_t thumb_ry = 0;
};

struct AndroidGamepadKeyEvent {
  int keycode = 0; /* Android gamepad key code (see AndroidGamepadKey) */
  int down = 0;
};

/* Maps an XInput button bit mask to its Android gamepad key code, or 0. */
int xinput_button_to_android_key(uint16_t xinput_button);

/* Emits Android key down/up events for buttons that changed between prev and
 * cur. Returns the number of events written, or -1 for bad arguments. */
int xinput_to_android_key_events(const XInputGamepad& prev,
                                 const XInputGamepad& cur,
                                 AndroidGamepadKeyEvent* out, int out_cap);

/* Converts XInput axes/triggers to the canonical GamepadState (sticks
 * -1.0..1.0 with Y inverted for screen coordinates, triggers 0.0..1.0). */
GamepadState xinput_to_gamepad_state(const XInputGamepad& in);

/* Routes an XInput state change through the Android gamepad key event path
 * (xinput_to_android_key_events -> gamepad_apply_android_key) and merges the
 * canonical stick/trigger values into state. Returns the number of Android
 * key events applied, or -1 for a bad state pointer. */
int xinput_route_state(GamepadState* state, const XInputGamepad& prev,
                       const XInputGamepad& cur);

}  // namespace pocketnt::input
