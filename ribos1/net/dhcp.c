/* RibOS 1.0 - DHCP client (RFC 2131). */
#include "net.h"

typedef struct {
    uint8_t  op, htype, hlen, hops;
    uint32_t xid;
    uint16_t secs, flags;
    uint32_t ciaddr, yiaddr, siaddr, giaddr;
    uint8_t  chaddr[16];
    uint8_t  sname[64];
    uint8_t  file[128];
    uint32_t magic;
    uint8_t  options[312];
} __attribute__((packed)) dhcp_pkt_t;

enum { DISCOVER = 1, OFFER = 2, REQUEST = 3, ACK = 5, NAK = 6 };

static int state = DHCP_OFF;
static uint32_t xid, offered_ip, server_ip, lease_secs;
static uint32_t last_send, tries;

static uint8_t *opt(uint8_t *p, uint8_t code, uint8_t len, const void *data)
{
    *p++ = code;
    *p++ = len;
    memcpy(p, data, len);
    return p + len;
}

static void send_packet(int type)
{
    dhcp_pkt_t pkt;
    memset(&pkt, 0, sizeof pkt);
    pkt.op = 1;
    pkt.htype = 1;
    pkt.hlen = 6;
    pkt.xid = htonl(xid);
    pkt.secs = htons((timer_ms() / 1000) & 0xFFFF);
    pkt.flags = htons(0x8000);      /* ask for broadcast replies: we have no address yet */
    memcpy(pkt.chaddr, net_if->mac, 6);
    pkt.magic = htonl(0x63825363);

    uint8_t *p = pkt.options;
    uint8_t t = type;
    p = opt(p, 53, 1, &t);
    uint8_t client_id[7] = { 1 };
    memcpy(client_id + 1, net_if->mac, 6);
    p = opt(p, 61, 7, client_id);
    if (type == REQUEST) {
        uint32_t req = htonl(offered_ip), srv = htonl(server_ip);
        p = opt(p, 50, 4, &req);
        p = opt(p, 54, 4, &srv);
    }
    p = opt(p, 12, 5, "ribos");
    static const uint8_t params[] = { 1, 3, 6, 15, 51 };
    p = opt(p, 55, sizeof params, params);
    *p++ = 255;

    uint32_t saved_ip = net_if->ip;
    net_if->ip = 0;                 /* DHCP messages come from 0.0.0.0 */
    udp_send(0xFFFFFFFF, 68, 67, &pkt, sizeof pkt - sizeof pkt.options + (p - pkt.options));
    net_if->ip = saved_ip;
    last_send = timer_ms();
}

static void on_packet(uint32_t src, uint16_t sport, const uint8_t *data, uint16_t len)
{
    if (len < sizeof(dhcp_pkt_t) - 312)
        return;
    const dhcp_pkt_t *pkt = (const dhcp_pkt_t *)data;
    if (pkt->op != 2 || ntohl(pkt->xid) != xid || memcmp(pkt->chaddr, net_if->mac, 6))
        return;
    if (ntohl(pkt->magic) != 0x63825363)
        return;

    int type = 0;
    uint32_t mask = 0, router = 0, dns = 0, server = 0, lease = 0;
    const uint8_t *p = pkt->options, *end = data + len;
    while (p < end && *p != 255) {
        if (*p == 0) { p++; continue; }
        if (p + 2 > end || p + 2 + p[1] > end)
            break;
        uint8_t code = p[0], olen = p[1];
        const uint8_t *v = p + 2;
        uint32_t v32 = olen >= 4 ? ((uint32_t)v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3]) : 0;
        switch (code) {
        case 53: type = v[0]; break;
        case 1:  mask = v32; break;
        case 3:  router = v32; break;
        case 6:  dns = v32; break;
        case 54: server = v32; break;
        case 51: lease = v32; break;
        }
        p += 2 + olen;
    }

    if (type == OFFER && state == DHCP_SELECTING) {
        offered_ip = ntohl(pkt->yiaddr);
        server_ip = server ? server : src;
        state = DHCP_REQUESTING;
        tries = 0;
        send_packet(REQUEST);
    } else if (type == ACK && state == DHCP_REQUESTING) {
        net_if->ip = ntohl(pkt->yiaddr);
        net_if->netmask = mask ? mask : 0xFFFFFF00;
        net_if->gateway = router;
        net_if->dns = dns ? dns : router;
        lease_secs = lease;
        state = DHCP_BOUND;
        char ip[16], gw[16];
        ip_to_str(net_if->ip, ip);
        ip_to_str(router, gw);
        kprintf("dhcp: bound to %s, gateway %s\n", ip, gw);
    } else if (type == NAK) {
        dhcp_start();
    }
}

void dhcp_start(void)
{
    if (!net_if)
        return;
    udp_bind(68, on_packet);
    xid = rand32();
    tries = 0;
    state = DHCP_SELECTING;
    net_if->ip = net_if->netmask = net_if->gateway = net_if->dns = 0;
    send_packet(DISCOVER);
}

void dhcp_tick(void)
{
    if (state != DHCP_SELECTING && state != DHCP_REQUESTING)
        return;
    if (timer_ms() - last_send < 2000)
        return;
    if (++tries >= 5) {
        state = DHCP_FAILED;
        kprintf("dhcp: no answer\n");
        return;
    }
    send_packet(state == DHCP_SELECTING ? DISCOVER : REQUEST);
}

int dhcp_state(void) { return state; }
uint32_t dhcp_server(void) { return server_ip; }
uint32_t dhcp_lease(void) { return lease_secs; }

const char *dhcp_state_name(void)
{
    switch (state) {
    case DHCP_SELECTING:  return "Searching for a DHCP server...";
    case DHCP_REQUESTING: return "Requesting an address...";
    case DHCP_BOUND:      return "Configured by DHCP";
    case DHCP_FAILED:     return "No DHCP server answered";
    default:              return "Not configured";
    }
}
