/* RibOS - ws2_32.dll: Windows Sockets, as TCP client connections through
 * RibOS's own TCP/IP (SYS_SOCK_*) and its DNS resolver (SYS_DNS). Calls
 * that would wait (connect, recv, send on a full window, name lookups) wait
 * here, yielding, unless the socket is non-blocking (FIONBIO). */
#define WINSOCK_API __declspec(dllexport)
#include "w32.h"
#include <winsock2.h>

#define MAX_SOCKS 64
#define SOCK_BASE 0x200

typedef struct {
    bool used, nonblocking, connected, shut_send;
    int kernel;                         /* SYS_SOCK_* number, or -1 before connect */
    uint32_t peer_ip;                   /* host byte order */
    uint16_t peer_port;
    DWORD rcv_timeout;                  /* ms, 0: for ever */
} sock_t;

static sock_t socks[MAX_SOCKS];
static int started;
static volatile LONG lock;

EXPORT int WINAPI WSAGetLastError(void) { return (int)GetLastError(); }
EXPORT void WINAPI WSASetLastError(int e) { SetLastError((DWORD)e); }
static int fail(int e) { SetLastError((DWORD)e); return SOCKET_ERROR; }

static sock_t *S(SOCKET s)
{
    if (s < SOCK_BASE || s >= SOCK_BASE + MAX_SOCKS || !socks[s - SOCK_BASE].used)
        return NULL;
    return &socks[s - SOCK_BASE];
}

EXPORT u_short WINAPI htons(u_short v) { return (u_short)((v >> 8) | (v << 8)); }
EXPORT u_short WINAPI ntohs(u_short v) { return htons(v); }
EXPORT u_long WINAPI htonl(u_long v) { return __builtin_bswap32(v); }
EXPORT u_long WINAPI ntohl(u_long v) { return __builtin_bswap32(v); }

EXPORT int WINAPI WSAStartup(WORD version, LPWSADATA d)
{
    if (d) {
        w_memset(d, 0, sizeof *d);
        d->wVersion = d->wHighVersion = 0x0202;
        d->iMaxSockets = MAX_SOCKS;
        w_strncpy0(d->szDescription, "RibOS Sockets", sizeof d->szDescription);
        w_strncpy0(d->szSystemStatus, "Running", sizeof d->szSystemStatus);
    }
    started++;
    return 0;
}
EXPORT int WINAPI WSACleanup(void) { if (started) started--; return 0; }

EXPORT SOCKET WINAPI socket(int af, int type, int proto)
{
    if (af != AF_INET && af != AF_UNSPEC) {
        SetLastError(WSAEAFNOSUPPORT);
        return INVALID_SOCKET;
    }
    if (type != SOCK_STREAM) {
        SetLastError(WSAEPROTONOSUPPORT);           /* UDP isn't there yet */
        return INVALID_SOCKET;
    }
    while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE))
        Sleep(0);
    SOCKET r = INVALID_SOCKET;
    for (int i = 0; i < MAX_SOCKS; i++)
        if (!socks[i].used) {
            w_memset(&socks[i], 0, sizeof socks[i]);
            socks[i].used = true;
            socks[i].kernel = -1;
            r = SOCK_BASE + i;
            break;
        }
    __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
    if (r == INVALID_SOCKET)
        SetLastError(WSAEMFILE);
    return r;
}

static int state(sock_t *s) { return s->kernel < 0 ? RIBOS_TCP_ERROR : (int)SYS1(SYS_SOCK_STATE, s->kernel); }

