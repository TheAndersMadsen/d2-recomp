#!/usr/bin/env python3
"""Tests for concurrent admission in ONE host process (realm slice 6).

D2NET_JOIN.md §7 item 4, delivered: GateHost serves every accepted
connection on its own thread, so one live host process admits N peers
concurrently — over REAL loopback sockets, in this process plus the
host's threads:

  * three peers walk the presentation concurrently; each gets its own
    welcome + first 0x53; the membership lane reports the full-state
    truth (1 -> 2 -> 3 -> 0) and the gate log records every decision;
  * a same-token RACE: N simultaneous presentations of one grant yield
    exactly one admission (the ONE validator's atomic single-use, the
    teeth tickets_test pins at the unit level, now proven at the
    boundary);
  * the MULTI-GAME registry: two host boundaries for two games in one
    process feed one MembershipBoard — per-game player counts stay
    per-game, and the account-level InGame bit survives a leave while
    another game still holds the account (§9 Q10's cross-game rule,
    under concurrent live admissions).

No guest boots, no Blizzard bytes: the 0x68 bytes are OUR clean-room
builder of the wave-80 layout.

Run:  python3 tests/realm/gatehost_concurrency_test.py
"""
from __future__ import annotations

import json
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2net_join, d2s_meta, membership, tickets  # noqa: E402
from realm.gatehost import D2NetJoinClient, GateHost  # noqa: E402
from realm.wire import TrafficLog  # noqa: E402

PAL_CLASS_ID = d2s_meta.CLASS_CODES.index("pal")


def _read_jsonl(path: Path) -> list[dict]:
    return [json.loads(line) for line in
            path.read_text().splitlines() if line.strip()]


