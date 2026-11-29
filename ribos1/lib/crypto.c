/* RibOS - cryptography for TLS: SHA-256, HMAC, HKDF, X25519,
 * ChaCha20-Poly1305 and AES-128-GCM, from their specifications
 * (FIPS 180-4, RFC 2104, RFC 5869, RFC 7748, RFC 8439, FIPS 197, SP 800-38D). */
#include "crypto.h"

static void *cmemcpy(void *d, const void *s, size_t n)
{
    uint8_t *a = d;
    const uint8_t *b = s;
    while (n--)
        *a++ = *b++;
    return d;
}

static void cmemset(void *d, int c, size_t n)
{
    volatile uint8_t *a = d;
    while (n--)
        *a++ = (uint8_t)c;
}

static inline uint32_t rd32be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static inline void wr32be(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static inline uint32_t rd32le(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static inline void wr32le(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* ---- SHA-256 ------------------------------------------------------------------------- */

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_block(uint32_t h[8], const uint8_t *p)
{
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = rd32be(p + 4 * i);
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = hh + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void sha256_init(sha256_t *s)
{
    static const uint32_t iv[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    cmemcpy(s->h, iv, sizeof iv);
    s->len = 0;
    s->used = 0;
}

void sha256_update(sha256_t *s, const void *data, size_t n)
{
    const uint8_t *p = data;
    s->len += n;
    while (n) {
        size_t take = 64 - s->used < n ? 64 - s->used : n;
        cmemcpy(s->buf + s->used, p, take);
        s->used += take;
        p += take;
        n -= take;
        if (s->used == 64) {
            sha256_block(s->h, s->buf);
            s->used = 0;
        }
    }
}

void sha256_final(sha256_t *s, uint8_t out[32])
{
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80;
    sha256_update(s, &pad, 1);
    pad = 0;
    while (s->used != 56)
        sha256_update(s, &pad, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++)
        len[i] = bits >> (56 - 8 * i);
    sha256_update(s, len, 8);
    for (int i = 0; i < 8; i++)
        wr32be(out + 4 * i, s->h[i]);
}

void sha256(const void *data, size_t n, uint8_t out[32])
{
    sha256_t s;
    sha256_init(&s);
    sha256_update(&s, data, n);
    sha256_final(&s, out);
}

void hmac_sha256(const uint8_t *key, size_t klen, const void *msg, size_t n, uint8_t out[32])
{
    uint8_t k[64], pad[64], inner[32];
    cmemset(k, 0, 64);
    if (klen > 64)
        sha256(key, klen, k);
    else
        cmemcpy(k, key, klen);
    sha256_t s;
    for (int i = 0; i < 64; i++)
        pad[i] = k[i] ^ 0x36;
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    sha256_update(&s, msg, n);
    sha256_final(&s, inner);
    for (int i = 0; i < 64; i++)
        pad[i] = k[i] ^ 0x5c;
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    sha256_update(&s, inner, 32);
    sha256_final(&s, out);
}

void hkdf_extract(const uint8_t *salt, size_t slen, const uint8_t *ikm, size_t ilen, uint8_t prk[32])
{
    uint8_t zero[32] = { 0 };
    if (!salt || !slen) {
        salt = zero;
        slen = 32;
    }
    hmac_sha256(salt, slen, ikm, ilen, prk);
}

void hkdf_expand(const uint8_t prk[32], const uint8_t *info, size_t ilen, uint8_t *out, size_t n)
{
    uint8_t t[32], buf[32 + 256 + 1];
    size_t tlen = 0;
    for (uint8_t i = 1; n; i++) {
        size_t m = 0;
        cmemcpy(buf, t, tlen);
        m += tlen;
        if (ilen > 256)
            ilen = 256;
        cmemcpy(buf + m, info, ilen);
        m += ilen;
        buf[m++] = i;
        hmac_sha256(prk, 32, buf, m, t);
        tlen = 32;
        size_t take = n < 32 ? n : 32;
        cmemcpy(out, t, take);
        out += take;
        n -= take;
    }
}

/* ---- X25519 (RFC 7748), with 16 limbs of 16 bits ------------------------------------ */

typedef int64_t gf[16];

static void car(gf o)
{
    for (int i = 0; i < 16; i++) {
        o[i] += (int64_t)1 << 16;
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}

static void sel(gf p, gf q, int b)
{
    int64_t c = ~(b - 1);
    for (int i = 0; i < 16; i++) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

static void pack(uint8_t *o, const gf n)
{
    gf m, t;
    for (int i = 0; i < 16; i++)
        t[i] = n[i];
    car(t);
    car(t);
    car(t);
    for (int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        sel(t, m, 1 - b);
    }
    for (int i = 0; i < 16; i++) {
        o[2 * i] = t[i] & 0xff;
        o[2 * i + 1] = t[i] >> 8;
    }
}

static void unpack(gf o, const uint8_t *n)
{
    for (int i = 0; i < 16; i++)
        o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    o[15] &= 0x7fff;
}

static void fadd(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
static void fsub(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }

static void fmul(gf o, const gf a, const gf b)
{
    int64_t t[31];
    for (int i = 0; i < 31; i++)
        t[i] = 0;
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < 16; j++)
            t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; i++)
        t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; i++)
        o[i] = t[i];
    car(o);
    car(o);
}

static void finv(gf o, const gf i)
{
    gf c;
    for (int a = 0; a < 16; a++)
        c[a] = i[a];
    for (int a = 253; a >= 0; a--) {
        fmul(c, c, c);
        if (a != 2 && a != 4)
            fmul(c, c, i);
    }
    for (int a = 0; a < 16; a++)
        o[a] = c[a];
}

void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32])
{
    static const gf a24 = { 0xDB41, 1 };
    uint8_t z[32];
    gf x, a, b, c, d, e, f;
    for (int i = 0; i < 32; i++)
        z[i] = scalar[i];
    z[31] = (z[31] & 127) | 64;
    z[0] &= 248;
    unpack(x, point);
    for (int i = 0; i < 16; i++) {
        b[i] = x[i];
        d[i] = a[i] = c[i] = 0;
    }
    a[0] = d[0] = 1;
    for (int i = 254; i >= 0; i--) {
        int r = (z[i >> 3] >> (i & 7)) & 1;
        sel(a, b, r);
        sel(c, d, r);
        fadd(e, a, c);
        fsub(a, a, c);
        fadd(c, b, d);
        fsub(b, b, d);
        fmul(d, e, e);
        fmul(f, a, a);
        fmul(a, c, a);
        fmul(c, b, e);
        fadd(e, a, c);
        fsub(a, a, c);
        fmul(b, a, a);
        fsub(c, d, f);
        fmul(a, c, a24);
        fadd(a, a, d);
        fmul(c, c, a);
        fmul(a, d, f);
        fmul(d, b, x);
        fmul(b, e, e);
        sel(a, b, r);
        sel(c, d, r);
    }
    finv(c, c);
    fmul(a, a, c);
    pack(out, a);
}

void x25519_base(uint8_t out[32], const uint8_t scalar[32])
{
    static const uint8_t nine[32] = { 9 };
    x25519(out, scalar, nine);
}

/* ---- ChaCha20 and Poly1305 (RFC 8439) -------------------------------------------------- */

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define QR(a, b, c, d) (a += b, d ^= a, d = ROL(d, 16), c += d, b ^= c, b = ROL(b, 12), \
                        a += b, d ^= a, d = ROL(d, 8), c += d, b ^= c, b = ROL(b, 7))

static void chacha_block(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t out[64])
{
    uint32_t s[16], x[16];
    s[0] = 0x61707865; s[1] = 0x3320646e; s[2] = 0x79622d32; s[3] = 0x6b206574;
    for (int i = 0; i < 8; i++)
        s[4 + i] = rd32le(key + 4 * i);
    s[12] = counter;
    for (int i = 0; i < 3; i++)
        s[13 + i] = rd32le(nonce + 4 * i);
    for (int i = 0; i < 16; i++)
        x[i] = s[i];
    for (int i = 0; i < 10; i++) {
        QR(x[0], x[4], x[8], x[12]); QR(x[1], x[5], x[9], x[13]);
        QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
        QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]);
        QR(x[2], x[7], x[8], x[13]); QR(x[3], x[4], x[9], x[14]);
    }
    for (int i = 0; i < 16; i++)
        wr32le(out + 4 * i, x[i] + s[i]);
}

static void chacha_xor(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], const uint8_t *in,
                       uint8_t *out, size_t n)
{
    uint8_t ks[64];
    for (size_t off = 0; off < n; off += 64, counter++) {
        chacha_block(key, counter, nonce, ks);
        size_t m = n - off < 64 ? n - off : 64;
        for (size_t i = 0; i < m; i++)
            out[off + i] = in[off + i] ^ ks[i];
    }
}

