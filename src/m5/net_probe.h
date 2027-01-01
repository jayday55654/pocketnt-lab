#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Minimal TCP/UDP loopback readiness probe. Checks that loopback TCP works,
 * that loopback UDP works, and that two UDP datagrams can be queued before
 * the first receive (the unread-datagram send path). It also reports bound
 * ephemeral ports and local DNS / IPv4-IPv6 dual-stack socket state. No
 * external network traffic is used. */
typedef struct PocketntNetProbe {
  int checked;
  int tcp_loopback;
  int udp_loopback;
  int udp_queued_send;
  int ready;
  int ephemeral_bind; /* TCP and UDP bound ephemeral port 0 (nonzero ports) */
  int tcp_port;       /* bound loopback TCP port, 0 when unavailable */
  int udp_port;       /* bound loopback UDP port, 0 when unavailable */
  int dns_ipv4;       /* localhost resolved to at least one IPv4 address */
  int dns_ipv6;       /* localhost resolved to at least one IPv6 address */
  int ipv6_loopback;  /* IPv6 [::1] socket usable on this host */
  int dual_stack;     /* IPv6 socket with IPV6_V6ONLY=0 bindable */
  char dns_state[32]; /* LOCALHOST V4+V6, V4, V6, or NONE */
  char stack_state[64]; /* V4=OK/NO V6=OK/NO DUAL=OK/NO */
  char status[96];
  char summary[192];
  /* Active network / VPN DNS servers (e.g. from Android LinkProperties or
   * /etc/resolv.conf). Catches mobile-data and VPN DNS gaps: an active VPN
   * with zero DNS servers, or no active DNS servers at all, is reported
   * honestly instead of being hidden behind localhost resolution. */
  int active_dns_count;        /* 0..4 validated servers */
  char active_dns_servers[128]; /* comma-separated validated servers */
  int vpn_network;             /* 1 when the active network is VPN */
  char active_dns_state[64];   /* "ACTIVE DNS 2 | VPN" etc. */
} PocketntNetProbe;

/* Pure evaluation from probe result bits (for host tests). Ephemeral ports,
 * DNS, and dual-stack fields stay zero/unknown until the runtime probe runs. */
void pocketnt_net_probe_eval(int tcp, int udp, int queued,
                             PocketntNetProbe* out);
/* Pure text evaluation for DNS and IPv4/IPv6 dual-stack state. */
void pocketnt_net_stack_eval(int ipv4_ok, int dns_ipv4, int dns_ipv6,
                             int ipv6_loopback, int dual_stack,
                             char* dns_state, int dns_cap, char* stack_state,
                             int stack_cap);
/* Pure evaluation of active network/VPN DNS servers from a comma, semicolon,
 * or space separated list. Only syntactically valid IPv4/IPv6 addresses are
 * kept (at most 4, deduplicated). state receives "ACTIVE DNS 2 | VPN",
 * "ACTIVE DNS 2", "VPN | NO DNS", or "NO ACTIVE DNS". */
void pocketnt_net_active_dns_eval(const char* dns_csv, int vpn,
                                  char* servers, int servers_cap, int* count,
                                  char* state, int state_cap);
/* Injects active DNS servers and VPN state for the runtime probe (Android
 * LinkProperties). Pass null/empty to return to automatic detection from
 * /etc/resolv.conf and (on Android) net.dns* system properties. */
void pocketnt_net_probe_set_active_dns(const char* dns_csv, int vpn);
/* Runs loopback TCP/UDP plus DNS/dual-stack checks. Returns 0 when TCP, UDP,
 * and two queued UDP sends all pass. */
int pocketnt_net_probe_run(PocketntNetProbe* out);

#ifdef __cplusplus
}
#endif