EXPORT int WINAPI connect(SOCKET h, const struct sockaddr *a, int len)
{
    sock_t *s = S(h);
    if (!s)
        return fail(WSAENOTSOCK);
    if (!a || len < (int)sizeof(struct sockaddr_in) || a->sa_family != AF_INET)
        return fail(WSAEAFNOSUPPORT);
    if (s->kernel >= 0)
        return fail(s->connected ? WSAEISCONN : WSAEALREADY);
    const struct sockaddr_in *in = (const struct sockaddr_in *)a;
    s->peer_ip = ntohl(in->sin_addr.s_addr);
    s->peer_port = ntohs(in->sin_port);
    s->kernel = (int)SYS2(SYS_SOCK_CONNECT, s->peer_ip, s->peer_port);
    if (s->kernel < 0)
        return fail(WSAENETDOWN);
    if (s->nonblocking)
        return fail(WSAEWOULDBLOCK);
    DWORD start = GetTickCount();
    for (;;) {
        int st = state(s);
        if (st == RIBOS_TCP_OPEN) {
            s->connected = true;
            return 0;
        }
        if (st == RIBOS_TCP_ERROR || st == RIBOS_TCP_CLOSED)
            return fail(WSAECONNREFUSED);
        if (GetTickCount() - start > 21000)
            return fail(WSAETIMEDOUT);
        Sleep(1);
    }
}

EXPORT int WINAPI send(SOCKET h, const char *buf, int len, int flags)
{
    sock_t *s = S(h);
    if (!s)
        return fail(WSAENOTSOCK);
    if (s->kernel < 0)
        return fail(WSAENOTCONN);
    if (s->shut_send)
        return fail(WSAESHUTDOWN);
    int sent = 0;
    while (sent < len) {
        int st = state(s);
        if (st == RIBOS_TCP_CONNECTING) {
            if (s->nonblocking)
                return sent ? sent : fail(WSAEWOULDBLOCK);
            Sleep(1);
            continue;
        }
        if (st != RIBOS_TCP_OPEN)
            return sent ? sent : fail(WSAECONNRESET);
        int n = (int)SYS3(SYS_SOCK_SEND, s->kernel, buf + sent, len - sent);
        if (n < 0)
            return sent ? sent : fail(WSAECONNRESET);
        sent += n;
        if (sent < len) {
            if (s->nonblocking)
                return sent ? sent : fail(WSAEWOULDBLOCK);
            Sleep(1);                           /* the send window is full: wait for acknowledgements */
        }
    }
    return sent;
}

EXPORT int WINAPI recv(SOCKET h, char *buf, int len, int flags)
{
    sock_t *s = S(h);
    if (!s)
        return fail(WSAENOTSOCK);
    if (s->kernel < 0)
        return fail(WSAENOTCONN);
    DWORD start = GetTickCount();
    for (;;) {
        int avail = (int)SYS1(SYS_SOCK_AVAIL, s->kernel);
        if (avail > 0) {
            if (flags & MSG_PEEK)
                return fail(WSAEOPNOTSUPP);
            return (int)SYS3(SYS_SOCK_RECV, s->kernel, buf, len);
        }
        int st = state(s);
        if (st == RIBOS_TCP_CLOSED)
            return 0;                           /* the other end finished */
        if (st == RIBOS_TCP_ERROR)
            return fail(WSAECONNRESET);
        if (s->nonblocking)
            return fail(WSAEWOULDBLOCK);
        if (s->rcv_timeout && GetTickCount() - start >= s->rcv_timeout)
            return fail(WSAETIMEDOUT);
        Sleep(1);
    }
}

EXPORT int WINAPI closesocket(SOCKET h)
{
    sock_t *s = S(h);
    if (!s)
        return fail(WSAENOTSOCK);
    if (s->kernel >= 0)
        SYS1(SYS_SOCK_CLOSE, s->kernel);
    s->used = false;
    return 0;
}

EXPORT int WINAPI shutdown(SOCKET h, int how)
{
    sock_t *s = S(h);
    if (!s)
        return fail(WSAENOTSOCK);
    if (how == SD_SEND || how == SD_BOTH)
        s->shut_send = true;
    return 0;
}

EXPORT int WINAPI ioctlsocket(SOCKET h, long cmd, u_long *arg)
{
    sock_t *s = S(h);
    if (!s)
        return fail(WSAENOTSOCK);
    if (cmd == FIONBIO) {
        s->nonblocking = *arg != 0;
        return 0;
    }
    if (cmd == FIONREAD) {
        *arg = s->kernel >= 0 ? (u_long)SYS1(SYS_SOCK_AVAIL, s->kernel) : 0;
        return 0;
    }
    return fail(WSAEINVAL);
}