/* Poly1305 with five 26-bit limbs */
typedef struct { uint32_t r[5], h[5], pad[4]; } poly_t;

static void poly_init(poly_t *p, const uint8_t key[32])
{
    p->r[0] = rd32le(key) & 0x3ffffff;
    p->r[1] = (rd32le(key + 3) >> 2) & 0x3ffff03;
    p->r[2] = (rd32le(key + 6) >> 4) & 0x3ffc0ff;
    p->r[3] = (rd32le(key + 9) >> 6) & 0x3f03fff;
    p->r[4] = (rd32le(key + 12) >> 8) & 0x00fffff;
    for (int i = 0; i < 5; i++)
        p->h[i] = 0;
    for (int i = 0; i < 4; i++)
        p->pad[i] = rd32le(key + 16 + 4 * i);
}

/* one 16-byte block (or the last, shorter one, padded with 1 then zeros) */
static void poly_block(poly_t *p, const uint8_t *m, size_t n, bool full)
{
    uint8_t b[17] = { 0 };
    cmemcpy(b, m, n);
    uint32_t hibit = full ? (1u << 24) : 0;
    if (!full)
        b[n] = 1;
    uint32_t r0 = p->r[0], r1 = p->r[1], r2 = p->r[2], r3 = p->r[3], r4 = p->r[4];
    uint32_t s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;
    uint32_t h0 = p->h[0], h1 = p->h[1], h2 = p->h[2], h3 = p->h[3], h4 = p->h[4];
    h0 += rd32le(b) & 0x3ffffff;
    h1 += (rd32le(b + 3) >> 2) & 0x3ffffff;
    h2 += (rd32le(b + 6) >> 4) & 0x3ffffff;
    h3 += (rd32le(b + 9) >> 6) & 0x3ffffff;
    h4 += (rd32le(b + 12) >> 8) | hibit;
    uint64_t d0 = (uint64_t)h0 * r0 + (uint64_t)h1 * s4 + (uint64_t)h2 * s3 + (uint64_t)h3 * s2 + (uint64_t)h4 * s1;
    uint64_t d1 = (uint64_t)h0 * r1 + (uint64_t)h1 * r0 + (uint64_t)h2 * s4 + (uint64_t)h3 * s3 + (uint64_t)h4 * s2;
    uint64_t d2 = (uint64_t)h0 * r2 + (uint64_t)h1 * r1 + (uint64_t)h2 * r0 + (uint64_t)h3 * s4 + (uint64_t)h4 * s3;
    uint64_t d3 = (uint64_t)h0 * r3 + (uint64_t)h1 * r2 + (uint64_t)h2 * r1 + (uint64_t)h3 * r0 + (uint64_t)h4 * s4;
    uint64_t d4 = (uint64_t)h0 * r4 + (uint64_t)h1 * r3 + (uint64_t)h2 * r2 + (uint64_t)h3 * r1 + (uint64_t)h4 * r0;
    uint32_t c = (uint32_t)(d0 >> 26); h0 = (uint32_t)d0 & 0x3ffffff;
    d1 += c; c = (uint32_t)(d1 >> 26); h1 = (uint32_t)d1 & 0x3ffffff;
    d2 += c; c = (uint32_t)(d2 >> 26); h2 = (uint32_t)d2 & 0x3ffffff;
    d3 += c; c = (uint32_t)(d3 >> 26); h3 = (uint32_t)d3 & 0x3ffffff;
    d4 += c; c = (uint32_t)(d4 >> 26); h4 = (uint32_t)d4 & 0x3ffffff;
    h0 += c * 5; c = h0 >> 26; h0 &= 0x3ffffff;
    h1 += c;
    p->h[0] = h0; p->h[1] = h1; p->h[2] = h2; p->h[3] = h3; p->h[4] = h4;
}

