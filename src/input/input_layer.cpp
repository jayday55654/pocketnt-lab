#include "input_layer.h"

#include <cmath>
#include <cstring>

namespace pocketnt::input {
namespace {

constexpr float kStickDeadzone = 0.08f;
constexpr float kMoveThreshold = 8.0f;
constexpr float kZoomThreshold = 0.002f;
constexpr long long kTapMaxMs = 250;
constexpr long long kLongPressMs = 500;

float clampf(float v, float lo, float hi) {
  if (!(v == v)) return 0.0f;
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

float normalize_stick(float v) {
  float c = clampf(v, -1.0f, 1.0f);
  return std::fabs(c) < kStickDeadzone ? 0.0f : c;
}

float normalize_trigger(float v) { return clampf(v, 0.0f, 1.0f); }

void set_button(GamepadState* state, uint32_t bit, int down) {
  if (!state) return;
  if (down) {
    state->buttons |= bit;
  } else {
    state->buttons &= ~bit;
  }
  state->connected = 1;
}

void clear_event(TrackpadEvent* out) {
  if (out) std::memset(out, 0, sizeof(*out));
  if (out) out->zoom = 1.0f;
}

void emit(TrackpadEvent* out, int type, float x, float y) {
  if (!out) return;
  out->type = type;
  out->x = x;
  out->y = y;
}

}  // namespace

void gamepad_reset(GamepadState* state) {
  if (!state) return;
  *state = GamepadState{};
  state->connected = 1;
}

void gamepad_apply_android_key(GamepadState* state, int keycode, int down) {
  if (!state) return;
  switch (keycode) {
    case kAndroidDpadUp: set_button(state, kButtonDpadUp, down); break;
    case kAndroidDpadDown: set_button(state, kButtonDpadDown, down); break;
    case kAndroidDpadLeft: set_button(state, kButtonDpadLeft, down); break;
    case kAndroidDpadRight: set_button(state, kButtonDpadRight, down); break;
    case kAndroidButtonA: set_button(state, kButtonA, down); break;
    case kAndroidButtonB: set_button(state, kButtonB, down); break;
    case kAndroidButtonC: set_button(state, kButtonRightStick, down); break;
    case kAndroidButtonX: set_button(state, kButtonX, down); break;
    case kAndroidButtonY: set_button(state, kButtonY, down); break;
    case kAndroidButtonZ: set_button(state, kButtonLeftStick, down); break;
    case kAndroidButtonL1: set_button(state, kButtonLeftBumper, down); break;
    case kAndroidButtonR1: set_button(state, kButtonRightBumper, down); break;
    case kAndroidButtonL2:
      state->left_trigger = down ? 1.0f : 0.0f;
      state->connected = 1;
      break;
    case kAndroidButtonR2:
      state->right_trigger = down ? 1.0f : 0.0f;
      state->connected = 1;
      break;
    case kAndroidButtonThumbL: set_button(state, kButtonLeftStick, down); break;
    case kAndroidButtonThumbR: set_button(state, kButtonRightStick, down); break;
    case kAndroidButtonStart: set_button(state, kButtonStart, down); break;
    case kAndroidButtonSelect: set_button(state, kButtonBack, down); break;
    case kAndroidButtonMode: set_button(state, kButtonGuide, down); break;
    case kAndroidButton1: set_button(state, kButtonA, down); break;
    case kAndroidButton2: set_button(state, kButtonB, down); break;
    case kAndroidButton3: set_button(state, kButtonX, down); break;
    case kAndroidButton4: set_button(state, kButtonY, down); break;
    case kAndroidButton5: set_button(state, kButtonLeftBumper, down); break;
    case kAndroidButton6: set_button(state, kButtonRightBumper, down); break;
    case kAndroidButton7:
      state->left_trigger = down ? 1.0f : 0.0f;
      state->connected = 1;
      break;
    case kAndroidButton8:
      state->right_trigger = down ? 1.0f : 0.0f;
      state->connected = 1;
      break;
    case kAndroidButton9: set_button(state, kButtonLeftStick, down); break;
    case kAndroidButton10: set_button(state, kButtonRightStick, down); break;
    case kAndroidButton11: set_button(state, kButtonStart, down); break;
    case kAndroidButton12: set_button(state, kButtonBack, down); break;
    case kAndroidButton13: set_button(state, kButtonGuide, down); break;
    default: break;
  }
}

void gamepad_apply_sdl_button(GamepadState* state, int button, int down) {
  if (!state) return;
  switch (button) {
    case kSdlButtonA: set_button(state, kButtonA, down); break;
    case kSdlButtonB: set_button(state, kButtonB, down); break;
    case kSdlButtonX: set_button(state, kButtonX, down); break;
    case kSdlButtonY: set_button(state, kButtonY, down); break;
    case kSdlButtonBack: set_button(state, kButtonBack, down); break;
    case kSdlButtonGuide: set_button(state, kButtonGuide, down); break;
    case kSdlButtonStart: set_button(state, kButtonStart, down); break;
    case kSdlButtonLeftStick: set_button(state, kButtonLeftStick, down); break;
    case kSdlButtonRightStick: set_button(state, kButtonRightStick, down); break;
    case kSdlButtonLeftShoulder:
      set_button(state, kButtonLeftBumper, down);
      break;
    case kSdlButtonRightShoulder:
      set_button(state, kButtonRightBumper, down);
      break;
    case kSdlButtonDpadUp: set_button(state, kButtonDpadUp, down); break;
    case kSdlButtonDpadDown: set_button(state, kButtonDpadDown, down); break;
    case kSdlButtonDpadLeft: set_button(state, kButtonDpadLeft, down); break;
    case kSdlButtonDpadRight: set_button(state, kButtonDpadRight, down); break;
    default: break;
  }
}

void gamepad_apply_sdl_axis(GamepadState* state, int axis, float value) {
  if (!state) return;
  switch (axis) {
    case kSdlAxisLeftX:
      state->left_x = normalize_stick(value);
      state->connected = 1;
      break;
    case kSdlAxisLeftY:
      state->left_y = normalize_stick(value);
      state->connected = 1;
      break;
    case kSdlAxisRightX:
      state->right_x = normalize_stick(value);
      state->connected = 1;
      break;
    case kSdlAxisRightY:
      state->right_y = normalize_stick(value);
      state->connected = 1;
      break;
    case kSdlAxisTriggerLeft:
      state->left_trigger = normalize_trigger(value);
      state->connected = 1;
      break;
    case kSdlAxisTriggerRight:
      state->right_trigger = normalize_trigger(value);
      state->connected = 1;
      break;
    default: break;
  }
}

void gamepad_to_win_gi(const GamepadState* state,
                       WinGiGamepadReading* out_reading) {
  if (!out_reading) return;
  *out_reading = WinGiGamepadReading{};
  if (!state) return;
  uint32_t mapped = 0;
  if (state->buttons & kButtonA) mapped |= kWinGiA;
  if (state->buttons & kButtonB) mapped |= kWinGiB;
  if (state->buttons & kButtonX) mapped |= kWinGiX;
  if (state->buttons & kButtonY) mapped |= kWinGiY;
  if (state->buttons & kButtonBack) mapped |= kWinGiView;
  if (state->buttons & kButtonGuide) mapped |= kWinGiGuide;
  if (state->buttons & kButtonStart) mapped |= kWinGiMenu;
  if (state->buttons & kButtonLeftStick) mapped |= kWinGiLeftThumbstick;
  if (state->buttons & kButtonRightStick) mapped |= kWinGiRightThumbstick;
  if (state->buttons & kButtonLeftBumper) mapped |= kWinGiLeftShoulder;
  if (state->buttons & kButtonRightBumper) mapped |= kWinGiRightShoulder;
  if (state->buttons & kButtonDpadUp) mapped |= kWinGiDpadUp;
  if (state->buttons & kButtonDpadDown) mapped |= kWinGiDpadDown;
  if (state->buttons & kButtonDpadLeft) mapped |= kWinGiDpadLeft;
  if (state->buttons & kButtonDpadRight) mapped |= kWinGiDpadRight;
  out_reading->buttons = mapped;
  out_reading->left_trigger = state->left_trigger;
  out_reading->right_trigger = state->right_trigger;
  out_reading->left_x = state->left_x;
  out_reading->left_y = state->left_y;
  out_reading->right_x = state->right_x;
  out_reading->right_y = state->right_y;
}

void trackpad_reset(TrackpadState* state) {
  if (state) *state = TrackpadState{};
}

int trackpad_touch_down(TrackpadState* state, int pointer_count, float x,
                        float y, long long time_ms) {
  if (!state) return 0;
  trackpad_reset(state);
  state->down = 1;
  state->pointers = pointer_count < 1 ? 1 : pointer_count;
  state->down_ms = time_ms;
  state->start_x = x;
  state->start_y = y;
  state->last_x = x;
  state->last_y = y;
  return 1;
}

int trackpad_touch_move(TrackpadState* state, int pointer_count, float x,
                        float y, float second_x, float second_y,
                        long long time_ms, TrackpadEvent* out_event) {
  clear_event(out_event);
  if (!state || !state->down) return 0;
  state->pointers = pointer_count;
  if (state->pointers >= 2) {
    float dx = x - second_x;
    float dy = y - second_y;
    float dist = std::sqrt(dx * dx + dy * dy);
    if (state->previous_distance <= 0.0f) {
      state->previous_distance = dist;
      state->last_x = x;
      state->last_y = y;
      return 0;
    }
    if (dist <= 0.0f) return 0;
    float factor = dist / state->previous_distance;
    if (factor < 0.5f) factor = 0.5f;
    if (factor > 2.0f) factor = 2.0f;
    bool emit_zoom = std::fabs(factor - 1.0f) > kZoomThreshold;
    state->previous_distance = dist;
    state->last_x = x;
    state->last_y = y;
    if (emit_zoom) {
      state->moved = 1;
      if (out_event) {
        emit(out_event, kTrackpadZoom, (x + second_x) * 0.5f,
             (y + second_y) * 0.5f);
        out_event->zoom = factor;
      }
      return 1;
    }
    return 0;
  }

  // One finger: dragging turns into scroll deltas after the tap slop.
  float dx = x - state->last_x;
  float dy = y - state->last_y;
  float total_x = x - state->start_x;
  float total_y = y - state->start_y;
  float total = std::sqrt(total_x * total_x + total_y * total_y);
  if (!state->moved && total < kMoveThreshold) return 0;
  if (state->long_fired) return 0;
  state->moved = 1;
  state->scrolling = 1;
  state->last_x = x;
  state->last_y = y;
  if (std::fabs(dx) < 0.001f && std::fabs(dy) < 0.001f) return 0;
  if (out_event) {
    emit(out_event, kTrackpadScroll, x, y);
    out_event->dx = dx;
    out_event->dy = dy;
  }
  return 1;
}

int trackpad_touch_up(TrackpadState* state, int pointer_count, long long time_ms,
                      TrackpadEvent* out_event) {
  clear_event(out_event);
  if (!state || !state->down) return 0;
  long long duration = time_ms - state->down_ms;
  int had_moved = state->moved;
  int long_fired = state->long_fired;
  float x = state->last_x;
  float y = state->last_y;
  state->down = 0;
  state->pointers = pointer_count;
  state->previous_distance = 0.0f;
  if (had_moved) return 0;
  if (long_fired) return 0;
  if (duration >= kLongPressMs) {
    if (out_event) {
      emit(out_event, kTrackpadRightClick, x, y);
    }
    return 1;
  }
  if (duration <= kTapMaxMs) {
    if (out_event) emit(out_event, kTrackpadLeftClick, x, y);
    return 1;
  }
  return 0;
}

int trackpad_tick(TrackpadState* state, long long time_ms,
                  TrackpadEvent* out_event) {
  clear_event(out_event);
  if (!state || !state->down || state->moved || state->long_fired) return 0;
  if (time_ms - state->down_ms < kLongPressMs) return 0;
  state->long_fired = 1;
  if (out_event) {
    emit(out_event, kTrackpadRightClick, state->last_x, state->last_y);
  }
  return 1;
}

}  // namespace pocketnt::input
