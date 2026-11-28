/* RibOS - helpers linked into each of RibOS's Windows DLLs: strings, UTF-16
 * and a printf engine (the Microsoft flavour: %I64d, %S, %ls ...). */
#include "w32.h"

void *w_memcpy(void *d, const void *s, size_t n)
{
    char *a = d;
    const char *b = s;
    while (n--)
        *a++ = *b++;
    return d;
}

void *w_memset(void *d, int c, size_t n)
{
    char *a = d;
    while (n--)
        *a++ = (char)c;
    return d;
}

int w_strlen(const char *s)
{
    int n = 0;
    while (s && s[n])
        n++;
    return n;
}

int w_wcslen(const WCHAR *s)
{
    int n = 0;
    while (s && s[n])
        n++;
    return n;
}

char *w_strncpy0(char *d, const char *s, size_t n)
{
    size_t i = 0;
    if (!n)
        return d;
    for (; s && s[i] && i + 1 < n; i++)
        d[i] = s[i];
    d[i] = 0;
    return d;
}

int w_toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
int w_tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int w_stricmp(const char *a, const char *b)
{
    while (*a && w_tolower((unsigned char)*a) == w_tolower((unsigned char)*b))
        a++, b++;
    return w_tolower((unsigned char)*a) - w_tolower((unsigned char)*b);
}

int w_to_utf8(const WCHAR *s, int n, char *out, int max)
{
    int o = 0;
    if (n < 0)
        n = w_wcslen(s);
    for (int i = 0; i < n; i++) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) {
            c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00);
            i++;
        }
        char b[4];
        int k;
        if (c < 0x80) b[0] = (char)c, k = 1;
        else if (c < 0x800) b[0] = (char)(0xC0 | (c >> 6)), b[1] = (char)(0x80 | (c & 63)), k = 2;
        else if (c < 0x10000) b[0] = (char)(0xE0 | (c >> 12)), b[1] = (char)(0x80 | ((c >> 6) & 63)),
                              b[2] = (char)(0x80 | (c & 63)), k = 3;
        else b[0] = (char)(0xF0 | (c >> 18)), b[1] = (char)(0x80 | ((c >> 12) & 63)),
             b[2] = (char)(0x80 | ((c >> 6) & 63)), b[3] = (char)(0x80 | (c & 63)), k = 4;
        if (out && o + k >= max)
            break;
        for (int j = 0; j < k; j++)
            if (out)
                out[o + j] = b[j];
        o += k;
    }
    if (out && max > 0)
        out[o < max ? o : max - 1] = 0;
    return o;
}

int w_from_utf8(const char *s, int n, WCHAR *out, int max)
{
    int o = 0;
    if (n < 0)
        n = w_strlen(s);
    for (int i = 0; i < n;) {
        uint32_t c = (unsigned char)s[i++];
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (more)
            c &= (0x3F >> more);
        for (; more && i < n && ((unsigned char)s[i] & 0xC0) == 0x80; more--)
            c = (c << 6) | ((unsigned char)s[i++] & 63);
        if (c >= 0x10000) {
            if (out && o + 2 >= max)
                break;
            if (out) {
                out[o] = (WCHAR)(0xD800 + ((c - 0x10000) >> 10));
                out[o + 1] = (WCHAR)(0xDC00 + ((c - 0x10000) & 0x3FF));
            }
            o += 2;
        } else {
            if (out && o + 1 >= max)
                break;
            if (out)
                out[o] = (WCHAR)c;
            o++;
        }
    }
    if (out && max > 0)
        out[o < max ? o : max - 1] = 0;
    return o;
}

/* ---- printf ------------------------------------------------------------------ */

static void pad(w_out_t out, void *ctx, char c, int n)
{
    char buf[16];
    for (int i = 0; i < 16; i++)
        buf[i] = c;
    while (n > 0) {
        int k = n > 16 ? 16 : n;
        out(ctx, buf, k);
        n -= k;
    }
}