static void poly_update(poly_t *p, const uint8_t *m, size_t n)       /* padded to 16 bytes (AEAD style) */
{
    while (n >= 16) {
        poly_block(p, m, 16, true);
        m += 16;
        n -= 16;
    }
    if (n) {
        uint8_t b[16] = { 0 };
        cmemcpy(b, m, n);
        poly_block(p, b, 16, true);
    }
}

static void poly_finish(poly_t *p, uint8_t tag[16])
{
    uint32_t h0 = p->h[0], h1 = p->h[1], h2 = p->h[2], h3 = p->h[3], h4 = p->h[4], c;
    c = h1 >> 26; h1 &= 0x3ffffff;
    h2 += c; c = h2 >> 26; h2 &= 0x3ffffff;
    h3 += c; c = h3 >> 26; h3 &= 0x3ffffff;
    h4 += c; c = h4 >> 26; h4 &= 0x3ffffff;
    h0 += c * 5; c = h0 >> 26; h0 &= 0x3ffffff;
    h1 += c;
    uint32_t g0 = h0 + 5; c = g0 >> 26; g0 &= 0x3ffffff;
    uint32_t g1 = h1 + c; c = g1 >> 26; g1 &= 0x3ffffff;
    uint32_t g2 = h2 + c; c = g2 >> 26; g2 &= 0x3ffffff;
    uint32_t g3 = h3 + c; c = g3 >> 26; g3 &= 0x3ffffff;
    uint32_t g4 = h4 + c - (1u << 26);
    uint32_t mask = (g4 >> 31) - 1;                  /* all ones if h >= p */
    h0 = (h0 & ~mask) | (g0 & mask);
    h1 = (h1 & ~mask) | (g1 & mask);
    h2 = (h2 & ~mask) | (g2 & mask);
    h3 = (h3 & ~mask) | (g3 & mask);
    h4 = (h4 & ~mask) | (g4 & mask);
    h0 = (h0 | (h1 << 26));
    h1 = ((h1 >> 6) | (h2 << 20));
    h2 = ((h2 >> 12) | (h3 << 14));
    h3 = ((h3 >> 18) | (h4 << 8));
    uint64_t f = (uint64_t)h0 + p->pad[0]; h0 = (uint32_t)f;
    f = (uint64_t)h1 + p->pad[1] + (f >> 32); h1 = (uint32_t)f;
    f = (uint64_t)h2 + p->pad[2] + (f >> 32); h2 = (uint32_t)f;
    f = (uint64_t)h3 + p->pad[3] + (f >> 32); h3 = (uint32_t)f;
    wr32le(tag, h0); wr32le(tag + 4, h1); wr32le(tag + 8, h2); wr32le(tag + 12, h3);
}

