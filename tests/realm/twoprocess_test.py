#!/usr/bin/env python3
"""Two-process ticket tests (realm slice 2): the real cross-process lane.

Spawns the hosting realm (P1) and the game host (P2) as separate OS
processes, wired by three loopback TCP connections (realm socket, the
server-private gameserver lane, the game socket) — the wave-80 lane's
Python-side analog. Proven across the process boundary:

  * the grant is MINTED in P1 and reaches P2 ONLY over the lane;
  * the game boundary in P2 admits the presented token (fresh from the
    wire's ?ticket= URL form) and refuses forged + replayed ones;
  * the wired hello gate: a mismatched compiled-corpus hash is answered
    dataMismatch before the peers could ever meet (§1.7.1);
  * slice 3 (§9 Q10): the membership/heartbeat report crosses the lane —
    the registry's players count comes back as a membership-ack for the
    boundary's OWN report, proving the count is the host's word;
  * both sides keep wave-80-style JSONL traffic logs (contiguous seq).

No guest boots, no Blizzard bytes: the compiled corpora are synthetic
36-table directories (the canonical table SET from excel_compile.c, authored
byte contents) per the dataprofile policy.

Run:  python3 tests/realm/twoprocess_test.py
"""
from __future__ import annotations

import json
import os
import select
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm.dataprofile import fixture_corpus, hash_corpus_dir  # noqa: E402

P1_TIMEOUT_S = 90
P2_TIMEOUT_S = 60


def make_corpus(dir_path: Path, tag: str) -> None:
    """A synthetic compiled corpus: one .bin per canonical table, authored
    contents derived from (tag, table) — two tags never hash equal. Slice
    3: the shared fixture_corpus helper, whose every file is MARKED
    synthetic in its bytes (FIXTURE_MARKER)."""
    fixture_corpus(dir_path, tag)


def spawn(role_args: list[str], env: dict) -> subprocess.Popen:
    return subprocess.Popen(
        [sys.executable, "-m", "realm.hosting", *role_args],
        cwd=str(ROOT), env=env, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True)


