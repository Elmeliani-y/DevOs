/*
 * DevOS Minimal Network Stack
 *
 * Layers implemented:
 *   Ethernet II → ARP → IPv4 → ICMP / UDP → DHCP / DNS
 *   + a minimal TCP engine for one concurrent HTTP connection
 *
 * All multi-byte integers in packets are big-endian (network order).
 * The CPU is x86 little-endian, so we byte-swap explicitly.
 */

#include "net.h"
#include "../drivers/rtl8139.h"
#include "../kernel/timer.h"
#include "../libc/string.h"
#include "../libc/stdio.h"

/* ── Byte-swap helpers ─────────────────────────────────────────── */
static ALWAYS_INLINE uint16_t htons(uint16_t x) { return (uint16_t)((x>>8)|(x<<8)); }
static ALWAYS_INLINE uint16_t ntohs(uint16_t x) { return htons(x); }
static ALWAYS_INLINE uint32_t htonl(uint32_t x) {
    return ((x>>24)&0xFF)|((x>>8)&0xFF00)|((x<<8)&0xFF0000)|((x<<24)&0xFF000000u);
}
static ALWAYS_INLINE uint32_t ntohl(uint32_t x) { return htonl(x); }

/* ── Ethernet ──────────────────────────────────────────────────── */
#define ETH_ALEN   6
#define ETHERTYPE_IP  0x0800
#define ETHERTYPE_ARP 0x0806

typedef struct {
    uint8_t  dst[ETH_ALEN];
    uint8_t  src[ETH_ALEN];
    uint16_t type;        /* big-endian */
} PACKED eth_hdr_t;

#define BCAST_MAC "\xff\xff\xff\xff\xff\xff"

/* ── ARP ───────────────────────────────────────────────────────── */
#define ARP_REQUEST 1
#define ARP_REPLY   2

typedef struct {
    uint16_t hw_type;   /* 1 = Ethernet */
    uint16_t proto;     /* 0x0800 = IPv4 */
    uint8_t  hw_len;    /* 6 */
    uint8_t  proto_len; /* 4 */
    uint16_t op;        /* 1=request, 2=reply */
    uint8_t  sha[6];    /* sender hw addr */
    uint8_t  spa[4];    /* sender proto addr */
    uint8_t  tha[6];    /* target hw addr */
    uint8_t  tpa[4];    /* target proto addr */
} PACKED arp_pkt_t;

/* ARP cache – 16 entries */
#define ARP_CACHE_SIZE 16
typedef struct { uint8_t ip[4]; uint8_t mac[6]; bool valid; } arp_entry_t;
static arp_entry_t arp_cache[ARP_CACHE_SIZE];

/* ── IPv4 ──────────────────────────────────────────────────────── */
#define IPPROTO_ICMP 1
#define IPPROTO_TCP  6
#define IPPROTO_UDP  17

typedef struct {
    uint8_t  ver_ihl;
    uint8_t  tos;
    uint16_t total_len;
    uint16_t id;
    uint16_t flags_off;
    uint8_t  ttl;
    uint8_t  proto;
    uint16_t checksum;
    uint8_t  src[4];
    uint8_t  dst[4];
} PACKED ip_hdr_t;

static uint16_t ip_id_ctr = 1;

static uint16_t ip_checksum(const void *data, uint32_t len)
{
    const uint16_t *p = (const uint16_t *)data;
    uint32_t sum = 0;
    while (len > 1) { sum += *p++; len -= 2; }
    if (len) sum += *(const uint8_t*)p;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)(~sum);
}

/* ── ICMP ──────────────────────────────────────────────────────── */
#define ICMP_ECHO_REQUEST 8
#define ICMP_ECHO_REPLY   0

typedef struct {
    uint8_t  type;
    uint8_t  code;
    uint16_t checksum;
    uint16_t id;
    uint16_t seq;
} PACKED icmp_hdr_t;

/* ── UDP ───────────────────────────────────────────────────────── */
typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t length;
    uint16_t checksum;
} PACKED udp_hdr_t;

/* ── DHCP ──────────────────────────────────────────────────────── */
#define DHCP_PORT_CLIENT 68
#define DHCP_PORT_SERVER 67
#define DHCP_MAGIC       0x63825363u

#define DHCPDISCOVER 1
#define DHCPOFFER    2
#define DHCPREQUEST  3
#define DHCPACK      5