static void chacha_tag(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t alen,
                       const uint8_t *ct, size_t n, uint8_t tag[16])
{
    uint8_t otk[64], lens[16];
    chacha_block(key, 0, nonce, otk);
    poly_t p;
    poly_init(&p, otk);
    poly_update(&p, aad, alen);
    poly_update(&p, ct, n);
    for (int i = 0; i < 8; i++) {
        lens[i] = (uint64_t)alen >> (8 * i);
        lens[8 + i] = (uint64_t)n >> (8 * i);
    }
    poly_update(&p, lens, 16);
    poly_finish(&p, tag);
}

void chacha20poly1305_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t alen,
                           const uint8_t *in, size_t n, uint8_t *out)
{
    chacha_xor(key, 1, nonce, in, out, n);
    chacha_tag(key, nonce, aad, alen, out, n, out + n);
}

static bool same16(const uint8_t *a, const uint8_t *b)
{
    uint8_t d = 0;
    for (int i = 0; i < 16; i++)
        d |= a[i] ^ b[i];
    return d == 0;
}

bool chacha20poly1305_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t alen,
                           const uint8_t *in, size_t n, uint8_t *out)
{
    if (n < 16)
        return false;
    uint8_t tag[16];
    chacha_tag(key, nonce, aad, alen, in, n - 16, tag);
    if (!same16(tag, in + n - 16))
        return false;
    chacha_xor(key, 1, nonce, in, out, n - 16);
    return true;
}

