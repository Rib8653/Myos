/* RibOS SDK: system call wrappers, a small C library and drawing helpers. */
#include "ribos.h"

extern const uint8_t font8x16[256][16];

long syscall6(long nr, long a, long b, long c, long d, long e, long f)
{
    register long x8 __asm__("x8") = nr;
    register long x0 __asm__("x0") = a;
    register long x1 __asm__("x1") = b;
    register long x2 __asm__("x2") = c;
    register long x3 __asm__("x3") = d;
    register long x4 __asm__("x4") = e;
    register long x5 __asm__("x5") = f;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}

void exit(int code)
{
    syscall1(SYS_EXIT, code);
    for (;;)
        ;
}

int write(int fd, const void *buf, int len) { return (int)syscall3(SYS_WRITE, fd, buf, len); }
int read(int fd, void *buf, int max) { return (int)syscall3(SYS_READ, fd, buf, max); }
unsigned time_ms(void) { return (unsigned)syscall0(SYS_TIME_MS); }
void sleep_ms(unsigned ms) { syscall1(SYS_SLEEP, ms); }
void local_time(ribos_time_t *t) { syscall1(SYS_LOCALTIME, t); }
unsigned random32(void) { return (unsigned)syscall0(SYS_RANDOM); }
void *sbrk(long bytes) { return (void *)syscall1(SYS_SBRK, bytes); }

long file_read(const char *path, void *buf, long max) { return syscall3(SYS_FILE_READ, path, buf, max); }
int file_write(const char *path, const void *buf, long len) { return (int)syscall3(SYS_FILE_WRITE, path, buf, len); }
long file_size(const char *path) { return syscall1(SYS_FILE_SIZE, path); }
int file_delete(const char *path) { return (int)syscall1(SYS_FILE_DELETE, path); }
long list_dir(const char *path, char *buf, long max) { return syscall3(SYS_LIST_DIR, path, buf, max); }
void message_box(const char *title, const char *text) { syscall2(SYS_MESSAGE, title, text); }
int run(const char *program, const char *argument) { return (int)syscall2(SYS_RUN, program, argument); }

/* ---- strings ------------------------------------------------------------------ */

void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *dp = d;
    const uint8_t *sp = s;
    while (n--)
        *dp++ = *sp++;
    return d;
}

void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *dp = d;
    const uint8_t *sp = s;
    if (dp < sp)
        while (n--)
            *dp++ = *sp++;
    else
        while (n--)
            dp[n] = sp[n];
    return d;
}

void *memset(void *d, int c, size_t n)
{
    uint8_t *p = d;
    while (n--)
        *p++ = (uint8_t)c;
    return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *x = a, *y = b;
    for (; n; n--, x++, y++)
        if (*x != *y)
            return *x - *y;
    return 0;
}

size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (uint8_t)*a - (uint8_t)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++)
        if (*a != *b || !*a)
            return (uint8_t)*a - (uint8_t)*b;
    return 0;
}

char *strcpy(char *d, const char *s) { return memcpy(d, s, strlen(s) + 1); }

char *strncpy(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; i++)
        d[i] = s[i];
    for (; i < n; i++)
        d[i] = 0;
    return d;
}

char *strcat(char *d, const char *s)
{
    strcpy(d + strlen(d), s);
    return d;
}

char *strchr(const char *s, int c)
{
    for (; *s; s++)
        if (*s == (char)c)
            return (char *)s;
    return c ? NULL : (char *)s;
}

char *strrchr(const char *s, int c)
{
    const char *last = NULL;
    for (; *s; s++)
        if (*s == (char)c)
            last = s;
    return (char *)(c ? last : s);
}

int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return (c | 32) >= 'a' && (c | 32) <= 'z'; }
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
int tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int abs(int v) { return v < 0 ? -v : v; }

int atoi(const char *s)
{
    while (isspace(*s))
        s++;
    int sign = 1, v = 0;
    if (*s == '-' || *s == '+')
        sign = *s++ == '-' ? -1 : 1;
    while (isdigit(*s))
        v = v * 10 + (*s++ - '0');
    return sign * v;
}

/* ---- printf --------------------------------------------------------------------- */

typedef struct { char *buf; size_t n, len; } out_t;

static void out(out_t *o, char c)
{
    if (o->len + 1 < o->n)
        o->buf[o->len] = c;
    o->len++;
}