typedef struct {
    uint8_t  op, htype, hlen, hops;
    uint32_t xid;
    uint16_t secs, flags;
    uint8_t  ciaddr[4], yiaddr[4], siaddr[4], giaddr[4];
    uint8_t  chaddr[16];
    uint8_t  sname[64];
    uint8_t  file[128];
    uint32_t magic;
    uint8_t  options[308];
} PACKED dhcp_pkt_t;

/* ── DNS ───────────────────────────────────────────────────────── */
#define DNS_PORT 53
typedef struct {
    uint16_t id, flags, qdcount, ancount, nscount, arcount;
} PACKED dns_hdr_t;

/* ── TCP (minimal single-connection) ──────────────────────────── */
#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_ACK 0x10
#define TCP_FLAG_PSH 0x08
#define TCP_FLAG_FIN 0x01
#define TCP_FLAG_RST 0x04

typedef struct {
    uint16_t src_port, dst_port;
    uint32_t seq, ack;
    uint8_t  data_off;   /* high nibble = header len in 32b words */
    uint8_t  flags;
    uint16_t window;
    uint16_t checksum;
    uint16_t urgent;
} PACKED tcp_hdr_t;

/* ── State ─────────────────────────────────────────────────────── */
static uint8_t  my_mac[6];
static uint8_t  my_ip[4]  = {0,0,0,0};
static uint8_t  my_gw[4]  = {0,0,0,0};
static uint8_t  my_dns[4] = {10,0,2,3};  /* QEMU default */
static bool     dhcp_bound = false;
static uint32_t dhcp_xid;

/* Inbound frame queue – filled by IRQ, drained by net_poll() */
#define FRAME_QUEUE_SIZE 8
#define FRAME_MAX_LEN    1536
static uint8_t  fq_data[FRAME_QUEUE_SIZE][FRAME_MAX_LEN];
static uint16_t fq_len [FRAME_QUEUE_SIZE];
static volatile int fq_head = 0, fq_tail = 0;

/* DNS response cache */
static char     dns_resolve_name[64];
static uint8_t  dns_resolve_ip[4];
static bool     dns_resolve_done = false;
static uint16_t dns_query_id = 0;

/* TCP state for one connection */
typedef enum { TCP_CLOSED, TCP_SYN_SENT, TCP_ESTABLISHED, TCP_CLOSE_WAIT, TCP_FIN_WAIT } tcp_state_t;
static tcp_state_t tcp_state = TCP_CLOSED;
static uint8_t  tcp_remote_ip[4];
static uint8_t  tcp_remote_mac[6];
static uint16_t tcp_local_port  = 49152;
static uint16_t tcp_remote_port = 80;
static uint32_t tcp_seq = 0x12345678u;
static uint32_t tcp_ack = 0;
static char    *tcp_rx_buf = NULL;
static int      tcp_rx_len = 0;
static int      tcp_rx_max = 0;
static bool     tcp_got_fin = false;

/* ── Forward declarations ──────────────────────────────────────── */
static void arp_query(const uint8_t ip[4]);
static bool arp_lookup(const uint8_t ip[4], uint8_t mac_out[6]);
static void eth_send(const uint8_t dst_mac[6], uint16_t et,
                     const uint8_t *payload, uint16_t plen);
static void ip_send(const uint8_t dst_ip[4], uint8_t proto,
                    const uint8_t *payload, uint16_t plen);
static void udp_send_raw(const uint8_t dst_ip[4], const uint8_t dst_mac[6],
                         uint16_t sp, uint16_t dp,
                         const uint8_t *data, uint16_t dlen);

/* ── Receive callback (from IRQ) ───────────────────────────────── */
static void rx_enqueue(const uint8_t *frame, uint16_t len)
{
    int next = (fq_head + 1) % FRAME_QUEUE_SIZE;
    if (next == fq_tail) return;  /* queue full, drop */
    if (len > FRAME_MAX_LEN) len = FRAME_MAX_LEN;
    memcpy(fq_data[fq_head], frame, len);
    fq_len[fq_head] = len;
    fq_head = next;
}

/* ── ARP cache operations ──────────────────────────────────────── */
static void arp_cache_insert(const uint8_t ip[4], const uint8_t mac[6])
{
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (!arp_cache[i].valid || memcmp(arp_cache[i].ip, ip, 4) == 0) {
            memcpy(arp_cache[i].ip,  ip,  4);
            memcpy(arp_cache[i].mac, mac, 6);
            arp_cache[i].valid = true;
            return;
        }
    }
}