/* a double as text: fixed (%f), exponent (%e) or shortest (%g) */
static int fmt_double(char *buf, double v, int prec, char kind, int alt)
{
    int n = 0;
    if (v != v) {
        buf[0] = 'n', buf[1] = 'a', buf[2] = 'n';
        return 3;
    }
    if (v < 0 || (v == 0 && 1 / v < 0)) {
        buf[n++] = '-';
        v = -v;
    }
    if (v > 1.7e308) {
        buf[n++] = 'i', buf[n++] = 'n', buf[n++] = 'f';
        return n;
    }
    if (prec < 0)
        prec = 6;
    if (prec > 30)
        prec = 30;
    int exp10 = 0;
    char k = kind | 32;
    if (k == 'g') {
        if (prec == 0)
            prec = 1;
        double t = v;
        int e = 0;
        if (t != 0) {
            while (t >= 10) t /= 10, e++;
            while (t < 1) t *= 10, e--;
        }
        if (e < -4 || e >= prec) {
            k = 'e';
            prec--;
        } else {
            k = 'f';
            prec = prec - 1 - e;
        }
        if (!alt) {                             /* %g drops trailing zeros */
            char tmp[64];
            int m = fmt_double(tmp, v, prec, k == 'e' ? (kind & 32 ? 'e' : 'E') : 'f', 0);
            int dot = -1, epos = m;
            for (int i = 0; i < m; i++) {
                if (tmp[i] == '.') dot = i;
                if (tmp[i] == 'e' || tmp[i] == 'E') { epos = i; break; }
            }
            int end = epos;
            if (dot >= 0) {
                while (end > dot + 1 && tmp[end - 1] == '0')
                    end--;
                if (end == dot + 1)
                    end = dot;
            }
            for (int i = 0; i < end; i++)
                buf[n++] = tmp[i];
            for (int i = epos; i < m; i++)
                buf[n++] = tmp[i];
            return n;
        }
    }
    if (k == 'e' && v != 0) {
        while (v >= 10) v /= 10, exp10++;
        while (v < 1) v *= 10, exp10--;
    }
    double r = 0.5;
    for (int i = 0; i < prec; i++)
        r /= 10;
    v += r;
    if (k == 'e' && v >= 10) {
        v /= 10;
        exp10++;
    }
    uint64_t ip = (uint64_t)v;
    double frac = v - (double)ip;
    char digits[24];
    int nd = 0;
    do {
        digits[nd++] = (char)('0' + ip % 10);
        ip /= 10;
    } while (ip && nd < 24);
    while (nd)
        buf[n++] = digits[--nd];
    if (prec || alt)
        buf[n++] = '.';
    for (int i = 0; i < prec; i++) {
        frac *= 10;
        int d = (int)frac;
        if (d > 9) d = 9;
        buf[n++] = (char)('0' + d);
        frac -= d;
    }
    if (k == 'e') {
        buf[n++] = (kind & 32) ? 'e' : 'E';
        buf[n++] = exp10 < 0 ? '-' : '+';
        int e = exp10 < 0 ? -exp10 : exp10;
        if (e >= 100)
            buf[n++] = (char)('0' + e / 100);
        buf[n++] = (char)('0' + (e / 10) % 10);
        buf[n++] = (char)('0' + e % 10);
    }
    return n;
}

