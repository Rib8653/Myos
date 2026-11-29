/* RibOS - a TLS 1.3 client (RFC 8446), on top of RibOS's TCP.
 *
 * The handshake: the ClientHello offers TLS 1.3 only, the cipher suites
 * TLS_AES_128_GCM_SHA256 and TLS_CHACHA20_POLY1305_SHA256 and an X25519 key
 * share. From the ServerHello's key share both sides compute the same secret;
 * the key schedule turns it into handshake keys, which decrypt the rest of
 * the server's flight (EncryptedExtensions, Certificate, CertificateVerify,
 * Finished). The server's Finished is checked (it proves the server took part
 * in this handshake), then the client sends its own Finished and both switch
 * to application keys.
 *
 * What is not done: the certificate chain is not verified (there are no
 * trusted root certificates in RibOS), so this protects against eavesdropping
 * but not against an active attacker pretending to be the site. No session
 * resumption, no client certificates, no HelloRetryRequest (X25519 only). */
#include "tls.h"
#include "crypto.h"

#define REC_MAX   (16384 + 256)
#define IN_CAP    (2 * (REC_MAX + 5))
#define HS_CAP    (64 * 1024)               /* certificate chains can be large */

enum { T_TCP, T_HELLO, T_HANDSHAKE, T_OPEN, T_CLOSED, T_ERROR };

struct tls {
    tcp_t *tcp;
    int phase;
    char error[120], host[128];
    uint8_t priv[32], pub[32];
    sha256_t transcript;
    uint16_t suite;
    int keylen;
    uint8_t hs_secret[32], c_hs[32], s_hs[32], s_ap[32];
    uint8_t rkey[32], riv[12], wkey[32], wiv[12];
    uint64_t rseq, wseq;
    bool rprotected;
    uint8_t *in;  int in_len;               /* records from TCP */
    uint8_t *hs;  int hs_len;               /* handshake messages, possibly split across records */
    uint8_t *app; int app_len, app_cap;     /* decrypted data for the caller */
    uint8_t *out; int out_len, out_cap;     /* records waiting for TCP to take them */
    bool peer_closed;
};

static const uint8_t hrr_random[32] = {
    0xCF, 0x21, 0xAD, 0x74, 0xE5, 0x9A, 0x61, 0x11, 0xBE, 0x1D, 0x8C, 0x02, 0x1E, 0x65, 0xB8, 0x91,
    0xC2, 0xA2, 0x11, 0x16, 0x7A, 0xBB, 0x8C, 0x5E, 0x07, 0x9E, 0x09, 0xE2, 0xC8, 0xA8, 0x33, 0x9C,
};

static void fail(tls_t *t, const char *why)
{
    if (t->phase != T_ERROR) {
        strlcpy(t->error, why, sizeof t->error);
        kprintf("tls: %s: %s\n", t->host, why);
    }
    t->phase = T_ERROR;
}

/* ---- output ------------------------------------------------------------------------------ */

static bool queue(tls_t *t, const void *data, int n)
{
    if (t->out_len + n > t->out_cap) {
        int cap = MAX(t->out_cap * 2, t->out_len + n + 4096);
        uint8_t *nb = krealloc(t->out, cap);
        if (!nb)
            return false;
        t->out = nb;
        t->out_cap = cap;
    }
    memcpy(t->out + t->out_len, data, n);
    t->out_len += n;
    return true;
}

static void flush(tls_t *t)
{
    while (t->out_len) {
        int n = tcp_send(t->tcp, t->out, t->out_len);
        if (n <= 0)
            return;
        memmove(t->out, t->out + n, t->out_len - n);
        t->out_len -= n;
    }
}

static void nonce_for(const uint8_t iv[12], uint64_t seq, uint8_t nonce[12])
{
    memcpy(nonce, iv, 12);
    for (int i = 0; i < 8; i++)
        nonce[11 - i] ^= (uint8_t)(seq >> (8 * i));
}

/* an encrypted record: the data, then its real content type */
static bool send_record(tls_t *t, uint8_t type, const void *data, int n)
{
    uint8_t *rec = kmalloc(5 + n + 1 + 16), nonce[12];
    if (!rec)
        return false;
    int len = n + 1 + 16;
    uint8_t hdr[5] = { 23, 3, 3, (uint8_t)(len >> 8), (uint8_t)len };
    uint8_t *plain = kmalloc(n + 1);
    if (!plain) {
        kfree(rec);
        return false;
    }
    memcpy(plain, data, n);
    plain[n] = type;
    memcpy(rec, hdr, 5);
    nonce_for(t->wiv, t->wseq++, nonce);
    if (t->suite == 0x1303)
        chacha20poly1305_seal(t->wkey, nonce, hdr, 5, plain, n + 1, rec + 5);
    else
        aes128gcm_seal(t->wkey, nonce, hdr, 5, plain, n + 1, rec + 5);
    bool ok = queue(t, rec, 5 + len);
    kfree(plain);
    kfree(rec);
    return ok;
}