static bool arp_lookup(const uint8_t ip[4], uint8_t mac_out[6])
{
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].valid && memcmp(arp_cache[i].ip, ip, 4) == 0) {
            memcpy(mac_out, arp_cache[i].mac, 6);
            return true;
        }
    }
    return false;
}

/* ── Ethernet send ─────────────────────────────────────────────── */
static void eth_send(const uint8_t dst_mac[6], uint16_t et,
                     const uint8_t *payload, uint16_t plen)
{
    uint8_t frame[FRAME_MAX_LEN];
    eth_hdr_t *eh = (eth_hdr_t *)frame;
    memcpy(eh->dst, dst_mac, 6);
    memcpy(eh->src, my_mac,  6);
    eh->type = htons(et);
    uint16_t total = (uint16_t)(sizeof(eth_hdr_t) + plen);
    if (total > FRAME_MAX_LEN) return;
    memcpy(frame + sizeof(eth_hdr_t), payload, plen);
    rtl8139_send(frame, total);
}

/* ── ARP send ──────────────────────────────────────────────────── */
static void arp_query(const uint8_t ip[4])
{
    arp_pkt_t a;
    memset(&a, 0, sizeof(a));
    a.hw_type   = htons(1);
    a.proto     = htons(ETHERTYPE_IP);
    a.hw_len    = 6;
    a.proto_len = 4;
    a.op        = htons(ARP_REQUEST);
    memcpy(a.sha, my_mac,  6);
    memcpy(a.spa, my_ip,   4);
    memset(a.tha, 0,       6);
    memcpy(a.tpa, ip,      4);
    eth_send((const uint8_t *)BCAST_MAC, ETHERTYPE_ARP,
             (const uint8_t *)&a, sizeof(a));
}

static void arp_reply(const uint8_t dst_ip[4], const uint8_t dst_mac[6])
{
    arp_pkt_t a;
    memset(&a, 0, sizeof(a));
    a.hw_type   = htons(1);
    a.proto     = htons(ETHERTYPE_IP);
    a.hw_len    = 6;
    a.proto_len = 4;
    a.op        = htons(ARP_REPLY);
    memcpy(a.sha, my_mac,  6);
    memcpy(a.spa, my_ip,   4);
    memcpy(a.tha, dst_mac, 6);
    memcpy(a.tpa, dst_ip,  4);
    eth_send(dst_mac, ETHERTYPE_ARP, (const uint8_t *)&a, sizeof(a));
}

/* ── IP send ───────────────────────────────────────────────────── */
static void ip_send(const uint8_t dst_ip[4], uint8_t proto,
                    const uint8_t *payload, uint16_t plen)
{
    /* Decide route: if dst is on same /24 send direct, else via gateway */
    const uint8_t *nexthop = dst_ip;
    if ((dst_ip[0] != my_ip[0] || dst_ip[1] != my_ip[1] || dst_ip[2] != my_ip[2])
         && my_gw[0] != 0) {
        nexthop = my_gw;
    }

    uint8_t dst_mac[6];
    if (!arp_lookup(nexthop, dst_mac)) {
        arp_query(nexthop);
        /* Brief busy-wait for ARP reply (≤50 ms) */
        uint32_t t0 = timer_get_ticks();
        while (!arp_lookup(nexthop, dst_mac) && timer_get_ticks() - t0 < 5)
            net_poll();
        if (!arp_lookup(nexthop, dst_mac)) return;  /* no reply */
    }

    uint8_t pkt[FRAME_MAX_LEN];
    ip_hdr_t *ih = (ip_hdr_t *)pkt;
    ih->ver_ihl   = 0x45;
    ih->tos       = 0;
    ih->total_len = htons((uint16_t)(sizeof(ip_hdr_t) + plen));
    ih->id        = htons(ip_id_ctr++);
    ih->flags_off = 0;
    ih->ttl       = 64;
    ih->proto     = proto;
    ih->checksum  = 0;
    memcpy(ih->src, my_ip,   4);
    memcpy(ih->dst, dst_ip,  4);
    ih->checksum  = ip_checksum(ih, sizeof(ip_hdr_t));
    memcpy(pkt + sizeof(ip_hdr_t), payload, plen);
    eth_send(dst_mac, ETHERTYPE_IP, pkt, (uint16_t)(sizeof(ip_hdr_t) + plen));
}

