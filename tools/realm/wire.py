#!/usr/bin/env python3
"""wire.py — the framing layer over real stream sockets (realm slice 2).

Slice 1's carrier rode in-memory pipes (loopback.py); slice 2 charters a
real loopback-TCP endpoint for the cross-process ticket lane (the wave-80
winsock lane's Python-side analog: plain stream sockets on 127.0.0.1, the
same containment domain `D2R_WINSOCK_ALLOW` already scopes). The carrier is
STILL our framing shim (framing.py's TODO header — replaced wholesale when
a real WebSocket endpoint is chartered, ADOPTION §9 Q13); this module only
moves frames over sockets instead of byte pipes.

Also here: the wave-80 per-call traffic-log precedent (TCPIP_SESSION.md's
winsock.jsonl, analyzed by tools/mp/wslog.py), adapted one level up — one
JSON object per FRAME per direction (kind, length, payload hex of the first
LOG_HEX_MAX bytes, and the control opcode when decodable). The realm
protocol's own "no MACs, no per-frame checksums" rule (BUNDLES §1.7) is
untouched: the log observes, it never modifies.

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import json
import socket
import time
from pathlib import Path
from typing import Callable, Optional

from .framing import (FRAME_KIND_TEXT, Frame, FramingError, StreamFramer,
                      encode as frame_encode)

LOG_HEX_MAX = 64  # payload hex logged per frame; whole frames still flow

RECV_BUF = 65536


def _default_clock() -> float:
    return time.time()


class FramingEOF(ConnectionError):
    """Peer closed the stream cleanly between frames."""


class FramePort:
    """One framed connection: send/recv carrier Frames over a socket.

    `recv_frame` blocks up to `timeout` seconds; returns None on a clean
    peer close at a frame boundary, raises FramingError on a truncated tail
    (StreamFramer.feed_eof) — the same malformed-stream rule slice 1 pins.
    """

    def __init__(self, sock: socket.socket, *,
                 logger: Optional[Callable[[dict], None]] = None,
                 clock: Callable[[], float] = _default_clock) -> None:
        self.sock = sock
        self._framer = StreamFramer()
        self._pending: list[Frame] = []   # decoded, not yet returned
        self._eof = False
        self._logger = logger
        self._clock = clock

    @classmethod
    def connect(cls, host: str, port: int, *, timeout: float = 5.0,
                **kw) -> "FramePort":
        sock = socket.create_connection((host, port), timeout=timeout)
        return cls(sock, **kw)

    def send_frame(self, frame: Frame) -> None:
        self.sock.sendall(frame_encode(frame))
        self._log("send", frame)

    def recv_frame(self, timeout: float = 5.0) -> Optional[Frame]:
        while True:
            if self._pending:
                return self._log_recv(self._pending.pop(0))
            if self._eof:
                self._framer.feed_eof()  # raises on a truncated tail
                return None
            self.sock.settimeout(timeout)
            try:
                data = self.sock.recv(RECV_BUF)
            except socket.timeout:
                raise TimeoutError(f"no frame within {timeout}s") from None
            if not data:
                self._eof = True
                continue
            self._pending.extend(self._framer.feed(data))

    def _log_recv(self, frame: Frame) -> Frame:
        self._log("recv", frame)
        return frame

    def _log(self, direction: str, frame: Frame) -> None:
        if self._logger is None:
            return
        entry = {"t": self._clock(), "dir": direction,
                 "kind": "text" if frame.kind == FRAME_KIND_TEXT else "binary",
                 "bytes": len(frame.payload),
                 "hex": frame.payload[:LOG_HEX_MAX].hex()}
        if frame.kind == FRAME_KIND_TEXT:
            try:
                envelope = frame.json()
                entry["opcode"] = envelope.get("t") or envelope.get("lane")
            except (ValueError, UnicodeDecodeError):
                pass
        self._logger(entry)

    def close(self) -> None:
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.sock.close()


class TrafficLog:
    """JSONL frame log — the wave-80 traffic-log precedent (one JSON object
    per line; sequence numbers contiguous from 0)."""

    def __init__(self, path: Path | str) -> None:
        self.path = Path(path)
        self._seq = 0
        self._fh = self.path.open("w", encoding="utf-8")

    def __call__(self, entry: dict) -> None:
        record = {"seq": self._seq, **entry}
        self._seq += 1
        self._fh.write(json.dumps(record, separators=(",", ":")) + "\n")
        self._fh.flush()

    def close(self) -> None:
        if not self._fh.closed:
            self._fh.close()

    def __del__(self) -> None:
        try:
            self.close()
        except Exception:
            pass


def listen_local(port: int = 0, *, backlog: int = 4) -> socket.socket:
    """A loopback listener (127.0.0.1; port 0 = ephemeral). Only loopback is
    in scope — the containment domain the wave-80 allowlist already pins."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("127.0.0.1", port))
    sock.listen(backlog)
    return sock


if __name__ == "__main__":
    import tempfile
    import threading
    with tempfile.TemporaryDirectory() as tmp:
        log_path = Path(tmp) / "lane.jsonl"
        server_sock = listen_local()
        port = server_sock.getsockname()[1]

        def server() -> None:
            conn, _ = server_sock.accept()
            port_s = FramePort(conn, logger=TrafficLog(log_path))
            (hello,) = [port_s.recv_frame()]
            port_s.send_frame(Frame.from_json({"t": "pong",
                                               "n": hello.json()["n"]}))
            port_s.close()

        t = threading.Thread(target=server)
        t.start()
        client = FramePort.connect("127.0.0.1", port)
        client.send_frame(Frame.from_json({"t": "ping", "n": 1.5}))
        assert client.recv_frame().json()["n"] == 1.5
        client.close()
        t.join()
        server_sock.close()
        lines = [json.loads(line) for line in
                 log_path.read_text().splitlines()]
        assert [rec["opcode"] for rec in lines] == ["ping", "pong"], lines
        assert all(rec["bytes"] > 0 and rec["hex"] for rec in lines)
    print("wire: self-check ok (framed loopback round trip, JSONL traffic "
          "log with contiguous seq)")
