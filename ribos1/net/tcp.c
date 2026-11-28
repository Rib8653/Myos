/* RibOS - TCP, the client side: what Internet Explorer needs to talk to web
 * servers.
 *
 * A connection is opened with tcp_connect and driven from the event loop
 * (tcp_tick, called by net_poll): nothing here blocks. Data arrives in a
 * 64 KiB ring and the window RibOS advertises is the free space in it;
 * segments that arrive out of order are dropped and acknowledged again, so
 * the server sends them anew. Data to send waits in a buffer until it is
 * acknowledged; if no acknowledgement comes within the retransmission
 * timeout, everything unacknowledged is sent again (go-back-N), with the
 * timeout doubling each time. */
#include "net.h"

#define MAX_CONNS   8
#define RX_SIZE     (64 * 1024)
#define TX_SIZE     (16 * 1024)
#define MSS         1460
#define RTO_START   1000
#define RTO_MAX     8000
#define MAX_RETRIES 8

enum { F_FIN = 1, F_SYN = 2, F_RST = 4, F_PSH = 8, F_ACK = 16 };
enum { S_FREE, S_SYN_SENT, S_OPEN, S_FIN_WAIT, S_CLOSING, S_TIME_WAIT };

typedef struct {
    uint16_t sport, dport;
    uint32_t seq, ack;
    uint8_t off, flags;
    uint16_t win, csum, urg;
} __attribute__((packed)) tcp_hdr_t;

struct tcp_conn {
    int state;
    uint32_t ip;
    uint16_t lport, rport;
    uint32_t snd_una, snd_nxt, iss, rcv_nxt, snd_wnd;
    uint8_t *rx;                    /* received, not yet read: a ring */
    int rx_head, rx_len;
    uint8_t *tx;                    /* to send or unacknowledged, from snd_una */
    int tx_len;
    bool fin_queued, fin_sent, peer_fin, error, reset;
    uint32_t rto, sent_at, retries, timer;
    uint16_t peer_mss;
};

static tcp_t conns[MAX_CONNS];
static uint16_t next_port = 49152;

static uint16_t tcp_checksum(uint32_t src, uint32_t dst, const uint8_t *seg, int len)
{
    uint32_t sum = 0;
    sum += (src >> 16) + (src & 0xFFFF) + (dst >> 16) + (dst & 0xFFFF);
    sum += 6 + len;
    for (int i = 0; i + 1 < len; i += 2)
        sum += (seg[i] << 8) | seg[i + 1];
    if (len & 1)
        sum += seg[len - 1] << 8;
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return htons((uint16_t)~sum);
}

static int rx_free(tcp_t *c) { return RX_SIZE - c->rx_len; }

static void send_segment(tcp_t *c, uint32_t seq, uint8_t flags, const uint8_t *data, int len)
{
    if (!net_if)
        return;
    uint8_t buf[1500];
    tcp_hdr_t *h = (tcp_hdr_t *)buf;
    int hlen = sizeof *h + ((flags & F_SYN) ? 4 : 0);
    memset(h, 0, hlen);
    h->sport = htons(c->lport);
    h->dport = htons(c->rport);
    h->seq = htonl(seq);
    h->ack = htonl((flags & F_ACK) ? c->rcv_nxt : 0);
    h->off = (uint8_t)((hlen / 4) << 4);
    h->flags = flags;
    h->win = htons((uint16_t)MIN(rx_free(c), 65535));
    if (flags & F_SYN) {                    /* the MSS option */
        buf[20] = 2;
        buf[21] = 4;
        buf[22] = MSS >> 8;
        buf[23] = MSS & 255;
    }
    if (len)
        memcpy(buf + hlen, data, len);
    h->csum = 0;
    h->csum = tcp_checksum(net_if->ip, c->ip, buf, hlen + len);
    ip_send(c->ip, 6, buf, hlen + len);
}

static void send_ack(tcp_t *c) { send_segment(c, c->snd_nxt, F_ACK, NULL, 0); }

