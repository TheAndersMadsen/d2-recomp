#!/usr/bin/env python3
"""Tests for tools/realm/gatehost.py (realm slice 4): the D2Net join
boundary on a REAL socket.

Two layers:

 * GateHostSocketTests — the gate, its listener, the presentation
   carrier and the first 0x53 snapshot, exercised over loopback TCP in
   one process (threads). Every refusal leg of the gate is proven at the
   socket: the client gets a clean close with NO bytes back, and the
   reason lands in the gate log.

 * CrossProcessJoinTests — P1 (realm) + P2 (gatehost) as separate OS
   processes, the JOINING CLIENT in this test process: the full walk
   realm session -> ticket -> game-socket welcome -> first 0x53 snapshot
   decode over real sockets, plus the fault-injection legs (wrong-game
   ticket, expired ticket, host killed mid-join) with clean error states
   and the registry never moving for a refused/killed peer.

No guest boots, no Blizzard bytes: corpora are the MARKED synthetic
fixtures (dataprofile.policy); the 0x68 bytes are OUR clean-room builder
of the wave-80 layout.

Run:  python3 tests/realm/gatehost_test.py
"""
from __future__ import annotations

import json
import os
import select
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2net_join, d2s_meta, membership, tickets  # noqa: E402
from realm.dataprofile import fixture_corpus, hash_corpus_dir  # noqa: E402
from realm.framing import FRAME_KIND_TEXT, Frame  # noqa: E402
from realm.gatehost import (D2NetJoinClient, FIRST_SNAPSHOT_TICK,  # noqa: E402
                            JOINER_UNIT_ID, GateHost,
                            REASON_BAD_PRESENTATION,
                            joiner_snapshot_unit)
from realm.hosting import _walk  # noqa: E402
from realm.session import RealmSession, SessionState  # noqa: E402
from realm.snapshot import decode_snapshot, encode_snapshot  # noqa: E402
from realm.wire import FramePort, TrafficLog  # noqa: E402

PAL_CLASS_ID = d2s_meta.CLASS_CODES.index("pal")
SNAPSHOT_WIRE_BYTES = 7 + 16   # the first snapshot: header + one unit


def _read_jsonl(path: Path) -> list[dict]:
    return [json.loads(line) for line in
            path.read_text().splitlines() if line.strip()]