/* ---- the key schedule ------------------------------------------------------------------ */

static void expand_label(const uint8_t secret[32], const char *label, const uint8_t *ctx, int clen, uint8_t *out,
                         int n)
{
    uint8_t info[2 + 1 + 6 + 32 + 1 + 32];
    int ll = strlen(label), k = 0;
    info[k++] = n >> 8;
    info[k++] = n;
    info[k++] = 6 + ll;
    memcpy(info + k, "tls13 ", 6);
    k += 6;
    memcpy(info + k, label, ll);
    k += ll;
    info[k++] = clen;
    memcpy(info + k, ctx, clen);
    k += clen;
    hkdf_expand(secret, info, k, out, n);
}

static void transcript_hash(tls_t *t, uint8_t out[32])
{
    sha256_t copy = t->transcript;
    sha256_final(&copy, out);
}

static void derive(const uint8_t secret[32], const char *label, const uint8_t hash[32], uint8_t out[32])
{
    expand_label(secret, label, hash, 32, out, 32);
}

static void traffic_keys(tls_t *t, const uint8_t secret[32], bool reading)
{
    if (reading) {
        expand_label(secret, "key", NULL, 0, t->rkey, t->keylen);
        expand_label(secret, "iv", NULL, 0, t->riv, 12);
        t->rseq = 0;
    } else {
        expand_label(secret, "key", NULL, 0, t->wkey, t->keylen);
        expand_label(secret, "iv", NULL, 0, t->wiv, 12);
        t->wseq = 0;
    }
}

/* ---- the handshake ---------------------------------------------------------------------- */

static void put16(uint8_t *p, int v) { p[0] = v >> 8; p[1] = v; }

static void send_client_hello(tls_t *t)
{
    uint8_t m[600];
    int k = 4;
    m[k++] = 3, m[k++] = 3;                             /* legacy version: TLS 1.2 */
    random_bytes(m + k, 32);                            /* random */
    k += 32;
    m[k++] = 32;                                        /* a session id, for middleboxes */
    random_bytes(m + k, 32);
    k += 32;
    put16(m + k, 4); k += 2;
    put16(m + k, 0x1301); k += 2;                       /* TLS_AES_128_GCM_SHA256 */
    put16(m + k, 0x1303); k += 2;                       /* TLS_CHACHA20_POLY1305_SHA256 */
    m[k++] = 1, m[k++] = 0;                             /* no compression */
    int ext = k;
    k += 2;
    uint32_t dummy;
    int hl = strlen(t->host);
    if (!ip_parse(t->host, &dummy) && hl && hl < 200) { /* server_name */
        put16(m + k, 0); put16(m + k + 2, hl + 5); put16(m + k + 4, hl + 3);
        m[k + 6] = 0;
        put16(m + k + 7, hl);
        memcpy(m + k + 9, t->host, hl);
        k += 9 + hl;
    }
    static const uint8_t fixed[] = {
        0x00, 0x0a, 0x00, 0x04, 0x00, 0x02, 0x00, 0x1d,                      /* supported_groups: x25519 */
        0x00, 0x0d, 0x00, 0x14, 0x00, 0x12, 0x04, 0x03, 0x08, 0x04, 0x04, 0x01, /* signature_algorithms */
        0x05, 0x03, 0x08, 0x05, 0x05, 0x01, 0x08, 0x06, 0x06, 0x01, 0x02, 0x01,
        0x00, 0x2b, 0x00, 0x03, 0x02, 0x03, 0x04,                            /* supported_versions: 1.3 */
        0x00, 0x2d, 0x00, 0x02, 0x01, 0x01,                                  /* psk_key_exchange_modes */
        0x00, 0x10, 0x00, 0x0b, 0x00, 0x09, 0x08, 'h', 't', 't', 'p', '/', '1', '.', '1',   /* ALPN */
        0x00, 0x33, 0x00, 0x26, 0x00, 0x24, 0x00, 0x1d, 0x00, 0x20,          /* key_share: x25519, then the key */
    };
    memcpy(m + k, fixed, sizeof fixed);
    k += sizeof fixed;
    memcpy(m + k, t->pub, 32);
    k += 32;
    put16(m + ext, k - ext - 2);
    m[0] = 1;                                           /* ClientHello */
    m[1] = 0;
    put16(m + 2, k - 4);
    sha256_update(&t->transcript, m, k);
    uint8_t hdr[5] = { 22, 3, 1, (uint8_t)(k >> 8), (uint8_t)k };
    queue(t, hdr, 5);
    queue(t, m, k);
    flush(t);
    t->phase = T_HELLO;
}

