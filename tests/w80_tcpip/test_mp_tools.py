#!/usr/bin/env python3
"""Unit tests for tools/mp (stdlib only, synthetic inputs, no game files).

    python3 -B tests/w80_tcpip/test_mp_tools.py
"""
import io
import json
import os
import shutil
import struct
import sys
import tempfile
import unittest
import zlib
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/mp"))
import ppm2png  # noqa: E402
import send  # noqa: E402
import wslog  # noqa: E402

SCRATCH = ROOT / "build/w80-tcpip/tests"


def event(seq, api, **kw):
    return dict({"seq": seq, "t": 100.0 + seq / 100, "tid": 1, "api": api}, **kw)


def xfer(seq, api, sock, data, local, peer, **kw):
    return event(seq, api, sock=sock, len=1460, flags=2 if kw.get("peek") else 0,
                 rc=len(data), local=local, peer=peer, n=len(data), hex=data.hex(), **kw)


class Fixture:
    """A two-role run directory with an authored raw-mode (no compression)
    session: join connects to the host's port 4000 and the host accepts."""
    JOIN = (bytes([0x68]) + bytes(7) + (14).to_bytes(4, "little") + bytes(25)
            + bytes([0x6d]) + bytes(12) + bytes([0x01, 0x10, 0x00, 0x20, 0x00]))
    GREETING_AND_SC = bytes([0xaf, 0x00, 0x00, 0x02, 0x04])

    def __init__(self, base: Path, join_cs=None, extra_join=()):
        self.run = Path(tempfile.mkdtemp(prefix="wslog-", dir=base))
        (self.run / "run.json").write_text(json.dumps({"allow": "127.0.0.0/8,10.80.0.1/32"}))
        h, j = "127.0.0.1:4000", "127.0.0.1:50000"
        cs = join_cs if join_cs is not None else self.JOIN
        host = [event(0, "WSAStartup", rc=0),
                event(1, "bind", sock="53000000", addr="0.0.0.0:4000", rc=0),
                event(2, "listen", sock="53000000", local="0.0.0.0:4000", backlog=25, rc=0),
                event(3, "accept", sock="53000000", local=h, peer=j, new="53000001", rc=1),
                xfer(4, "send", "53000001", self.GREETING_AND_SC[:2], h, j),
                xfer(5, "recv", "53000001", self.JOIN[:10], h, j),
                xfer(6, "recv", "53000001", self.JOIN[10:], h, j),
                xfer(7, "send", "53000001", self.GREETING_AND_SC[2:], h, j),
                event(8, "reset", depth_before=1, closed=2)]
        join = [event(0, "WSAStartup", rc=0),
                event(1, "block", call="connect", dest="24.105.29.30:7"),
                event(2, "connect", sock="53000000", addr=h, rc=0, local=j, peer=h),
                xfer(3, "recv", "53000000", self.GREETING_AND_SC[:2], j, h, peek=1),
                xfer(4, "recv", "53000000", self.GREETING_AND_SC[:2], j, h),
                xfer(5, "send", "53000000", cs, j, h),
                xfer(6, "recv", "53000000", self.GREETING_AND_SC[2:], j, h)]
        for i, e in enumerate(extra_join):
            join.append(dict(e, seq=len(join)))
        for role, events in (("host", host), ("join", join)):
            (self.run / role).mkdir()
            (self.run / role / "winsock.jsonl").write_text(
                "".join(json.dumps(e) + "\n" for e in events))

    def analyze(self):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = wslog.main([str(self.run), "--game-exe", str(self.run / "absent.exe")])
        summary = json.loads((self.run / "analysis/summary.json").read_text())
        return rc, summary, buf.getvalue()


class WslogTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        cls.base = Path(tempfile.mkdtemp(prefix="mp-tools-", dir=SCRATCH))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.base, ignore_errors=True)

    def test_session_streams_pair_and_dissect(self):
        rc, s, out = Fixture(self.base).analyze()
        self.assertEqual(rc, 0, out)
        self.assertTrue(s["ok"])
        self.assertEqual(len(s["connections"]), 2)
        server = next(c for c in s["connections"] if c["side"] == "server")
        client = next(c for c in s["connections"] if c["side"] == "client")
        for c in (server, client):
            self.assertEqual(c["cs_bytes"], len(Fixture.JOIN))
            self.assertEqual(c["sc_bytes"], len(Fixture.GREETING_AND_SC))  # peek excluded
            self.assertEqual(c["cs"]["rc"], 0)
            self.assertEqual(c["cs"]["first"], ["0x68", "0x6d", "0x01"])
            self.assertEqual(c["cs"]["join_request"]["game_version"], 14)
            self.assertEqual(c["sc"]["first"], ["0xaf", "0x00", "0x02", "0x04"])
            self.assertEqual(c["sc"]["compression_mode"], 0)
        self.assertEqual(len(s["pairs"]), 1)
        self.assertTrue(s["pairs"][0]["cs_identical"] and s["pairs"][0]["sc_identical"])
        self.assertEqual(s["roles"]["join"]["blocked"][0]["dest"], "24.105.29.30:7")
        self.assertEqual(s["roles"]["host"]["listens"][0]["local"], "0.0.0.0:4000")
        self.assertEqual(s["violations"], [])

    def test_escaped_endpoint_is_a_violation(self):
        leak = event(0, "connect", sock="53000009", addr="8.8.8.8:53", rc=0,
                     local="10.0.0.2:4444", peer="8.8.8.8:53")
        rc, s, _ = Fixture(self.base, extra_join=[leak]).analyze()
        self.assertEqual(rc, 1)
        self.assertFalse(s["ok"])
        self.assertEqual(s["violations"][0]["addr"], "8.8.8.8:53")

    def test_refused_connect_is_not_a_violation(self):
        refused = event(0, "connect", sock="53000009", addr="8.8.8.8:53", rc=-1, err=10051)
        rc, s, _ = Fixture(self.base, extra_join=[refused]).analyze()
        self.assertEqual(rc, 0)
        self.assertEqual(s["violations"], [])

    def test_mismatched_ends_and_truncated_stream(self):
        rc, s, _ = Fixture(self.base, join_cs=Fixture.JOIN[:20]).analyze()
        self.assertEqual(rc, 1)                       # truncated 0x68 fails dissection
        self.assertFalse(s["pairs"][0]["cs_identical"])
        self.assertTrue(s["pairs"][0]["cs_prefix"])

    def test_noncontiguous_sequence_is_rejected(self):
        f = Fixture(self.base)
        log = f.run / "host/winsock.jsonl"
        lines = log.read_text().splitlines()
        log.write_text("\n".join(lines[:2] + lines[3:]) + "\n")
        with self.assertRaises(SystemExit):
            f.analyze()