/* ── UDP send (with known MAC) ─────────────────────────────────── */
static void udp_send_raw(const uint8_t dst_ip[4], const uint8_t dst_mac[6],
                         uint16_t sp, uint16_t dp,
                         const uint8_t *data, uint16_t dlen)
{
    uint8_t buf[FRAME_MAX_LEN];
    ip_hdr_t  *ih = (ip_hdr_t  *)buf;
    udp_hdr_t *uh = (udp_hdr_t *)(buf + sizeof(ip_hdr_t));
    uint8_t   *payload = buf + sizeof(ip_hdr_t) + sizeof(udp_hdr_t);
    uint16_t   udplen  = (uint16_t)(sizeof(udp_hdr_t) + dlen);

    memcpy(payload, data, dlen);
    uh->src_port = htons(sp);
    uh->dst_port = htons(dp);
    uh->length   = htons(udplen);
    uh->checksum = 0;  /* optional for UDP/IPv4 */

    ih->ver_ihl   = 0x45;
    ih->tos       = 0;
    ih->total_len = htons((uint16_t)(sizeof(ip_hdr_t) + udplen));
    ih->id        = htons(ip_id_ctr++);
    ih->flags_off = 0;
    ih->ttl       = 64;
    ih->proto     = IPPROTO_UDP;
    ih->checksum  = 0;
    memcpy(ih->src, my_ip,   4);
    memcpy(ih->dst, dst_ip,  4);
    ih->checksum  = ip_checksum(ih, sizeof(ip_hdr_t));

    uint16_t total = (uint16_t)(sizeof(ip_hdr_t) + udplen);
    eth_send(dst_mac, ETHERTYPE_IP, buf, total);
}

/* ── UDP send (public, resolves MAC) ───────────────────────────── */
void net_udp_send(const uint8_t dst_ip[4], uint16_t src_port, uint16_t dst_port,
                  const uint8_t *payload, uint16_t plen)
{
    const uint8_t *nexthop = dst_ip;
    if ((dst_ip[0] != my_ip[0] || dst_ip[1] != my_ip[1] || dst_ip[2] != my_ip[2])
        && my_gw[0] != 0)
        nexthop = my_gw;

    uint8_t dst_mac[6];
    if (!arp_lookup(nexthop, dst_mac)) {
        arp_query(nexthop);
        uint32_t t0 = timer_get_ticks();
        while (!arp_lookup(nexthop, dst_mac) && timer_get_ticks() - t0 < 5)
            net_poll();
        if (!arp_lookup(nexthop, dst_mac)) return;
    }
    udp_send_raw(dst_ip, dst_mac, src_port, dst_port, payload, plen);
}

/* ── DHCP ──────────────────────────────────────────────────────── */
static void dhcp_send_discover(void)
{
    dhcp_xid = 0xDEAD1234u;
    dhcp_pkt_t p;
    memset(&p, 0, sizeof(p));
    p.op    = 1;   /* BOOTREQUEST */
    p.htype = 1;   /* Ethernet */
    p.hlen  = 6;
    p.xid   = htonl(dhcp_xid);
    memcpy(p.chaddr, my_mac, 6);
    p.magic = htonl(DHCP_MAGIC);
    /* Options: message type = DISCOVER */
    p.options[0] = 53; p.options[1] = 1; p.options[2] = DHCPDISCOVER;
    p.options[3] = 55; p.options[4] = 4;
    p.options[5] = 1;  /* subnet mask */
    p.options[6] = 3;  /* router */
    p.options[7] = 6;  /* DNS */
    p.options[8] = 15; /* domain name */
    p.options[9] = 255;/* end */

    static const uint8_t bcast[4] = {255,255,255,255};
    static const uint8_t zero[4]  = {0,0,0,0};
    uint8_t bmac[6]; memset(bmac, 0xFF, 6);
    udp_send_raw(bcast, bmac,
                 DHCP_PORT_CLIENT, DHCP_PORT_SERVER,
                 (const uint8_t *)&p, sizeof(p));
}

