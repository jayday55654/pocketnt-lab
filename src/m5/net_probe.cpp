#include "net_probe.h"

#include <cstdio>
#include <cstring>

#if !defined(_WIN32)
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

void copy_str(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  std::snprintf(dst, cap, "%s", src ? src : "");
}

#if !defined(_WIN32)

int wait_readable(int fd, int timeout_ms) {
  struct pollfd pfd {};
  pfd.fd = fd;
  pfd.events = POLLIN;
  int rc = 0;
  do {
    rc = poll(&pfd, 1, timeout_ms);
  } while (rc < 0 && errno == EINTR);
  return rc > 0 && (pfd.revents & POLLIN) ? 1 : 0;
}

int send_byte(int fd, char value) {
#if defined(MSG_NOSIGNAL)
  const int flags = MSG_NOSIGNAL;
#else
  const int flags = 0;
#endif
  return send(fd, &value, 1, flags) == 1 ? 1 : 0;
}

int tcp_loopback_check() {
  int listener = socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0) return 0;
  int one = 1;
  setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  struct sockaddr_in addr {};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  if (bind(listener, reinterpret_cast<struct sockaddr*>(&addr),
           sizeof(addr)) != 0 ||
      listen(listener, 1) != 0) {
    close(listener);
    return 0;
  }
  socklen_t len = sizeof(addr);
  if (getsockname(listener, reinterpret_cast<struct sockaddr*>(&addr),
                  &len) != 0) {
    close(listener);
    return 0;
  }
  int client = socket(AF_INET, SOCK_STREAM, 0);
  if (client < 0) {
    close(listener);
    return 0;
  }
  int ok = 0;
  if (connect(client, reinterpret_cast<struct sockaddr*>(&addr),
              sizeof(addr)) == 0 &&
      wait_readable(listener, 1000)) {
    int server = accept(listener, nullptr, nullptr);
    if (server >= 0) {
      char value = 0;
      if (send_byte(client, 'P') && wait_readable(server, 1000) &&
          recv(server, &value, 1, 0) == 1 && value == 'P') {
        char back = 0;
        if (send_byte(server, 'Q') && wait_readable(client, 1000) &&
            recv(client, &back, 1, 0) == 1 && back == 'Q') {
          ok = 1;
        }
      }
      close(server);
    }
  }
  close(client);
  close(listener);
  return ok;
}

int udp_loopback_check(int* queued_ok) {
  if (queued_ok) *queued_ok = 0;
  int receiver = socket(AF_INET, SOCK_DGRAM, 0);
  if (receiver < 0) return 0;
  struct sockaddr_in addr {};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  if (bind(receiver, reinterpret_cast<struct sockaddr*>(&addr),
           sizeof(addr)) != 0) {
    close(receiver);
    return 0;
  }
  socklen_t len = sizeof(addr);
  if (getsockname(receiver, reinterpret_cast<struct sockaddr*>(&addr),
                  &len) != 0) {
    close(receiver);
    return 0;
  }
  int sender = socket(AF_INET, SOCK_DGRAM, 0);
  if (sender < 0) {
    close(receiver);
    return 0;
  }
  const char first = 'A';
  const char second = 'B';
  int send_ok =
      sendto(sender, &first, 1, 0, reinterpret_cast<struct sockaddr*>(&addr),
             sizeof(addr)) == 1 &&
      sendto(sender, &second, 1, 0,
             reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 1;
  int got_first = 0, got_second = 0;
  if (send_ok) {
    for (int i = 0; i < 2; ++i) {
      if (!wait_readable(receiver, 1000)) break;
      char value = 0;
      ssize_t n = recvfrom(receiver, &value, 1, 0, nullptr, nullptr);
      if (n == 1 && value == 'A') got_first = 1;
      if (n == 1 && value == 'B') got_second = 1;
    }
  }
  if (queued_ok) *queued_ok = send_ok ? 1 : 0;
  int ok = send_ok && got_first && got_second;
  close(sender);
  close(receiver);
  return ok;
}

#else

int tcp_loopback_check() { return 0; }

int udp_loopback_check(int* queued_ok) {
  if (queued_ok) *queued_ok = 0;
  return 0;
}

#endif

}  // namespace

extern "C" void pocketnt_net_probe_eval(int tcp, int udp, int queued,
                                         PocketntNetProbe* out) {
  if (!out) return;
  std::memset(out, 0, sizeof(*out));
  out->checked = 1;
  out->tcp_loopback = tcp ? 1 : 0;
  out->udp_loopback = udp ? 1 : 0;
  out->udp_queued_send = queued ? 1 : 0;
  out->ready =
      (out->tcp_loopback && out->udp_loopback && out->udp_queued_send) ? 1 : 0;
  std::snprintf(out->status, sizeof(out->status), "TCP=%s UDP=%s QUEUED=%s",
                out->tcp_loopback ? "OK" : "FAIL",
                out->udp_loopback ? "OK" : "FAIL",
                out->udp_queued_send ? "OK" : "FAIL");
  copy_str(out->summary, sizeof(out->summary),
           out->ready ? "LOOPBACK TCP/UDP READY"
                      : "LOOPBACK TCP/UDP NOT READY");
}

extern "C" int pocketnt_net_probe_run(PocketntNetProbe* out) {
  if (!out) return -1;
  int queued = 0;
  int tcp = tcp_loopback_check();
  int udp = udp_loopback_check(&queued);
  pocketnt_net_probe_eval(tcp, udp, queued, out);
  return out->ready ? 0 : -1;
}