class GateHostSocketTests(unittest.TestCase):
    """The gate over loopback TCP, the listener on a thread."""

    def setUp(self) -> None:
        self.now = [1000.0]
        clock = lambda: self.now[0]  # noqa: E731
        self.validator = tickets.TicketValidator(clock=clock)
        self.reports: list[membership.MembershipReport] = []
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.gate_log_path = Path(self.tmp.name) / "gate.jsonl"
        self.gate_log = TrafficLog(self.gate_log_path)
        self.host = GateHost(
            game="g1", validator=self.validator,
            reporter=membership.MembershipReporter(self.reports.append,
                                                   game="g1", clock=clock),
            gate_log=self.gate_log, clock=clock)
        self.host.start()
        self.addCleanup(self._teardown_host)
        self.seen: list[tickets.TicketGrant] = []
        self.authority = tickets.TicketAuthority(
            deliver=self.seen.append, clock=clock, ttl=60.0)

    def _teardown_host(self) -> None:
        self.host.shutdown()
        self.host._thread.join(timeout=2)  # noqa: SLF001
        self.gate_log.close()

    def _mint(self, game: str = "g1", *, account: str = "tester",
              char: str = "chara", cls: str = "pal",
              with_ctx: bool = True) -> tickets.TicketGrant:
        grant = self.authority.mint(game, account, char)
        if with_ctx:
            self.host.welcome_ctx[grant.token] = {
                "cls": cls,
                "game": {"name": game, "difficulty": 0, "expansion": True,
                         "hardcore": False},
                "seed": 123456789}
        self.validator.publish(grant)
        return grant

    def _wait_reports(self, count: int, timeout: float = 5.0) -> None:
        deadline = time.monotonic() + timeout
        while len(self.reports) < count and time.monotonic() < deadline:
            time.sleep(0.02)
        self.assertGreaterEqual(len(self.reports), count)

    def _decisions(self) -> list[dict]:
        return _read_jsonl(self.gate_log_path)

    def _expect_refused(self, token: str, packet: bytes) -> None:
        """A refused presentation: the connection closes with NOTHING
        back (D2NET_JOIN.md §5 — no close code, never a session)."""
        client = D2NetJoinClient("127.0.0.1", self.host.port)
        client.present(token, packet)
        with self.assertRaises(ConnectionError):
            client.recv_welcome()
        client.close()

    # -- the admitted walk ---------------------------------------------------

    def test_admitted_join_gets_welcome_then_first_snapshot(self):
        grant = self._mint()
        client = D2NetJoinClient("127.0.0.1", self.host.port)
        client.present(grant.token,
                       d2net_join.build_join_packet(PAL_CLASS_ID))
        welcome = client.recv_welcome()
        self.assertEqual(welcome["t"], "welcome")
        self.assertEqual(welcome["cls"], "pal")
        self.assertEqual(welcome["seed"], 123456789)
        self.assertEqual(welcome["game"]["name"], "g1")
        # The first 0x53: raw world-state bytes, decodable, the joiner's
        # own unit seeded (§1.7.4's motion/life plane).
        tick, units = decode_snapshot(client.recv_snapshot())
        self.assertEqual(tick, FIRST_SNAPSHOT_TICK)
        self.assertEqual([u.id for u in units], [JOINER_UNIT_ID])
        # The admission is the boundary's membership word (§9 Q10)...
        self._wait_reports(1)
        self.assertEqual(self.reports[0].players, 1)
        self.assertEqual(self.reports[0].members, (("tester", "chara"),))
        # ...and the leave follows the peer going away.
        client.close()
        self._wait_reports(2)
        self.assertEqual(self.reports[1].players, 0)
        # Every decision hit the gate log; tokens never did.
        records = self._decisions()
        self.assertEqual([(r["admitted"], r["reason"]) for r in records],
                         [(True, None)])
        self.assertNotIn(grant.token, json.dumps(records))

    def test_admission_consumes_the_grant_in_the_one_validator(self):
        grant = self._mint()
        client = D2NetJoinClient("127.0.0.1", self.host.port)
        client.present(grant.token, d2net_join.build_join_packet(1))
        self.assertEqual(client.recv_welcome()["t"], "welcome")
        client.close()
        with self.assertRaises(tickets.TicketRefused) as caught:
            self.validator.validate(grant.token, game="g1")
        self.assertEqual(caught.exception.reason, "replay")

    def test_url_form_resolves_to_the_presentation(self):
        grant = self._mint()
        url = self.host.url_for(grant.token)
        parts = urlsplit(url)
        self.assertEqual(parts.port, self.host.port)
        self.assertEqual(parse_qs(parts.query)["ticket"][0], grant.token)

    # -- the refusal legs, each at the socket ---------------------------------

    def test_forged_token_refused_unknown(self):
        self._mint()
        self._expect_refused("f" * 32, d2net_join.build_join_packet(1))
        self.assertEqual(self.host.refusals[-1]["reason"], "unknown")
        self.assertEqual([r["reason"] for r in self._decisions()],
                         ["unknown"])
        # A refusal reports nothing: the reporter never fired.
        self.assertEqual(self.reports, [])

    def test_wrong_game_ticket_refused(self):
        self._mint()                    # the gate hosts g1
        stray = self._mint("g2")        # ...this ticket was minted for g2
        self._expect_refused(stray.token, d2net_join.build_join_packet(1))
        self.assertEqual(self.host.refusals[-1]["reason"], "wrong-game")

    def test_expired_ticket_refused(self):
        grant = self._mint()
        self.now[0] += 61.0   # past the mint's TTL on the gate's clock
        self._expect_refused(grant.token, d2net_join.build_join_packet(1))
        self.assertEqual(self.host.refusals[-1]["reason"], "expired")

    def test_replayed_ticket_refused(self):
        grant = self._mint()
        first = D2NetJoinClient("127.0.0.1", self.host.port)
        first.present(grant.token, d2net_join.build_join_packet(1))
        self.assertEqual(first.recv_welcome()["t"], "welcome")
        first.close()         # one peer at a time; then the replay:
        self._expect_refused(grant.token, d2net_join.build_join_packet(1))
        self.assertEqual(self.host.refusals[-1]["reason"], "replay")

    def test_bad_join_bytes_refused_and_grant_not_burned(self):
        grant = self._mint()
        junk = b"\x67" + bytes(36)   # wrong opcode, right size
        self._expect_refused(grant.token, junk)
        self.assertEqual(self.host.refusals[-1]["reason"], "bad-join-info")
        # The packet leg short-circuits BEFORE the ticket leg: the grant
        # is still good and admits with the REAL packet.
        client = D2NetJoinClient("127.0.0.1", self.host.port)
        client.present(grant.token, d2net_join.build_join_packet(1))
        self.assertEqual(client.recv_welcome()["t"], "welcome")

    def test_wrong_join_version_refused(self):
        grant = self._mint()
        self._expect_refused(grant.token,
                             d2net_join.build_join_packet(1, game_version=13))
        self.assertEqual(self.host.refusals[-1]["reason"], "bad-join-info")

    def test_carrier_text_as_join_refused_bad_presentation(self):
        grant = self._mint()
        client = D2NetJoinClient("127.0.0.1", self.host.port)
        client.send_open(grant.token)
        client._port.send_frame(  # noqa: SLF001 — a malformed CARRIER:
            Frame.from_json({"t": "join", "stub": True}))  # text, not 0x68
        with self.assertRaises(ConnectionError):
            client.recv_welcome()
        client.close()
        self.assertEqual(self.host.refusals[-1]["reason"],
                         REASON_BAD_PRESENTATION)

    def test_validated_grant_without_context_refuses_clean(self):
        # Published grant, but this host never got a welcome context for
        # it (the finding-16 posture): no KeyError, a clean refusal.
        grant = self._mint(with_ctx=False)
        self._expect_refused(grant.token, d2net_join.build_join_packet(1))
        self.assertEqual(self.host.refusals[-1]["reason"], "unknown")

    def test_client_leaving_mid_presentation_is_a_gate_log_record(self):
        grant = self._mint()
        client = D2NetJoinClient("127.0.0.1", self.host.port)
        client.send_open(grant.token)
        client.close()        # never sends the 0x68
        deadline = time.monotonic() + 5.0
        while not self.host.refusals and time.monotonic() < deadline:
            time.sleep(0.02)
        self.assertEqual(self.host.refusals[-1]["reason"],
                         REASON_BAD_PRESENTATION)
        # The grant was never evaluated, never burned.
        self.assertNotIn(grant.token, self.validator._used)  # noqa: SLF001