static void dhcp_send_request(const uint8_t offered_ip[4], const uint8_t server_ip[4])
{
    dhcp_pkt_t p;
    memset(&p, 0, sizeof(p));
    p.op    = 1;
    p.htype = 1;
    p.hlen  = 6;
    p.xid   = htonl(dhcp_xid);
    memcpy(p.chaddr, my_mac, 6);
    p.magic = htonl(DHCP_MAGIC);
    int i = 0;
    p.options[i++]=53; p.options[i++]=1; p.options[i++]=DHCPREQUEST;
    p.options[i++]=50; p.options[i++]=4;
    p.options[i++]=offered_ip[0]; p.options[i++]=offered_ip[1];
    p.options[i++]=offered_ip[2]; p.options[i++]=offered_ip[3];
    p.options[i++]=54; p.options[i++]=4;
    p.options[i++]=server_ip[0]; p.options[i++]=server_ip[1];
    p.options[i++]=server_ip[2]; p.options[i++]=server_ip[3];
    p.options[i++]=255;
    static const uint8_t bcast[4] = {255,255,255,255};
    uint8_t bmac[6]; memset(bmac, 0xFF, 6);
    udp_send_raw(bcast, bmac,
                 DHCP_PORT_CLIENT, DHCP_PORT_SERVER,
                 (const uint8_t *)&p, sizeof(p));
}

/* ── DNS query ─────────────────────────────────────────────────── */
static void dns_send_query(const char *hostname)
{
    uint8_t buf[512];
    memset(buf, 0, sizeof(buf));
    dns_hdr_t *dh = (dns_hdr_t *)buf;
    dns_query_id = 0xAB01;
    dh->id      = htons(dns_query_id);
    dh->flags   = htons(0x0100);  /* RD bit */
    dh->qdcount = htons(1);

    /* Encode hostname as DNS labels */
    uint8_t *q = buf + sizeof(dns_hdr_t);
    const char *h = hostname;
    while (*h) {
        const char *dot = strchr(h, '.');
        int llen = dot ? (int)(dot - h) : (int)strlen(h);
        *q++ = (uint8_t)llen;
        memcpy(q, h, (uint32_t)llen);
        q += llen;
        if (!dot) break;
        h = dot + 1;
    }
    *q++ = 0;          /* root label */
    *q++ = 0; *q++ = 1;/* QTYPE A */
    *q++ = 0; *q++ = 1;/* QCLASS IN */

    uint16_t qlen = (uint16_t)(q - buf);
    net_udp_send(my_dns, 12345, DNS_PORT, buf, qlen);
}

/* ── TCP engine ────────────────────────────────────────────────── */
static uint16_t tcp_checksum(const uint8_t src[4], const uint8_t dst[4],
                              const uint8_t *tcpseg, uint16_t tcplen)
{
    /* Pseudo-header sum */
    uint32_t sum = 0;
    for (int i = 0; i < 4; i += 2)
        sum += (uint32_t)((src[i]<<8)|src[i+1]) + ((dst[i]<<8)|dst[i+1]);
    sum += IPPROTO_TCP;
    sum += tcplen;
    const uint16_t *p = (const uint16_t *)tcpseg;
    uint16_t len2 = tcplen;
    while (len2 > 1) { sum += *p++; len2 -= 2; }
    if (len2) sum += *(const uint8_t*)p;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)(~sum);
}

static void tcp_send_segment(uint8_t flags, const uint8_t *data, uint16_t dlen)
{
    uint8_t buf[FRAME_MAX_LEN];
    tcp_hdr_t *th = (tcp_hdr_t *)buf;
    memset(th, 0, sizeof(*th));
    th->src_port = htons(tcp_local_port);
    th->dst_port = htons(tcp_remote_port);
    th->seq      = htonl(tcp_seq);
    th->ack      = htonl(tcp_ack);
    th->data_off = 0x50;   /* 20 bytes header, no options */
    th->flags    = flags;
    th->window   = htons(8192);
    if (data && dlen) memcpy(buf + sizeof(tcp_hdr_t), data, dlen);
    uint16_t tcplen = (uint16_t)(sizeof(tcp_hdr_t) + dlen);
    th->checksum = tcp_checksum(my_ip, tcp_remote_ip, buf, tcplen);
    ip_send(tcp_remote_ip, IPPROTO_TCP, buf, tcplen);
}

