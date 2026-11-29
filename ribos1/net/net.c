/* RibOS - network core: Ethernet, ARP, IPv4, ICMP and UDP. */
#include "net.h"
#include "drivers.h"

netif_t *net_if;
static const uint8_t broadcast_mac[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

#define ETH_IPV4 0x0800
#define ETH_ARP  0x0806

typedef struct { uint8_t dst[6], src[6]; uint16_t type; } __attribute__((packed)) eth_hdr_t;
typedef struct {
    uint16_t htype, ptype;
    uint8_t  hlen, plen;
    uint16_t op;
    uint8_t  sha[6];
    uint32_t spa;
    uint8_t  tha[6];
    uint32_t tpa;
} __attribute__((packed)) arp_pkt_t;
typedef struct {
    uint8_t  ver_ihl, tos;
    uint16_t len, id, frag;
    uint8_t  ttl, proto;
    uint16_t csum;
    uint32_t src, dst;
} __attribute__((packed)) ip_hdr_t;
typedef struct { uint8_t type, code; uint16_t csum, id, seq; } __attribute__((packed)) icmp_hdr_t;
typedef struct { uint16_t sport, dport, len, csum; } __attribute__((packed)) udp_hdr_t;

/* ---- helpers ------------------------------------------------------------ */

void ip_to_str(uint32_t ip, char *buf)
{
    ksnprintf(buf, 16, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
}

bool ip_parse(const char *s, uint32_t *ip)
{
    uint32_t v = 0;
    for (int part = 0; part < 4; part++) {
        if (!isdigit(*s))
            return false;
        int n = 0;
        while (isdigit(*s))
            n = n * 10 + (*s++ - '0');
        if (n > 255)
            return false;
        v = (v << 8) | n;
        if (part < 3 && *s++ != '.')
            return false;
    }
    if (*s)
        return false;
    *ip = v;
    return true;
}

void mac_to_str(const uint8_t *m, char *buf)
{
    ksnprintf(buf, 18, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}

uint16_t net_checksum(const void *data, int len)
{
    const uint8_t *p = data;
    uint32_t sum = 0;
    for (; len > 1; len -= 2, p += 2)
        sum += (p[0] << 8) | p[1];
    if (len)
        sum += p[0] << 8;
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return htons(~sum & 0xFFFF);
}

/* ---- interface ------------------------------------------------------------ */

void net_register(netif_t *nif)
{
    char mac[18];
    mac_to_str(nif->mac, mac);
    kprintf("net: %s, MAC %s\n", nif->name, mac);
    if (!net_if)
        net_if = nif;
}

void net_init(void)
{
    net_probe();
    if (net_if)
        dhcp_start();
    else
        kprintf("net: no supported network card\n");
}

void net_poll(void)
{
    if (!net_if)
        return;
    net_if->poll(net_if);
    arp_tick();
    dhcp_tick();
    dns_tick();
    tcp_tick();
}

int eth_send(const uint8_t *dst, uint16_t type, const void *payload, uint16_t len)
{
    if (!net_if || len > 1500)
        return -1;
    uint8_t frame[1514];
    eth_hdr_t *h = (eth_hdr_t *)frame;
    memcpy(h->dst, dst, 6);
    memcpy(h->src, net_if->mac, 6);
    h->type = htons(type);
    memcpy(frame + sizeof *h, payload, len);
    net_if->tx_packets++;
    net_if->tx_bytes += len + sizeof *h;
    return net_if->send(net_if, frame, len + sizeof *h);
}

void net_rx(netif_t *nif, const uint8_t *frame, uint16_t len)
{
    if (len < sizeof(eth_hdr_t))
        return;
    nif->rx_packets++;
    nif->rx_bytes += len;
    random_add(frame, MIN(len, 64));
    const eth_hdr_t *h = (const eth_hdr_t *)frame;
    uint16_t type = ntohs(h->type);
    if (type == ETH_ARP)
        arp_input(frame + sizeof *h, len - sizeof *h);
    else if (type == ETH_IPV4)
        ip_input(frame + sizeof *h, len - sizeof *h);
}

/* ---- ARP --------------------------------------------------------------------- */

#define ARP_CACHE 16
#define ARP_PENDING 8
static struct { uint32_t ip; uint8_t mac[6]; uint32_t time; bool used; } arp_cache[ARP_CACHE];
static struct {
    bool used;
    uint32_t next_hop, since, last_request;
    uint16_t len;
    uint8_t data[1500];
} pending[ARP_PENDING];

static void arp_send(uint16_t op, const uint8_t *tha, uint32_t tpa)
{
    arp_pkt_t a;
    a.htype = htons(1);
    a.ptype = htons(ETH_IPV4);
    a.hlen = 6;
    a.plen = 4;
    a.op = htons(op);
    memcpy(a.sha, net_if->mac, 6);
    a.spa = htonl(net_if->ip);
    memcpy(a.tha, tha, 6);
    a.tpa = htonl(tpa);
    eth_send(op == 1 ? broadcast_mac : tha, ETH_ARP, &a, sizeof a);
}

static void arp_store(uint32_t ip, const uint8_t *mac)
{
    int slot = -1;
    for (int i = 0; i < ARP_CACHE; i++) {
        if (arp_cache[i].used && arp_cache[i].ip == ip) { slot = i; break; }
        if (!arp_cache[i].used && slot < 0) slot = i;
    }
    if (slot < 0) {                  /* evict the oldest */
        slot = 0;
        for (int i = 1; i < ARP_CACHE; i++)
            if (arp_cache[i].time < arp_cache[slot].time)
                slot = i;
    }
    arp_cache[slot].used = true;
    arp_cache[slot].ip = ip;
    memcpy(arp_cache[slot].mac, mac, 6);
    arp_cache[slot].time = timer_ms();

    /* send anything that was waiting for this address */
    for (int i = 0; i < ARP_PENDING; i++) {
        if (pending[i].used && pending[i].next_hop == ip) {
            eth_send(mac, ETH_IPV4, pending[i].data, pending[i].len);
            pending[i].used = false;
        }
    }
}

static bool arp_lookup(uint32_t ip, uint8_t *mac)
{
    for (int i = 0; i < ARP_CACHE; i++) {
        if (arp_cache[i].used && arp_cache[i].ip == ip) {
            memcpy(mac, arp_cache[i].mac, 6);
            return true;
        }
    }
    return false;
}

void arp_input(const uint8_t *pkt, uint16_t len)
{
    if (len < sizeof(arp_pkt_t))
        return;
    const arp_pkt_t *a = (const arp_pkt_t *)pkt;
    if (ntohs(a->htype) != 1 || ntohs(a->ptype) != ETH_IPV4)
        return;
    uint32_t spa = ntohl(a->spa), tpa = ntohl(a->tpa);
    if (spa)
        arp_store(spa, a->sha);
    if (ntohs(a->op) == 1 && net_if->ip && tpa == net_if->ip)
        arp_send(2, a->sha, spa);
}

void arp_tick(void)
{
    uint32_t now = timer_ms();
    for (int i = 0; i < ARP_PENDING; i++) {
        if (!pending[i].used)
            continue;
        if (now - pending[i].since > 3000)
            pending[i].used = false;        /* give up */
        else if (now - pending[i].last_request > 1000) {
            pending[i].last_request = now;
            arp_send(1, broadcast_mac, pending[i].next_hop);
        }
    }
}

int arp_count(void)
{
    int n = 0;
    for (int i = 0; i < ARP_CACHE; i++)
        n += arp_cache[i].used;
    return n;
}

bool arp_entry(int index, uint32_t *ip, uint8_t *mac)
{
    for (int i = 0; i < ARP_CACHE; i++) {
        if (arp_cache[i].used && index-- == 0) {
            *ip = arp_cache[i].ip;
            memcpy(mac, arp_cache[i].mac, 6);
            return true;
        }
    }
    return false;
}

/* ---- IPv4 ----------------------------------------------------------------------- */

static uint16_t ip_ident = 1;

int ip_send(uint32_t dst, uint8_t proto, const void *data, uint16_t len)
{
    if (!net_if || len > 1480)
        return -1;
    uint8_t pkt[1500];
    ip_hdr_t *h = (ip_hdr_t *)pkt;
    h->ver_ihl = 0x45;
    h->tos = 0;
    h->len = htons(sizeof *h + len);
    h->id = htons(ip_ident++);
    h->frag = htons(0x4000);     /* don't fragment */
    h->ttl = 64;
    h->proto = proto;
    h->csum = 0;
    h->src = htonl(net_if->ip);
    h->dst = htonl(dst);
    h->csum = net_checksum(h, sizeof *h);
    memcpy(pkt + sizeof *h, data, len);
    uint16_t total = sizeof *h + len;

    if (dst == 0xFFFFFFFF || (net_if->netmask && (dst | net_if->netmask) == 0xFFFFFFFF))
        return eth_send(broadcast_mac, ETH_IPV4, pkt, total);

    uint32_t hop = dst;
    if (net_if->netmask && (dst & net_if->netmask) != (net_if->ip & net_if->netmask))
        hop = net_if->gateway;
    if (!hop)
        return -1;
    uint8_t mac[6];
    if (arp_lookup(hop, mac))
        return eth_send(mac, ETH_IPV4, pkt, total);

    /* queue the packet until ARP resolves the next hop */
    for (int i = 0; i < ARP_PENDING; i++) {
        if (!pending[i].used) {
            pending[i].used = true;
            pending[i].next_hop = hop;
            pending[i].since = pending[i].last_request = timer_ms();
            pending[i].len = total;
            memcpy(pending[i].data, pkt, total);
            arp_send(1, broadcast_mac, hop);
            return 0;
        }
    }
    return -1;
}

void ip_input(const uint8_t *pkt, uint16_t len)
{
    if (len < sizeof(ip_hdr_t))
        return;
    const ip_hdr_t *h = (const ip_hdr_t *)pkt;
    if ((h->ver_ihl >> 4) != 4)
        return;
    int hlen = (h->ver_ihl & 15) * 4;
    int total = ntohs(h->len);
    if (hlen < 20 || total > len || total < hlen)
        return;
    if (net_checksum(h, hlen) != 0)
        return;
    if (ntohs(h->frag) & 0x3FFF)
        return;     /* fragments are not supported */
    uint32_t src = ntohl(h->src), dst = ntohl(h->dst);
    bool for_us = !net_if->ip || dst == net_if->ip || dst == 0xFFFFFFFF ||
                  (net_if->netmask && (dst | net_if->netmask) == 0xFFFFFFFF);
    if (!for_us)
        return;
    const uint8_t *payload = pkt + hlen;
    uint16_t plen = total - hlen;
    if (h->proto == 1)
        icmp_input(src, h->ttl, payload, plen);
    else if (h->proto == 17)
        udp_input(src, dst, payload, plen);
    else if (h->proto == 6)
        tcp_input(src, dst, payload, plen);
}

/* ---- ICMP ------------------------------------------------------------------------- */

#define PING_HANDLERS 4
static struct { ping_cb_t cb; void *ctx; } ping_handlers[PING_HANDLERS];

void icmp_add_ping_handler(ping_cb_t cb, void *ctx)
{
    int free_slot = -1;
    for (int i = 0; i < PING_HANDLERS; i++) {
        if (ping_handlers[i].cb && ping_handlers[i].ctx == ctx) {
            ping_handlers[i].cb = cb;
            return;
        }
        if (!ping_handlers[i].cb && free_slot < 0)
            free_slot = i;
    }
    if (free_slot >= 0) {
        ping_handlers[free_slot].cb = cb;
        ping_handlers[free_slot].ctx = ctx;
    }
}

void icmp_clear_ping_handler(void *ctx)
{
    for (int i = 0; i < PING_HANDLERS; i++)
        if (ping_handlers[i].ctx == ctx)
            ping_handlers[i].cb = NULL, ping_handlers[i].ctx = NULL;
}

void icmp_input(uint32_t src, uint8_t ttl, const uint8_t *data, uint16_t len)
{
    if (len < sizeof(icmp_hdr_t))
        return;
    const icmp_hdr_t *h = (const icmp_hdr_t *)data;
    if (h->type == 8 && net_if->ip) {             /* echo request: answer it */
        uint8_t reply[1480];
        if (len > sizeof reply)
            return;
        memcpy(reply, data, len);
        icmp_hdr_t *r = (icmp_hdr_t *)reply;
        r->type = 0;
        r->csum = 0;
        r->csum = net_checksum(reply, len);
        ip_send(src, 1, reply, len);
    } else if (h->type == 0) {                  /* echo reply */
        for (int i = 0; i < PING_HANDLERS; i++)
            if (ping_handlers[i].cb)
                ping_handlers[i].cb(ping_handlers[i].ctx, src, ntohs(h->id), ntohs(h->seq), ttl, len - sizeof *h);
    }
}

int icmp_ping(uint32_t dst, uint16_t id, uint16_t seq)
{
    uint8_t pkt[sizeof(icmp_hdr_t) + 32];
    icmp_hdr_t *h = (icmp_hdr_t *)pkt;
    h->type = 8;
    h->code = 0;
    h->csum = 0;
    h->id = htons(id);
    h->seq = htons(seq);
    for (int i = 0; i < 32; i++)
        pkt[sizeof *h + i] = 'a' + (i % 23);
    h->csum = net_checksum(pkt, sizeof pkt);
    return ip_send(dst, 1, pkt, sizeof pkt);
}

/* ---- UDP -------------------------------------------------------------------------- */

#define UDP_PORTS 8
static struct { uint16_t port; udp_handler_t h; } udp_ports[UDP_PORTS];

bool udp_bind(uint16_t port, udp_handler_t h)
{
    for (int i = 0; i < UDP_PORTS; i++) {
        if (udp_ports[i].port == port || !udp_ports[i].h) {
            udp_ports[i].port = port;
            udp_ports[i].h = h;
            return true;
        }
    }
    return false;
}

void udp_unbind(uint16_t port)
{
    for (int i = 0; i < UDP_PORTS; i++)
        if (udp_ports[i].port == port)
            udp_ports[i].h = NULL, udp_ports[i].port = 0;
}

int udp_send(uint32_t dst, uint16_t sport, uint16_t dport, const void *data, uint16_t len)
{
    uint8_t pkt[1480];
    if (len + sizeof(udp_hdr_t) > sizeof pkt)
        return -1;
    udp_hdr_t *h = (udp_hdr_t *)pkt;
    h->sport = htons(sport);
    h->dport = htons(dport);
    h->len = htons(sizeof *h + len);
    h->csum = 0;        /* optional for IPv4 */
    memcpy(pkt + sizeof *h, data, len);
    return ip_send(dst, 17, pkt, sizeof *h + len);
}

void udp_input(uint32_t src, uint32_t dst, const uint8_t *data, uint16_t len)
{
    if (len < sizeof(udp_hdr_t))
        return;
    const udp_hdr_t *h = (const udp_hdr_t *)data;
    uint16_t ulen = ntohs(h->len);
    if (ulen < sizeof *h || ulen > len)
        return;
    uint16_t port = ntohs(h->dport);
    for (int i = 0; i < UDP_PORTS; i++)
        if (udp_ports[i].h && udp_ports[i].port == port)
            udp_ports[i].h(src, ntohs(h->sport), data + sizeof *h, ulen - sizeof *h);
}
