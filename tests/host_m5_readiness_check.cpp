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
  check(audio.sample_rate == 48000 && audio.buffer_frames == 192 &&
            audio.buffer_ms == 4 && audio.underruns == 0,
        "audio eval reports preferred rate, buffer, and zero underruns");

  pocketnt_audio_probe_eval(1, 1, 1, &audio);
  check(audio.aaudio == 1 && audio.opensles == 1 && audio.sdl3 == 1,
        "audio eval keeps detected library bits");
  check(audio.platform_ok == 1 && audio.integration == 0,
        "aaudio platform is ready but Oboe/SDL3 is not integrated");
  check(std::strcmp(audio.backend, "oboe-aaudio") == 0,
        "aaudio selects the Oboe AAudio backend first");
  check(std::strstr(audio.summary, "AAUDIO PLATFORM PRESENT") != nullptr,
        "aaudio summary names the platform");
  check(audio.aaudio_request_valid == 1 && audio.aaudio_encoding == 2 &&
            audio.aaudio_channel_mask == 3 &&
            audio.aaudio_performance_mode == 12 &&
            audio.aaudio_frames_per_burst == 192 &&
            audio.aaudio_buffer_frames == 192,
        "aaudio probe fills XAudio2->AAudio low-latency request");

  pocketnt_audio_probe_eval(0, 1, 1, &audio);
  check(audio.aaudio_request_valid == 1 &&
            audio.aaudio_performance_mode == 10,
        "non-AAudio probe uses the none performance mode");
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

  /* Isolated audio init/teardown stub with rate/buffer clamping and
   * underrun tracking. It never opens a device or sets integration=1. */
  PocketntAudioSession sess{};
  check(pocketnt_audio_stub_init(nullptr, "none", 48000, 192) == -1,
        "audio stub init rejects null session");
  check(pocketnt_audio_stub_init(&sess, "oboe-aaudio", 0, 0) == 0 &&
            sess.initialized == 1 && sess.integration == 0 &&
            sess.sample_rate == 48000 && sess.buffer_frames == 192 &&
            sess.buffer_ms == 4 && sess.channels == 2 &&
            std::strcmp(sess.backend, "oboe-aaudio") == 0,
        "audio stub defaults: 48000 Hz, 192 frames, 4 ms, stereo, integration 0");
  check(sess.underruns == 0 && sess.underrun_frames == 0 &&
            sess.frames_rendered == 0 && sess.teardown_ok == 0,
        "audio stub starts with zero underruns and no teardown");
  pocketnt_audio_stub_underrun(&sess, 64);
  pocketnt_audio_stub_underrun(&sess, 32);
  pocketnt_audio_stub_underrun(&sess, 0);
  pocketnt_audio_stub_underrun(&sess, -5);
  check(sess.underruns == 2 && sess.underrun_frames == 96,
        "audio stub tracks underrun events and frames");
  pocketnt_audio_stub_render(&sess, 960);
  pocketnt_audio_stub_render(&sess, 480);
  pocketnt_audio_stub_render(&sess, -1);
  check(sess.frames_rendered == 1440,
        "audio stub tracks rendered frames");
  check(pocketnt_audio_stub_teardown(&sess) == 0 && sess.initialized == 0 &&
            sess.teardown_ok == 1 && sess.integration == 0,
        "audio stub tears down cleanly and keeps integration 0");
  pocketnt_audio_stub_underrun(&sess, 16);
  pocketnt_audio_stub_render(&sess, 16);
  check(sess.underruns == 2 && sess.frames_rendered == 1440,
        "audio stub ignores activity after teardown");
  check(pocketnt_audio_stub_teardown(&sess) == 0 && sess.teardown_ok == 1,
        "audio stub teardown is idempotent");
  check(pocketnt_audio_stub_teardown(nullptr) == -1,
        "audio stub teardown rejects null");

  PocketntAudioSession low{};
  check(pocketnt_audio_stub_init(&low, "sdl3", 1000, 3) == 0 &&
            low.sample_rate == 8000 && low.buffer_frames == 16 &&
            low.buffer_ms == 2 && std::strcmp(low.backend, "sdl3") == 0,
        "audio stub clamps low rate and buffer");
  pocketnt_audio_stub_teardown(&low);
  PocketntAudioSession high{};
  check(pocketnt_audio_stub_init(&high, "", 400000, 99999) == 0 &&
            high.sample_rate == 192000 && high.buffer_frames == 4096 &&
            high.buffer_ms == 22 && std::strcmp(high.backend, "none") == 0,
        "audio stub clamps high rate and buffer");
  pocketnt_audio_stub_teardown(&high);

  PocketntNetProbe net{};

  pocketnt_net_probe_eval(0, 0, 0, &net);
  check(net.checked == 1 && net.ready == 0, "empty net eval is not ready");
  check(std::strcmp(net.status, "TCP=FAIL UDP=FAIL QUEUED=FAIL") == 0,
        "empty net status lists each failure");
  check(std::strstr(net.summary, "NOT READY") != nullptr,
        "empty net summary says not ready");
  check(std::strcmp(net.dns_state, "LOCALHOST NONE") == 0 &&
            std::strcmp(net.stack_state, "V4=NO V6=NO DUAL=NO") == 0,
        "pure net eval reports unknown DNS and stack state");
  check(net.ephemeral_bind == 0 && net.tcp_port == 0 && net.udp_port == 0,
        "pure net eval leaves ephemeral ports unset");

  pocketnt_net_probe_eval(1, 0, 0, &net);
  check(net.ready == 0 && std::strstr(net.status, "TCP=OK") != nullptr &&
            std::strstr(net.status, "UDP=FAIL") != nullptr,
        "TCP-only net eval is not ready");
  check(std::strcmp(net.stack_state, "V4=OK V6=NO DUAL=NO") == 0,
        "TCP-only eval reports IPv4 socket state");

  pocketnt_net_probe_eval(1, 1, 0, &net);
  check(net.ready == 0 && std::strstr(net.status, "QUEUED=FAIL") != nullptr,
        "queued-send failure blocks net readiness");

  pocketnt_net_probe_eval(1, 1, 1, &net);
  check(net.ready == 1 && std::strcmp(net.status, "TCP=OK UDP=OK QUEUED=OK") == 0,
        "complete net eval is ready");
  check(std::strcmp(net.summary, "LOOPBACK TCP/UDP READY") == 0,
        "complete net summary says ready");

  char dns[32] = {};
  char stack[64] = {};
  pocketnt_net_stack_eval(1, 1, 1, 1, 1, dns, sizeof(dns), stack, sizeof(stack));
  check(std::strcmp(dns, "LOCALHOST V4+V6") == 0 &&
            std::strcmp(stack, "V4=OK V6=OK DUAL=OK") == 0,
        "dual-stack eval reports V4+V6 and dual socket");
  pocketnt_net_stack_eval(1, 1, 0, 0, 0, dns, sizeof(dns), stack, sizeof(stack));
  check(std::strcmp(dns, "LOCALHOST V4") == 0 &&
            std::strcmp(stack, "V4=OK V6=NO DUAL=NO") == 0,
        "IPv4-only eval reports V4 and no IPv6");
  pocketnt_net_stack_eval(0, 0, 1, 1, 0, dns, sizeof(dns), stack, sizeof(stack));
  check(std::strcmp(dns, "LOCALHOST V6") == 0 &&
            std::strcmp(stack, "V4=NO V6=OK DUAL=NO") == 0,
        "IPv6 resolution without dual-stack reports honestly");
  pocketnt_net_stack_eval(0, 0, 0, 0, 0, dns, sizeof(dns), stack, sizeof(stack));
  check(std::strcmp(dns, "LOCALHOST NONE") == 0 &&
            std::strcmp(stack, "V4=NO V6=NO DUAL=NO") == 0,
        "empty stack eval reports none");

  /* Active network / VPN DNS server evaluation. */
  char dns_servers[128] = {};
  char dns_active[64] = {};
  int dns_count = -1;
  pocketnt_net_active_dns_eval(
      "1.1.1.1, 8.8.8.8;2606:4700:4700::1111 garbage 1.1.1.1", 1,
      dns_servers, sizeof(dns_servers), &dns_count, dns_active,
      sizeof(dns_active));
  check(dns_count == 3 &&
            std::strcmp(dns_servers,
                        "1.1.1.1, 8.8.8.8, 2606:4700:4700::1111") == 0,
        "active DNS eval keeps valid unique IPv4/IPv6 servers");
  check(std::strcmp(dns_active, "ACTIVE DNS 3 | VPN") == 0,
        "active DNS state annotates VPN");
  pocketnt_net_active_dns_eval("", 0, dns_servers, sizeof(dns_servers),
                               &dns_count, dns_active, sizeof(dns_active));
  check(dns_count == 0 && dns_servers[0] == '\0' &&
            std::strcmp(dns_active, "NO ACTIVE DNS") == 0,
        "empty active DNS reports NO ACTIVE DNS");
  pocketnt_net_active_dns_eval("10.0.0.1", 0, dns_servers,
                               sizeof(dns_servers), &dns_count, dns_active,
                               sizeof(dns_active));
  check(dns_count == 1 && std::strcmp(dns_active, "ACTIVE DNS 1") == 0,
        "single active DNS server counted");
  pocketnt_net_active_dns_eval("not-an-ip", 1, dns_servers,
                               sizeof(dns_servers), &dns_count, dns_active,
                               sizeof(dns_active));
  check(dns_count == 0 && std::strcmp(dns_active, "VPN | NO DNS") == 0,
        "VPN without DNS is reported as a gap");
  pocketnt_net_active_dns_eval(nullptr, 0, nullptr, 0, nullptr, nullptr, 0);
  pocketnt_net_probe_eval(0, 0, 0, &net);
  check(std::strcmp(net.active_dns_state, "NO ACTIVE DNS") == 0 &&
            net.active_dns_count == 0 && net.vpn_network == 0,
        "pure net eval zeros active DNS fields");

  PocketntNetProbe loop{};
  int net_rc = pocketnt_net_probe_run(&loop);
  check(loop.active_dns_count >= 0 && loop.active_dns_count <= 4 &&
            std::strstr(loop.active_dns_state, "DNS") != nullptr,
        "runtime probe fills active DNS state");
  pocketnt_net_probe_set_active_dns("10.0.0.2, 10.0.0.3", 1);
  PocketntNetProbe injected{};
  pocketnt_net_probe_run(&injected);
  check(injected.active_dns_count == 2 &&
            std::strstr(injected.active_dns_servers, "10.0.0.2") != nullptr &&
            injected.vpn_network == 1 &&
            std::strstr(injected.active_dns_state, "VPN") != nullptr,
        "injected active DNS and VPN state populate runtime probe");
  pocketnt_net_probe_set_active_dns(nullptr, 0);
  check(loop.checked == 1, "runtime net probe sets checked");
  check(loop.tcp_loopback == 1, "loopback TCP check passes on this host");
  check(loop.udp_loopback == 1, "loopback UDP check passes on this host");
  check(loop.udp_queued_send == 1,
        "two queued UDP sends pass before the first receive");
  check(net_rc == 0 && loop.ready == 1, "loopback net probe reports ready");
  check(loop.ephemeral_bind == 1 && loop.tcp_port > 0 && loop.udp_port > 0,
        "runtime probe binds ephemeral loopback ports and reports them");
  check(loop.dns_ipv4 == 1 && std::strstr(loop.dns_state, "V4") != nullptr,
        "localhost resolves to IPv4 on this host");
  check(std::strstr(loop.stack_state, "V4=OK") != nullptr &&
            std::strstr(loop.stack_state, "V6=") != nullptr &&
            std::strstr(loop.stack_state, "DUAL=") != nullptr,
        "runtime probe reports IPv4/IPv6 dual-stack state text");
  check((loop.ipv6_loopback == 0 || loop.ipv6_loopback == 1) &&
            (loop.dual_stack == 0 || loop.dual_stack == 1) &&
            !(loop.dual_stack && !loop.ipv6_loopback),
        "IPv6 loopback and dual-stack flags stay consistent");

  if (failed != 0) {
    std::printf("m5 readiness check FAILED: %d/%d\n", checks - failed, checks);
    return 1;
  }
  std::printf("m5 readiness check OK: %d checks\n", checks);
  return 0;
}