/* send what the window allows, starting at snd_nxt */
static void push_data(tcp_t *c)
{
    if (c->state != S_OPEN && c->state != S_FIN_WAIT)
        return;
    uint32_t sent = c->snd_nxt - c->snd_una;
    uint32_t mss = MIN(c->peer_mss ? c->peer_mss : 536, MSS);
    uint32_t wnd = MAX(c->snd_wnd, 1);
    while ((int)sent < c->tx_len && sent < wnd) {
        int n = (int)MIN(mss, MIN((uint32_t)c->tx_len - sent, wnd - sent));
        send_segment(c, c->snd_nxt, F_ACK | F_PSH, c->tx + sent, n);
        if (c->snd_nxt == c->snd_una)
            c->sent_at = timer_ms();
        c->snd_nxt += n;
        sent += n;
    }
    if (c->fin_queued && !c->fin_sent && (int)sent == c->tx_len) {
        send_segment(c, c->snd_nxt, F_ACK | F_FIN, NULL, 0);
        if (c->snd_nxt == c->snd_una)
            c->sent_at = timer_ms();
        c->snd_nxt++;
        c->fin_sent = true;
        if (c->state == S_OPEN)
            c->state = S_FIN_WAIT;
    }
}

tcp_t *tcp_connect(uint32_t ip, uint16_t port)
{
    if (!net_if || !net_if->ip)
        return NULL;
    tcp_t *c = NULL;
    for (int i = 0; i < MAX_CONNS && !c; i++)
        if (conns[i].state == S_FREE)
            c = &conns[i];
    if (!c)
        return NULL;
    memset(c, 0, sizeof *c);
    c->rx = kmalloc(RX_SIZE);
    c->tx = kmalloc(TX_SIZE);
    if (!c->rx || !c->tx) {
        kfree(c->rx);
        kfree(c->tx);
        c->rx = c->tx = NULL;
        return NULL;
    }
    c->ip = ip;
    c->rport = port;
    c->lport = next_port++;
    if (next_port < 49152)
        next_port = 49152;
    c->iss = rand32();
    c->snd_una = c->iss;
    c->snd_nxt = c->iss + 1;
    c->rto = RTO_START;
    c->state = S_SYN_SENT;
    c->sent_at = timer_ms();
    send_segment(c, c->iss, F_SYN, NULL, 0);
    return c;
}

int tcp_state(tcp_t *c)
{
    if (!c)
        return TCP_ERROR;
    if (c->error)
        return TCP_ERROR;
    if (c->state == S_SYN_SENT)
        return TCP_CONNECTING;
    if (c->peer_fin && !c->rx_len)
        return TCP_CLOSED;
    return TCP_OPEN;
}

int tcp_send(tcp_t *c, const void *data, int len)
{
    if (!c || c->error || c->fin_queued || c->state == S_FREE)
        return -1;
    int n = MIN(len, TX_SIZE - c->tx_len);
    memcpy(c->tx + c->tx_len, data, n);
    c->tx_len += n;
    push_data(c);
    return n;
}

int tcp_available(tcp_t *c) { return c ? c->rx_len : 0; }

int tcp_recv(tcp_t *c, void *buf, int max)
{
    if (!c)
        return -1;
    bool was_full = rx_free(c) < MSS;
    int n = MIN(max, c->rx_len);
    for (int i = 0; i < n; i++)
        ((uint8_t *)buf)[i] = c->rx[(c->rx_head + i) % RX_SIZE];
    c->rx_head = (c->rx_head + n) % RX_SIZE;
    c->rx_len -= n;
    if (was_full && n && c->state != S_FREE)
        send_ack(c);                        /* the window opened again */
    return n;
}

void tcp_close(tcp_t *c)
{
    if (!c || c->state == S_FREE)
        return;
    if (c->state == S_SYN_SENT || c->error) {
        if (!c->error && !c->reset)
            send_segment(c, c->snd_nxt, F_RST, NULL, 0);
        kfree(c->rx);
        kfree(c->tx);
        memset(c, 0, sizeof *c);
        return;
    }
    c->fin_queued = true;
    c->rx_len = 0;
    push_data(c);
    c->timer = timer_ms();
}