class TwoProcessTicketTests(unittest.TestCase):
    def test_ticket_mint_validate_across_two_processes(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            corpus_good = tmp / "corpus-good"
            corpus_bad = tmp / "corpus-bad"
            make_corpus(corpus_good, "good")
            make_corpus(corpus_bad, "bad")
            good_hash, good_profile = hash_corpus_dir(corpus_good)
            bad_hash, _ = hash_corpus_dir(corpus_bad)
            self.assertNotEqual(good_hash, bad_hash)
            self.assertNotEqual(good_profile["bytes"], 0)

            env = dict(os.environ,
                       PYTHONPATH=str(ROOT / "tools") + os.pathsep
                       + os.environ.get("PYTHONPATH", ""),
                       PYTHONDONTWRITEBYTECODE="1")
            p1 = spawn(["realm",
                        "--realm-log", str(tmp / "p1-realm.jsonl"),
                        "--lane-log", str(tmp / "p1-lane.jsonl"),
                        "--corpus-dir", str(corpus_good)], env)
            p2 = None
            try:
                ready = select.select([p1.stdout], [], [], P1_TIMEOUT_S)[0]
                if not ready:
                    self.fail(f"P1 never printed ports; stderr:\n"
                              f"{self._drain(p1)}")
                ports = json.loads(p1.stdout.readline())

                p2 = spawn(["gamehost",
                            "--realm-port", str(ports["realm_port"]),
                            "--lane-port", str(ports["lane_port"]),
                            "--game-log", str(tmp / "p2-game.jsonl"),
                            "--lane-log", str(tmp / "p2-lane.jsonl"),
                            "--gameserver-log", str(tmp / "p2-gs.jsonl"),
                            "--corpus-dir", str(corpus_good),
                            "--corpus-mismatch-dir", str(corpus_bad),
                            # The pinned cadence is 5 s (membership.py);
                            # the test bounds ack latency with the CLI knob.
                            "--beat-interval", "0.2"], env)
                out, err = p2.communicate(timeout=P2_TIMEOUT_S)
                status = json.loads(out.strip().splitlines()[-1])

                # The machine ended IN_GAME via the cross-process handoff.
                self.assertEqual(status["state"], "IN_GAME", status)
                self.assertEqual(status["welcome_cls"], "pal", status)
                self.assertEqual(status["seed"], 123456789, status)
                # The wired hello gate refused the mismatched corpus.
                self.assertEqual(status["mismatch_code"], "dataMismatch",
                                 status)
                # The boundary refused forged + replayed presentations.
                self.assertEqual(status["refusals"], ["forged", "replay"],
                                 status)
                self.assertEqual(status["refused_reasons"],
                                 ["replay", "unknown"], status)
                # Slice 3 (§9 Q10): the registry's players count is the
                # HOST's word now — P2 saw the realm's membership-acks, and
                # one of them mirrors the admitted count (1) that only the
                # boundary (never the mint) could know.
                self.assertIn(1, status["registry_players_seen"], status)
                self.assertNotIn("errors", status, status)
                self.assertTrue(status["ok"], status)

                # The wave-80 traffic-log precedent, both processes: JSONL,
                # contiguous seq, and the ticket flow visible on the wire.
                self._assert_traffic_log(tmp / "p1-realm.jsonl")
                self._assert_traffic_log(tmp / "p2-game.jsonl",
                                         expect_opcodes=("createGame",
                                                         "gameTicket"))
                # Slice 3: the membership/heartbeat report crossed the
                # lane BOTH ways (host->realm reports, realm->host acks).
                self._assert_traffic_log(tmp / "p2-lane.jsonl",
                                         expect_opcodes=("membership",))
                self._assert_traffic_log(tmp / "p1-lane.jsonl",
                                         expect_opcodes=("membership",
                                                         "membership-ack"))
                lane_records = self._read_jsonl(tmp / "p2-lane.jsonl")
                tickets_delivered = [r for r in lane_records
                                     if r.get("opcode") == "ticket"]
                self.assertTrue(tickets_delivered,
                                "the grant never crossed the lane")
            finally:
                for proc in (p2, p1):
                    if proc is not None:
                        if proc.poll() is None:
                            proc.kill()
                        try:
                            proc.wait(timeout=10)
                        except subprocess.TimeoutExpired:
                            pass
                        for stream in (proc.stdout, proc.stderr):
                            if stream is not None:
                                try:
                                    stream.close()
                                except (OSError, ValueError):
                                    pass

    # -- helpers -------------------------------------------------------------

    def _read_jsonl(self, path: Path) -> list[dict]:
        return [json.loads(line) for line in
                path.read_text().splitlines() if line.strip()]

    def _assert_traffic_log(self, path: Path,
                            expect_opcodes: tuple = ()) -> None:
        records = self._read_jsonl(path)
        self.assertTrue(records, f"{path} is empty")
        self.assertEqual([r["seq"] for r in records],
                         list(range(len(records))),
                         f"{path}: seq not contiguous from 0")
        for record in records:
            self.assertIn(record["dir"], ("send", "recv"))
            self.assertIn(record["kind"], ("text", "binary"))
            self.assertGreater(record["bytes"], 0)
        opcodes = [r["opcode"] for r in records if "opcode" in r]
        for expected in expect_opcodes:
            self.assertIn(expected, opcodes,
                          f"{path}: opcode {expected} never hit the wire "
                          f"(saw {opcodes})")

    def _drain(self, proc: subprocess.Popen) -> str:
        try:
            proc.terminate()
            _, err = proc.communicate(timeout=10)
        except (subprocess.TimeoutExpired, ValueError):
            err = ""
        return err if isinstance(err, str) else (err or "").decode(
            errors="replace")


if __name__ == "__main__":
    unittest.main(verbosity=2)
