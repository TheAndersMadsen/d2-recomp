#!/usr/bin/env python3
"""Tests for tools/realm/wire.py (realm slice 2: frames over real sockets).

The spec pins frame CONTENT (BUNDLES §1.7); the carrier is our shim
(framing.py). wire.py moves those frames over loopback TCP — the wave-80
lane's Python-side analog — and keeps the per-frame JSONL traffic log the
wave-80 precedent (TCPIP_SESSION.md) established.

Run:  python3 tests/realm/wire_test.py
"""
from __future__ import annotations

import json
import socket
import sys
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm.framing import (FRAME_KIND_BINARY, FRAME_KIND_TEXT, Frame,  # noqa: E402
                           FramingError)
from realm.wire import (FramePort, TrafficLog, listen_local)  # noqa: E402


class LoopbackPair(unittest.TestCase):
    """A real loopback TCP pair per test (127.0.0.1 only — the containment
    domain the wave-80 allowlist already pins). Clients connect FIRST so
    the server thread's accept() never blocks the test."""

    def setUp(self):
        self.listener = listen_local()
        self.port = self.listener.getsockname()[1]
        self.server_sock = None
        self.clients: list[FramePort] = []

    def connect(self, **kw) -> FramePort:
        client = FramePort.connect("127.0.0.1", self.port, timeout=5, **kw)
        self.clients.append(client)
        return client

    def tearDown(self):
        for client in self.clients:
            try:
                client.close()
            except OSError:
                pass
        for sock in (self.server_sock, self.listener):
            if sock is not None:
                try:
                    sock.close()
                except OSError:
                    pass

    def accept(self, **kw) -> FramePort:
        self.listener.settimeout(5)
        conn, _ = self.listener.accept()
        self.server_sock = conn
        return FramePort(conn, **kw)


class FrameTransportTests(LoopbackPair):
    def test_text_and_binary_frames_round_trip(self):
        received = []
        client = self.connect()

        def serve():
            server = self.accept()
            received.append(server.recv_frame(timeout=5))
            received.append(server.recv_frame(timeout=5))
            server.close()

        thread = threading.Thread(target=serve)
        thread.start()
        client.send_frame(Frame.from_json({"t": "ping", "n": 1.5}))
        client.send_frame(Frame.binary(b"\x53" + b"\x00" * 22))
        thread.join(timeout=5)
        self.assertEqual(len(received), 2)
        text, binary = received
        self.assertEqual(text.json(), {"t": "ping", "n": 1.5})
        self.assertEqual(binary.kind, FRAME_KIND_BINARY)
        self.assertEqual(binary.payload[0], 0x53)

    def test_coalesced_and_split_frames_stream_correctly(self):
        # Carrier bytes may coalesce or split arbitrarily; the framer
        # reassembles. Two frames in one segment, then one in three pieces.
        from realm.framing import encode as frame_encode
        frames = [Frame.from_json({"t": "a"}), Frame.from_json({"t": "b"}),
                  Frame.binary(b"\x53" + b"\x00" * 22)]
        received = []
        client = self.connect()

        def serve():
            server = self.accept()
            for _ in frames:
                received.append(server.recv_frame(timeout=5))
            server.close()

        thread = threading.Thread(target=serve)
        thread.start()
        blob = b"".join(frame_encode(f) for f in frames[:2])
        client.sock.sendall(blob)                      # coalesced
        single = frame_encode(frames[2])
        client.sock.sendall(single[:3])                # split
        client.sock.sendall(single[3:9])
        client.sock.sendall(single[9:])
        thread.join(timeout=5)
        self.assertEqual([f.json()["t"] for f in received[:2]], ["a", "b"])
        self.assertEqual(received[2].payload, frames[2].payload)

    def test_clean_close_returns_none_at_frame_boundary(self):
        client = self.connect()
        done = []

        def serve():
            server = self.accept()
            done.append(server.recv_frame(timeout=5))
            server.close()

        thread = threading.Thread(target=serve)
        thread.start()
        client.close()  # clean EOF between frames
        thread.join(timeout=5)
        self.assertEqual(done, [None])

    def test_truncated_tail_raises(self):
        from realm.framing import HEADER_SIZE, encode as frame_encode
        client = self.connect()
        done = []

        def serve():
            server = self.accept()
            try:
                server.recv_frame(timeout=5)     # the whole frame
                server.recv_frame(timeout=5)     # a truncated one
            except FramingError as exc:
                done.append(exc)

        thread = threading.Thread(target=serve)
        thread.start()
        client.send_frame(Frame.from_json({"t": "ok"}))
        whole = frame_encode(Frame.from_json({"t": "cut"}))
        client.sock.sendall(whole[:HEADER_SIZE - 1])
        client.close()  # EOF mid-frame: StreamFramer.feed_eof must refuse
        thread.join(timeout=5)
        self.assertEqual(len(done), 1)

    def test_recv_timeout_raises_timeout_error(self):
        client = self.connect()
        server = self.accept()
        with self.assertRaises(TimeoutError):
            server.recv_frame(timeout=0.05)
        # The transport is still healthy after an idle timeout.
        client.send_frame(Frame.from_json({"t": "ping", "n": 1}))
        frame = server.recv_frame(timeout=5)
        self.assertEqual(frame.json()["t"], "ping")


