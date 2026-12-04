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
import time


def frame(event):
    payload = json.dumps(event, separators=(",", ":")).encode()
    if len(payload) < 126:
        return bytes((0x81, len(payload))) + payload
    return b"\x81\x7e" + struct.pack("!H", len(payload)) + payload


def receive(request):
    opcode, size = request.read(2)
    assert size & 0x80
    size &= 0x7f
    if size == 126:
        size = struct.unpack("!H", request.read(2))[0]
    assert size < 4096
    mask = request.read(4)
    payload = request.read(size)
    assert len(payload) == size
    return opcode, bytes(byte ^ mask[i % 4] for i, byte in enumerate(payload))


def finish(peer, mode, work):
    with peer.makefile("rb") as request, (work / "tail.packets").open("wb") as tail:
        if mode == "capture-no-clock":
            assert request.read(1) == b""
            return
        if mode == "capture-short":
            opcode, payload = receive(request)
            assert opcode == 0x81 and json.loads(payload) == {
                "type": "AudioClock", "epoch_ms": 123456789, "pre_skip_ms": 6,
            }
            opcode, payload = receive(request)
            assert opcode == 0x82 and len(payload) > 1
        if mode in ("blocked-keepalive", "blocked-finish"):
            peer.settimeout(15)
            opcode, payload = receive(request)
            expected = "KeepAlive" if mode == "blocked-keepalive" else "CloseStream"
            assert opcode == 0x81 and json.loads(payload) == {"type": expected}
            assert receive(request) == (0x88, b"\x03\xe8")
            return
        if mode in ("blocked-ping", "blocked-close"):
            # The client fixture delivers control input during an unfinished
            # audio write. The actual wire must complete that audio first.
            opcode, payload = receive(request)
            assert opcode == 0x82 and len(payload) > 1
            if mode == "blocked-close":
                assert receive(request) == (0x88, b"\x03\xe8")
                return
            assert receive(request) == (0x8a, b"idle")
        if mode == "ping":
            peer.settimeout(2)
            peer.sendall(b"\x89\x04idle")
            assert receive(request) == (0x8a, b"idle")
        code = b"\x03\xe9" if mode in ("peer-close", "finish-error") else b"\x03\xe8"
        if mode not in ("ping", "peer-close"):
            packets = 0
            while True:
                opcode, payload = receive(request)
                if opcode == 0x82:
                    if mode.startswith("tail-"):
                        tail.write(struct.pack("!H", len(payload)))
                        tail.write(payload)
                    packets += 1
                    continue
                assert opcode == 0x81 and json.loads(payload) == {"type": "CloseStream"}
                break
            if mode == "capture-untimed":
                assert packets == 1
            if mode.startswith("tail-"):
                peer.sendall(frame(dict(type="Transcript", turn_id=1,
                                        text=str(packets)))
                             + frame(dict(type="TurnEnd", turn_id=1)))
            elif mode == "joined":
                peer.sendall(frame(dict(type="Transcript", turn_id=1,
                                        text="你"))
                             + frame(dict(type="Transcript", turn_id=1,
                                          text="好", join_previous=True))
                             + frame(dict(type="TurnEnd", turn_id=1)))
            elif mode in ("complete", "truncated"):
                peer.sendall(frame(dict(type="Transcript", turn_id=1,
                                        text="Finished.")))
                if mode == "complete":
                    peer.sendall(frame(dict(type="TurnEnd", turn_id=1)))
        peer.sendall(b"\x88\x02" + code)
        assert receive(request) == (0x88, code)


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
            if mode == "startup-deadline":
                time.sleep(1.25)
            peer.sendall(
                b"HTTP/1.1 101 Switching Protocols\r\n"
                b"Upgrade: websocket\r\nConnection: Upgrade\r\n"
                b"Sec-WebSocket-Accept: " + accept + b"\r\n\r\n"
            )
            if mode == "slow-metadata":
                time.sleep(31)
            if mode == "startup-deadline":
                time.sleep(1.25)
                try:
                    peer.sendall(frame(dict(type="Metadata", encoding="opus",
                                            sample_rate=16000, channels=1)))
                    peer.recv(1)
                except (BrokenPipeError, ConnectionResetError, ssl.SSLEOFError):
                    pass
                return
            metadata = dict(type="Metadata", encoding="opus",
                            sample_rate=16000, channels=1)
            if mode in ("capture-short", "capture-no-clock"):
                metadata["timestamp_unit"] = "ms"
            peer.sendall(frame(metadata))
            if mode == "formatted":
                peer.sendall(frame(dict(type="Transcript", turn_id=1,
                                        text="A" + "a" * 4095 + "."))
                             + frame(dict(type="Transcript", turn_id=1,
                                          text="a" * 32768)))
                try:
                    peer.recv(1)
                except ConnectionResetError:
                    pass
            else:
                finish(peer, mode, work)


serve(Path(sys.argv[1]), sys.argv[2])
