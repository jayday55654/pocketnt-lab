#include "xaudio2_aaudio.h"

#include <cstdio>
#include <cstring>

namespace pocketnt::m5 {

int32_t aaudio_channel_mask_for_count(uint16_t channels) {
  switch (channels) {
    case 1: return 0x1;      /* front center */
    case 2: return 0x3;      /* front left | front right */
    case 4: return 0x33;     /* quad */
    case 6: return 0x3F;     /* 5.1 */
    case 8: return 0x63F;    /* 7.1 */
    default: return 0;
  }
}

AAudioStreamRequest map_xaudio2_to_aaudio(const XAudio2Format& format,
                                          bool low_latency) {
  AAudioStreamRequest req;
  auto fail = [&](const char* msg) {
    req.valid = false;
    std::snprintf(req.error, sizeof(req.error), "%s", msg);
    return req;
  };

  if (format.sample_rate_hz < 8000 || format.sample_rate_hz > 192000) {
    return fail("sample rate outside 8000..192000 Hz");
  }
  const int32_t mask = aaudio_channel_mask_for_count(format.channels);
  if (mask == 0) {
    return fail("unsupported channel count (1, 2, 4, 6, or 8)");
  }
  switch (format.format) {
    case XAudio2SampleFormat::kPcm16:
      req.encoding = kAAudioEncodingPcmI16;
      break;
    case XAudio2SampleFormat::kPcm24:
      /* AAudio has no packed 24-bit encoding; signed 32-bit PCM carries it. */
      req.encoding = kAAudioEncodingPcmI32;
      break;
    case XAudio2SampleFormat::kPcm32Float:
      req.encoding = kAAudioEncodingPcmFloat;
      break;
    default:
      return fail("unsupported XAudio2 sample format");
  }

  uint32_t frames = format.buffer_frames;
  if (frames == 0) frames = 192; /* 4 ms at 48 kHz */
  if (frames < 16) frames = 16;
  if (frames > 4096) frames = 4096;
  /* Round up to a whole number of 4 ms bursts at 48 kHz scale (192 frames). */
  const uint32_t burst = 192;
  uint32_t bursts = (frames + burst - 1) / burst;
  if (bursts == 0) bursts = 1;
  const uint32_t max_bursts = 4096 / burst;
  if (bursts > max_bursts) bursts = max_bursts;
  frames = bursts * burst;

  req.valid = true;
  req.sample_rate_hz = format.sample_rate_hz;
  req.channel_mask = mask;
  req.performance_mode = low_latency ? kAAudioPerformanceLowLatency
                                     : kAAudioPerformanceNone;
  req.frames_per_burst = frames < burst ? frames : burst;
  req.buffer_frames = frames;
  return req;
}

}  // namespace pocketnt::m5
