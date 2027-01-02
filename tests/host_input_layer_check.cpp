#include "input_layer.h"
#include "xinput_android.h"

#include <cmath>
#include <cstdio>

namespace {
int checks = 0;
int failures = 0;
void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.0001f; }
}  // namespace

int main() {
  using namespace pocketnt::input;

  // Android gamepad key normalization.
  GamepadState g;
  gamepad_reset(&g);
  gamepad_apply_android_key(&g, kAndroidButtonA, 1);
  gamepad_apply_android_key(&g, kAndroidButtonX, 1);
  gamepad_apply_android_key(&g, kAndroidDpadUp, 1);
  gamepad_apply_android_key(&g, kAndroidButtonL2, 1);
  check((g.buttons & kButtonA) && (g.buttons & kButtonX) &&
            (g.buttons & kButtonDpadUp),
        "android buttons normalized");
  check(near(g.left_trigger, 1.0f), "android L2 trigger");
  gamepad_apply_android_key(&g, kAndroidButtonA, 0);
  gamepad_apply_android_key(&g, kAndroidButtonL2, 0);
  check((g.buttons & kButtonA) == 0, "android button release");
  check(near(g.left_trigger, 0.0f), "android trigger release");
  // Button 1..16 aliases map to the same canonical bits.
  gamepad_apply_android_key(&g, kAndroidButton2, 1);
  gamepad_apply_android_key(&g, kAndroidButton11, 1);
  check((g.buttons & kButtonB) && (g.buttons & kButtonStart),
        "android button alias mapping");
  gamepad_apply_android_key(&g, kAndroidButton2, 0);
  gamepad_apply_android_key(&g, kAndroidButton11, 0);

  // SDL3 button/axis normalization with stick deadzone and trigger clamp.
  gamepad_reset(&g);
  gamepad_apply_sdl_button(&g, kSdlButtonY, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonRightShoulder, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonDpadLeft, 1);
  gamepad_apply_sdl_axis(&g, kSdlAxisLeftX, 0.02f);
  gamepad_apply_sdl_axis(&g, kSdlAxisLeftY, -0.85f);
  gamepad_apply_sdl_axis(&g, kSdlAxisRightX, 1.7f);
  gamepad_apply_sdl_axis(&g, kSdlAxisTriggerLeft, 0.4f);
  gamepad_apply_sdl_axis(&g, kSdlAxisTriggerRight, 2.0f);
  check((g.buttons & kButtonY) && (g.buttons & kButtonRightBumper) &&
            (g.buttons & kButtonDpadLeft),
        "sdl buttons normalized");
  check(near(g.left_x, 0.0f), "sdl left x deadzone");
  check(near(g.left_y, -0.85f), "sdl left y");
  check(near(g.right_x, 1.0f), "sdl right x clamped");
  check(near(g.left_trigger, 0.4f), "sdl left trigger");
  check(near(g.right_trigger, 1.0f), "sdl right trigger clamped");
  gamepad_apply_sdl_axis(&g, kSdlAxisTriggerLeft, -3.0f);
  check(near(g.left_trigger, 0.0f), "sdl trigger clamped low");
  gamepad_apply_sdl_button(&g, 99, 1);  // unknown ignored
  gamepad_apply_sdl_axis(&g, 99, 0.5f);

  // Windows.Gaming.Input-style pass-through mapping.
  gamepad_reset(&g);
  gamepad_apply_sdl_button(&g, kSdlButtonA, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonB, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonX, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonY, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonBack, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonStart, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonGuide, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonLeftStick, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonRightStick, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonLeftShoulder, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonRightShoulder, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonDpadUp, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonDpadDown, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonDpadLeft, 1);
  gamepad_apply_sdl_button(&g, kSdlButtonDpadRight, 1);
  gamepad_apply_sdl_axis(&g, kSdlAxisLeftX, 0.5f);
  gamepad_apply_sdl_axis(&g, kSdlAxisLeftY, -0.25f);
  gamepad_apply_sdl_axis(&g, kSdlAxisRightX, 0.75f);
  gamepad_apply_sdl_axis(&g, kSdlAxisRightY, 0.1f);
  gamepad_apply_sdl_axis(&g, kSdlAxisTriggerLeft, 0.3f);
  gamepad_apply_sdl_axis(&g, kSdlAxisTriggerRight, 0.9f);
  WinGiGamepadReading w{};
  gamepad_to_win_gi(&g, &w);
  check((w.buttons & kWinGiA) && (w.buttons & kWinGiB) &&
            (w.buttons & kWinGiX) && (w.buttons & kWinGiY),
        "win-gi face buttons");
  check((w.buttons & kWinGiMenu) && (w.buttons & kWinGiView) &&
            (w.buttons & kWinGiGuide),
        "win-gi menu/view/guide");
  check((w.buttons & kWinGiLeftThumbstick) &&
            (w.buttons & kWinGiRightThumbstick) &&
            (w.buttons & kWinGiLeftShoulder) &&
            (w.buttons & kWinGiRightShoulder),
        "win-gi sticks and shoulders");
  check((w.buttons & kWinGiDpadUp) && (w.buttons & kWinGiDpadDown) &&
            (w.buttons & kWinGiDpadLeft) && (w.buttons & kWinGiDpadRight),
        "win-gi dpad");
  check(std::fabs(w.left_x - 0.5) < 1e-4 &&
            std::fabs(w.left_y + 0.25) < 1e-4 &&
            std::fabs(w.right_x - 0.75) < 1e-4 &&
            std::fabs(w.left_trigger - 0.3) < 1e-4 &&
            std::fabs(w.right_trigger - 0.9) < 1e-4,
        "win-gi axes and triggers");
  gamepad_to_win_gi(nullptr, &w);
  check(w.buttons == 0 && w.left_x == 0.0, "win-gi null state safe");
  gamepad_to_win_gi(&g, nullptr);  // must not crash

  // Trackpad: tap = left click.
  TrackpadState tp{};
  TrackpadEvent ev{};
  trackpad_reset(&tp);
  check(trackpad_touch_down(&tp, 1, 100.0f, 200.0f, 1000) == 1,
        "trackpad down");
  check(trackpad_touch_move(&tp, 1, 101.0f, 201.0f, 0, 0, 1030, &ev) == 0,
        "trackpad small jitter no scroll");
  check(trackpad_touch_up(&tp, 0, 1060, &ev) == 1, "trackpad tap emits");
  check(ev.type == kTrackpadLeftClick && ev.x == 100.0f && ev.y == 200.0f,
        "trackpad tap left click event");

  // Trackpad: long press = right click.
  trackpad_reset(&tp);
  trackpad_touch_down(&tp, 1, 50.0f, 60.0f, 2000);
  check(trackpad_tick(&tp, 2200, &ev) == 0, "long press not yet");
  check(trackpad_tick(&tp, 2500, &ev) == 1, "long press fires");
  check(ev.type == kTrackpadRightClick, "long press right click");
  check(trackpad_tick(&tp, 2600, &ev) == 0, "long press fires once");
  check(trackpad_touch_up(&tp, 0, 2700, &ev) == 0,
        "up after long press no extra click");
  // If tick was not polled, release after threshold still emits right click.
  trackpad_reset(&tp);
  trackpad_touch_down(&tp, 1, 10.0f, 10.0f, 3000);
  check(trackpad_touch_move(&tp, 1, 11.0f, 11.0f, 0, 0, 3050, &ev) == 0,
        "long press jitter ignored");
  check(trackpad_touch_up(&tp, 0, 3600, &ev) == 1,
        "late up emits long-press right click");
  check(ev.type == kTrackpadRightClick, "late up right click type");
  // Medium press (250..500 ms) with no movement is not a click.
  trackpad_reset(&tp);
  trackpad_touch_down(&tp, 1, 10.0f, 10.0f, 4000);
  check(trackpad_touch_up(&tp, 0, 4350, &ev) == 0,
        "medium press no click");

  // Trackpad: one-finger drag = scroll deltas.
  trackpad_reset(&tp);
  trackpad_touch_down(&tp, 1, 100.0f, 100.0f, 5000);
  check(trackpad_touch_move(&tp, 1, 104.0f, 101.0f, 0, 0, 5016, &ev) == 0,
        "one finger below slop");
  check(trackpad_touch_move(&tp, 1, 115.0f, 100.0f, 0, 0, 5032, &ev) == 1,
        "one finger scroll starts");
  check(ev.type == kTrackpadScroll && ev.dx == 15.0f && ev.dy == 0.0f,
        "scroll first delta from start");
  check(trackpad_touch_move(&tp, 1, 118.0f, 94.0f, 0, 0, 5048, &ev) == 1,
        "one finger scroll continues");
  check(ev.type == kTrackpadScroll && ev.dx == 3.0f && ev.dy == -6.0f,
        "scroll incremental delta");
  check(trackpad_touch_up(&tp, 0, 5060, &ev) == 0,
        "drag release emits no click");

  // Trackpad: two-finger pinch = zoom factor.
  trackpad_reset(&tp);
  trackpad_touch_down(&tp, 2, 100.0f, 100.0f, 6000);
  check(trackpad_touch_move(&tp, 2, 100.0f, 100.0f, 200.0f, 100.0f, 6016, &ev) ==
            0,
        "two finger initial distance");
  check(trackpad_touch_move(&tp, 2, 100.0f, 100.0f, 300.0f, 100.0f, 6032, &ev) ==
            1,
        "two finger zoom out");
  check(ev.type == kTrackpadZoom && near(ev.zoom, 2.0f) && ev.x == 200.0f &&
            ev.y == 100.0f,
        "zoom factor 2.0");
  check(trackpad_touch_move(&tp, 2, 100.0f, 100.0f, 150.0f, 100.0f, 6048, &ev) ==
            1,
        "two finger zoom in");
  check(ev.type == kTrackpadZoom && near(ev.zoom, 0.5f), "zoom factor 0.5");
  check(trackpad_touch_up(&tp, 0, 6060, &ev) == 0,
        "pinch release emits no click");
  // Null/misuse safety.
  check(trackpad_touch_down(nullptr, 1, 0, 0, 0) == 0, "null down safe");
  check(trackpad_touch_move(nullptr, 1, 0, 0, 0, 0, 0, &ev) == 0,
        "null move safe");
  check(trackpad_tick(nullptr, 0, &ev) == 0, "null tick safe");

  // XInput -> Android key events -> canonical GamepadState routing.
  GamepadState xg;
  gamepad_reset(&xg);
  XInputGamepad prev{};
  XInputGamepad cur{};
  cur.buttons = kXiA | kXiDpadUp;
  cur.left_trigger = 128;
  cur.thumb_ly = 16384;
  check(xinput_route_state(&xg, prev, cur) == 2,
        "xinput route emits two android key events");
  check((xg.buttons & kButtonA) && (xg.buttons & kButtonDpadUp),
        "xinput route applies android button events");
  check(near(xg.left_trigger, 128.0f / 255.0f) && near(xg.left_y, -0.5f),
        "xinput route merges canonical axes and triggers");
  XInputGamepad released{};
  check(xinput_route_state(&xg, cur, released) == 2,
        "xinput route emits two android release events");
  check((xg.buttons & kButtonA) == 0 && (xg.buttons & kButtonDpadUp) == 0,
        "xinput route clears released buttons");
  check(xinput_route_state(nullptr, prev, cur) == -1,
        "xinput route rejects null state");

  std::printf("input_layer_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