static void server_hello(tls_t *t, const uint8_t *b, int n)
{
    if (n < 38 || b[0] != 3 || b[1] != 3) {
        fail(t, "The server's hello was not understood.");
        return;
    }
    if (!memcmp(b + 2, hrr_random, 32)) {
        fail(t, "The server wants a key type RibOS doesn't offer (it asked for another key share).");
        return;
    }
    int k = 34, sid = b[k++];
    k += sid;
    if (k + 3 > n) {
        fail(t, "The server's hello is too short.");
        return;
    }
    t->suite = b[k] << 8 | b[k + 1];
    k += 3;
    if (t->suite != 0x1301 && t->suite != 0x1303) {
        fail(t, "The server chose a cipher RibOS didn't offer.");
        return;
    }
    t->keylen = t->suite == 0x1303 ? 32 : 16;
    if (k + 2 > n)
        { fail(t, "The server's hello has no extensions (TLS 1.2 or older)."); return; }
    int end = k + 2 + (b[k] << 8 | b[k + 1]);
    k += 2;
    bool v13 = false;
    const uint8_t *share = NULL;
    while (k + 4 <= end && end <= n) {
        int type = b[k] << 8 | b[k + 1], len = b[k + 2] << 8 | b[k + 3];
        const uint8_t *e = b + k + 4;
        if (k + 4 + len > end)
            break;
        if (type == 43 && len == 2 && e[0] == 3 && e[1] == 4)
            v13 = true;
        if (type == 51 && len == 36 && e[0] == 0 && e[1] == 0x1d && e[2] == 0 && e[3] == 32)
            share = e + 4;
        k += 4 + len;
    }
    if (!v13) {
        fail(t, "The server only speaks TLS 1.2 or older; RibOS speaks TLS 1.3.");
        return;
    }
    if (!share) {
        fail(t, "The server sent no X25519 key share.");
        return;
    }
    /* the handshake secrets */
    uint8_t shared[32], zero[32] = { 0 }, early[32], empty_hash[32], derived[32], hash[32];
    x25519(shared, t->priv, share);
    hkdf_extract(NULL, 0, zero, 32, early);
    sha256("", 0, empty_hash);
    derive(early, "derived", empty_hash, derived);
    hkdf_extract(derived, 32, shared, 32, t->hs_secret);
    transcript_hash(t, hash);
    derive(t->hs_secret, "c hs traffic", hash, t->c_hs);
    derive(t->hs_secret, "s hs traffic", hash, t->s_hs);
    traffic_keys(t, t->s_hs, true);
    traffic_keys(t, t->c_hs, false);
    t->rprotected = true;
    t->phase = T_HANDSHAKE;
}

static void server_finished(tls_t *t, const uint8_t *msg, int n, const uint8_t before[32])
{
    uint8_t key[32], expect[32];
    expand_label(t->s_hs, "finished", NULL, 0, key, 32);
    hmac_sha256(key, 32, before, 32, expect);
    uint8_t d = n != 32;
    for (int i = 0; i < 32 && n == 32; i++)
        d |= expect[i] ^ msg[i];
    if (d) {
        fail(t, "The server's Finished message doesn't match: the handshake was tampered with.");
        return;
    }
    /* the application secrets cover the transcript up to the server's Finished */
    uint8_t hash[32], empty_hash[32], derived[32], master[32], zero[32] = { 0 }, c_ap[32];
    transcript_hash(t, hash);
    sha256("", 0, empty_hash);
    derive(t->hs_secret, "derived", empty_hash, derived);
    hkdf_extract(derived, 32, zero, 32, master);
    derive(master, "c ap traffic", hash, c_ap);
    derive(master, "s ap traffic", hash, t->s_ap);
    /* our Finished, under the handshake keys */
    uint8_t ckey[32], fin[4 + 32];
    expand_label(t->c_hs, "finished", NULL, 0, ckey, 32);
    fin[0] = 20;
    fin[1] = 0;
    put16(fin + 2, 32);
    hmac_sha256(ckey, 32, hash, 32, fin + 4);
    static const uint8_t ccs[6] = { 20, 3, 3, 0, 1, 1 };   /* for middleboxes */
    queue(t, ccs, 6);
    send_record(t, 22, fin, sizeof fin);
    traffic_keys(t, t->s_ap, true);
    traffic_keys(t, c_ap, false);
    flush(t);
    t->phase = T_OPEN;
    kprintf("tls: %s: connected, %s\n", t->host, tls_cipher(t));
}