static void out_num(out_t *o, unsigned long long v, int base, bool upper, bool neg, int width, bool zero, bool left)
{
    char tmp[24];
    int n = 0;
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    do {
        tmp[n++] = digits[v % base];
        v /= base;
    } while (v);
    int len = n + (neg ? 1 : 0);
    if (!left && !zero)
        for (; width > len; width--)
            out(o, ' ');
    if (neg)
        out(o, '-');
    if (!left && zero)
        for (; width > len; width--)
            out(o, '0');
    while (n)
        out(o, tmp[--n]);
    if (left)
        for (; width > len; width--)
            out(o, ' ');
}

int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    out_t o = { buf, n, 0 };
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            out(&o, *fmt);
            continue;
        }
        fmt++;
        bool left = false, zero = false;
        for (;; fmt++) {
            if (*fmt == '-') left = true;
            else if (*fmt == '0') zero = true;
            else break;
        }
        int width = 0, prec = -1, longs = 0;
        if (*fmt == '*') {
            width = va_arg(ap, int);
            fmt++;
        }
        while (isdigit(*fmt))
            width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            while (isdigit(*fmt))
                prec = prec * 10 + (*fmt++ - '0');
        }
        while (*fmt == 'l') {
            longs++;
            fmt++;
        }
        if (*fmt == 'z')
            longs = 1, fmt++;
        switch (*fmt) {
        case 'd':
        case 'i': {
            long long v = longs ? va_arg(ap, long long) : va_arg(ap, int);
            out_num(&o, v < 0 ? -(unsigned long long)v : (unsigned long long)v, 10, false, v < 0, width, zero, left);
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            unsigned long long v = longs ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned);
            out_num(&o, v, *fmt == 'u' ? 10 : 16, *fmt == 'X', false, width, zero, left);
            break;
        }
        case 'p':
            out(&o, '0');
            out(&o, 'x');
            out_num(&o, (uintptr_t)va_arg(ap, void *), 16, false, false, 0, false, false);
            break;
        case 'c':
            out(&o, (char)va_arg(ap, int));
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s)
                s = "(null)";
            int len = strlen(s);
            if (prec >= 0 && prec < len)
                len = prec;
            if (!left)
                for (int i = len; i < width; i++)
                    out(&o, ' ');
            for (int i = 0; i < len; i++)
                out(&o, s[i]);
            if (left)
                for (int i = len; i < width; i++)
                    out(&o, ' ');
            break;
        }
        case 'f': {
            double v = va_arg(ap, double);
            if (prec < 0)
                prec = 6;
            bool neg = v < 0;
            if (neg)
                v = -v;
            double round = 0.5;
            for (int i = 0; i < prec; i++)
                round /= 10;
            v += round;
            unsigned long long ip = (unsigned long long)v;
            double frac = v - (double)ip;
            out_num(&o, ip, 10, false, neg, width > prec ? width - prec - (prec ? 1 : 0) : 0, zero, false);
            if (prec)
                out(&o, '.');
            for (int i = 0; i < prec; i++) {
                frac *= 10;
                int d = (int)frac;
                out(&o, '0' + d);
                frac -= d;
            }
            break;
        }
        case '%':
            out(&o, '%');
            break;
        default:
            out(&o, '%');
            out(&o, *fmt);
            break;
        }
    }
    if (o.n)
        o.buf[o.len < o.n ? o.len : o.n - 1] = 0;
    return (int)o.len;
}

int snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

int printf(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    write(1, buf, r < (int)sizeof buf ? r : (int)sizeof buf - 1);
    return r;
}

int puts(const char *s)
{
    write(1, s, strlen(s));
    write(1, "\n", 1);
    return 0;
}

int putchar(int c)
{
    char ch = (char)c;
    write(1, &ch, 1);
    return c;
}

char *read_line(char *buf, int max)
{
    int n = read(0, buf, max - 1);
    if (n <= 0)
        return NULL;
    buf[n] = 0;
    if (n && buf[n - 1] == '\n')
        buf[n - 1] = 0;
    return buf;
}

/* ---- memory: a first-fit list of blocks on top of sbrk -------------------------- */

typedef struct block {
    size_t size;                    /* bytes after the header */
    struct block *next;
    int free;
    int pad;
} block_t;

static block_t *heap;

void *malloc(size_t n)
{
    n = (n + 15) & ~(size_t)15;
    block_t *last = NULL;
    for (block_t *b = heap; b; last = b, b = b->next) {
        if (!b->free || b->size < n)
            continue;
        if (b->size >= n + sizeof(block_t) + 32) {     /* split */
            block_t *rest = (block_t *)((uint8_t *)(b + 1) + n);
            rest->size = b->size - n - sizeof(block_t);
            rest->next = b->next;
            rest->free = 1;
            b->next = rest;
            b->size = n;
        }
        b->free = 0;
        return b + 1;
    }
    block_t *b = sbrk(sizeof(block_t) + n);
    if (b == (void *)-1)
        return NULL;
    b->size = n;
    b->next = NULL;
    b->free = 0;
    if (last)
        last->next = b;
    else
        heap = b;
    return b + 1;
}

