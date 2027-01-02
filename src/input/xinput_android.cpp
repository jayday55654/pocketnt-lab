#include "xinput_android.h"

#include <algorithm>

namespace pocketnt::input {

int xinput_button_to_android_key(uint16_t xinput_button) {
  switch (xinput_button) {
    case kXiDpadUp: return kAndroidDpadUp;
    case kXiDpadDown: return kAndroidDpadDown;
    case kXiDpadLeft: return kAndroidDpadLeft;
    case kXiDpadRight: return kAndroidDpadRight;
    case kXiStart: return kAndroidButtonStart;
    case kXiBack: return kAndroidButtonSelect;
    case kXiLeftThumb: return kAndroidButtonThumbL;
    case kXiRightThumb: return kAndroidButtonThumbR;
    case kXiLeftShoulder: return kAndroidButtonL1;
    case kXiRightShoulder: return kAndroidButtonR1;
    case kXiA: return kAndroidButtonA;
    case kXiB: return kAndroidButtonB;
    case kXiX: return kAndroidButtonX;
    case kXiY: return kAndroidButtonY;
    default: return 0;
  }
}

int xinput_to_android_key_events(const XInputGamepad& prev,
                                 const XInputGamepad& cur,
                                 AndroidGamepadKeyEvent* out, int out_cap) {
  if (!out || out_cap < 0) return -1;
  static const uint16_t kButtons[] = {
      kXiDpadUp,     kXiDpadDown,      kXiDpadLeft,      kXiDpadRight,
      kXiStart,      kXiBack,          kXiLeftThumb,     kXiRightThumb,
      kXiLeftShoulder, kXiRightShoulder, kXiA,           kXiB,
      kXiX,          kXiY,
  };
  int count = 0;
  for (uint16_t bit : kButtons) {
    bool was = (prev.buttons & bit) != 0;
    bool now = (cur.buttons & bit) != 0;
    if (was == now) continue;
    if (count >= out_cap) return -1;
    out[count].keycode = xinput_button_to_android_key(bit);
    out[count].down = now ? 1 : 0;
    ++count;
  }
  return count;
}

GamepadState xinput_to_gamepad_state(const XInputGamepad& in) {
  GamepadState state;
  state.buttons = 0;
  auto bit = [&](uint16_t xi, uint32_t win) {
    if (in.buttons & xi) state.buttons |= win;
  };
  bit(kXiA, kButtonA);
  bit(kXiB, kButtonB);
  bit(kXiX, kButtonX);
  bit(kXiY, kButtonY);
  bit(kXiBack, kButtonBack);
  bit(kXiStart, kButtonStart);
  bit(kXiLeftThumb, kButtonLeftStick);
  bit(kXiRightThumb, kButtonRightStick);
  bit(kXiLeftShoulder, kButtonLeftBumper);
  bit(kXiRightShoulder, kButtonRightBumper);
  bit(kXiDpadUp, kButtonDpadUp);
  bit(kXiDpadDown, kButtonDpadDown);
  bit(kXiDpadLeft, kButtonDpadLeft);
  bit(kXiDpadRight, kButtonDpadRight);

  auto norm = [](int16_t v) {
    float f = static_cast<float>(v) / 32767.0f;
    return std::clamp(f, -1.0f, 1.0f);
  };
  state.left_x = norm(in.thumb_lx);
  state.left_y = -norm(in.thumb_ly); /* XInput up is positive; canonical is screen-like */
  state.right_x = norm(in.thumb_rx);
  state.right_y = -norm(in.thumb_ry);
  state.left_trigger = static_cast<float>(in.left_trigger) / 255.0f;
  state.right_trigger = static_cast<float>(in.right_trigger) / 255.0f;
  state.connected = 1;
  return state;
}

int xinput_route_state(GamepadState* state, const XInputGamepad& prev,
                       const XInputGamepad& cur) {
  if (!state) return -1;
  AndroidGamepadKeyEvent events[16];
  int count = xinput_to_android_key_events(prev, cur, events, 16);
  if (count > 0) {
    for (int i = 0; i < count; ++i) {
      gamepad_apply_android_key(state, events[i].keycode, events[i].down);
    }
  }
  GamepadState canonical = xinput_to_gamepad_state(cur);
  state->left_x = canonical.left_x;
  state->left_y = canonical.left_y;
  state->right_x = canonical.right_x;
  state->right_y = canonical.right_y;
  state->left_trigger = canonical.left_trigger;
  state->right_trigger = canonical.right_trigger;
  state->connected = 1;
  return count < 0 ? 0 : count;
}

}  // namespace pocketnt::input
