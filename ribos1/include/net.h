/* RibOS - network stack: Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS. */
#pragma once
#include "kernel.h"

typedef struct netif {
    char     name[40];
    uint8_t  mac[6];
    int      (*send)(struct netif *nif, const void *frame, uint16_t len);
    void     (*poll)(struct netif *nif);
    bool     (*link_up)(struct netif *nif);
    uint32_t ip, netmask, gateway, dns;      /* host byte order */
    uint32_t rx_packets, tx_packets, rx_bytes, tx_bytes, rx_dropped;
    void    *priv;
} netif_t;

extern netif_t *net_if;      /* the (single) network interface, or NULL */

void net_init(void);
void net_register(netif_t *nif);
void net_poll(void);                         /* called from the main loop */
void net_rx(netif_t *nif, const uint8_t *frame, uint16_t len);

static inline uint16_t htons(uint16_t v) { return (v >> 8) | (v << 8); }
static inline uint16_t ntohs(uint16_t v) { return htons(v); }
static inline uint32_t htonl(uint32_t v) { return __builtin_bswap32(v); }
static inline uint32_t ntohl(uint32_t v) { return __builtin_bswap32(v); }
#define IP4(a, b, c, d) (((uint32_t)(a) << 24) | ((b) << 16) | ((c) << 8) | (d))

void ip_to_str(uint32_t ip, char *buf);      /* buf >= 16 bytes */
bool ip_parse(const char *s, uint32_t *ip);
void mac_to_str(const uint8_t *mac, char *buf); /* buf >= 18 bytes */
uint16_t net_checksum(const void *data, int len);

/* layers */
int  eth_send(const uint8_t *dst, uint16_t type, const void *payload, uint16_t len);
void arp_input(const uint8_t *pkt, uint16_t len);
void arp_tick(void);
int  arp_count(void);
bool arp_entry(int i, uint32_t *ip, uint8_t *mac);
int  ip_send(uint32_t dst, uint8_t proto, const void *data, uint16_t len);
void ip_input(const uint8_t *pkt, uint16_t len);
void icmp_input(uint32_t src, uint8_t ttl, const uint8_t *data, uint16_t len);

/* ping */
typedef void (*ping_cb_t)(void *ctx, uint32_t from, uint16_t id, uint16_t seq, uint8_t ttl, uint16_t bytes);
int  icmp_ping(uint32_t dst, uint16_t id, uint16_t seq);
void icmp_add_ping_handler(ping_cb_t cb, void *ctx);     /* every echo reply is passed on */
void icmp_clear_ping_handler(void *ctx);

/* UDP */
typedef void (*udp_handler_t)(uint32_t src_ip, uint16_t src_port, const uint8_t *data, uint16_t len);
bool udp_bind(uint16_t port, udp_handler_t h);
void udp_unbind(uint16_t port);
int  udp_send(uint32_t dst, uint16_t src_port, uint16_t dst_port, const void *data, uint16_t len);
void udp_input(uint32_t src, uint32_t dst, const uint8_t *data, uint16_t len);

/* TCP (net/tcp.c): client connections, driven by the event loop */
typedef struct tcp_conn tcp_t;
enum { TCP_CONNECTING, TCP_OPEN, TCP_CLOSED, TCP_ERROR };
tcp_t *tcp_connect(uint32_t ip, uint16_t port);   /* NULL: no network or too many */
int    tcp_state(tcp_t *c);                        /* TCP_*; CLOSED: the other end finished */
int    tcp_send(tcp_t *c, const void *data, int len);  /* bytes taken, or -1 */
int    tcp_recv(tcp_t *c, void *buf, int max);     /* bytes read (0: none yet) */
int    tcp_available(tcp_t *c);
void   tcp_close(tcp_t *c);                        /* the handle is gone after this */
void   tcp_input(uint32_t src, uint32_t dst, const uint8_t *data, uint16_t len);
void   tcp_tick(void);

/* DHCP client */
enum { DHCP_OFF, DHCP_SELECTING, DHCP_REQUESTING, DHCP_BOUND, DHCP_FAILED };
void        dhcp_start(void);
void        dhcp_tick(void);
int         dhcp_state(void);
const char *dhcp_state_name(void);
uint32_t    dhcp_server(void);
uint32_t    dhcp_lease(void);

/* DNS resolver */
typedef void (*dns_cb_t)(void *ctx, const char *name, bool ok, uint32_t ip);
bool dns_resolve(const char *name, dns_cb_t cb, void *ctx);
void dns_cancel(void *ctx);
void dns_tick(void);