int w_format(w_out_t out, void *ctx, const char *fmt, va_list ap, int wide_fmt)
{
    int total = 0;
#define EMIT(s, n) do { out(ctx, (s), (n)); total += (n); } while (0)
    while (*fmt) {
        const char *start = fmt;
        while (*fmt && *fmt != '%')
            fmt++;
        if (fmt > start)
            EMIT(start, (int)(fmt - start));
        if (!*fmt)
            break;
        fmt++;
        int left = 0, plus = 0, space = 0, zero = 0, alt = 0, width = -1, prec = -1;
        for (;; fmt++) {
            if (*fmt == '-') left = 1;
            else if (*fmt == '+') plus = 1;
            else if (*fmt == ' ') space = 1;
            else if (*fmt == '0') zero = 1;
            else if (*fmt == '#') alt = 1;
            else break;
        }
        if (*fmt == '*') {
            width = va_arg(ap, int);
            if (width < 0) left = 1, width = -width;
            fmt++;
        } else {
            for (width = 0; *fmt >= '0' && *fmt <= '9'; fmt++)
                width = width * 10 + (*fmt - '0');
        }
        if (*fmt == '.') {
            fmt++;
            if (*fmt == '*') {
                prec = va_arg(ap, int);
                fmt++;
            } else {
                for (prec = 0; *fmt >= '0' && *fmt <= '9'; fmt++)
                    prec = prec * 10 + (*fmt - '0');
            }
        }
        int size = 0;                       /* 1 h, 2 hh, 3 l, 4 ll/I64/j/z/t/I, 5 w (wide) */
        for (;;) {
            if (*fmt == 'h') { size = size == 1 ? 2 : 1; fmt++; }
            else if (*fmt == 'l') { size = size == 3 ? 4 : 3; fmt++; }
            else if (*fmt == 'L' || *fmt == 'q' || *fmt == 'j' || *fmt == 'z' || *fmt == 't') { size = 4; fmt++; }
            else if (*fmt == 'I' && fmt[1] == '6' && fmt[2] == '4') { size = 4; fmt += 3; }
            else if (*fmt == 'I' && fmt[1] == '3' && fmt[2] == '2') { size = 0; fmt += 3; }
            else if (*fmt == 'I') { size = 4; fmt++; }
            else if (*fmt == 'w') { size = 5; fmt++; }
            else break;
        }
        char c = *fmt ? *fmt++ : 0;
        char buf[96];
        int n = 0;
        const char *s = buf;
        char prefix[3] = { 0 };
        int npre = 0;
        switch (c) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'p': case 'b': {
            uint64_t v;
            int neg = 0;
            if (c == 'p') {
                v = (uint64_t)va_arg(ap, void *);
                if (prec < 0) prec = 16;
                c = 'X';
            } else if (c == 'd' || c == 'i') {
                int64_t sv = size == 4 ? va_arg(ap, long long) : size == 3 ? (long)va_arg(ap, long) : va_arg(ap, int);
                if (size == 1) sv = (short)sv;
                if (size == 2) sv = (signed char)sv;
                neg = sv < 0;
                v = neg ? (uint64_t)(-sv) : (uint64_t)sv;
            } else {
                v = size == 4 ? va_arg(ap, unsigned long long) : size == 3 ? (unsigned long)va_arg(ap, unsigned long)
                                                                           : va_arg(ap, unsigned int);
                if (size == 1) v = (unsigned short)v;
                if (size == 2) v = (unsigned char)v;
            }
            int base = (c == 'x' || c == 'X') ? 16 : c == 'o' ? 8 : c == 'b' ? 2 : 10;
            const char *dig = c == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            char tmp[70];
            int k = 0;
            while (v) {
                tmp[k++] = dig[v % base];
                v /= base;
            }
            if (prec < 0 && !k)
                tmp[k++] = '0';
            while (k < prec && k < 64)
                tmp[k++] = '0';
            if (neg) prefix[npre++] = '-';
            else if (plus && (c == 'd' || c == 'i')) prefix[npre++] = '+';
            else if (space && (c == 'd' || c == 'i')) prefix[npre++] = ' ';
            if (alt && base == 16 && k) prefix[npre++] = '0', prefix[npre++] = c;
            if (alt && base == 8) tmp[k++] = '0';
            while (k)
                buf[n++] = tmp[--k];
            if (prec >= 0)
                zero = 0;
            break;
        }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': {
            double v = va_arg(ap, double);
            n = fmt_double(buf, v, prec, c == 'a' ? 'e' : c == 'A' ? 'E' : c, alt);
            if (buf[0] == '-') {
                prefix[npre++] = '-';
                s = buf + 1;
                n--;
            } else if (plus) {
                prefix[npre++] = '+';
            } else if (space) {
                prefix[npre++] = ' ';
            }
            break;
        }
        case 'c': case 'C': {
            int wide = size == 3 || size == 5 || (c == 'C') != (wide_fmt && size != 1);
            int ch = va_arg(ap, int);
            if (wide) {
                WCHAR w = (WCHAR)ch;
                n = w_to_utf8(&w, 1, buf, sizeof buf);
            } else {
                buf[0] = (char)ch;
                n = 1;
            }
            break;
        }
        case 's': case 'S': case 'Z': {
            int wide = size == 3 || size == 5 || (size != 1 && ((c == 'S') != !!wide_fmt));
            void *p = va_arg(ap, void *);
            if (!p) {
                s = "(null)";
                n = 6;
            } else if (wide) {
                const WCHAR *ws = p;
                int len = 0;
                while (ws[len] && (prec < 0 || len < prec))
                    len++;
                /* convert in pieces */
                int w = 0;
                for (int i = 0; i < len; i += 32)
                    w += w_to_utf8(ws + i, len - i > 32 ? 32 : len - i, NULL, 0);
                if (!left && width > w) pad(out, ctx, ' ', width - w), total += width - w;
                for (int i = 0; i < len; i += 32) {
                    char tmp[32 * 3 + 1];
                    int m = w_to_utf8(ws + i, len - i > 32 ? 32 : len - i, tmp, sizeof tmp);
                    EMIT(tmp, m);
                }
                if (left && width > w) pad(out, ctx, ' ', width - w), total += width - w;
                continue;
            } else {
                s = p;
                n = 0;
                while (s[n] && (prec < 0 || n < prec))
                    n++;
            }
            break;
        }
        case 'n': {
            int *p = va_arg(ap, int *);
            if (p) *p = total;
            continue;
        }
        case '%':
            buf[0] = '%';
            n = 1;
            break;
        default:
            continue;
        }
        int len = n + npre;
        if (!left && !zero && width > len) pad(out, ctx, ' ', width - len), total += width - len;
        if (npre) EMIT(prefix, npre);
        if (!left && zero && width > len) pad(out, ctx, '0', width - len), total += width - len;
        if (n) EMIT(s, n);
        if (left && width > len) pad(out, ctx, ' ', width - len), total += width - len;
    }
    return total;
#undef EMIT
}

typedef struct { char *buf; size_t n, used; } sbuf_t;
static void sbuf_out(void *ctx, const char *s, int n)
{
    sbuf_t *b = ctx;
    for (int i = 0; i < n; i++, b->used++)
        if (b->n && b->used < b->n - 1)
            b->buf[b->used] = s[i];
}

int w_vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    sbuf_t b = { buf, n, 0 };
    int r = w_format(sbuf_out, &b, fmt, ap, 0);
    if (n)
        buf[b.used < n ? b.used : n - 1] = 0;
    return r;
}

int w_snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = w_vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