/* ---- AES-128 and GCM ---------------------------------------------------------------------- */

static uint8_t sbox[256];
static bool sbox_ready;

static uint8_t xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x >> 7) * 0x1b)); }

static void make_sbox(void)
{
    /* the multiplicative inverse in GF(2^8), then the affine map */
    uint8_t p = 1, q = 1;
    do {
        p = p ^ (uint8_t)(p << 1) ^ (p & 0x80 ? 0x1b : 0);            /* p * 3 */
        q ^= q << 1;                                                    /* q / 3 */
        q ^= q << 2;
        q ^= q << 4;
        if (q & 0x80)
            q ^= 0x09;
        uint8_t x = q ^ (uint8_t)(q << 1 | q >> 7) ^ (uint8_t)(q << 2 | q >> 6) ^ (uint8_t)(q << 3 | q >> 5) ^
                    (uint8_t)(q << 4 | q >> 4);
        sbox[p] = x ^ 0x63;
    } while (p != 1);
    sbox[0] = 0x63;
    sbox_ready = true;
}

static void aes_expand(const uint8_t key[16], uint8_t rk[176])
{
    if (!sbox_ready)
        make_sbox();
    cmemcpy(rk, key, 16);
    uint8_t rcon = 1;
    for (int i = 16; i < 176; i += 4) {
        uint8_t t[4] = { rk[i - 4], rk[i - 3], rk[i - 2], rk[i - 1] };
        if (i % 16 == 0) {
            uint8_t u = t[0];
            t[0] = sbox[t[1]] ^ rcon;
            t[1] = sbox[t[2]];
            t[2] = sbox[t[3]];
            t[3] = sbox[u];
            rcon = xtime(rcon);
        }
        for (int k = 0; k < 4; k++)
            rk[i + k] = rk[i - 16 + k] ^ t[k];
    }
}

static void aes_encrypt(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16];
    for (int i = 0; i < 16; i++)
        s[i] = in[i] ^ rk[i];
    for (int round = 1; round <= 10; round++) {
        uint8_t t[16];
        for (int i = 0; i < 16; i++)                    /* SubBytes and ShiftRows */
            t[i] = sbox[s[(i + 4 * (i % 4)) % 16]];
        if (round < 10)
            for (int c = 0; c < 4; c++) {               /* MixColumns */
                uint8_t *col = t + 4 * c, a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                uint8_t all = a0 ^ a1 ^ a2 ^ a3;
                col[0] ^= all ^ xtime(a0 ^ a1);
                col[1] ^= all ^ xtime(a1 ^ a2);
                col[2] ^= all ^ xtime(a2 ^ a3);
                col[3] ^= all ^ xtime(a3 ^ a0);
            }
        for (int i = 0; i < 16; i++)
            s[i] = t[i] ^ rk[16 * round + i];
    }
    cmemcpy(out, s, 16);
}

