/* RibOS - TLS 1.3 client connections (net/tls.c), used like TCP ones.
 *
 * The connection is encrypted (X25519 key agreement, AES-128-GCM or
 * ChaCha20-Poly1305), and the server's Finished message is checked, but the
 * server's certificate is NOT checked against trusted authorities: someone
 * who can intercept the traffic can pretend to be the site. */
#pragma once
#include "net.h"

typedef struct tls tls_t;
tls_t      *tls_connect(uint32_t ip, uint16_t port, const char *host);   /* host: for SNI */
int         tls_state(tls_t *t);            /* TCP_*: CONNECTING until the handshake is done */
int         tls_send(tls_t *t, const void *data, int len);
int         tls_recv(tls_t *t, void *buf, int max);
int         tls_available(tls_t *t);
void        tls_close(tls_t *t);
const char *tls_error(tls_t *t);            /* why it failed */
const char *tls_cipher(tls_t *t);           /* e.g. "TLS 1.3, AES-128-GCM" */
