/* RibOS - Network: adapter status and simple tools. */
#include "apps.h"
#include "net.h"

#define LOG_LINES 6
typedef struct {
    char log[LOG_LINES][72];
    int nlog;
    uint16_t ping_id;
    uint32_t ping_ip, ping_sent;
    bool ping_waiting;
    uint32_t last_rx, last_tx, last_state;
    int pressed;
} netapp_t;

static const char *const buttons[3] = { "Renew address", "Ping gateway", "Look up..." };

static void log_line(netapp_t *n, const char *fmt, ...)
{
    if (n->nlog == LOG_LINES) {
        memmove(n->log[0], n->log[1], sizeof n->log[0] * (LOG_LINES - 1));
        n->nlog--;
    }
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(n->log[n->nlog++], sizeof n->log[0], fmt, ap);
    va_end(ap);
    wm_invalidate();
}

static void button_rect(window_t *w, int i, int *x, int *y, int *bw)
{
    *bw = CLAMP((w->cw - 32 - 16) / 3, 72, 136);
    int total = 3 * *bw + 2 * 8;
    *x = MAX((w->cw - total) / 2, 8) + i * (*bw + 8);
    *y = 186;
}

static void row(int y, const char *label, const char *value)
{
    gfx_text(16, y, label, COL_DARKGRAY, COL_NONE);
    gfx_text(120, y, value, COL_BLACK, COL_NONE);
}

static void paint(window_t *w)
{
    netapp_t *n = w->data;
    char buf[80], a[16], b[16];
    icon_draw(ICON_NETWORK, 16, 8);
    gfx_text_bold(60, 16, "Network connection", COL_BLACK);
    if (!net_if) {
        gfx_text(16, 56, "No supported network adapter was found.", COL_BLACK, COL_NONE);
        return;
    }
    row(52, "Adapter", net_if->name);
    row(70, "Link", net_if->link_up(net_if) ? "connected" : "cable unplugged");
    mac_to_str(net_if->mac, buf);
    row(88, "MAC", buf);
    ip_to_str(net_if->ip, a);
    ip_to_str(net_if->netmask, b);
    ksnprintf(buf, sizeof buf, "%s  (mask %s)", a, b);
    row(106, "Address", net_if->ip ? buf : "none yet");
    ip_to_str(net_if->gateway, a);
    ip_to_str(net_if->dns, b);
    ksnprintf(buf, sizeof buf, "%s   DNS %s", a, b);
    row(124, "Gateway", buf);
    row(142, "DHCP", dhcp_state_name());
    ksnprintf(buf, sizeof buf, "%u packets in (%u KB), %u out (%u KB)", (unsigned)net_if->rx_packets,
              (unsigned)(net_if->rx_bytes / 1024), (unsigned)net_if->tx_packets, (unsigned)(net_if->tx_bytes / 1024));
    row(160, "Traffic", buf);

    int last_y = 0;
    for (int i = 0; i < 3; i++) {
        int x, y, bw;
        button_rect(w, i, &x, &y, &bw);
        ui_button(x, y, bw, 24, buttons[i], n->pressed == i, false);
        last_y = y + 24;
    }
    int ly = last_y + 14;
    gfx_hline(8, ly - 6, w->cw - 16, COL_LIGHTGRAY);
    for (int i = 0; i < n->nlog; i++)
        gfx_text(16, ly + i * 18, n->log[i], COL_BLUE, COL_NONE);
}

static void ping_reply(void *ctx, uint32_t from, uint16_t id, uint16_t seq, uint8_t ttl, uint16_t bytes)
{
    window_t *w = ctx;
    netapp_t *n = w->data;
    if (!n->ping_waiting || id != n->ping_id || from != n->ping_ip)
        return;
    n->ping_waiting = false;
    char s[16];
    ip_to_str(from, s);
    log_line(n, "%s answered in %u ms (TTL %u)", s, (unsigned)(timer_ms() - n->ping_sent), ttl);
}

static void resolved(void *ctx, const char *name, bool ok, uint32_t ip)
{
    window_t *w = ctx;
    netapp_t *n = w->data;
    char s[16];
    ip_to_str(ip, s);
    if (ok)
        log_line(n, "%s is %s", name, s);
    else
        log_line(n, "Could not find %s", name);
}

static void lookup_cb(void *ctx, bool ok, const char *text)
{
    window_t *w = ctx;
    netapp_t *n = w->data;
    if (!ok || !text[0])
        return;
    if (!net_if || !net_if->ip)
        log_line(n, "The network is not configured yet.");
    else if (!dns_resolve(text, resolved, w))
        log_line(n, "The resolver is busy, try again.");
    else
        log_line(n, "Looking up %s...", text);
}

static void action(window_t *w, int i)
{
    netapp_t *n = w->data;
    if (!net_if)
        return;
    if (i == 0) {
        dhcp_start();
        log_line(n, "Asking the DHCP server for an address...");
    } else if (i == 1) {
        if (!net_if->gateway) {
            log_line(n, "There is no gateway yet.");
            return;
        }
        n->ping_ip = net_if->gateway;
        n->ping_id = rand32() & 0xFFFF;
        n->ping_sent = timer_ms();
        n->ping_waiting = true;
        icmp_ping(n->ping_ip, n->ping_id, 1);
        char s[16];
        ip_to_str(n->ping_ip, s);
        log_line(n, "Pinging %s...", s);
    } else {
        wm_prompt("Look up name", "Host name:", "example.com", lookup_cb, w);
    }
}

static void mouse(window_t *w, int ev, int x, int y, int b)
{
    netapp_t *n = w->data;
    for (int i = 0; i < 3; i++) {
        int bx, by, bw;
        button_rect(w, i, &bx, &by, &bw);
        bool hit = ui_hit(x, y, bx, by, bw, 24);
        if ((ev == EV_DOWN || ev == EV_DBLCLICK) && hit)
            n->pressed = i;
        if (ev == EV_UP && n->pressed == i) {
            n->pressed = -1;
            if (hit)
                action(w, i);
        }
    }
    if (ev == EV_UP)
        n->pressed = -1;
}

static void tick(window_t *w)
{
    netapp_t *n = w->data;
    if (n->ping_waiting && timer_ms() - n->ping_sent > 3000) {
        n->ping_waiting = false;
        log_line(n, "No answer to the ping.");
    }
    if (net_if && (net_if->rx_packets != n->last_rx || net_if->tx_packets != n->last_tx ||
                   (uint32_t)dhcp_state() != n->last_state)) {
        n->last_rx = net_if->rx_packets;
        n->last_tx = net_if->tx_packets;
        n->last_state = dhcp_state();
        wm_invalidate();
    }
}

static void destroy(window_t *w)
{
    icmp_clear_ping_handler(w);
    dns_cancel(w);
    kfree(w->data);
}

window_t *netapp_launch(const char *arg)
{
    window_t *w = wm_create("Network", ICON_NETWORK);
    if (!w)
        return NULL;
    netapp_t *n = kzalloc(sizeof *n);
    n->pressed = -1;
    w->data = n;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_tick = tick;
    w->on_destroy = destroy;
    icmp_add_ping_handler(ping_reply, w);
    wm_set_client_size(w, 520, 340);
    return w;
}
