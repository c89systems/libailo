# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
"""Serve the verified Kokoro voice and lexicon files to the preparation test."""

from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from shutil import copyfileobj
from urllib.parse import urlsplit
import ssl
import sys

work, voice, lexicons = map(Path, sys.argv[1:])


class Fixture(BaseHTTPRequestHandler):
    def do_GET(self):
        path = urlsplit(self.path).path
        if path.endswith("/voices/af_heart.pt"):
            source = voice
        elif path == "/misaki-0.9.4-py3-none-any.whl":
            source = lexicons
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Length", str(source.stat().st_size))
        self.end_headers()
        with source.open("rb") as stream:
            copyfileobj(stream, self.wfile)


with HTTPServer(("127.0.0.1", 0), Fixture) as server:
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(work / "cert.pem", work / "key.pem")
    server.socket = tls.wrap_socket(server.socket, server_side=True)
    (work / "port").write_text(f"{server.server_port}\n")
    server.serve_forever()