class Ppm2PngTest(unittest.TestCase):
    def test_round_trip(self):
        w, h = 3, 2
        rgb = bytes(range(w * h * 3))
        ppm = b"P6\n# shot\n3 2\n255\n" + rgb
        width, height, pixels = ppm2png.read_ppm(ppm)
        self.assertEqual((width, height, pixels), (w, h, rgb))
        png = ppm2png.png_bytes(w, h, rgb)
        self.assertTrue(png.startswith(b"\x89PNG\r\n\x1a\n"))
        pos, idat = 8, b""
        while pos < len(png):
            n, kind = struct.unpack(">I4s", png[pos:pos + 8])
            body = png[pos + 8:pos + 8 + n]
            self.assertEqual(struct.unpack(">I", png[pos + 8 + n:pos + 12 + n])[0],
                             zlib.crc32(kind + body) & 0xFFFFFFFF)
            if kind == b"IDAT":
                idat += body
            pos += 12 + n
        raw = zlib.decompress(idat)
        rows = [raw[i * (1 + 3 * w) + 1:(i + 1) * (1 + 3 * w)] for i in range(h)]
        self.assertEqual(b"".join(rows), rgb)

    def test_rejects_bad_input(self):
        for bad in (b"P5\n1 1\n255\n\0", b"P6\n2 2\n255\n\0\0\0", b"P6\n1 1\n65535\n\0\0"):
            with self.assertRaises(ValueError):
                ppm2png.read_ppm(bad)


class SendTest(unittest.TestCase):
    def setUp(self):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        self.run = Path(tempfile.mkdtemp(prefix="send-", dir=SCRATCH))
        self.role = self.run / "host"
        self.role.mkdir()
        os.mkfifo(self.role / "control.fifo", 0o600)
        (self.role / "stdout.txt").write_text("")

    def tearDown(self):
        shutil.rmtree(self.run, ignore_errors=True)

    def records(self):
        return [json.loads(x) for x in (self.role / "sent.jsonl").read_text().splitlines()]

    def test_undelivered_without_reader_is_audited(self):
        (self.role / "manifest.json").write_text(json.dumps({"pid": os.getpid()}))
        with redirect_stdout(io.StringIO()):
            rc = send.main([str(self.run), "host", "--reason", "r", "click 1 2"])
        self.assertEqual(rc, 1)
        rec = self.records()[-1]
        self.assertFalse(rec["delivered"])
        self.assertIn("error", rec)

    def test_delivered_with_live_reader(self):
        (self.role / "manifest.json").write_text(json.dumps({"pid": os.getpid()}))
        reader = os.open(self.role / "control.fifo", os.O_RDONLY | os.O_NONBLOCK)
        try:
            with redirect_stdout(io.StringIO()):
                rc = send.main([str(self.run), "host", "--reason", "viewed x",
                                "click 400 307", "shot y"])
            self.assertEqual(rc, 0)
            self.assertEqual(os.read(reader, 100), b"click 400 307\nshot y\n")
        finally:
            os.close(reader)
        rec = self.records()[-1]
        self.assertTrue(rec["delivered"] and rec["pid_alive"])
        self.assertEqual(rec["reason"], "viewed x")

    def test_rejects_multiline_and_oversized(self):
        (self.role / "manifest.json").write_text(json.dumps({"pid": os.getpid()}))
        for bad in ("a\nb", "x" * 256):
            with self.assertRaises(SystemExit), redirect_stdout(io.StringIO()):
                import contextlib
                with contextlib.redirect_stderr(io.StringIO()):
                    send.main([str(self.run), "host", "--reason", "r", bad])
        self.assertFalse((self.role / "sent.jsonl").exists())


if __name__ == "__main__":
    unittest.main(verbosity=1)