static void handle_tcp(const ip_hdr_t *ih, const uint8_t *seg, uint16_t seglen)
{
    if (tcp_state == TCP_CLOSED) return;
    if (memcmp(ih->src, tcp_remote_ip, 4) != 0) return;

    const tcp_hdr_t *th = (const tcp_hdr_t *)seg;
    uint8_t  flags  = th->flags;
    uint32_t rseq   = ntohl(th->seq);
    uint32_t rack   = ntohl(th->ack);
    uint16_t hlen   = (uint16_t)((th->data_off >> 4) * 4);
    const uint8_t *payload = seg + hlen;
    uint16_t paylen = (uint16_t)(seglen - hlen);

    (void)rack;

    if (tcp_state == TCP_SYN_SENT && (flags & (TCP_FLAG_SYN|TCP_FLAG_ACK))) {
        tcp_ack = rseq + 1;
        tcp_seq++;  /* our SYN consumed one seq number */
        tcp_send_segment(TCP_FLAG_ACK, NULL, 0);
        tcp_state = TCP_ESTABLISHED;
    } else if (tcp_state == TCP_ESTABLISHED || tcp_state == TCP_CLOSE_WAIT) {
        if (paylen > 0 && tcp_rx_buf) {
            int copy = (int)paylen;
            if (tcp_rx_len + copy > tcp_rx_max) copy = tcp_rx_max - tcp_rx_len;
            if (copy > 0) {
                memcpy(tcp_rx_buf + tcp_rx_len, payload, (uint32_t)copy);
                tcp_rx_len += copy;
            }
        }
        tcp_ack = rseq + paylen;
        if (paylen > 0) tcp_send_segment(TCP_FLAG_ACK, NULL, 0);

        if (flags & TCP_FLAG_FIN) {
            tcp_ack++;
            tcp_send_segment(TCP_FLAG_ACK|TCP_FLAG_FIN, NULL, 0);
            tcp_seq++;
            tcp_got_fin = true;
            tcp_state = TCP_CLOSED;
        }
    }
}

/* ── ICMP ping ─────────────────────────────────────────────────── */
void net_ping(const uint8_t dst_ip[4])
{
    uint8_t buf[sizeof(icmp_hdr_t) + 16];
    icmp_hdr_t *ih = (icmp_hdr_t *)buf;
    ih->type     = ICMP_ECHO_REQUEST;
    ih->code     = 0;
    ih->checksum = 0;
    ih->id       = htons(0x1234);
    ih->seq      = htons(1);
    memset(buf + sizeof(icmp_hdr_t), 0xAB, 16);
    ih->checksum = ip_checksum(buf, sizeof(buf));
    ip_send(dst_ip, IPPROTO_ICMP, buf, sizeof(buf));
}