EXPORT int WINAPI setsockopt(SOCKET h, int level, int name, const char *v, int len)
{
    sock_t *s = S(h);
    if (!s)
        return fail(WSAENOTSOCK);
    if (level == SOL_SOCKET && name == SO_RCVTIMEO && v && len >= 4)
        s->rcv_timeout = *(const DWORD *)v;
    return 0;                                   /* the others are accepted and ignored */
}
EXPORT int WINAPI getsockopt(SOCKET h, int level, int name, char *v, int *len)
{
    if (!S(h))
        return fail(WSAENOTSOCK);
    if (v && len && *len >= 4) {
        *(int *)v = 0;
        *len = 4;
    }
    return 0;
}

static void fill_addr(struct sockaddr *a, int *len, uint32_t ip, uint16_t port)
{
    if (!a || !len || *len < (int)sizeof(struct sockaddr_in))
        return;
    struct sockaddr_in *in = (struct sockaddr_in *)a;
    w_memset(in, 0, sizeof *in);
    in->sin_family = AF_INET;
    in->sin_port = htons(port);
    in->sin_addr.s_addr = htonl(ip);
    *len = sizeof *in;
}
EXPORT int WINAPI getpeername(SOCKET h, struct sockaddr *a, int *len)
{
    sock_t *s = S(h);
    if (!s || !s->connected)
        return fail(s ? WSAENOTCONN : WSAENOTSOCK);
    fill_addr(a, len, s->peer_ip, s->peer_port);
    return 0;
}
EXPORT int WINAPI getsockname(SOCKET h, struct sockaddr *a, int *len)
{
    if (!S(h))
        return fail(WSAENOTSOCK);
    fill_addr(a, len, 0, 0);
    return 0;
}

/* readable: data waiting or the other end finished; writable: connected */
EXPORT int WINAPI __WSAFDIsSet(SOCKET s, fd_set *set)
{
    for (u_int i = 0; set && i < set->fd_count; i++)
        if (set->fd_array[i] == s)
            return 1;
    return 0;
}
EXPORT int WINAPI select(int n, fd_set *r, fd_set *w, fd_set *e, const struct timeval *t)
{
    DWORD start = GetTickCount(), limit = t ? (DWORD)(t->tv_sec * 1000 + t->tv_usec / 1000) : 0xFFFFFFFF;
    fd_set rin = r ? *r : (fd_set){ 0 }, win = w ? *w : (fd_set){ 0 };
    for (;;) {
        int ready = 0;
        if (r) r->fd_count = 0;
        if (w) w->fd_count = 0;
        if (e) e->fd_count = 0;
        for (u_int i = 0; i < rin.fd_count; i++) {
            sock_t *s = S(rin.fd_array[i]);
            if (s && s->kernel >= 0 && (SYS1(SYS_SOCK_AVAIL, s->kernel) > 0 || state(s) >= RIBOS_TCP_CLOSED)) {
                r->fd_array[r->fd_count++] = rin.fd_array[i];
                ready++;
            }
        }
        for (u_int i = 0; i < win.fd_count; i++) {
            sock_t *s = S(win.fd_array[i]);
            if (s && s->kernel >= 0 && state(s) == RIBOS_TCP_OPEN) {
                s->connected = true;
                w->fd_array[w->fd_count++] = win.fd_array[i];
                ready++;
            }
        }
        if (ready || GetTickCount() - start >= limit)
            return ready;
        Sleep(1);
    }
}

/* ---- names and addresses -------------------------------------------------------------- */

static bool lookup(const char *name, uint32_t *ip)
{
    if (!name || !*name)
        return false;
    if (!w_stricmp(name, "localhost")) {
        *ip = 0x7F000001;
        return true;
    }
    DWORD start = GetTickCount();
    for (;;) {
        sl_t r = SYS2(SYS_DNS, name, ip);
        if (r == 1)
            return true;
        if (r < 0 || GetTickCount() - start > 10000)
            return false;
        Sleep(5);
    }
}

