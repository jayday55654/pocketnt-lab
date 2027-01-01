#pragma once
#ifdef __cplusplus
extern "C" {
#endif

/* Minimal TCP/UDP loopback readiness probe. Checks that loopback TCP works,
 * that loopback UDP works, and that two UDP datagrams can be queued before
 * the first receive (the unread-datagram send path). No external network. */
typedef struct PocketntNetProbe {
  int checked;
  int tcp_loopback;
  int udp_loopback;
  int udp_queued_send;
  int ready;
  char status[96];
  char summary[192];
} PocketntNetProbe;

/* Pure evaluation from probe result bits (for host tests). */
void pocketnt_net_probe_eval(int tcp, int udp, int queued,
                             PocketntNetProbe* out);
/* Runs loopback TCP/UDP checks. Returns 0 when all checks pass. */
int pocketnt_net_probe_run(PocketntNetProbe* out);

#ifdef __cplusplus
}
#endif