/* ── Frame dispatcher ──────────────────────────────────────────── */
static void process_frame(const uint8_t *frame, uint16_t len)
{
    if (len < (uint16_t)sizeof(eth_hdr_t)) return;
    const eth_hdr_t *eh = (const eth_hdr_t *)frame;
    uint16_t et = ntohs(eh->type);
    const uint8_t *payload = frame + sizeof(eth_hdr_t);
    uint16_t plen = (uint16_t)(len - sizeof(eth_hdr_t));

    if (et == ETHERTYPE_ARP) {
        if (plen < (uint16_t)sizeof(arp_pkt_t)) return;
        const arp_pkt_t *ap = (const arp_pkt_t *)payload;
        /* Learn sender */
        arp_cache_insert(ap->spa, ap->sha);
        if (ntohs(ap->op) == ARP_REQUEST && memcmp(ap->tpa, my_ip, 4) == 0)
            arp_reply(ap->spa, ap->sha);
    } else if (et == ETHERTYPE_IP) {
        if (plen < (uint16_t)sizeof(ip_hdr_t)) return;
        const ip_hdr_t *ih = (const ip_hdr_t *)payload;
        uint16_t ihl  = (uint16_t)((ih->ver_ihl & 0x0F) * 4);
        const uint8_t *idata = payload + ihl;
        uint16_t ilen = (uint16_t)(ntohs(ih->total_len) - ihl);

        /* Learn IP→MAC from any incoming packet */
        arp_cache_insert(ih->src, eh->src);

        if (ih->proto == IPPROTO_UDP && ilen >= (uint16_t)sizeof(udp_hdr_t)) {
            const udp_hdr_t *uh = (const udp_hdr_t *)idata;
            uint16_t dp = ntohs(uh->dst_port);
            uint16_t sp = ntohs(uh->src_port);
            const uint8_t *udata = idata + sizeof(udp_hdr_t);
            uint16_t udlen = (uint16_t)(ntohs(uh->length) - sizeof(udp_hdr_t));

            if (dp == DHCP_PORT_CLIENT && sp == DHCP_PORT_SERVER) {
                /* DHCP reply */
                if (udlen < (uint16_t)sizeof(dhcp_pkt_t)) return;
                const dhcp_pkt_t *dp_pkt = (const dhcp_pkt_t *)udata;
                if (ntohl(dp_pkt->xid) != dhcp_xid) return;

                uint8_t msg_type = 0;
                uint8_t offered[4], server[4];
                memcpy(offered, dp_pkt->yiaddr, 4);
                /* Parse options */
                const uint8_t *opt = dp_pkt->options;
                while (*opt != 255) {
                    uint8_t tag = *opt++;
                    uint8_t olen = *opt++;
                    if (tag == 53 && olen == 1) msg_type = *opt;
                    if (tag == 3  && olen >= 4) memcpy(server, opt, 4);
                    if (tag == 6  && olen >= 4) memcpy(my_dns, opt, 4);
                    opt += olen;
                }
                if (msg_type == DHCPOFFER) {
                    dhcp_send_request(offered, server);
                } else if (msg_type == DHCPACK) {
                    memcpy(my_ip, offered, 4);
                    memcpy(my_gw, server, 4);
                    dhcp_bound = true;
                    kprintf("NET: DHCP bound: %d.%d.%d.%d gw=%d.%d.%d.%d\n",
                        my_ip[0],my_ip[1],my_ip[2],my_ip[3],
                        my_gw[0],my_gw[1],my_gw[2],my_gw[3]);
                }
            } else if (sp == DNS_PORT && udlen > sizeof(dns_hdr_t)) {
                /* DNS reply */
                const dns_hdr_t *dh = (const dns_hdr_t *)udata;
                if (ntohs(dh->id) == dns_query_id && ntohs(dh->ancount) > 0) {
                    /* Skip question section then parse answer */
                    const uint8_t *p = udata + sizeof(dns_hdr_t);
                    /* Skip question name */
                    while (*p && (p - udata) < (int)udlen) {
                        if ((*p & 0xC0) == 0xC0) { p += 2; break; }
                        p += *p + 1;
                    }
                    if (!*p) p++;  /* root label */
                    p += 4; /* QTYPE + QCLASS */
                    /* First answer */
                    if ((*p & 0xC0) == 0xC0) p += 2; else while (*p) p += *p + 1;
                    /* TYPE(2) CLASS(2) TTL(4) RDLEN(2) */
                    uint16_t atype = (uint16_t)((p[0]<<8)|p[1]);
                    p += 8;
                    uint16_t rdlen = (uint16_t)((p[0]<<8)|p[1]); p += 2;
                    if (atype == 1 && rdlen == 4) {
                        memcpy(dns_resolve_ip, p, 4);
                        dns_resolve_done = true;
                    }
                }
            }
        } else if (ih->proto == IPPROTO_TCP && ilen >= (uint16_t)sizeof(tcp_hdr_t)) {
            handle_tcp(ih, idata, ilen);
        } else if (ih->proto == IPPROTO_ICMP) {
            /* Reply to ping if it's for us */
            if (ilen >= (uint16_t)sizeof(icmp_hdr_t) && memcmp(ih->dst, my_ip, 4) == 0) {
                const icmp_hdr_t *ic = (const icmp_hdr_t *)idata;
                if (ic->type == ICMP_ECHO_REQUEST) {
                    uint8_t reply[64];
                    uint16_t rlen = (uint16_t)(ilen > 64 ? 64 : ilen);
                    memcpy(reply, idata, rlen);
                    icmp_hdr_t *ir = (icmp_hdr_t *)reply;
                    ir->type = ICMP_ECHO_REPLY;
                    ir->checksum = 0;
                    ir->checksum = ip_checksum(reply, rlen);
                    ip_send(ih->src, IPPROTO_ICMP, reply, rlen);
                }
            }
        }
    }
}

/* ── Public API ────────────────────────────────────────────────── */
void net_init(void)
{
    memset(arp_cache, 0, sizeof(arp_cache));
    dhcp_bound = false;
    tcp_state  = TCP_CLOSED;

    if (!rtl8139_init(rx_enqueue)) {
        kprintf("NET: No NIC found, network unavailable\n");
        return;
    }
    rtl8139_get_mac(my_mac);

    /* Start DHCP */
    dhcp_send_discover();
    kprintf("NET: DHCP discover sent\n");
}

void net_poll(void)
{
    while (fq_tail != fq_head) {
        int idx = fq_tail;
        fq_tail = (fq_tail + 1) % FRAME_QUEUE_SIZE;
        process_frame(fq_data[idx], fq_len[idx]);
    }
}

bool net_is_up(void)  { return dhcp_bound; }

