#include "audio_probe.h"
#include "net_probe.h"

#include <cstdio>
#include <cstring>

namespace {

int checks = 0;
int failed = 0;

void check(bool ok, const char* what) {
  ++checks;
  if (!ok) {
    ++failed;
    std::printf("FAIL: %s\n", what);
  }
}

}  // namespace

int main() {
  PocketntAudioProbe audio{};

  pocketnt_audio_probe_eval(0, 0, 0, &audio);
  check(audio.checked == 1, "audio eval sets checked");
  check(audio.platform_ok == 0 && audio.integration == 0,
        "no platform audio is not ready and not integrated");
  check(std::strcmp(audio.backend, "none") == 0, "no audio backend is none");
  check(std::strstr(audio.summary, "NOT LINKED") != nullptr,
        "no audio summary stays honest about Oboe/SDL3");

  pocketnt_audio_probe_eval(1, 1, 1, &audio);
  check(audio.aaudio == 1 && audio.opensles == 1 && audio.sdl3 == 1,
        "audio eval keeps detected library bits");
  check(audio.platform_ok == 1 && audio.integration == 0,
        "aaudio platform is ready but Oboe/SDL3 is not integrated");
  check(std::strcmp(audio.backend, "oboe-aaudio") == 0,
        "aaudio selects the Oboe AAudio backend first");
  check(std::strstr(audio.summary, "AAUDIO PLATFORM PRESENT") != nullptr,
        "aaudio summary names the platform");

  pocketnt_audio_probe_eval(0, 1, 1, &audio);
  check(std::strcmp(audio.backend, "oboe-opensles") == 0,
        "OpenSL ES is the Oboe fallback before SDL3");
  check(audio.aaudio == 0 && audio.opensles == 1 && audio.sdl3 == 1,
        "OpenSL ES bits preserved");

  pocketnt_audio_probe_eval(0, 0, 1, &audio);
  check(std::strcmp(audio.backend, "sdl3") == 0,
        "SDL3 audio backend selected when only SDL3 exists");
  check(std::strstr(audio.summary, "SDL3 PLATFORM PRESENT") != nullptr,
        "SDL3 summary names the platform");

  PocketntAudioProbe live{};
  int audio_rc = pocketnt_audio_probe_run(&live);
  check(live.checked == 1 && live.integration == 0,
        "runtime audio probe checks without faking integration");
  check(audio_rc == (live.platform_ok ? 0 : -1),
        "runtime audio probe status matches platform presence");

  PocketntNetProbe net{};

  pocketnt_net_probe_eval(0, 0, 0, &net);
  check(net.checked == 1 && net.ready == 0, "empty net eval is not ready");
  check(std::strcmp(net.status, "TCP=FAIL UDP=FAIL QUEUED=FAIL") == 0,
        "empty net status lists each failure");
  check(std::strstr(net.summary, "NOT READY") != nullptr,
        "empty net summary says not ready");

  pocketnt_net_probe_eval(1, 0, 0, &net);
  check(net.ready == 0 && std::strstr(net.status, "TCP=OK") != nullptr &&
            std::strstr(net.status, "UDP=FAIL") != nullptr,
        "TCP-only net eval is not ready");

  pocketnt_net_probe_eval(1, 1, 0, &net);
  check(net.ready == 0 && std::strstr(net.status, "QUEUED=FAIL") != nullptr,
        "queued-send failure blocks net readiness");

  pocketnt_net_probe_eval(1, 1, 1, &net);
  check(net.ready == 1 && std::strcmp(net.status, "TCP=OK UDP=OK QUEUED=OK") == 0,
        "complete net eval is ready");
  check(std::strcmp(net.summary, "LOOPBACK TCP/UDP READY") == 0,
        "complete net summary says ready");

  PocketntNetProbe loop{};
  int net_rc = pocketnt_net_probe_run(&loop);
  check(loop.checked == 1, "runtime net probe sets checked");
  check(loop.tcp_loopback == 1, "loopback TCP check passes on this host");
  check(loop.udp_loopback == 1, "loopback UDP check passes on this host");
  check(loop.udp_queued_send == 1,
        "two queued UDP sends pass before the first receive");
  check(net_rc == 0 && loop.ready == 1, "loopback net probe reports ready");

  if (failed != 0) {
    std::printf("m5 readiness check FAILED: %d/%d\n", checks - failed, checks);
    return 1;
  }
  std::printf("m5 readiness check OK: %d checks\n", checks);
  return 0;
}
