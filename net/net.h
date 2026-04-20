#ifndef NET_H
#define NET_H

#include "../include/types.h"

/*
 * DevOS minimal network stack
 *   Layer 2 : Ethernet
 *   Layer 2.5: ARP
 *   Layer 3 : IPv4  (ICMP + UDP)
 *   Layer 4 : UDP   (used for DHCP & DNS)
 *
 * Call net_init() once after rtl8139_init().
 * Then call net_poll() regularly from the main loop.
 */

/* ── Initialise & poll ── */
void net_init(void);
void net_poll(void);          /* call every frame to process queued frames */

/* ── Status ── */
bool    net_is_up(void);      /* true once DHCP lease obtained */
void    net_get_ip(uint8_t ip[4]);
void    net_get_mac(uint8_t mac[6]);
void    net_get_gw(uint8_t gw[4]);
const char *net_status_str(void);   /* human-readable one-liner */

/* ── ICMP ping ── */
void net_ping(const uint8_t dst_ip[4]);

/* ── UDP send ── */
void net_udp_send(const uint8_t dst_ip[4], uint16_t src_port, uint16_t dst_port,
                  const uint8_t *payload, uint16_t plen);

/* ── Simple blocking DNS resolve (sends query, waits ~200ms) ──
   Returns true and fills ip_out[4] on success. */
bool net_dns_resolve(const char *hostname, uint8_t ip_out[4]);

/* ── Simple blocking HTTP/1.0 GET (plain TCP, no TLS) ──
   host_ip: dotted-quad string or 4-byte array (use dns_resolve first)
   path: e.g. "/"
   buf: output buffer, buflen: max chars to write
   Returns number of bytes in body (0 on failure). */
int net_http_get(const uint8_t host_ip[4], const char *path,
                 char *buf, int buflen);

/* Same as above but with custom port */
int net_http_get_port(const uint8_t host_ip[4], uint16_t port, const char *path,
                      char *buf, int buflen);

#endif /* NET_H */