/* multiplication in GF(2^128), bit by bit */
static void gmul(uint8_t x[16], const uint8_t h[16])
{
    uint8_t z[16] = { 0 }, v[16];
    cmemcpy(v, h, 16);
    for (int i = 0; i < 128; i++) {
        if (x[i / 8] & (0x80 >> (i % 8)))
            for (int k = 0; k < 16; k++)
                z[k] ^= v[k];
        bool lsb = v[15] & 1;
        for (int k = 15; k > 0; k--)
            v[k] = (uint8_t)(v[k] >> 1 | v[k - 1] << 7);
        v[0] >>= 1;
        if (lsb)
            v[0] ^= 0xe1;
    }
    cmemcpy(x, z, 16);
}

static void ghash_update(uint8_t y[16], const uint8_t h[16], const uint8_t *d, size_t n)
{
    while (n) {
        size_t m = n < 16 ? n : 16;
        for (size_t i = 0; i < m; i++)
            y[i] ^= d[i];
        gmul(y, h);
        d += m;
        n -= m;
    }
}

static void gcm(const uint8_t key[16], const uint8_t nonce[12], const uint8_t *aad, size_t alen, const uint8_t *in,
                uint8_t *out, size_t n, bool encrypting, uint8_t tag[16])
{
    uint8_t rk[176], h[16] = { 0 }, ctr[16], ks[16], y[16] = { 0 };
    aes_expand(key, rk);
    aes_encrypt(rk, h, h);
    cmemcpy(ctr, nonce, 12);
    wr32be(ctr + 12, 1);
    uint8_t j0[16];
    cmemcpy(j0, ctr, 16);
    ghash_update(y, h, aad, alen);
    if (!encrypting)
        ghash_update(y, h, in, n);
    for (size_t off = 0; off < n; off += 16) {
        wr32be(ctr + 12, rd32be(ctr + 12) + 1);
        aes_encrypt(rk, ctr, ks);
        size_t m = n - off < 16 ? n - off : 16;
        for (size_t i = 0; i < m; i++)
            out[off + i] = in[off + i] ^ ks[i];
    }
    if (encrypting)
        ghash_update(y, h, out, n);
    uint8_t lens[16];
    uint64_t abits = (uint64_t)alen * 8, cbits = (uint64_t)n * 8;
    for (int i = 0; i < 8; i++) {
        lens[i] = abits >> (56 - 8 * i);
        lens[8 + i] = cbits >> (56 - 8 * i);
    }
    ghash_update(y, h, lens, 16);
    aes_encrypt(rk, j0, ks);
    for (int i = 0; i < 16; i++)
        tag[i] = y[i] ^ ks[i];
}

void aes128gcm_seal(const uint8_t key[16], const uint8_t nonce[12], const uint8_t *aad, size_t alen,
                    const uint8_t *in, size_t n, uint8_t *out)
{
    gcm(key, nonce, aad, alen, in, out, n, true, out + n);
}

bool aes128gcm_open(const uint8_t key[16], const uint8_t nonce[12], const uint8_t *aad, size_t alen,
                    const uint8_t *in, size_t n, uint8_t *out)
{
    if (n < 16)
        return false;
    /* check the tag before using the plaintext: decrypt into out, compare, wipe on failure */
    uint8_t tag[16];
    gcm(key, nonce, aad, alen, in, out, n - 16, false, tag);
    if (!same16(tag, in + n - 16)) {
        cmemset(out, 0, n - 16);
        return false;
    }
    return true;
}