static void handshake_messages(tls_t *t)
{
    while (t->hs_len >= 4 && t->phase != T_ERROR) {
        int type = t->hs[0], len = t->hs[1] << 16 | t->hs[2] << 8 | t->hs[3];
        if (len > HS_CAP - 4) {
            fail(t, "A handshake message is too large.");
            return;
        }
        if (t->hs_len < 4 + len)
            return;
        const uint8_t *body = t->hs + 4;
        uint8_t before[32];
        transcript_hash(t, before);
        if (t->phase != T_OPEN)
            sha256_update(&t->transcript, t->hs, 4 + len);
        switch (type) {
        case 2:                                         /* ServerHello */
            if (t->phase == T_HELLO)
                server_hello(t, body, len);
            else
                fail(t, "An unexpected ServerHello.");
            break;
        case 8: case 11: case 15:                       /* EncryptedExtensions, Certificate, CertificateVerify */
            if (t->phase != T_HANDSHAKE)
                fail(t, "Handshake messages out of order.");
            break;
        case 13:
            fail(t, "The server asks for a client certificate, which RibOS doesn't have.");
            break;
        case 20:                                        /* Finished */
            if (t->phase == T_HANDSHAKE)
                server_finished(t, body, len, before);
            else
                fail(t, "An unexpected Finished.");
            break;
        case 4:                                         /* NewSessionTicket: no resumption here */
            break;
        case 24:                                        /* KeyUpdate: the server's next key */
            if (t->phase == T_OPEN) {
                uint8_t next[32];
                expand_label(t->s_ap, "traffic upd", NULL, 0, next, 32);
                memcpy(t->s_ap, next, 32);
                traffic_keys(t, t->s_ap, true);
            }
            break;
        default:
            fail(t, "An unknown handshake message.");
            break;
        }
        memmove(t->hs, t->hs + 4 + len, t->hs_len - 4 - len);
        t->hs_len -= 4 + len;
    }
}

static void add_handshake(tls_t *t, const uint8_t *p, int n)
{
    if (t->hs_len + n > HS_CAP) {
        fail(t, "The handshake is too large.");
        return;
    }
    memcpy(t->hs + t->hs_len, p, n);
    t->hs_len += n;
    handshake_messages(t);
}

static void add_app(tls_t *t, const uint8_t *p, int n)
{
    if (t->app_len + n > t->app_cap) {
        int cap = MAX(t->app_cap * 2, t->app_len + n + 16384);
        uint8_t *nb = krealloc(t->app, cap);
        if (!nb) {
            fail(t, "Out of memory.");
            return;
        }
        t->app = nb;
        t->app_cap = cap;
    }
    memcpy(t->app + t->app_len, p, n);
    t->app_len += n;
}

static void alert(tls_t *t, const uint8_t *p, int n)
{
    if (n >= 2 && p[1] == 0) {                          /* close_notify */
        t->peer_closed = true;
        return;
    }
    char m[96];
    ksnprintf(m, sizeof m, "The server ended the connection (TLS alert %d).", n >= 2 ? p[1] : -1);
    fail(t, m);
}

static void record(tls_t *t, uint8_t type, uint8_t *body, int n)
{
    if (type == 20)                                     /* ChangeCipherSpec: ignored in TLS 1.3 */
        return;
    if (!t->rprotected) {
        if (type == 22)
            add_handshake(t, body, n);
        else if (type == 21)
            alert(t, body, n);
        else
            fail(t, "The server sent data before the handshake.");
        return;
    }
    if (type != 23) {
        if (type == 21)
            alert(t, body, n);
        else
            fail(t, "A record that should have been encrypted wasn't.");
        return;
    }
    uint8_t hdr[5] = { 23, 3, 3, (uint8_t)(n >> 8), (uint8_t)n }, nonce[12];
    uint8_t *plain = kmalloc(n);
    if (!plain) {
        fail(t, "Out of memory.");
        return;
    }
    nonce_for(t->riv, t->rseq++, nonce);
    bool ok = t->suite == 0x1303 ? chacha20poly1305_open(t->rkey, nonce, hdr, 5, body, n, plain)
                                 : aes128gcm_open(t->rkey, nonce, hdr, 5, body, n, plain);
    if (!ok) {
        kfree(plain);
        fail(t, "A record failed to decrypt: the connection was tampered with or damaged.");
        return;
    }
    int len = n - 16;
    while (len > 0 && plain[len - 1] == 0)              /* padding */
        len--;
    if (len <= 0) {
        kfree(plain);
        fail(t, "An empty record.");
        return;
    }
    uint8_t inner = plain[--len];
    if (inner == 22)
        add_handshake(t, plain, len);
    else if (inner == 23 && t->phase == T_OPEN)
        add_app(t, plain, len);
    else if (inner == 21)
        alert(t, plain, len);
    else
        fail(t, "An unexpected record.");
    kfree(plain);
}