class TrafficLogTests(LoopbackPair):
    def test_log_is_jsonl_with_contiguous_seq_and_opcodes(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            log_dir = Path(tmp)
            received = []

            def serve():
                server = self.accept(logger=TrafficLog(log_dir / "p1.jsonl"))
                received.append(server.recv_frame(timeout=5))
                server.close()

            thread = threading.Thread(target=serve)
            thread.start()
            client = self.connect(logger=TrafficLog(log_dir / "p2.jsonl"))
            client.send_frame(Frame.from_json({"t": "gameTicket",
                                               "ticket": "0" * 32}))
            client.send_frame(Frame.binary(b"\x53" + b"\x00" * 22))
            thread.join(timeout=5)
            client.close()

            client_log = self._read(log_dir / "p2.jsonl")
            self.assertEqual([r["seq"] for r in client_log], [0, 1])
            self.assertEqual(client_log[0]["dir"], "send")
            self.assertEqual(client_log[0]["opcode"], "gameTicket")
            self.assertEqual(client_log[1]["kind"], "binary")
            self.assertNotIn("opcode", client_log[1])
            self.assertTrue(client_log[0]["hex"].startswith("7b2274"))  # '{"t'

            server_log = self._read(log_dir / "p1.jsonl")
            self.assertEqual([r["dir"] for r in server_log], ["recv"])
            self.assertEqual(server_log[0]["opcode"], "gameTicket")

    def test_lane_frames_log_their_lane_opcode(self):
        # Server-private lane frames carry "lane", not "t"; the log still
        # names them (hosted/ticket) — the wave-80 log's whole point.
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            log_path = Path(tmp) / "lane.jsonl"
            received = []

            def serve():
                server = self.accept(logger=TrafficLog(log_path))
                received.append(server.recv_frame(timeout=5))
                server.close()

            thread = threading.Thread(target=serve)
            thread.start()
            client = self.connect()
            client.send_frame(Frame.from_json({"lane": "host",
                                               "game": "g1"}))
            thread.join(timeout=5)
            client.close()
            records = self._read(log_path)
            self.assertEqual(records[0]["opcode"], "host")

    def _read(self, path: Path) -> list[dict]:
        return [json.loads(line) for line
                in path.read_text().splitlines() if line.strip()]


class ListenLocalTests(unittest.TestCase):
    def test_binds_loopback_only_ephemeral(self):
        listener = listen_local()  # port 0
        host, port = listener.getsockname()
        self.assertEqual(host, "127.0.0.1")
        self.assertGreater(port, 0)
        listener.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