class ConcurrentAdmissionTests(unittest.TestCase):
    """N peers, one process, real sockets, one validator."""

    def setUp(self) -> None:
        self.now = [1000.0]
        self.clock = lambda: self.now[0]  # noqa: E731
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.gate_log_path = Path(self.tmp.name) / "gate.jsonl"
        self.gate_log = TrafficLog(self.gate_log_path)
        self._cleanup_hosts: list[GateHost] = []

    def tearDown(self) -> None:
        for host in self._cleanup_hosts:
            host.shutdown()
            host._thread.join(timeout=5)  # noqa: SLF001
            host.gate_log.close()

    def _host(self, game: str, validator: tickets.TicketValidator,
              reporter: membership.MembershipReporter
              ) -> GateHost:
        host = GateHost(game=game, validator=validator,
                        reporter=reporter, gate_log=self.gate_log,
                        clock=self.clock)
        host.start()
        self._cleanup_hosts.append(host)
        return host

    def _validator(self) -> tickets.TicketValidator:
        return tickets.TicketValidator(clock=self.clock)

    def _authority(self, validator: tickets.TicketValidator
                   ) -> tuple[tickets.TicketAuthority, list]:
        delivered: list[tickets.TicketGrant] = []
        authority = tickets.TicketAuthority(
            deliver=lambda grant: (delivered.append(grant),
                                   validator.publish(grant)),
            clock=self.clock, ttl=60.0)
        return authority, delivered

    def _ctx(self, host: GateHost, grant: tickets.TicketGrant) -> None:
        host.welcome_ctx[grant.token] = {
            "cls": "pal",
            "game": {"name": host.game, "difficulty": 0, "expansion": True,
                     "hardcore": False},
            "seed": 123456789}

    def _wait_for(self, predicate, timeout: float = 5.0) -> None:
        deadline = time.monotonic() + timeout
        while not predicate() and time.monotonic() < deadline:
            time.sleep(0.02)
        self.assertTrue(predicate())

    def _walk_async(self, host: GateHost, grant: tickets.TicketGrant,
                    *, barrier: threading.Barrier | None = None,
                    release: threading.Event | None = None
                    ) -> tuple[D2NetJoinClient, threading.Thread, list]:
        """One concurrent joiner in a thread: present -> welcome -> 0x53,
        then hold the session open until `release`. Errors land in the
        returned list (never a dead thread)."""
        client = D2NetJoinClient("127.0.0.1", host.port)
        errors: list[Exception] = []

        def run() -> None:
            try:
                if barrier is not None:
                    barrier.wait()
                client.present(grant.token,
                               d2net_join.build_join_packet(PAL_CLASS_ID))
                welcome = client.recv_welcome()
                if welcome.get("t") != "welcome":
                    errors.append(AssertionError(f"not a welcome: {welcome}"))
                    return
                client.recv_snapshot()
            except Exception as exc:  # noqa: BLE001 — the thread's record
                errors.append(exc)
                return
            if release is not None:
                release.wait()

        thread = threading.Thread(target=run)
        thread.start()
        return client, thread, errors

    # -- N peers, one process ---------------------------------------------------

    def test_three_peers_admit_concurrently_in_one_process(self) -> None:
        validator = self._validator()
        authority, delivered = self._authority(validator)
        reports: list[membership.MembershipReport] = []
        host = self._host("g1", validator,
                          membership.MembershipReporter(
                              reports.append, game="g1", clock=self.clock))
        grants = []
        for i, (account, char) in enumerate(
                (("tester", "pal"), ("amy", "sor"), ("beno", "bar"))):
            grants.append(authority.mint("g1", account, char))
            self._ctx(host, grants[-1])
        self.assertEqual(len(delivered), 3)
        release = threading.Event()
        walked = [self._walk_async(host, grant, release=release)
                  for grant in grants]
        # All three welcome concurrently: the registry climbs 1 -> 2 -> 3.
        self._wait_for(lambda: len(reports) >= 3
                       and reports[-1].players == 3)
        self.assertEqual(sorted(reports[-1].members),
                         [("amy", "sor"), ("beno", "bar"),
                          ("tester", "pal")])
        release.set()
        for client, thread, errors in walked:
            thread.join(timeout=5)
            self.assertEqual(errors, [])
            client.close()
        # Every leave reported: the registry drains to the empty truth.
        self._wait_for(lambda: reports[-1].players == 0)
        # Every decision hit the gate log; all three grants consumed.
        records = _read_jsonl(self.gate_log_path)
        self.assertEqual([r["admitted"] for r in records],
                         [True, True, True])
        for grant in grants:
            with self.assertRaises(tickets.TicketRefused) as caught:
                validator.validate(grant.token, game="g1")
            self.assertEqual(caught.exception.reason, "replay")

    def test_same_token_race_admits_exactly_once(self) -> None:
        """Four simultaneous presentations of ONE grant at the boundary:
        exactly one welcome — the unit-level single-use race (tickets
        test) proven through the REAL socket path."""
        validator = self._validator()
        authority, delivered = self._authority(validator)
        reports: list[membership.MembershipReport] = []
        host = self._host("g1", validator,
                          membership.MembershipReporter(
                              reports.append, game="g1", clock=self.clock))
        grant = authority.mint("g1", "tester", "chara")
        self._ctx(host, grant)
        barrier = threading.Barrier(4)
        outcomes: list[tuple[D2NetJoinClient, threading.Thread, list]] = [
            self._walk_async(host, grant, barrier=barrier)
            for _ in range(4)]
        for _client, thread, _errors in outcomes:
            thread.join(timeout=5)
        errors = [e for _c, _t, errs in outcomes for e in errs]
        welcomed = [client for client, _t, errs in outcomes if not errs]
        refused = [client for client, _t, errs in outcomes if errs]
        self.assertEqual(len(welcomed), 1)
        self.assertEqual(len(refused), 3)
        self.assertTrue(all(isinstance(e, ConnectionError) for e in errors))
        self._wait_for(lambda: len(host.gate.decisions) == 4)
        verdicts = sorted(d.admitted for d in host.gate.decisions)
        self.assertEqual(verdicts, [False, False, False, True])
        records = _read_jsonl(self.gate_log_path)
        self.assertEqual(sorted(r["admitted"] for r in records),
                         [False, False, False, True])
        self.assertEqual([r["reason"] for r in records if not r["admitted"]],
                         ["replay", "replay", "replay"])
        for client, _t, _e in outcomes:
            client.close()
        # The one admission joined; nobody else moved the registry.
        self._wait_for(lambda: reports and reports[-1].players == 0)
        self.assertEqual(sorted({r.players for r in reports}), [0, 1])

    # -- the multi-game registry under concurrent admissions -----------------

    def test_multi_game_registry_tracks_concurrent_admissions(self) -> None:
        """Two boundaries, two games, one process, one board: per-game
        counts stay per-game, and the account-level InGame bit stays lit
        while ANY game holds the account (§9 Q10) — proven under
        concurrent live admissions, not just unit reports."""
        board = membership.MembershipBoard(clock=self.clock)
        reports: list[membership.MembershipReport] = []
        sink_lock = threading.Lock()

        def sink(report: membership.MembershipReport) -> None:
            with sink_lock:
                reports.append(report)
                board.apply(report)

        v1, v2 = self._validator(), self._validator()
        a1, _d1 = self._authority(v1)
        a2, _d2 = self._authority(v2)
        host1 = self._host("g1", v1,
                           membership.MembershipReporter(
                               sink, game="g1", clock=self.clock))
        host2 = self._host("g2", v2,
                           membership.MembershipReporter(
                               sink, game="g2", clock=self.clock))
        g1_grants = [a1.mint("g1", "tester", "pal"),
                     a1.mint("g1", "amy", "sor")]
        for grant in g1_grants:
            self._ctx(host1, grant)
        g2_grant = a2.mint("g2", "tester", "bar")   # SAME account, game 2
        self._ctx(host2, g2_grant)
        release = threading.Event()
        walked1 = [self._walk_async(host1, grant, release=release)
                   for grant in g1_grants]
        walked2 = [self._walk_async(host2, g2_grant, release=release)]
        self._wait_for(lambda: board.players("g1") == 2
                       and board.players("g2") == 1)
        self.assertTrue(board.in_game("tester"))
        self.assertTrue(board.in_game("amy"))
        # g1 drains; the account g2 still holds keeps its InGame bit.
        for client, _t, _e in walked1:
            client.close()
        self._wait_for(lambda: board.players("g1") == 0)
        self.assertFalse(board.in_game("amy"))
        self.assertTrue(board.in_game("tester"))    # g2 still holds it
        self.assertEqual(board.players("g2"), 1)
        # The last leave darkens the bit.
        for client, _t, _e in walked2:
            client.close()
        self._wait_for(lambda: board.players("g2") == 0)
        self.assertFalse(board.in_game("tester"))
        release.set()
        for _client, thread, _e in walked1 + walked2:
            thread.join(timeout=5)
        self.assertEqual(sorted(board.players(g) for g in ("g1", "g2")),
                         [0, 0])


if __name__ == "__main__":
    unittest.main()