/* move bytes from TCP into records and handle them */
static void pump(tls_t *t)
{
    if (t->phase == T_ERROR || t->phase == T_CLOSED)
        return;
    int st = tcp_state(t->tcp);
    if (t->phase == T_TCP) {
        if (st == TCP_OPEN)
            send_client_hello(t);
        else if (st == TCP_ERROR || st == TCP_CLOSED)
            fail(t, "The server did not accept the connection.");
        return;
    }
    flush(t);
    int avail;
    while ((avail = tcp_available(t->tcp)) > 0 && t->in_len < IN_CAP) {
        t->in_len += tcp_recv(t->tcp, t->in + t->in_len, MIN(avail, IN_CAP - t->in_len));
        while (t->in_len >= 5 && t->phase != T_ERROR) {
            int len = t->in[3] << 8 | t->in[4];
            if (len > REC_MAX + 256) {
                fail(t, "The server sent a record that is too large (is it really TLS?).");
                return;
            }
            if (t->in_len < 5 + len)
                break;
            record(t, t->in[0], t->in + 5, len);
            memmove(t->in, t->in + 5 + len, t->in_len - 5 - len);
            t->in_len -= 5 + len;
        }
    }
    if ((st == TCP_CLOSED || st == TCP_ERROR) && !tcp_available(t->tcp)) {
        if (t->phase == T_OPEN)
            t->peer_closed = true;
        else if (t->phase != T_ERROR)
            fail(t, "The server closed the connection during the handshake.");
    }
}

/* ---- the interface ------------------------------------------------------------------------ */

tls_t *tls_connect(uint32_t ip, uint16_t port, const char *host)
{
    tls_t *t = kzalloc(sizeof *t);
    if (!t)
        return NULL;
    t->in = kmalloc(IN_CAP);
    t->hs = kmalloc(HS_CAP);
    t->tcp = tcp_connect(ip, port);
    if (!t->in || !t->hs || !t->tcp) {
        if (t->tcp)
            tcp_close(t->tcp);
        kfree(t->in);
        kfree(t->hs);
        kfree(t);
        return NULL;
    }
    strlcpy(t->host, host, sizeof t->host);
    random_bytes(t->priv, 32);
    x25519_base(t->pub, t->priv);
    sha256_init(&t->transcript);
    t->phase = T_TCP;
    return t;
}

int tls_state(tls_t *t)
{
    pump(t);
    switch (t->phase) {
    case T_OPEN:  return t->peer_closed && !t->app_len ? TCP_CLOSED : TCP_OPEN;
    case T_ERROR: return TCP_ERROR;
    case T_CLOSED: return TCP_CLOSED;
    default:      return TCP_CONNECTING;
    }
}

int tls_send(tls_t *t, const void *data, int len)
{
    if (t->phase != T_OPEN)
        return -1;
    const uint8_t *p = data;
    for (int off = 0; off < len; off += 16384)
        if (!send_record(t, 23, p + off, MIN(len - off, 16384)))
            return -1;
    flush(t);
    return len;
}

int tls_available(tls_t *t)
{
    pump(t);
    return t->app_len;
}

int tls_recv(tls_t *t, void *buf, int max)
{
    int n = MIN(max, t->app_len);
    memcpy(buf, t->app, n);
    memmove(t->app, t->app + n, t->app_len - n);
    t->app_len -= n;
    return n;
}

void tls_close(tls_t *t)
{
    if (!t)
        return;
    if (t->phase == T_OPEN) {
        static const uint8_t close_notify[2] = { 1, 0 };
        send_record(t, 21, close_notify, 2);
        flush(t);
    }
    tcp_close(t->tcp);
    kfree(t->in);
    kfree(t->hs);
    kfree(t->app);
    kfree(t->out);
    memset(t, 0, sizeof *t);                            /* the keys too */
    kfree(t);
}

const char *tls_error(tls_t *t) { return t->error; }
const char *tls_cipher(tls_t *t) { return t->suite == 0x1303 ? "TLS 1.3, ChaCha20-Poly1305" : "TLS 1.3, AES-128-GCM"; }