EXPORT unsigned long WINAPI inet_addr(const char *s)
{
    uint32_t v = 0;
    for (int part = 0; part < 4; part++) {
        if (*s < '0' || *s > '9')
            return INADDR_NONE;
        uint32_t n = 0;
        while (*s >= '0' && *s <= '9')
            n = n * 10 + (*s++ - '0');
        if (n > 255 || (part < 3 && *s++ != '.'))
            return INADDR_NONE;
        v = v << 8 | n;
    }
    return *s ? INADDR_NONE : htonl(v);
}
EXPORT char *WINAPI inet_ntoa(struct in_addr a)
{
    static char buf[16];
    uint32_t v = ntohl(a.s_addr);
    w_snprintf(buf, sizeof buf, "%u.%u.%u.%u", v >> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255);
    return buf;
}
EXPORT int WINAPI inet_pton(int af, const char *src, void *dst)
{
    if (af != AF_INET)
        return fail(WSAEAFNOSUPPORT);
    unsigned long v = inet_addr(src);
    if (v == INADDR_NONE && w_stricmp(src, "255.255.255.255"))
        return 0;
    *(unsigned long *)dst = v;
    return 1;
}
EXPORT const char *WINAPI inet_ntop(int af, const void *src, char *dst, size_t n)
{
    if (af != AF_INET)
        return NULL;
    struct in_addr a;
    a.s_addr = *(const unsigned long *)src;
    w_strncpy0(dst, inet_ntoa(a), n);
    return dst;
}

EXPORT struct hostent *WINAPI gethostbyname(const char *name)
{
    static struct hostent h;
    static char hname[128], *aliases[1], *addrs[2];
    static uint32_t addr;
    uint32_t ip;
    if (!lookup(name, &ip)) {
        SetLastError(WSAHOST_NOT_FOUND);
        return NULL;
    }
    w_strncpy0(hname, name, sizeof hname);
    addr = htonl(ip);
    addrs[0] = (char *)&addr;
    addrs[1] = NULL;
    aliases[0] = NULL;
    h.h_name = hname;
    h.h_aliases = aliases;
    h.h_addrtype = AF_INET;
    h.h_length = 4;
    h.h_addr_list = addrs;
    return &h;
}
EXPORT int WINAPI gethostname(char *name, int len)
{
    DWORD n = len;
    return GetComputerNameA(name, &n) ? 0 : fail(WSAEFAULT);
}

EXPORT int WINAPI getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res)
{
    *res = NULL;
    if (hints && hints->ai_family != AF_UNSPEC && hints->ai_family != AF_INET)
        return EAI_FAMILY;
    uint32_t ip = 0;
    if (node && !lookup(node, &ip))
        return EAI_NONAME;
    uint16_t port = 0;
    for (const char *p = service; p && *p >= '0' && *p <= '9'; p++)
        port = port * 10 + (*p - '0');
    if (service && !port) {
        if (!w_stricmp(service, "http")) port = 80;
        else if (!w_stricmp(service, "https")) port = 443;
    }
    struct { struct addrinfo ai; struct sockaddr_in sa; } *b = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *b);
    if (!b)
        return WSATRY_AGAIN;
    b->sa.sin_family = AF_INET;
    b->sa.sin_port = htons(port);
    b->sa.sin_addr.s_addr = htonl(ip);
    b->ai.ai_family = AF_INET;
    b->ai.ai_socktype = hints && hints->ai_socktype ? hints->ai_socktype : SOCK_STREAM;
    b->ai.ai_protocol = IPPROTO_TCP;
    b->ai.ai_addrlen = sizeof b->sa;
    b->ai.ai_addr = (struct sockaddr *)&b->sa;
    *res = &b->ai;
    return 0;
}
EXPORT void WINAPI freeaddrinfo(struct addrinfo *ai) { if (ai) HeapFree(GetProcessHeap(), 0, ai); }

EXPORT int WINAPI GetAddrInfoW(const WCHAR *node, const WCHAR *service, const ADDRINFOW *hints, ADDRINFOW **res)
{
    char n[256], s[32];
    if (node) w_to_utf8(node, -1, n, sizeof n);
    if (service) w_to_utf8(service, -1, s, sizeof s);
    return getaddrinfo(node ? n : NULL, service ? s : NULL, (const struct addrinfo *)hints, (struct addrinfo **)res);
}
EXPORT void WINAPI FreeAddrInfoW(ADDRINFOW *ai) { freeaddrinfo((struct addrinfo *)ai); }