void tcp_input(uint32_t src, uint32_t dst, const uint8_t *data, uint16_t len)
{
    if (len < sizeof(tcp_hdr_t) || tcp_checksum(src, dst, data, len) != 0)
        return;
    const tcp_hdr_t *h = (const tcp_hdr_t *)data;
    uint16_t sport = ntohs(h->sport), dport = ntohs(h->dport);
    tcp_t *c = NULL;
    for (int i = 0; i < MAX_CONNS && !c; i++)
        if (conns[i].state != S_FREE && conns[i].ip == src && conns[i].rport == sport && conns[i].lport == dport)
            c = &conns[i];
    if (!c)
        return;                             /* no listening sockets: ignore */
    int hlen = (h->off >> 4) * 4;
    if (hlen < 20 || hlen > len)
        return;
    uint32_t seq = ntohl(h->seq), ack = ntohl(h->ack);
    uint8_t flags = h->flags;
    const uint8_t *payload = data + hlen;
    int plen = len - hlen;

    if (flags & F_RST) {
        c->error = true;
        c->reset = true;
        return;
    }
    if (c->state == S_SYN_SENT) {
        if ((flags & (F_SYN | F_ACK)) != (F_SYN | F_ACK) || ack != c->iss + 1)
            return;
        c->rcv_nxt = seq + 1;
        c->snd_una = ack;
        c->snd_wnd = ntohs(h->win);
        c->peer_mss = 536;
        for (int i = 20; i + 1 < hlen;) {   /* options: MSS */
            uint8_t kind = data[i];
            if (kind == 0)
                break;
            if (kind == 1) {
                i++;
                continue;
            }
            uint8_t olen = data[i + 1];
            if (olen < 2)
                break;
            if (kind == 2 && olen == 4)
                c->peer_mss = (data[i + 2] << 8) | data[i + 3];
            i += olen;
        }
        c->state = S_OPEN;
        c->rto = RTO_START;
        c->retries = 0;
        send_ack(c);
        push_data(c);
        return;
    }
    /* acknowledgements */
    if (flags & F_ACK) {
        uint32_t acked = ack - c->snd_una;
        if (acked && acked <= c->snd_nxt - c->snd_una) {
            int data_acked = (int)MIN(acked, (uint32_t)c->tx_len);
            memmove(c->tx, c->tx + data_acked, c->tx_len - data_acked);
            c->tx_len -= data_acked;
            c->snd_una = ack;
            c->retries = 0;
            c->rto = RTO_START;
            c->sent_at = timer_ms();
        }
        c->snd_wnd = ntohs(h->win);
    }
    /* data, in order only */
    bool need_ack = false;
    if (plen > 0) {
        if (seq == c->rcv_nxt && plen <= rx_free(c) && !c->peer_fin) {
            for (int i = 0; i < plen; i++)
                c->rx[(c->rx_head + c->rx_len + i) % RX_SIZE] = payload[i];
            c->rx_len += plen;
            c->rcv_nxt += plen;
        }
        need_ack = true;
    }
    if ((flags & F_FIN) && seq + plen == c->rcv_nxt && !c->peer_fin) {
        c->peer_fin = true;
        c->rcv_nxt++;
        need_ack = true;
    }
    if (need_ack)
        send_ack(c);
    push_data(c);
    if (c->fin_sent && c->snd_una == c->snd_nxt && c->peer_fin) {
        c->state = S_TIME_WAIT;
        c->timer = timer_ms();
    }
}

void tcp_tick(void)
{
    uint32_t now = timer_ms();
    for (int i = 0; i < MAX_CONNS; i++) {
        tcp_t *c = &conns[i];
        if (c->state == S_FREE)
            continue;
        /* closed by us: free it once all is acknowledged, or after a while */
        if (c->fin_queued && (c->state == S_TIME_WAIT || c->error || now - c->timer > 10000 ||
                              (c->fin_sent && c->snd_una == c->snd_nxt && now - c->timer > 2000))) {
            kfree(c->rx);
            kfree(c->tx);
            memset(c, 0, sizeof *c);
            continue;
        }
        if (c->error)
            continue;
        bool outstanding = c->snd_nxt != c->snd_una;
        if (!outstanding || now - c->sent_at < c->rto)
            continue;
        if (++c->retries > MAX_RETRIES) {
            c->error = true;
            continue;
        }
        c->rto = MIN(c->rto * 2, (uint32_t)RTO_MAX);
        c->sent_at = now;
        if (c->state == S_SYN_SENT) {
            send_segment(c, c->iss, F_SYN, NULL, 0);
            continue;
        }
        /* go back: send everything unacknowledged again */
        c->snd_nxt = c->snd_una;
        if (c->fin_sent) {
            c->fin_sent = false;
            if (c->state == S_FIN_WAIT)
                c->state = S_OPEN;
        }
        push_data(c);
        if (c->snd_wnd == 0)                /* a window probe */
            send_segment(c, c->snd_una - 1, F_ACK, NULL, 0);
    }
}
