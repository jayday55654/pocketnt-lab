#pragma once
#include <cstdint>

namespace pocketnt::m5 {

/* Item 9: route XAudio2 mastering voice formats to an AAudio stream request.
 *
 * This is the host-testable mapping layer. It converts an XAudio2 source
 * format (sample rate, channels, bits, float vs PCM) into AAudio stream
 * parameters (encoding, channel mask, performance mode, burst/buffer size).
 * It does not open an AAudio stream: the Android port connects the request to
 * AAudioStreamBuilder in a device build. */

/* AAudio encoding values (android/AAudio.h). */
enum AAudioEncoding : int32_t {
  kAAudioEncodingPcmI16 = 1,
  kAAudioEncodingPcmFloat = 2,
  kAAudioEncodingPcmI32 = 4,
};

/* AAudio performance modes (android/AAudio.h). */
enum AAudioPerformanceMode : int32_t {
  kAAudioPerformanceNone = 10,
  kAAudioPerformanceLowLatency = 12,
  kAAudioPerformancePowerSaving = 13,
};

enum class XAudio2SampleFormat {
  kPcm16,
  kPcm24,
  kPcm32Float,
};

struct XAudio2Format {
  uint32_t sample_rate_hz = 48000;
  uint16_t channels = 2;
  XAudio2SampleFormat format = XAudio2SampleFormat::kPcm32Float;
  uint32_t buffer_frames = 0; /* 0 = backend default */
};

struct AAudioStreamRequest {
  bool valid = false;
  uint32_t sample_rate_hz = 0;
  int32_t encoding = 0;
  int32_t channel_mask = 0;
  int32_t performance_mode = kAAudioPerformanceNone;
  uint32_t frames_per_burst = 0;
  uint32_t buffer_frames = 0;
  char error[96] = {};
};

/* AAudio channel masks used by Android (native_audio_channel_masks.h). */
int32_t aaudio_channel_mask_for_count(uint16_t channels);

/* Maps an XAudio2 format to an AAudio stream request. Valid sample rates are
 * 8000..192000 Hz; 24-bit PCM maps to AAudio PCM I32 (AAudio has no packed
 * 24-bit encoding) and records that in no error field. Invalid input returns
 * valid=false with a short error. */
AAudioStreamRequest map_xaudio2_to_aaudio(const XAudio2Format& format,
                                          bool low_latency);

}  // namespace pocketnt::m5
