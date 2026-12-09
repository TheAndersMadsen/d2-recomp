#!/usr/bin/env python3
"""w95: tools/bnet/read_log.py states how far a Battle.net logon got.

Synthetic traffic logs in the Winsock lane's JSON-lines schema: no game
bytes, no network. The positive path (key check sent, accepted, account
logon) has not been seen live yet; it is written here from the public
packet layouts so the reader is known to say YES when it happens.
"""
import importlib.util
import json
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READ_LOG = ROOT / "tools/bnet/read_log.py"


def packet(pid: int, body: bytes) -> bytes:
    return b"\xff" + bytes([pid]) + struct.pack("<H", 4 + len(body)) + body


def auth_check_request(keys, exe_info: bytes, owner: bytes) -> bytes:
    body = struct.pack("<5I", 0x11111111, 0x22222222, 0x43324456, len(keys), 0)
    for k in keys:
        body += struct.pack("<6I", *k) + b"\0" * 12
    return packet(0x51, body + exe_info + b"\0" + owner + b"\0")


class Log:
    """A traffic log in the lane's schema, built event by event."""

    def __init__(self):
        self.events = []
        self.seq = 0

    def add(self, api, **fields):
        e = {"seq": self.seq, "t": 1000.0 + self.seq * 0.01, "tid": 1, "api": api}
        self.seq += 1
        e.update(fields)
        self.events.append(e)
        return e

    def connect(self, sock, peer, rc=0):
        return self.add("connect", sock=sock, addr=peer, rc=rc,
                        local="192.168.1.2:40000", peer=peer)

    def transfer(self, sock, api, data, t=None):
        e = self.add(api, sock=sock, len=len(data), flags=0, rc=len(data), n=len(data),
                     hex=data.hex(), local="192.168.1.2:40000", peer="37.244.28.156:6112")
        if t is not None:
            e["t"] = t
        return e

    def write(self, path: Path) -> Path:
        path.write_text("".join(json.dumps(e) + "\n" for e in sorted(self.events, key=lambda e: e["seq"])))
        return path


def auth_info_reply(file=b"CheckRevision.mpq", equation=b"JVT24gAA") -> bytes:
    return packet(0x50, struct.pack("<3IQ", 0, 0xB3E19F80, 0x2B26BF, 0x01DCD2B864BA0400)
                  + file + b"\0" + equation + b"\0")


def full_logon() -> Log:
    log = Log()
    log.add("WSAStartup", want="0x0101", ver="0x0101", rc=0, depth=1)
    log.connect("53000000", "37.244.28.156:6112")
    log.transfer("53000000", "send", b"\x01")
    ix86, d2xp = int.from_bytes(b"IX86", "big"), int.from_bytes(b"D2XP", "big")
    log.transfer("53000000", "send", packet(0x50, struct.pack("<9I", 0, ix86, d2xp, 14,
                                                               0x53556E65, 0xC0A80102, 0xFFFFFFC4, 0x409, 0x409)
                                            + b"USA\0United States\0"))
    ping = packet(0x25, struct.pack("<I", 0x1234))
    log.transfer("53000000", "recv", ping)
    log.transfer("53000000", "send", ping)
    log.transfer("53000000", "recv", auth_info_reply())
    # the download connection speaks BNFTP and must not be read as BNCS
    log.connect("53000001", "37.244.28.156:6112")
    log.transfer("53000001", "send", b"\x02")
    log.transfer("53000001", "send", struct.pack("<H", 50) + b"\x00\x01IX86VD2D" + b"\0" * 12
                 + struct.pack("<Q", 0x01DCD2B864BA0400) + b"CheckRevision.mpq\0")
    log.transfer("53000001", "recv", struct.pack("<I", 42) + struct.pack("<QIQ", 168704, 0,
                                                                      0x01DCD2B864BA0400)
                 + b"CheckRevision.mpq\0" + b"MPQ\x1a" + b"\0" * 100)
    # platform and product dwords as the packet stores them: "IX86", "D2DV", "D2XP"
    d2dv, d2xp = int.from_bytes(b"D2DV", "big"), int.from_bytes(b"D2XP", "big")
    keys = [(16, d2dv, 0x12345678, 0, 0xA, 0xB), (26, d2xp, 0x9ABCDEF0, 0, 0xC, 0xD)]
    log.transfer("53000000", "send", auth_check_request(keys, b"Game.exe 05/31/16 19:02:24 3618792",
                                                       b"Owner"))
    log.transfer("53000000", "recv", packet(0x51, struct.pack("<I", 0)))
    log.transfer("53000000", "send", packet(0x53, b"\0" * 32 + b"\0" * 32 + b"ACCOUNT\0"))
    log.transfer("53000000", "recv", packet(0x53, struct.pack("<I", 0) + b"\0" * 64))
    log.transfer("53000000", "send", packet(0x54, b"\0" * 20))
    log.transfer("53000000", "recv", packet(0x54, struct.pack("<I", 0) + b"\0" * 20))
    return log


class ReadLogTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        base = Path(os_dir())
        base.mkdir(parents=True, exist_ok=True)
        cls.tmp = tempfile.TemporaryDirectory(prefix="read-log-", dir=base)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def read(self, log: Log, *extra):
        path = log.write(Path(self.tmp.name) / f"{self.id().split('.')[-1]}.jsonl")
        p = subprocess.run([sys.executable, str(READ_LOG), str(path), "--json", *extra],
                           capture_output=True, text=True)
        return p, json.loads(p.stdout)

    def test_full_logon_is_yes_all_the_way(self):
        p, v = self.read(full_logon())
        self.assertEqual(p.returncode, 0, p.stderr)
        for k in ("connected", "auth_info_sent", "auth_info_reply", "auth_check_sent",
                  "auth_check_result", "account_logon", "logged_on"):
            self.assertTrue(v[k], k)
        c = v["auth_check_sent"]
        self.assertEqual(c["exe_info"], "Game.exe 05/31/16 19:02:24 3618792")
        self.assertEqual(c["key_lengths"], [16, 26])
        self.assertEqual(c["key_products"], ["D2DV", "D2XP"])
        self.assertEqual(c["key_owner"], "Owner")
        self.assertEqual(v["auth_check_result"]["code"], "0x0")
        self.assertEqual(v["auth_check_result"]["meaning"], "OK")
        self.assertTrue(v["logged_on"]["ok"])
        self.assertEqual(v["auth_info_reply"]["mpq_filename"], "CheckRevision.mpq")
        self.assertEqual(v["auth_info_reply"]["value_string"], "JVT24gAA")

    def test_rejected_key_is_reported(self):
        log = full_logon()
        for e in log.events:
            if e["api"] == "recv" and e["hex"].startswith("ff5108"):
                data = packet(0x51, struct.pack("<I", 0x201) + b"someone\0")
                e.update(hex=data.hex(), len=len(data), n=len(data), rc=len(data))
                # a rejected key ends the logon: nothing follows the answer
                log.events = [x for x in log.events if x["t"] <= e["t"]]
        p, v = self.read(log)
        self.assertEqual(p.returncode, 1)
        self.assertTrue(v["auth_check_sent"])
        self.assertEqual(v["auth_check_result"]["code"], "0x201")
        self.assertEqual(v["auth_check_result"]["meaning"], "cd-key in use")
        self.assertEqual(v["auth_check_result"]["info"], "someone")
        self.assertFalse(v["logged_on"])

    def test_stopped_at_the_version_check(self):
        """What the live runs of 2026-12-08 look like: the exchange up to the
        server's SID_AUTH_INFO reply, then nothing."""
        log = full_logon()
        cut = next(e for e in log.events if e["api"] == "send" and e["hex"].startswith("ff51"))
        log.events = [e for e in log.events if e["t"] < cut["t"]]
        p, v = self.read(log)
        self.assertEqual(p.returncode, 1)
        self.assertTrue(v["connected"] and v["auth_info_sent"] and v["auth_info_reply"])
        self.assertIsNone(v["auth_check_sent"])
        self.assertIsNone(v["auth_check_result"])
        self.assertIsNone(v["account_logon"])
        self.assertFalse(v["logged_on"])

    def test_offline_log(self):
        log = Log()
        log.add("WSAStartup", want="0x0101", ver="0x0101", rc=0, depth=1)
        log.add("block", call="gethostbyname", name="europe.battle.net", allow="127.0.0.0/8")
        p, v = self.read(log)
        self.assertEqual(p.returncode, 1, p.stderr)
        self.assertFalse(v["connected"])
        self.assertEqual(v["connections"], [])

    def test_bad_log_is_refused(self):
        path = Path(self.tmp.name) / "bad.jsonl"
        path.write_text('{"seq":1,"t":0,"api":"send"}\n')
        p = subprocess.run([sys.executable, str(READ_LOG), str(path), "--json"],
                           capture_output=True, text=True)
        self.assertNotEqual(p.returncode, 0)
        self.assertIn("not contiguous", p.stderr)
        p = subprocess.run([sys.executable, str(READ_LOG), str(Path(self.tmp.name) / "nope.jsonl")],
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 2)


def os_dir() -> str:
    import os
    return os.environ.get("D2R_READLOG_TEST_DIR") or str(ROOT / "build/read-log-tests")


if __name__ == "__main__":
    unittest.main(verbosity=2)
