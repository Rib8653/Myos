#!/usr/bin/env python3
"""A local HTTPS (TLS 1.3 only) server for make test-https:
tools/tls-server.py <port> <dir> <seconds>
Makes a throwaway self-signed certificate and two pages in <dir>, then
serves <dir> for <seconds>."""
import http.server, os, ssl, subprocess, sys, threading

port, root, seconds = int(sys.argv[1]), sys.argv[2], float(sys.argv[3])
os.makedirs(root, exist_ok=True)
cert, key = os.path.join(root, "cert.pem"), os.path.join(root, "key.pem")
subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", cert,
                "-days", "1", "-subj", "/CN=ribos-test"], check=True, capture_output=True)
with open(os.path.join(root, "index.html"), "w") as f:
    f.write("<html><head><title>Secure test page</title></head><body><h1>Hello over TLS 1.3</h1>"
            "<p>This page came over an encrypted connection.</p></body></html>")
with open(os.path.join(root, "big.html"), "w") as f:
    f.write("<html><head><title>Big secure page</title></head><body>" +
            "".join("<p>Line %d of a long page sent over many TLS records.</p>" % i for i in range(4000)) +
            "<h1>THE END</h1></body></html>")
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.minimum_version = ssl.TLSVersion.TLSv1_3
ctx.load_cert_chain(cert, key)


class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k):
        super().__init__(*a, directory=root, **k)


srv = http.server.HTTPServer(("0.0.0.0", port), Handler)
srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
threading.Timer(seconds, srv.shutdown).start()
srv.serve_forever()
