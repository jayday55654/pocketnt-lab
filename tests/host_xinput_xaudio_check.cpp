#include "xaudio2_aaudio.h"
#include "xinput_android.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using pocketnt::input::AndroidGamepadKeyEvent;
using pocketnt::input::GamepadState;
using pocketnt::input::XInputGamepad;
using pocketnt::m5::AAudioStreamRequest;
using pocketnt::m5::XAudio2Format;
using pocketnt::m5::XAudio2SampleFormat;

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

bool near(float a, float b, float eps = 0.001f) {
  return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
  using namespace pocketnt::m5;

  // --- XAudio2 -> AAudio ---
  check(aaudio_channel_mask_for_count(1) == 0x1 &&
            aaudio_channel_mask_for_count(2) == 0x3 &&
            aaudio_channel_mask_for_count(4) == 0x33 &&
            aaudio_channel_mask_for_count(6) == 0x3F &&
            aaudio_channel_mask_for_count(8) == 0x63F &&
            aaudio_channel_mask_for_count(3) == 0,
        "AAudio channel masks cover mono, stereo, quad, 5.1, 7.1");

  XAudio2Format fmt;
  fmt.sample_rate_hz = 48000;
  fmt.channels = 2;
  fmt.format = XAudio2SampleFormat::kPcm32Float;
  AAudioStreamRequest req = map_xaudio2_to_aaudio(fmt, true);
  check(req.valid && req.sample_rate_hz == 48000 &&
            req.encoding == kAAudioEncodingPcmFloat && req.channel_mask == 0x3 &&
            req.performance_mode == kAAudioPerformanceLowLatency &&
            req.frames_per_burst == 192 && req.buffer_frames == 192 &&
            req.error[0] == '\0',
        "48 kHz stereo float maps to low-latency AAudio PCM float");

  fmt.format = XAudio2SampleFormat::kPcm16;
  fmt.buffer_frames = 100;
  req = map_xaudio2_to_aaudio(fmt, false);
  check(req.valid && req.encoding == kAAudioEncodingPcmI16 &&
            req.performance_mode == kAAudioPerformanceNone &&
            req.buffer_frames == 192 && req.frames_per_burst == 192,
        "16-bit PCM maps to PCM I16 and buffer rounds up to a full burst");

  fmt.format = XAudio2SampleFormat::kPcm24;
  fmt.channels = 6;
  fmt.buffer_frames = 400;
  req = map_xaudio2_to_aaudio(fmt, true);
  check(req.valid && req.encoding == kAAudioEncodingPcmI32 &&
            req.channel_mask == 0x3F && req.buffer_frames == 576 &&
            req.frames_per_burst == 192,
        "24-bit 5.1 PCM maps to PCM I32 and rounds 400 frames to 576");

  fmt.channels = 1;
  fmt.buffer_frames = 8000;
  req = map_xaudio2_to_aaudio(fmt, false);
  check(req.valid && req.channel_mask == 0x1 && req.buffer_frames == 4032,
        "oversized buffer is clamped to a whole burst under 4096 frames");

  fmt.buffer_frames = 0;
  fmt.sample_rate_hz = 44100;
  req = map_xaudio2_to_aaudio(fmt, false);
  check(req.valid && req.sample_rate_hz == 44100 && req.buffer_frames == 192,
        "zero buffer uses the 192-frame default at any valid rate");

  XAudio2Format bad = fmt;
  bad.sample_rate_hz = 4000;
  req = map_xaudio2_to_aaudio(bad, false);
  check(!req.valid && req.error[0] != '\0',
        "sample rate below 8000 Hz is rejected");
  bad = fmt;
  bad.sample_rate_hz = 384000;
  check(!map_xaudio2_to_aaudio(bad, false).valid,
        "sample rate above 192000 Hz is rejected");
  bad = fmt;
  bad.channels = 3;
  check(!map_xaudio2_to_aaudio(bad, false).valid,
        "unsupported channel count is rejected");

  // --- XInput -> Android gamepad ---
  using namespace pocketnt::input;
  check(xinput_button_to_android_key(kXiA) == kAndroidButtonA &&
            xinput_button_to_android_key(kXiDpadUp) == kAndroidDpadUp &&
            xinput_button_to_android_key(kXiStart) == kAndroidButtonStart &&
            xinput_button_to_android_key(kXiLeftShoulder) == kAndroidButtonL1 &&
            xinput_button_to_android_key(0x0800) == 0,
        "XInput buttons map to Android gamepad key codes");

  XInputGamepad prev;
  XInputGamepad cur;
  cur.buttons = kXiA | kXiDpadRight;
  AndroidGamepadKeyEvent events[8];
  int n = xinput_to_android_key_events(prev, cur, events, 8);
  check(n == 2, "two new XInput buttons emit two Android key events");
  bool saw_a = false, saw_right = false;
  for (int i = 0; i < n; ++i) {
    if (events[i].keycode == kAndroidButtonA && events[i].down == 1) saw_a = true;
    if (events[i].keycode == kAndroidDpadRight && events[i].down == 1) saw_right = true;
  }
  check(saw_a && saw_right, "Android key events carry A and DpadRight down");
  check(xinput_to_android_key_events(cur, prev, events, 8) == 2 &&
            events[0].down == 0 && events[1].down == 0,
        "releasing the same buttons emits key up events");
  check(xinput_to_android_key_events(cur, cur, events, 8) == 0,
        "unchanged state emits no events");
  cur.buttons = kXiA | kXiB;
  check(xinput_to_android_key_events(prev, cur, events, 1) == -1,
        "too-small event buffer is rejected atomically");
  check(xinput_to_android_key_events(prev, cur, nullptr, 4) == -1,
        "null event buffer is rejected");

  XInputGamepad pad;
  pad.buttons = kXiA | kXiX | kXiLeftShoulder | kXiDpadUp;
  pad.thumb_lx = 32767;
  pad.thumb_ly = -32767;
  pad.thumb_rx = -16384;
  pad.thumb_ry = 32767;
  pad.left_trigger = 255;
  pad.right_trigger = 128;
  GamepadState state = xinput_to_gamepad_state(pad);
  check((state.buttons & kButtonA) && (state.buttons & kButtonX) &&
            (state.buttons & kButtonLeftBumper) &&
            (state.buttons & kButtonDpadUp) &&
            !(state.buttons & kButtonB),
        "XInput buttons map to canonical GamepadState bits");
  check(near(state.left_x, 1.0f) && near(state.left_y, 1.0f) &&
            near(state.right_x, -16384.0f / 32767.0f) &&
            near(state.right_y, -1.0f),
        "XInput sticks scale to -1..1 with Y inverted for screen coordinates");
  check(near(state.left_trigger, 1.0f) &&
            near(state.right_trigger, 128.0f / 255.0f),
        "XInput triggers scale to 0..1");
  WinGiGamepadReading win;
  gamepad_to_win_gi(&state, &win);
  check((win.buttons & kWinGiA) && (win.buttons & kWinGiX) &&
            (win.buttons & kWinGiLeftShoulder) &&
            (win.buttons & kWinGiDpadUp),
        "canonical XInput state converts to Windows.Gaming.Input buttons");

  // Android key event round trip through the existing input layer.
  GamepadState from_android;
  gamepad_reset(&from_android);
  gamepad_apply_android_key(&from_android, kAndroidButtonA, 1);
  gamepad_apply_android_key(&from_android, kAndroidDpadRight, 1);
  check((from_android.buttons & kButtonA) &&
            (from_android.buttons & kButtonDpadRight),
        "Android key events from XInput round-trip through input_layer");

  std::printf("xinput_xaudio_check: %d checks, %d failures\n", checks,
              failures);
  return failures == 0 ? 0 : 1;
}
