/* curl.exe: fetch a URL over HTTP with Windows Sockets (ws2_32.dll).
 *   curl [-i] [-I] [-o file] http://host[:port]/path
 * -i shows the response headers too, -I only the headers (a HEAD request),
 * -o saves the body to a file. Plain http only: RibOS's TLS is in the
 * kernel for Internet Explorer, not in ws2_32 yet. */
#include <winsock2.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int usage(void)
{
    printf("Usage: curl [-i] [-I] [-o file] http://host[:port]/path\n");
    return 2;
}

int main(int argc, char **argv)
{
    const char *url = NULL, *out = NULL;
    int show_headers = 0, head = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-i")) show_headers = 1;
        else if (!strcmp(argv[i], "-I")) head = show_headers = 1;
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
        else if (argv[i][0] != '-') url = argv[i];
        else return usage();
    }
    if (!url)
        return usage();
    if (!_strnicmp(url, "https://", 8)) {
        printf("curl: https isn't supported by RibOS's curl yet; Internet Explorer can open https pages.\n");
        return 1;
    }
    if (!_strnicmp(url, "http://", 7))
        url += 7;
    char host[256], path[1024] = "/";
    const char *slash = strchr(url, '/');
    size_t hl = slash ? (size_t)(slash - url) : strlen(url);
    if (hl >= sizeof host)
        return usage();
    memcpy(host, url, hl);
    host[hl] = 0;
    if (slash)
        snprintf(path, sizeof path, "%s", slash);
    char port[8] = "80";
    char *colon = strchr(host, ':');
    if (colon) {
        snprintf(port, sizeof port, "%s", colon + 1);
        *colon = 0;
    }

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    struct addrinfo hints = { 0 }, *ai;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &ai)) {
        printf("curl: (6) Could not resolve host: %s\n", host);
        return 6;
    }
    SOCKET s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (s == INVALID_SOCKET || connect(s, ai->ai_addr, (int)ai->ai_addrlen)) {
        printf("curl: (7) Failed to connect to %s port %s (error %d)\n", host, port, WSAGetLastError());
        freeaddrinfo(ai);
        return 7;
    }
    freeaddrinfo(ai);
    char req[1400];
    int n = snprintf(req, sizeof req,
                     "%s %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: curl/8.0 (RibOS)\r\nAccept: */*\r\n\r\n",
                     head ? "HEAD" : "GET", path, host);
    if (send(s, req, n, 0) != n) {
        printf("curl: (55) Failed sending the request (error %d)\n", WSAGetLastError());
        return 55;
    }
    /* read everything, then split the headers from the body */
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap + 1);
    for (;;) {
        if (len == cap) {
            cap *= 2;
            buf = realloc(buf, cap + 1);
        }
        int r = recv(s, buf + len, (int)(cap - len), 0);
        if (r <= 0)
            break;
        len += r;
    }
    closesocket(s);
    WSACleanup();
    buf[len] = 0;
    char *body = strstr(buf, "\r\n\r\n");
    size_t hlen = body ? (size_t)(body - buf) + 4 : len;
    if (show_headers)
        fwrite(buf, 1, hlen, stdout);
    if (head)
        return 0;
    if (out) {
        FILE *f = fopen(out, "wb");
        if (!f) {
            printf("curl: (23) Failed writing to %s\n", out);
            return 23;
        }
        fwrite(buf + hlen, 1, len - hlen, f);
        fclose(f);
        printf("Saved %u bytes to %s\n", (unsigned)(len - hlen), out);
    } else {
        fwrite(buf + hlen, 1, len - hlen, stdout);
        if (len > hlen && buf[len - 1] != '\n')
            printf("\n");
    }
    return 0;
}
