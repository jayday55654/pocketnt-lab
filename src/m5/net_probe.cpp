#include "net_probe.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

#if !defined(_WIN32)
#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace {

char g_dns_csv[256] = {};
int g_dns_vpn = 0;

void copy_str(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  std::snprintf(dst, cap, "%s", src ? src : "");
}

bool plausible_dns(const std::string& raw) {
  std::string s = raw;
  if (s.size() >= 2 && s.front() == '[' && s.back() == ']') {
    s = s.substr(1, s.size() - 2);
  }
  if (s.empty() || s.size() > 45) return false;
#if !defined(_WIN32)
  unsigned char buf[16];
  if (inet_pton(AF_INET, s.c_str(), buf) == 1) return true;
  if (inet_pton(AF_INET6, s.c_str(), buf) == 1) return true;
  return false;
#else
  bool dot = false, colon = false, ok = true;
  for (char c : s) {
    if (c == '.') dot = true;
    else if (c == ':') colon = true;
    else if (!std::isxdigit(static_cast<unsigned char>(c))) ok = false;
  }
  return ok && (dot || colon);
#endif
}

void read_auto_dns(std::string* out) {
  out->clear();
#if !defined(_WIN32)
  FILE* f = std::fopen("/etc/resolv.conf", "r");
  if (f) {
    char line[256];
    while (std::fgets(line, sizeof(line), f)) {
      char* p = line;
      while (*p == ' ' || *p == '\t') ++p;
      if (std::strncmp(p, "nameserver", 10) != 0) continue;
      p += 10;
      while (*p == ' ' || *p == '\t') ++p;
      char* end = p;
      while (*end && *end != ' ' && *end != '\t' && *end != '\r' &&
             *end != '\n' && *end != '#') {
        ++end;
      }
      *end = '\0';
      if (*p) {
        if (!out->empty()) out->push_back(',');
        out->append(p);
      }
    }
    std::fclose(f);
  }
#endif
#if defined(__ANDROID__)
  if (out->empty()) {
    const char* keys[4] = {"net.dns1", "net.dns2", "net.dns3", "net.dns4"};
    for (int i = 0; i < 4; ++i) {
      char value[PROP_VALUE_MAX] = {};
      if (__system_property_get(keys[i], value) > 0 && value[0]) {
        if (!out->empty()) out->push_back(',');
        out->append(value);
      }
    }
  }
#endif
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

int tcp_loopback_check(int* port_out) {
  if (port_out) *port_out = 0;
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
  if (port_out) *port_out = static_cast<int>(ntohs(addr.sin_port));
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

int udp_loopback_check(int* queued_ok, int* port_out) {
  if (queued_ok) *queued_ok = 0;
  if (port_out) *port_out = 0;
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
  if (port_out) *port_out = static_cast<int>(ntohs(addr.sin_port));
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

/* Local-only DNS resolution ("localhost") with no external query. */
void dns_localhost_check(int* v4, int* v6) {
  if (v4) *v4 = 0;
  if (v6) *v6 = 0;
  struct addrinfo hints {};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo* res = nullptr;
  if (getaddrinfo("localhost", nullptr, &hints, &res) != 0) return;
  for (struct addrinfo* ai = res; ai; ai = ai->ai_next) {
    if (ai->ai_family == AF_INET && v4) *v4 = 1;
    if (ai->ai_family == AF_INET6 && v6) *v6 = 1;
  }
  freeaddrinfo(res);
}

/* Reports whether an IPv6 loopback socket and a dual-stack (V6ONLY=0)
 * socket can be bound on this host. Never sends traffic. */
void ipv6_stack_check(int* loopback_ok, int* dual_ok) {
  if (loopback_ok) *loopback_ok = 0;
  if (dual_ok) *dual_ok = 0;
#if defined(IPV6_V6ONLY)
  int fd = socket(AF_INET6, SOCK_STREAM, 0);
  if (fd >= 0) {
    int off = 0;
    setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &off, sizeof(off));
    struct sockaddr_in6 addr {};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_loopback;
    addr.sin6_port = 0;
    if (bind(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 0 &&
        loopback_ok) {
      *loopback_ok = 1;
    }
    close(fd);
  }
  int dfd = socket(AF_INET6, SOCK_STREAM, 0);
  if (dfd >= 0) {
    int off = 0;
    int setterr =
        setsockopt(dfd, IPPROTO_IPV6, IPV6_V6ONLY, &off, sizeof(off));
    struct sockaddr_in6 any {};
    any.sin6_family = AF_INET6;
    any.sin6_addr = in6addr_any;
    any.sin6_port = 0;
    int bound = bind(dfd, reinterpret_cast<struct sockaddr*>(&any),
                     sizeof(any));
    int v6only = 1;
    socklen_t olen = sizeof(v6only);
    int got = getsockopt(dfd, IPPROTO_IPV6, IPV6_V6ONLY, &v6only, &olen);
    if (setterr == 0 && bound == 0 && got == 0 && v6only == 0 && dual_ok) {
      *dual_ok = 1;
    }
    close(dfd);
  }
#endif
}

#else

int tcp_loopback_check(int* port_out) {
  if (port_out) *port_out = 0;
  return 0;
}

int udp_loopback_check(int* queued_ok, int* port_out) {
  if (queued_ok) *queued_ok = 0;
  if (port_out) *port_out = 0;
  return 0;
}

void dns_localhost_check(int* v4, int* v6) {
  if (v4) *v4 = 0;
  if (v6) *v6 = 0;
}

void ipv6_stack_check(int* loopback_ok, int* dual_ok) {
  if (loopback_ok) *loopback_ok = 0;
  if (dual_ok) *dual_ok = 0;
}

std::string read_auto_dns_string() { return std::string(); }

#endif

}  // namespace

extern "C" void pocketnt_net_active_dns_eval(const char* dns_csv, int vpn,
                                              char* servers,
                                              int servers_cap, int* count,
                                              char* state, int state_cap) {
  std::string kept[4];
  int n = 0;
  std::string text = dns_csv ? dns_csv : "";
  size_t pos = 0;
  while (pos < text.size() && n < 4) {
    size_t sep = text.find_first_of(",; \t\r\n", pos);
    if (sep == std::string::npos) sep = text.size();
    std::string tok = text.substr(pos, sep - pos);
    pos = sep + 1;
    if (tok.empty() || !plausible_dns(tok)) continue;
    if (tok.size() >= 2 && tok.front() == '[' && tok.back() == ']') {
      tok = tok.substr(1, tok.size() - 2);
    }
    bool dup = false;
    for (int i = 0; i < n; ++i) {
      if (kept[i] == tok) {
        dup = true;
        break;
      }
    }
    if (!dup) kept[n++] = tok;
  }
  if (servers && servers_cap > 0) {
    std::string joined;
    for (int i = 0; i < n; ++i) {
      if (i) joined += ", ";
      joined += kept[i];
    }
    std::snprintf(servers, static_cast<size_t>(servers_cap), "%s",
                  joined.c_str());
  }
  if (count) *count = n;
  if (state && state_cap > 0) {
    char buf[64];
    if (n > 0 && vpn) {
      std::snprintf(buf, sizeof(buf), "ACTIVE DNS %d | VPN", n);
    } else if (n > 0) {
      std::snprintf(buf, sizeof(buf), "ACTIVE DNS %d", n);
    } else if (vpn) {
      std::snprintf(buf, sizeof(buf), "VPN | NO DNS");
    } else {
      std::snprintf(buf, sizeof(buf), "NO ACTIVE DNS");
    }
    std::snprintf(state, static_cast<size_t>(state_cap), "%s", buf);
  }
}

extern "C" void pocketnt_net_probe_set_active_dns(const char* dns_csv,
                                                  int vpn) {
  g_dns_csv[0] = '\0';
  g_dns_vpn = 0;
  if (!dns_csv || !dns_csv[0]) return;
  size_t j = 0;
  for (const char* s = dns_csv; *s && j + 1 < sizeof(g_dns_csv); ++s) {
    char c = *s;
    g_dns_csv[j++] = (c == '\n' || c == '\r') ? ' ' : c;
  }
  g_dns_csv[j] = '\0';
  g_dns_vpn = vpn ? 1 : 0;
}

extern "C" void pocketnt_net_stack_eval(int ipv4_ok, int dns_ipv4, int dns_ipv6,
                                         int ipv6_loopback, int dual_stack,
                                         char* dns_state, int dns_cap,
                                         char* stack_state, int stack_cap) {
  if (dns_state && dns_cap > 0) {
    const char* text = "LOCALHOST NONE";
    if (dns_ipv4 && dns_ipv6) text = "LOCALHOST V4+V6";
    else if (dns_ipv4) text = "LOCALHOST V4";
    else if (dns_ipv6) text = "LOCALHOST V6";
    std::snprintf(dns_state, static_cast<size_t>(dns_cap), "%s", text);
  }
  if (stack_state && stack_cap > 0) {
    std::snprintf(stack_state, static_cast<size_t>(stack_cap),
                  "V4=%s V6=%s DUAL=%s", ipv4_ok ? "OK" : "NO",
                  ipv6_loopback ? "OK" : "NO", dual_stack ? "OK" : "NO");
  }
}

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
  pocketnt_net_stack_eval(out->tcp_loopback || out->udp_loopback, 0, 0, 0, 0,
                          out->dns_state, sizeof(out->dns_state),
                          out->stack_state, sizeof(out->stack_state));
  copy_str(out->active_dns_state, sizeof(out->active_dns_state),
           "NO ACTIVE DNS");
}

extern "C" int pocketnt_net_probe_run(PocketntNetProbe* out) {
  if (!out) return -1;
  int queued = 0;
  int tcp_port = 0;
  int udp_port = 0;
  int tcp = tcp_loopback_check(&tcp_port);
  int udp = udp_loopback_check(&queued, &udp_port);
  pocketnt_net_probe_eval(tcp, udp, queued, out);
  int dns_v4 = 0, dns_v6 = 0;
  dns_localhost_check(&dns_v4, &dns_v6);
  int v6_loop = 0, dual = 0;
  ipv6_stack_check(&v6_loop, &dual);
  out->tcp_port = tcp_port;
  out->udp_port = udp_port;
  out->ephemeral_bind = (tcp_port > 0 && udp_port > 0) ? 1 : 0;
  out->dns_ipv4 = dns_v4;
  out->dns_ipv6 = dns_v6;
  out->ipv6_loopback = v6_loop;
  out->dual_stack = dual;
  pocketnt_net_stack_eval(tcp || udp, dns_v4, dns_v6, v6_loop, dual,
                          out->dns_state, sizeof(out->dns_state),
                          out->stack_state, sizeof(out->stack_state));
  std::string active;
  int vpn = 0;
  if (g_dns_csv[0]) {
    active = g_dns_csv;
    vpn = g_dns_vpn;
  } else {
#if !defined(_WIN32)
    read_auto_dns(&active);
#else
    active = read_auto_dns_string();
#endif
  }
  int active_count = 0;
  pocketnt_net_active_dns_eval(active.c_str(), vpn, out->active_dns_servers,
                               sizeof(out->active_dns_servers), &active_count,
                               out->active_dns_state,
                               sizeof(out->active_dns_state));
  out->active_dns_count = active_count;
  out->vpn_network = vpn ? 1 : 0;
  return out->ready ? 0 : -1;
}