void net_get_ip(uint8_t ip[4])  { memcpy(ip,  my_ip,  4); }
void net_get_mac(uint8_t mac[6]){ memcpy(mac, my_mac, 6); }
void net_get_gw(uint8_t gw[4])  { memcpy(gw,  my_gw,  4); }

const char *net_status_str(void)
{
    static char buf[64];
    if (!rtl8139_ready()) {
        strcpy(buf, "No network card detected");
    } else if (!dhcp_bound) {
        strcpy(buf, "Obtaining IP address...");
    } else {
        strcpy(buf, "Connected: ");
        char tmp[16];
        itoa(my_ip[0], tmp, 10); strcat(buf, tmp); strcat(buf, ".");
        itoa(my_ip[1], tmp, 10); strcat(buf, tmp); strcat(buf, ".");
        itoa(my_ip[2], tmp, 10); strcat(buf, tmp); strcat(buf, ".");
        itoa(my_ip[3], tmp, 10); strcat(buf, tmp);
    }
    return buf;
}

bool net_dns_resolve(const char *hostname, uint8_t ip_out[4])
{
    if (!dhcp_bound) return false;
    strncpy(dns_resolve_name, hostname, 63);
    dns_resolve_done = false;
    dns_send_query(hostname);
    uint32_t t0 = timer_get_ticks();
    while (!dns_resolve_done && timer_get_ticks() - t0 < 20)
        net_poll();
    if (dns_resolve_done) { memcpy(ip_out, dns_resolve_ip, 4); return true; }
    return false;
}

int net_http_get_port(const uint8_t host_ip[4], uint16_t port, const char *path,
                      char *buf, int buflen)
{
    if (!dhcp_bound || buflen < 1) return 0;

    /* Resolve MAC for host */
    memcpy(tcp_remote_ip, host_ip, 4);
    /* ARP to get MAC */
    const uint8_t *nexthop = host_ip;
    if ((host_ip[0] != my_ip[0] || host_ip[1] != my_ip[1] || host_ip[2] != my_ip[2])
        && my_gw[0] != 0)
        nexthop = my_gw;
    arp_query(nexthop);
    uint32_t ta = timer_get_ticks();
    while (!arp_lookup(nexthop, tcp_remote_mac) && timer_get_ticks() - ta < 10)
        net_poll();
    if (!arp_lookup(nexthop, tcp_remote_mac)) return 0;

    /* Setup TCP state */
    tcp_state      = TCP_SYN_SENT;
    tcp_remote_port= port;
    tcp_local_port = (uint16_t)(49152 + (ip_id_ctr & 0x3FFF));
    tcp_seq        = 0x12345678u + ip_id_ctr * 17;
    tcp_ack        = 0;
    tcp_rx_buf     = buf;
    tcp_rx_len     = 0;
    tcp_rx_max     = buflen - 1;
    tcp_got_fin    = false;

    /* Send SYN */
    tcp_send_segment(TCP_FLAG_SYN, NULL, 0);

    /* Wait for ESTABLISHED */
    uint32_t t0 = timer_get_ticks();
    while (tcp_state == TCP_SYN_SENT && timer_get_ticks() - t0 < 30)
        net_poll();
    if (tcp_state != TCP_ESTABLISHED) { tcp_state = TCP_CLOSED; return 0; }

    /* Send HTTP GET */
    char req[256];
    strcpy(req, "GET ");
    strcat(req, path);
    strcat(req, " HTTP/1.0\r\nHost: devos\r\nConnection: close\r\n\r\n");
    uint16_t rlen = (uint16_t)strlen(req);
    tcp_send_segment(TCP_FLAG_PSH | TCP_FLAG_ACK, (const uint8_t *)req, rlen);
    tcp_seq += rlen;

    /* Wait for response + FIN */
    t0 = timer_get_ticks();
    while (!tcp_got_fin && tcp_state != TCP_CLOSED && timer_get_ticks() - t0 < 200)
        net_poll();

    buf[tcp_rx_len] = '\0';
    tcp_state = TCP_CLOSED;

    /* Skip HTTP headers – find  \r\n\r\n */
    char *body = strstr(buf, "\r\n\r\n");
    if (body) {
        body += 4;
        int blen = (int)(tcp_rx_len - (body - buf));
        if (blen > 0) memmove(buf, body, (uint32_t)(blen + 1));
        return blen;
    }
    return tcp_rx_len;
}

int net_http_get(const uint8_t host_ip[4], const char *path,
                 char *buf, int buflen)
{
    return net_http_get_port(host_ip, 80, path, buf, buflen);
}
