/* RibOS 1.0 - a minimal DNS stub resolver (A records over UDP). */
#include "net.h"

#define DNS_PORT_LOCAL 53053

static struct {
    bool active;
    uint16_t id;
    char name[128];
    dns_cb_t cb;
    void *ctx;
    uint32_t sent, tries;
} q;

static void finish(bool ok, uint32_t ip)
{
    q.active = false;
    if (q.cb)
        q.cb(q.ctx, q.name, ok, ip);
}

static int skip_name(const uint8_t *msg, int pos, int len)
{
    while (pos < len) {
        uint8_t l = msg[pos];
        if (l == 0)
            return pos + 1;
        if ((l & 0xC0) == 0xC0)
            return pos + 2;
        pos += l + 1;
    }
    return -1;
}

static void on_reply(uint32_t src, uint16_t sport, const uint8_t *m, uint16_t len)
{
    if (!q.active || len < 12)
        return;
    if (((m[0] << 8) | m[1]) != q.id)
        return;
    int rcode = m[3] & 0x0F;
    int qd = (m[4] << 8) | m[5], an = (m[6] << 8) | m[7];
    if (rcode != 0) {
        finish(false, 0);
        return;
    }
    int pos = 12;
    for (int i = 0; i < qd && pos >= 0; i++) {
        pos = skip_name(m, pos, len);
        if (pos >= 0)
            pos += 4;
    }
    for (int i = 0; i < an && pos >= 0 && pos < len; i++) {
        pos = skip_name(m, pos, len);
        if (pos < 0 || pos + 10 > len)
            break;
        int type = (m[pos] << 8) | m[pos + 1];
        int rdlen = (m[pos + 8] << 8) | m[pos + 9];
        pos += 10;
        if (pos + rdlen > len)
            break;
        if (type == 1 && rdlen == 4) {
            finish(true, (uint32_t)m[pos] << 24 | m[pos + 1] << 16 | m[pos + 2] << 8 | m[pos + 3]);
            return;
        }
        pos += rdlen;
    }
    finish(false, 0);
}

static void send_query(void)
{
    uint8_t buf[300];
    memset(buf, 0, 12);
    buf[0] = q.id >> 8;
    buf[1] = q.id & 0xFF;
    buf[2] = 0x01;          /* recursion desired */
    buf[5] = 1;             /* one question */
    int pos = 12;
    const char *s = q.name;
    while (*s && pos < 280) {
        const char *dot = strchr(s, '.');
        int l = dot ? dot - s : (int)strlen(s);
        if (l == 0 || l > 63)
            break;
        buf[pos++] = l;
        memcpy(buf + pos, s, l);
        pos += l;
        s += l;
        if (*s == '.')
            s++;
    }
    buf[pos++] = 0;
    buf[pos++] = 0; buf[pos++] = 1;     /* type A */
    buf[pos++] = 0; buf[pos++] = 1;     /* class IN */
    udp_send(net_if->dns, DNS_PORT_LOCAL, 53, buf, pos);
    q.sent = timer_ms();
}

bool dns_resolve(const char *name, dns_cb_t cb, void *ctx)
{
    if (!net_if || !net_if->dns || q.active)
        return false;
    udp_bind(DNS_PORT_LOCAL, on_reply);
    strlcpy(q.name, name, sizeof q.name);
    q.id = rand32() & 0xFFFF;
    q.cb = cb;
    q.ctx = ctx;
    q.tries = 0;
    q.active = true;
    send_query();
    return true;
}

void dns_cancel(void *ctx)
{
    if (q.ctx == ctx)
        q.active = false, q.cb = NULL, q.ctx = NULL;
}

void dns_tick(void)
{
    if (!q.active || timer_ms() - q.sent < 2000)
        return;
    if (++q.tries >= 3)
        finish(false, 0);
    else
        send_query();
}
