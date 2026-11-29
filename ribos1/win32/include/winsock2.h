/* RibOS - Windows Sockets 2 (ws2_32.dll): TCP clients over RibOS's own TCP/IP.
 * IPv4 only; no listening sockets and no UDP yet. */
#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef WINSOCK_API
#define WINSOCK_API DECLSPEC_IMPORT
#endif

typedef UINT_PTR SOCKET;
#define INVALID_SOCKET ((SOCKET)~0)
#define SOCKET_ERROR   (-1)
typedef unsigned short u_short;
typedef unsigned long u_long;
typedef unsigned char u_char;
typedef unsigned int u_int;
typedef int socklen_t;

#define AF_UNSPEC   0
#define AF_INET     2
#define AF_INET6    23
#define PF_INET     AF_INET
#define SOCK_STREAM 1
#define SOCK_DGRAM  2
#define IPPROTO_IP  0
#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
#define INADDR_ANY  0UL
#define INADDR_NONE 0xFFFFFFFFUL
#define SOL_SOCKET  0xFFFF
#define SO_RCVTIMEO 0x1006
#define SO_SNDTIMEO 0x1005
#define SO_KEEPALIVE 0x0008
#define SO_REUSEADDR 0x0004
#define TCP_NODELAY 0x0001
#define SD_RECEIVE 0
#define SD_SEND    1
#define SD_BOTH    2
#define FIONBIO   ((long)0x8004667EL)
#define FIONREAD  ((long)0x4004667FL)
#define MSG_PEEK  0x2

#define WSABASEERR 10000
#define WSAEINTR        10004
#define WSAEBADF        10009
#define WSAEFAULT       10014
#define WSAEINVAL       10022
#define WSAEMFILE       10024
#define WSAEWOULDBLOCK  10035
#define WSAEINPROGRESS  10036
#define WSAEALREADY     10037
#define WSAENOTSOCK     10038
#define WSAEAFNOSUPPORT 10047
#define WSAEPROTONOSUPPORT 10043
#define WSAEOPNOTSUPP   10045
#define WSAENETDOWN     10050
#define WSAENOTCONN     10057
#define WSAESHUTDOWN    10058
#define WSAETIMEDOUT    10060
#define WSAECONNREFUSED 10061
#define WSAECONNRESET   10054
#define WSAEISCONN      10056
#define WSANOTINITIALISED 10093
#define WSAHOST_NOT_FOUND 11001
#define WSATRY_AGAIN    11002
#define WSANO_DATA      11004
#define EAI_NONAME      WSAHOST_NOT_FOUND
#define EAI_AGAIN       WSATRY_AGAIN
#define EAI_FAMILY      WSAEAFNOSUPPORT

struct in_addr { union { struct { u_char s_b1, s_b2, s_b3, s_b4; } S_un_b; u_long S_addr; } S_un; };
#define s_addr S_un.S_addr
typedef struct in_addr IN_ADDR;
struct sockaddr { u_short sa_family; char sa_data[14]; };
struct sockaddr_in { short sin_family; u_short sin_port; struct in_addr sin_addr; char sin_zero[8]; };
struct sockaddr_storage { short ss_family; char pad[126]; };
typedef struct sockaddr SOCKADDR, *PSOCKADDR, *LPSOCKADDR;
typedef struct sockaddr_in SOCKADDR_IN, *PSOCKADDR_IN;
struct hostent { char *h_name; char **h_aliases; short h_addrtype, h_length; char **h_addr_list; };
#define h_addr h_addr_list[0]
struct addrinfo {
    int ai_flags, ai_family, ai_socktype, ai_protocol;
    size_t ai_addrlen; char *ai_canonname; struct sockaddr *ai_addr; struct addrinfo *ai_next;
};
typedef struct addrinfo ADDRINFOA, *PADDRINFOA;
typedef struct addrinfoW {
    int ai_flags, ai_family, ai_socktype, ai_protocol;
    size_t ai_addrlen; WCHAR *ai_canonname; struct sockaddr *ai_addr; struct addrinfoW *ai_next;
} ADDRINFOW, *PADDRINFOW;
#define AI_PASSIVE     0x01
#define AI_CANONNAME   0x02
#define AI_NUMERICHOST 0x04

#define FD_SETSIZE 64
typedef struct fd_set { u_int fd_count; SOCKET fd_array[FD_SETSIZE]; } fd_set;
struct timeval { long tv_sec, tv_usec; };
#define FD_ZERO(s) ((s)->fd_count = 0)
#define FD_SET(fd, s) do { if ((s)->fd_count < FD_SETSIZE) (s)->fd_array[(s)->fd_count++] = (fd); } while (0)
WINSOCK_API int WINAPI __WSAFDIsSet(SOCKET s, fd_set *set);
#define FD_ISSET(fd, s) __WSAFDIsSet((SOCKET)(fd), (fd_set *)(s))

typedef struct WSAData {
    WORD wVersion, wHighVersion;
    unsigned short iMaxSockets, iMaxUdpDg; char *lpVendorInfo;
    char szDescription[257], szSystemStatus[129];
} WSADATA, *LPWSADATA;
#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | ((WORD)((BYTE)(b))) << 8))

WINSOCK_API int    WINAPI WSAStartup(WORD version, LPWSADATA data);
WINSOCK_API int    WINAPI WSACleanup(void);
WINSOCK_API int    WINAPI WSAGetLastError(void);
WINSOCK_API void   WINAPI WSASetLastError(int e);
WINSOCK_API SOCKET WINAPI socket(int af, int type, int protocol);
WINSOCK_API int    WINAPI connect(SOCKET s, const struct sockaddr *a, int len);
WINSOCK_API int    WINAPI send(SOCKET s, const char *buf, int len, int flags);
WINSOCK_API int    WINAPI recv(SOCKET s, char *buf, int len, int flags);
WINSOCK_API int    WINAPI closesocket(SOCKET s);
WINSOCK_API int    WINAPI shutdown(SOCKET s, int how);
WINSOCK_API int    WINAPI ioctlsocket(SOCKET s, long cmd, u_long *arg);
WINSOCK_API int    WINAPI select(int n, fd_set *r, fd_set *w, fd_set *e, const struct timeval *t);
WINSOCK_API int    WINAPI setsockopt(SOCKET s, int level, int name, const char *v, int len);
WINSOCK_API int    WINAPI getsockopt(SOCKET s, int level, int name, char *v, int *len);
WINSOCK_API int    WINAPI getpeername(SOCKET s, struct sockaddr *a, int *len);
WINSOCK_API int    WINAPI getsockname(SOCKET s, struct sockaddr *a, int *len);
WINSOCK_API struct hostent *WINAPI gethostbyname(const char *name);
WINSOCK_API int    WINAPI gethostname(char *name, int len);
WINSOCK_API int    WINAPI getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res);
WINSOCK_API void   WINAPI freeaddrinfo(struct addrinfo *ai);
WINSOCK_API unsigned long WINAPI inet_addr(const char *s);
WINSOCK_API char  *WINAPI inet_ntoa(struct in_addr a);
WINSOCK_API int    WINAPI inet_pton(int af, const char *src, void *dst);
WINSOCK_API const char *WINAPI inet_ntop(int af, const void *src, char *dst, size_t n);
WINSOCK_API u_short WINAPI htons(u_short v);
WINSOCK_API u_short WINAPI ntohs(u_short v);
WINSOCK_API u_long WINAPI htonl(u_long v);
WINSOCK_API u_long WINAPI ntohl(u_long v);

#ifdef __cplusplus
}
#endif