void free(void *p)
{
    if (!p)
        return;
    block_t *b = (block_t *)p - 1;
    b->free = 1;
    for (b = heap; b; b = b->next)              /* join neighbours */
        while (b->free && b->next && b->next->free &&
               (uint8_t *)(b + 1) + b->size == (uint8_t *)b->next) {
            b->size += sizeof(block_t) + b->next->size;
            b->next = b->next->next;
        }
}

void *calloc(size_t count, size_t n)
{
    void *p = malloc(count * n);
    if (p)
        memset(p, 0, count * n);
    return p;
}

void *realloc(void *p, size_t n)
{
    if (!p)
        return malloc(n);
    block_t *b = (block_t *)p - 1;
    if (b->size >= n)
        return p;
    void *q = malloc(n);
    if (q) {
        memcpy(q, p, b->size);
        free(p);
    }
    return q;
}

/* ---- windows ----------------------------------------------------------------------- */

window *window_open(const char *title, int width, int height)
{
    window *w = calloc(1, sizeof *w);
    if (!w)
        return NULL;
    w->pixels = malloc((size_t)width * height * 4);
    if (!w->pixels) {
        free(w);
        return NULL;
    }
    w->width = width;
    w->height = height;
    for (int i = 0; i < width * height; i++)
        w->pixels[i] = WHITE;
    w->id = (int)syscall4(SYS_WIN_CREATE, title, width, height, 0);
    if (w->id < 0) {
        free(w->pixels);
        free(w);
        return NULL;
    }
    window_show(w);
    return w;
}

void window_show(window *w) { syscall3(SYS_WIN_UPDATE, w->id, w->pixels, w->width); }
void window_title(window *w, const char *title) { syscall2(SYS_WIN_TITLE, w->id, title); }

void window_close(window *w)
{
    syscall1(SYS_WIN_CLOSE, w->id);
    free(w->pixels);
    free(w);
}

int wait_event(ribos_event_t *e, int timeout_ms) { return (int)syscall2(SYS_WAIT_EVENT, e, timeout_ms); }
int poll_event(ribos_event_t *e) { return (int)syscall1(SYS_POLL_EVENT, e); }

/* ---- drawing ---------------------------------------------------------------------- */

void put_pixel(window *w, int x, int y, uint32_t c)
{
    if (x >= 0 && y >= 0 && x < w->width && y < w->height)
        w->pixels[y * w->width + x] = c;
}

void fill_rect(window *w, int x, int y, int width, int height, uint32_t c)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + width > w->width ? w->width : x + width, y1 = y + height > w->height ? w->height : y + height;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++)
            w->pixels[j * w->width + i] = c;
}

void draw_rect(window *w, int x, int y, int width, int height, uint32_t c)
{
    fill_rect(w, x, y, width, 1, c);
    fill_rect(w, x, y + height - 1, width, 1, c);
    fill_rect(w, x, y, 1, height, c);
    fill_rect(w, x + width - 1, y, 1, height, c);
}

void draw_line(window *w, int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        put_pixel(w, x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void fill_circle(window *w, int cx, int cy, int r, uint32_t c)
{
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r)
                put_pixel(w, cx + dx, cy + dy, c);
}

void draw_circle(window *w, int cx, int cy, int r, uint32_t c)
{
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        put_pixel(w, cx + x, cy + y, c); put_pixel(w, cx - x, cy + y, c);
        put_pixel(w, cx + x, cy - y, c); put_pixel(w, cx - x, cy - y, c);
        put_pixel(w, cx + y, cy + x, c); put_pixel(w, cx - y, cy + x, c);
        put_pixel(w, cx + y, cy - x, c); put_pixel(w, cx - y, cy - x, c);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

int draw_text(window *w, int x, int y, const char *s, uint32_t c)
{
    int start = x;
    for (; *s; s++, x += 8) {
        const uint8_t *g = font8x16[(uint8_t)*s];
        for (int row = 0; row < 16; row++)
            for (int col = 0; col < 8; col++)
                if (g[row] & (0x80 >> col))
                    put_pixel(w, x + col, y + row, c);
    }
    return x - start;
}

int text_width(const char *s) { return (int)strlen(s) * 8; }