class CrossProcessJoinTests(unittest.TestCase):
    """P1 realm + P2 gatehost as OS processes; THIS process is the
    joining client. The first real integration: realm session -> ticket
    -> game-socket welcome -> first 0x53 snapshot, over real sockets."""

    P1_TIMEOUT_S = 90
    P2_TIMEOUT_S = 60
    TICKET_TTL_S = 3.0     # the expiry fault leg's budget (mint->present)

    def _spawn(self, role_args: list[str]) -> subprocess.Popen:
        env = dict(os.environ,
                   PYTHONPATH=str(ROOT / "tools") + os.pathsep
                   + os.environ.get("PYTHONPATH", ""),
                   PYTHONDONTWRITEBYTECODE="1")
        return subprocess.Popen(
            [sys.executable, "-m", *role_args],
            cwd=str(ROOT), env=env, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, text=True)

    def _readline(self, proc: subprocess.Popen, *,
                  timeout: float) -> str:
        ready = select.select([proc.stdout], [], [], timeout)[0]
        if not ready:
            self.fail(f"process never printed its first line: "
                      f"{self._drain_stderr(proc)}")
        line = proc.stdout.readline()
        if not line:
            self.fail(f"process died before printing: "
                      f"{self._drain_stderr(proc)}")
        return line

    def _drain_stderr(self, proc: subprocess.Popen) -> str:
        if proc.poll() is None:
            return ""
        try:
            _, err = proc.communicate(timeout=10)
        except (subprocess.TimeoutExpired, ValueError):
            return ""
        return err if isinstance(err, str) else (err or "").decode(
            errors="replace")

    def _cleanup(self, procs: list[subprocess.Popen | None]) -> None:
        for proc in procs:
            if proc is None:
                continue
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

    def _realm_connect(self, port: int, log: Path) -> tuple[FramePort,
                                                            RealmSession]:
        client = FramePort.connect("127.0.0.1", port,
                                   logger=TrafficLog(log))
        session = RealmSession(sender=lambda env: client.send_frame(
            Frame.from_json(env)))
        return client, session

    def _pump_env(self, client: FramePort, session: RealmSession) -> dict:
        frame = client.recv_frame(timeout=15.0)
        if frame is None:
            raise ConnectionError("realm closed the connection")
        if frame.kind != FRAME_KIND_TEXT:
            raise ValueError("unexpected binary realm frame")
        return session.on_envelope(frame.json())

    def _registry_players(self, client: FramePort, session: RealmSession,
                          game: str, want: int, *,
                          budget_s: float = 10.0) -> None:
        """Poll listGames until the registry reports `want` players for
        `game` — the membership lane is async, the count is the host's
        word crossing it."""
        deadline = time.monotonic() + budget_s
        last = None
        while time.monotonic() < deadline:
            session.list_games()
            env = self._pump_env(client, session)
            self.assertEqual(env["t"], "games")
            for entry in env["games"]:
                if entry["name"] == game:
                    last = entry
                    if entry["players"] == want:
                        return
            time.sleep(0.1)
        self.fail(f"registry players for {game!r} never reached {want} "
                  f"(last: {last})")

    def _assert_traffic_log(self, path: Path, *,
                            expect_opcodes: tuple = ()) -> None:
        records = _read_jsonl(path)
        self.assertTrue(records, f"{path} is empty")
        self.assertEqual([r["seq"] for r in records],
                         list(range(len(records))),
                         f"{path}: seq not contiguous from 0")
        opcodes = [r["opcode"] for r in records if "opcode" in r]
        for expected in expect_opcodes:
            self.assertIn(expected, opcodes,
                          f"{path}: opcode {expected} never hit the wire "
                          f"(saw {opcodes})")

    def _expect_refused_clean(self, token: str, gate_port: int) -> None:
        joiner = D2NetJoinClient("127.0.0.1", gate_port)
        joiner.present(token, d2net_join.build_join_packet(PAL_CLASS_ID))
        with self.assertRaises(ConnectionError):
            joiner.recv_welcome()
        joiner.close()

    def _fresh_walk(self, client: FramePort, *, good_hash: str,
                    good_profile: dict, game: str, join: bool = False
                    ) -> tuple[RealmSession, dict]:
        """A fresh client machine over the SAME realm socket (the server's
        conn state persists — P1 serves one connection): the honest way to
        request another game, since the pinned machine has no down-
        transition from IN_GAME (client game commands are a later slice)."""
        session = RealmSession(sender=lambda env: client.send_frame(
            Frame.from_json(env)))
        token_env = _walk(session, client, data_hash=good_hash,
                          profile=good_profile, account="tester",
                          password="pw3", char="chara", game=game,
                          join=join)
        return session, token_env

    def test_join_walk_over_real_sockets_and_fault_injection(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            corpus = tmp / "corpus"
            fixture_corpus(corpus, "gatehost")
            good_hash, good_profile = hash_corpus_dir(corpus)

            p1 = self._spawn(["realm.hosting", "realm",
                              "--realm-log", str(tmp / "p1-realm.jsonl"),
                              "--lane-log", str(tmp / "p1-lane.jsonl"),
                              "--corpus-dir", str(corpus),
                              "--ticket-ttl", str(self.TICKET_TTL_S)])
            p2 = None
            try:
                ports = json.loads(self._readline(
                    p1, timeout=self.P1_TIMEOUT_S))
                p2 = self._spawn(["realm.gatehost",
                                  "--lane-port", str(ports["lane_port"]),
                                  "--game", "g1",
                                  "--gameserver-log",
                                  str(tmp / "p2-gameserver.jsonl"),
                                  "--lane-log", str(tmp / "p2-lane.jsonl"),
                                  "--gate-log", str(tmp / "p2-gate.jsonl"),
                                  "--beat-interval", "0.2"])
                gate = json.loads(self._readline(
                    p2, timeout=self.P2_TIMEOUT_S))
                gate_port = gate["port"]

                # -- the good walk: realm session -> ticket -------------
                client, session = self._realm_connect(
                    ports["realm_port"], tmp / "client-realm.jsonl")
                token_env = _walk(session, client, data_hash=good_hash,
                                  profile=good_profile, account="tester",
                                  password="pw3", char="chara", game="g1")
                self.assertIs(session.state, SessionState.TICKETED)
                # Address routing: the registry names the gate's socket.
                self.assertEqual(token_env["game"]["host"],
                                 f"127.0.0.1:{gate_port}")
                token = token_env["ticket"]

                # -- the presentation: open + raw 0x68 -> welcome -> 0x53
                session.open_game_socket()          # TICKETED -> JOINING
                joiner = D2NetJoinClient("127.0.0.1", gate_port,
                                         logger=TrafficLog(
                                             tmp / "client-game.jsonl"))
                joiner.present(token,
                               d2net_join.build_join_packet(PAL_CLASS_ID))
                welcome = joiner.recv_welcome()
                session.on_game_envelope(welcome)   # JOINING -> IN_GAME
                self.assertIs(session.state, SessionState.IN_GAME)
                self.assertEqual(welcome["cls"], "pal")
                self.assertEqual(welcome["seed"], 123456789)
                tick, units = decode_snapshot(joiner.recv_snapshot())
                self.assertEqual(tick, FIRST_SNAPSHOT_TICK)
                self.assertEqual([u.id for u in units], [JOINER_UNIT_ID])

                # The host's word crossed the lane: the registry's count
                # is 1 for a game this process never minted a member for.
                self._registry_players(client, session, "g1", 1)
                joiner.close()                       # the leave
                self._registry_players(client, session, "g1", 0)

                # -- fault: WRONG-GAME ticket ---------------------------
                # A fresh walk mints a ticket for a game this gate does
                # not host (delivered over the same lane, published by
                # the same validator): the gate refuses it wrong-game.
                _session2, wrong = self._fresh_walk(
                    client, good_hash=good_hash, good_profile=good_profile,
                    game="g2")
                self._expect_refused_clean(wrong["ticket"], gate_port)

                # -- fault: EXPIRED ticket ------------------------------
                # A fresh g1 ticket, presented after its TTL: expired.
                _session3, stale = self._fresh_walk(
                    client, good_hash=good_hash, good_profile=good_profile,
                    game="g1", join=True)
                time.sleep(self.TICKET_TTL_S + 0.6)
                self._expect_refused_clean(stale["ticket"], gate_port)

                # -- fault: HOST KILLED MID-JOIN ------------------------
                # The presentation is half-done (open sent, no 0x68): the
                # gate can never admit; kill the host. The client sees a
                # clean connection error — never a hang, never a welcome.
                _session4, mid = self._fresh_walk(
                    client, good_hash=good_hash, good_profile=good_profile,
                    game="g1", join=True)
                half = D2NetJoinClient("127.0.0.1", gate_port)
                half.send_open(mid["ticket"])
                p2.kill()
                p2.wait(timeout=15)
                with self.assertRaises(ConnectionError):
                    half.recv_welcome()
                half.close()
                # The killed peer never admitted: the registry never
                # moved (P1 still runs; the boundary reported nothing).
                self._registry_players(client, session, "g1", 0)

                # -- the operator surface: the gate log -----------------
                decisions = _read_jsonl(tmp / "p2-gate.jsonl")
                self.assertEqual(
                    [(d["admitted"], d["reason"]) for d in decisions],
                    [(True, None), (False, "wrong-game"),
                     (False, "expired")], decisions)
                self.assertNotIn(mid["ticket"], json.dumps(decisions))

                # -- the wave-80 traffic-log precedent ------------------
                self._assert_traffic_log(tmp / "client-realm.jsonl",
                                         expect_opcodes=("gameTicket",))
                self._assert_traffic_log(tmp / "client-game.jsonl",
                                         expect_opcodes=("welcome",))
                self._assert_traffic_log(tmp / "p2-gameserver.jsonl",
                                         expect_opcodes=("open", "welcome"))
                gs_records = _read_jsonl(tmp / "p2-gameserver.jsonl")
                binary_sizes = [r["bytes"] for r in gs_records
                                if r["kind"] == "binary"]
                # The RAW 0x68 rode binary frames (37 B each)...
                self.assertIn(37, binary_sizes)
                # ...and exactly ONE first-snapshot (23 B) ever crossed.
                self.assertEqual(binary_sizes.count(SNAPSHOT_WIRE_BYTES), 1)
                # The membership loop crossed the lane BOTH ways.
                self._assert_traffic_log(tmp / "p2-lane.jsonl",
                                         expect_opcodes=("membership",
                                                         "membership-ack"))
                self._assert_traffic_log(tmp / "p1-lane.jsonl",
                                         expect_opcodes=("membership",
                                                         "membership-ack"))
                client.close()
            finally:
                self._cleanup([p2, p1])

    def test_gatehost_exits_clean_when_the_realm_dies(self):
        """Lane EOF = the realm is gone: the gatehost stops serving,
        prints its status, exits 0 — a gameserver hosts nothing alone."""
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            p1 = self._spawn(["realm.hosting", "realm",
                              "--realm-log", str(tmp / "p1-realm.jsonl"),
                              "--lane-log", str(tmp / "p1-lane.jsonl")])
            p2 = None
            try:
                ports = json.loads(self._readline(
                    p1, timeout=self.P1_TIMEOUT_S))
                p2 = self._spawn(["realm.gatehost",
                                  "--lane-port", str(ports["lane_port"]),
                                  "--game", "g1",
                                  "--gameserver-log",
                                  str(tmp / "p2-gameserver.jsonl"),
                                  "--lane-log", str(tmp / "p2-lane.jsonl"),
                                  "--gate-log", str(tmp / "p2-gate.jsonl"),
                                  "--beat-interval", "0.1"])
                gate = json.loads(self._readline(
                    p2, timeout=self.P2_TIMEOUT_S))
                self.assertIn("port", gate)
                time.sleep(0.8)   # let heartbeat beats cross the lane
                p1.terminate()               # the realm goes away...
                out, err = p2.communicate(timeout=self.P2_TIMEOUT_S)
                self.assertEqual(p2.returncode, 0, (out, err))
                status = json.loads(out.strip().splitlines()[-1])
                self.assertTrue(status["ok"], status)
                self.assertEqual(status["game"], "g1")
                self.assertEqual(status["admissions"], [])
                self.assertEqual(status["refused_reasons"], [])
                # The beats DID hit the wire (the ack side of this loop is
                # proven by the walk test; a client-less realm never pumps
                # its lane, so no ack can exist here — P1's topology).
                self._assert_traffic_log(tmp / "p2-lane.jsonl",
                                         expect_opcodes=("membership",))
            finally:
                self._cleanup([p2, p1])


class SnapshotShapeTests(unittest.TestCase):
    """The first snapshot's pinned truth (ours to choose, frozen here)."""

    def test_joiner_unit_encodes_to_the_pinned_shape(self):
        wire = encode_snapshot(FIRST_SNAPSHOT_TICK,
                               [joiner_snapshot_unit()])
        self.assertEqual(len(wire), SNAPSHOT_WIRE_BYTES)
        tick, units = decode_snapshot(wire)
        self.assertEqual(tick, FIRST_SNAPSHOT_TICK)
        unit = units[0]
        self.assertEqual(unit.id, JOINER_UNIT_ID)
        self.assertEqual(unit.mode_name(), "WL")
        self.assertEqual(unit.hp, 255)


if __name__ == "__main__":
    unittest.main(verbosity=2)
