# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
"""Exercise formatted transcript size and terminal turn boundaries."""

import base64
import hashlib
import json
from pathlib import Path
import socket
import ssl
import struct
import sys


def frame(event):
    payload = json.dumps(event, separators=(",", ":")).encode()
    if len(payload) < 126:
        return bytes((0x81, len(payload))) + payload
    return b"\x81\x7e" + struct.pack("!H", len(payload)) + payload


def close_stream(peer):
    with peer.makefile("rb") as request:
        opcode, size = request.read(2)
        assert opcode == 0x81 and size & 0x80 and size & 0x7f < 126
        mask = request.read(4)
        payload = request.read(size & 0x7f)
    control = bytes(byte ^ mask[i % 4] for i, byte in enumerate(payload))
    assert json.loads(control) == {"type": "CloseStream"}


def serve(work, mode):
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(work / "cert.pem", work / "key.pem")
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        listener.settimeout(10)
        (work / "transcript-port").write_text(f"{listener.getsockname()[1]}\n")
        connection, _ = listener.accept()
        connection.settimeout(10)
        with tls.wrap_socket(connection, server_side=True) as peer:
            with peer.makefile("rb") as request:
                assert request.readline() == b"GET /v1/listen HTTP/1.1\r\n"
                headers = {}
                for line in request:
                    if line == b"\r\n":
                        break
                    key, value = line.split(b":", 1)
                    headers[key.lower()] = value.strip()
            assert headers[b"authorization"] == b"Bearer fixture"
            accept = base64.b64encode(hashlib.sha1(
                headers[b"sec-websocket-key"] +
                b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
            ).digest())
            peer.sendall(
                b"HTTP/1.1 101 Switching Protocols\r\n"
                b"Upgrade: websocket\r\nConnection: Upgrade\r\n"
                b"Sec-WebSocket-Accept: " + accept + b"\r\n\r\n"
                + frame(dict(type="Metadata", encoding="opus",
                             sample_rate=16000, channels=1))
            )
            if mode == "formatted":
                peer.sendall(frame(dict(type="Transcript", turn_id=1,
                                        text="A" + "a" * 4095 + "."))
                             + frame(dict(type="Transcript", turn_id=1,
                                          text="a" * 32768)))
            else:
                close_stream(peer)
                if mode != "silent":
                    peer.sendall(frame(dict(type="Transcript", turn_id=1,
                                            text="Finished.")))
                    if mode == "complete":
                        peer.sendall(frame(dict(type="TurnEnd", turn_id=1)))
                peer.sendall(b"\x88\x02\x03\xe8")
            try:
                peer.recv(1)
            except ConnectionResetError:
                pass


serve(Path(sys.argv[1]), sys.argv[2])
