#!/usr/bin/env python3
"""Tests for tools/realm/adapter_tap.py (realm slice 5): the winsock-
adapter stream tap and the gate replay harness.

Layers, bottom up:

 * AdapterLogSchemaTests — the tap speaks the EXACT per-call JSONL
   schema runtime/src/winsock_adapters.c writes: field order, "%08x"
   tokens, seq contiguous from 0, the n == rc == len(hex)/2 invariant,
   MSG_PEEK moving no bytes, failed calls moving no bytes, recv rc==0
   ending the stream. The log's own corruption surface: a seq gap, a
   payload-length mismatch and a torn line MID-file are hard refusals
   (a gate never decides from a suspect stream); a torn FINAL line is
   the crash-mid-write case and is flagged, ending the stream there.

 * TapReplayTests — recorded adapter traffic feeds GateHost's REAL
   serving path (serve_frames, the same code a live socket walks) via
   ReplayPort: the admitted walk over fragmented and merged recv
   records; the fault legs — a join frame truncated by a lost record,
   a torn log tail, a short header, a text frame where the 0x68
   belongs — refusing bad-presentation with NOTHING back; interleaved
   clients demuxing per guest socket token down to BYTE fragments that
   interleave across tokens; the guest-side reconnect mapping (a
   refused attempt dies with its token; the retry is a NEW token with
   a FRESH ticket — tickets.py §5.4 — and nothing of the dead
   attempt's stream leaks into it); the 4-tuple pairing of host-side
   and joiner-side views.

No guest boots, no Blizzard bytes: the 0x68 bytes are OUR clean-room
builder of the wave-80 layout; the adapter records are OUR schema.

Run:  python3 tests/realm/adapter_tap_test.py
"""
from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2net_join, d2s_meta, membership, tickets  # noqa: E402
from realm.adapter_tap import (AdapterLog, AdapterTap, ReplayPort,  # noqa: E402
                               TapError, pair_connections,
                               replay_connection, replay_log)
from realm.framing import (FRAME_KIND_BINARY, FRAME_KIND_TEXT,  # noqa: E402
                           Frame, FramingError, encode as frame_encode)
from realm.gatehost import (GateHost, REASON_BAD_PRESENTATION,  # noqa: E402
                            joiner_snapshot_unit)
from realm.messages import GAME, S2C, spec_sample  # noqa: E402
from realm.session import RealmSession, SessionState  # noqa: E402
from realm.snapshot import decode_snapshot  # noqa: E402
from realm.wire import TrafficLog  # noqa: E402

PAL_CLASS = d2s_meta.CLASS_CODES.index("pal")
LISTENER = 0x5300000A
HOST_LOCAL = "127.0.0.1:4000"


def _read_jsonl(path: Path) -> list[dict]:
    return [json.loads(line) for line in
            path.read_text().splitlines() if line.strip()]


class AdapterLogSchemaTests(unittest.TestCase):
    """The exact record framing the C adapters write, pinned end to end."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name) / "winsock.jsonl"

    def _write(self, build) -> None:
        with AdapterLog(self.path) as log:
            self.log = log
            build(log)

    def test_recv_record_field_order_and_invariants(self) -> None:
        def build(log: AdapterLog) -> None:
            log.t = 12.5
            log.recv(0x53000002, b"\x01\x02\x03", local=HOST_LOCAL,
                     peer="127.0.0.1:51000")
        self._write(build)
        (rec,) = _read_jsonl(self.path)
        # The C writer's order: seq,t,tid,api,sock,len,flags,rc,local,
        # peer,n,hex (log_begin's head, then the transfer body).
        self.assertEqual(
            list(rec), ["seq", "t", "tid", "api", "sock", "len", "flags",
                        "rc", "local", "peer", "n", "hex"])
        self.assertEqual(rec["seq"], 0)
        self.assertEqual(rec["t"], 12.5)
        self.assertEqual(rec["sock"], "53000002")   # "%08x", like the C
        self.assertEqual(rec["rc"], 3)
        self.assertEqual(rec["n"], 3)
        self.assertEqual(rec["hex"], "010203")

    def test_accept_record_field_order(self) -> None:
        def build(log: AdapterLog) -> None:
            log.t = 1.0
            log.listen(LISTENER, backlog=25, local="0.0.0.0:4000")
            log.t = 2.0
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51000")
        self._write(build)
        listen_rec, accept_rec = _read_jsonl(self.path)
        self.assertEqual(
            list(accept_rec),
            ["seq", "t", "tid", "api", "sock", "local", "peer", "new",
             "rc"])
        self.assertEqual(accept_rec["sock"], AdapterLog.token(LISTENER))
        self.assertEqual(accept_rec["new"], "53000002")
        self.assertEqual(accept_rec["rc"], 0x53000002)  # the token, as a number

    def test_seq_contiguous_from_zero(self) -> None:
        def build(log: AdapterLog) -> None:
            log.listen(LISTENER, backlog=25, local="0.0.0.0:4000")
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51000")
            log.closesocket(0x53000002)
        self._write(build)
        tap = AdapterTap()
        tap.feed_path(self.path)
        self.assertEqual([rec["seq"] for rec in _read_jsonl(self.path)],
                         [0, 1, 2])
        self.assertEqual(tap.records, 3)
        self.assertEqual(tap.ignored, 1)          # the listen record
        conn = tap.connection("53000002")
        self.assertTrue(conn.closed and conn.ended)

    def test_seq_gap_is_a_hard_refusal(self) -> None:
        self._write(lambda log: (
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51000"),
            log.recv(0x53000002, b"\x68", local=HOST_LOCAL,
                     peer="127.0.0.1:51000"),
            log.recv(0x53000002, b"\x00", local=HOST_LOCAL,
                     peer="127.0.0.1:51000")))
        lines = self.path.read_text().splitlines()
        self.path.write_text(
            lines[0] + "\n" + lines[2] + "\n")    # drop the middle record
        with self.assertRaises(TapError):
            AdapterTap().feed_path(self.path)

    def test_payload_length_mismatch_is_a_hard_refusal(self) -> None:
        self._write(lambda log: log.accept(
            LISTENER, 0x53000002, local=HOST_LOCAL, peer="127.0.0.1:51000"))
        # Tampered record: rc claims 5 bytes the hex does not carry.
        self.path.write_text(json.dumps(
            {"seq": 1, "t": 1.0, "tid": 1, "api": "recv",
             "sock": "53000002", "len": 8, "flags": 0, "rc": 5,
             "local": HOST_LOCAL, "peer": "127.0.0.1:51000", "n": 5,
             "hex": "0102"}) + "\n")
        with self.assertRaises(TapError):
            AdapterTap().feed_path(self.path)

    def test_torn_final_line_is_the_crash_case(self) -> None:
        self._write(lambda log: log.accept(
            LISTENER, 0x53000002, local=HOST_LOCAL, peer="127.0.0.1:51000"))
        whole = self.path.read_text()
        # The writer died mid-record: half a last line, no newline.
        self.path.write_text(whole + '{"seq":1,"t":1.0,"tid":1,"api":"re')
        tap = AdapterTap()
        tap.feed_path(self.path)
        self.assertEqual(tap.torn_tail, 1)
        self.assertEqual(tap.records, 1)          # everything before survives

    def test_torn_line_mid_file_is_a_hard_refusal(self) -> None:
        self._write(lambda log: log.accept(
            LISTENER, 0x53000002, local=HOST_LOCAL, peer="127.0.0.1:51000"))
        whole = self.path.read_text()
        self.path.write_text(
            whole + '{"seq":1,"t":1.0,"tid":1,"api":"re\n' +
            '{"seq":2,"t":1.0,"tid":1,"api":"closesocket",'
            '"sock":"53000002","rc":0}\n')
        with self.assertRaises(TapError):
            AdapterTap().feed_path(self.path)

    def test_msg_peek_moves_no_bytes(self) -> None:
        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51000")
            log.recv(0x53000002, b"\x68", local=HOST_LOCAL,
                     peer="127.0.0.1:51000", flags=2)
            log.recv(0x53000002, b"\x68", local=HOST_LOCAL,
                     peer="127.0.0.1:51000")
        self._write(build)
        tap = AdapterTap()
        tap.feed_path(self.path)
        conn = tap.connection("53000002")
        self.assertEqual(conn.peek_calls, 1)
        self.assertEqual(bytes(conn.inbound), b"\x68")   # exactly once

    def test_failed_call_moves_no_bytes(self) -> None:
        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51000")
            log.recv(0x53000002, b"", local=HOST_LOCAL,
                     peer="127.0.0.1:51000", err=10058)  # WSAESHUTDOWN
        self._write(build)
        tap = AdapterTap()
        tap.feed_path(self.path)
        conn = tap.connection("53000002")
        self.assertEqual(conn.failed_calls, 1)
        self.assertEqual(len(conn.inbound), 0)
        self.assertFalse(conn.saw_eof)

    def test_recv_zero_is_the_peer_eof(self) -> None:
        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51000")
            log.recv(0x53000002, b"", local=HOST_LOCAL,
                     peer="127.0.0.1:51000")
        self._write(build)
        tap = AdapterTap()
        tap.feed_path(self.path)
        conn = tap.connection("53000002")
        self.assertTrue(conn.saw_eof and conn.ended)
        self.assertFalse(conn.closed)             # the guest never closed


class TapReplayTests(unittest.TestCase):
    """Recorded adapter traffic -> tap -> GateHost's ONE serving path."""

    def setUp(self) -> None:
        self.now = [1000.0]
        clock = lambda: self.now[0]  # noqa: E731
        self.validator = tickets.TicketValidator(clock=clock)
        self.seen: list[tickets.TicketGrant] = []
        self.authority = tickets.TicketAuthority(
            deliver=self.seen.append, clock=clock, ttl=60.0)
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
        self.addCleanup(self.host.shutdown)       # the (unused) listener

    def _mint(self, char: str = "chara") -> tickets.TicketGrant:
        grant = self.authority.mint("g1", "tester", char)
        self.host.welcome_ctx[grant.token] = {
            "cls": "pal",
            "game": {"name": "g1", "difficulty": 0, "expansion": True,
                     "hardcore": False},
            "seed": 123456789}
        self.validator.publish(grant)
        return grant

    def _write_host_log(self, name: str, build) -> AdapterTap:
        path = Path(self.tmp.name) / name
        with AdapterLog(path) as log:
            build(log)
        tap = AdapterTap()
        tap.feed_path(path)
        return tap

    def _recv(self, log: AdapterLog, token: int, data: bytes,
              peer: str) -> None:
        log.recv(token, data, local=HOST_LOCAL, peer=peer)

    def _presentation(self, log: AdapterLog, token: int, grant,
                      *, peer: str, join_cut: int | None = None) -> None:
        """One presentation's C>S records: the open TEXT frame, then the
        raw 0x68 BINARY frame (optionally truncated at join_cut bytes)."""
        open_raw = frame_encode(Frame.from_json({"t": "open",
                                                 "ticket": grant.token}))
        join_raw = frame_encode(Frame.binary(
            d2net_join.build_join_packet(PAL_CLASS)))
        self._recv(log, token, open_raw, peer)
        self._recv(log, token, join_raw[:join_cut if join_cut is not None
                                        else len(join_raw)], peer)

    def _gate_log(self) -> list[dict]:
        self.gate_log.close()
        return _read_jsonl(self.gate_log_path)

    # -- the admitted walk ----------------------------------------------------

    def test_admitted_replay_over_fragmented_recvs(self) -> None:
        grant = self._mint()
        peer = "127.0.0.1:51000"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            open_raw = frame_encode(Frame.from_json(
                {"t": "open", "ticket": grant.token}))
            # The open frame crosses in THREE recv calls at odd offsets —
            # the guest's receive loop owes the tap no frame boundaries.
            self._recv(log, 0x53000002, open_raw[:2], peer)
            self._recv(log, 0x53000002, open_raw[2:5], peer)
            self._recv(log, 0x53000002, open_raw[5:], peer)
            self._recv(log, 0x53000002, frame_encode(Frame.binary(
                d2net_join.build_join_packet(PAL_CLASS))), peer)
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=peer)  # EOF
        tap = self._write_host_log("admitted.jsonl", build)
        conn = tap.connection("53000002")
        self.assertEqual([f.kind for f in conn.frames_in],
                         [FRAME_KIND_TEXT, FRAME_KIND_BINARY])
        outcome = replay_connection(self.host, conn)
        self.assertIs(outcome.decision_admitted, True)
        # The FULL flow: welcome, first 0x53, then the session's teardown
        # close (slice 6) — the recorded EOF is an orderly end -> 4005.
        self.assertEqual(outcome.end_fact, "eof")
        (welcome, snapshot, close) = outcome.frames_out
        self.assertEqual(welcome.json()["t"], "welcome")
        self.assertEqual(welcome.json()["cls"], "pal")
        tick, units = decode_snapshot(snapshot.payload)
        self.assertEqual(tick, 0)
        self.assertEqual([u.id for u in units],
                         [joiner_snapshot_unit().id])
        self.assertEqual(close.json(), {"t": "close", "code": 4005})
        self.assertEqual(self.host.teardowns[-1]["code"], 4005)
        # The answers re-emit as adapter-schema send records: n == rc ==
        # the whole framed bytes (what a live send() call would log).
        self.assertEqual([r["api"] for r in outcome.records_out],
                         ["send", "send", "send"])
        self.assertEqual(outcome.records_out[0]["sock"], conn.token)
        sent = frame_encode(welcome)
        rec = outcome.records_out[0]
        self.assertEqual((rec["n"], rec["rc"], rec["hex"]),
                         (len(sent), len(sent), sent.hex()))
        close_sent = frame_encode(close)
        self.assertEqual(outcome.records_out[2]["hex"], close_sent.hex())
        self.assertEqual(outcome.records_out[2]["n"], len(close_sent))
        # Membership is the host's word: the admission joined, the EOF left.
        self.assertEqual([r.players for r in self.reports], [1, 0])
        # The gate log saw exactly one ADMITTED decision, never the token.
        self._gate_log()
        entries = _read_jsonl(self.gate_log_path)
        self.assertEqual([e["admitted"] for e in entries], [True])
        self.assertNotIn(grant.token, self.gate_log_path.read_text())

    def test_merged_single_recv_admits(self) -> None:
        grant = self._mint()
        peer = "127.0.0.1:51001"
        open_raw = frame_encode(Frame.from_json({"t": "open",
                                                 "ticket": grant.token}))
        join_raw = frame_encode(Frame.binary(
            d2net_join.build_join_packet(PAL_CLASS)))

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._recv(log, 0x53000002, open_raw + join_raw, peer)
            log.closesocket(0x53000002)
        tap = self._write_host_log("merged.jsonl", build)
        outcome = replay_connection(self.host, tap.connection("53000002"))
        self.assertIs(outcome.decision_admitted, True)
        self.assertEqual(outcome.frames_out[0].json()["t"], "welcome")
        self.assertEqual(outcome.frames_out[-1].json()["code"], 4005)

    # -- teardown close codes through the shim (slice 6, §7 item 3) -----

    def test_orderly_close_emits_4005_in_the_host_records(self) -> None:
        """An ADMITTED session whose stream ends in the guest's own
        closesocket tears down 4005 — and the emission re-emits as an
        adapter-schema send record, so the recorded host half is
        diffable end to end (welcome -> 0x53 -> close 4005)."""
        grant = self._mint()
        peer = "127.0.0.1:51021"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, grant, peer=peer)
            log.closesocket(0x53000002)       # the guest's own goodbye
        tap = self._write_host_log("bye.jsonl", build)
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "close")
        outcome = replay_connection(self.host, conn)
        self.assertIs(outcome.decision_admitted, True)
        self.assertEqual(outcome.end_fact, "close")
        (welcome, _snap, close) = outcome.frames_out
        self.assertEqual(close.json(), {"t": "close", "code": 4005})
        (teardown,) = self.host.teardowns
        self.assertEqual(teardown["code"], 4005)
        self.assertEqual(teardown["peer"], peer)
        self.assertEqual(teardown["char"], "chara")
        # The close record carries the same invariant as every send.
        raw = frame_encode(close)
        self.assertEqual(outcome.records_out[2]["hex"], raw.hex())
        self.assertEqual(outcome.records_out[2]["n"], len(raw))
        # Membership joined on admission and left on the teardown.
        self.assertEqual([r.players for r in self.reports], [1, 0])

    def test_truncation_after_admission_emits_1006(self) -> None:
        """The link dies MID-FRAME after the presentation was admitted:
        the session ran, so the teardown says 1006 — connection lost,
        saved up to the last few seconds — and the membership leave
        still reports (the boundary's truth follows the session)."""
        grant = self._mint()
        peer = "127.0.0.1:51022"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, grant, peer=peer)
            # In-game traffic begins; the stream dies mid-frame.
            self._recv(log, 0x53000002, b"\x02\x40\x00", peer)
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=peer)  # FIN
        tap = self._write_host_log("lost.jsonl", build)
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "truncated")
        outcome = replay_connection(self.host, conn)
        self.assertIs(outcome.decision_admitted, True)
        self.assertTrue(outcome.truncation_hit)
        (welcome, _snap, close) = outcome.frames_out
        self.assertEqual(welcome.json()["t"], "welcome")
        self.assertEqual(close.json(), {"t": "close", "code": 1006})
        self.assertEqual(self.host.teardowns[-1]["code"], 1006)
        self.assertEqual([r.players for r in self.reports], [1, 0])

    def test_recorded_reset_emits_1006(self) -> None:
        """A failed recv (rc -1, WSAECONNRESET) ends the stream between
        frames: orderly-looking bytes before it, but the end_fact is
        `reset` and the teardown must say 1006."""
        grant = self._mint()
        peer = "127.0.0.1:51023"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, grant, peer=peer)
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=peer,
                     err=10054)               # WSAECONNRESET
        tap = self._write_host_log("reset.jsonl", build)
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "reset")
        outcome = replay_connection(self.host, conn)
        self.assertIs(outcome.decision_admitted, True)
        (close,) = outcome.frames_out[-1:]
        self.assertEqual(close.json(), {"t": "close", "code": 1006})
        self.assertEqual(self.host.teardowns[-1]["code"], 1006)
        self.assertIn("link lost", self.host.teardowns[-1]["detail"])

    # -- slice 7: the replayed close drives the SAME guest decision ------

    @staticmethod
    def _machine_to_joining() -> RealmSession:
        """The machine staged to JOINING; the replay's frames drive the
        game-socket half exactly as the live bytes would."""
        s = RealmSession(sender=lambda env: None)
        s.start_connect("00112233")
        s.on_envelope(spec_sample("welcome", S2C))
        s.on_envelope(spec_sample("ready", S2C))
        s.login("tester", "pw3")
        s.on_envelope(spec_sample("loggedIn", S2C))
        s.select_char("chara")
        s.on_envelope(spec_sample("charSelected", S2C))
        s.join_game("g1")
        s.on_envelope(spec_sample("gameTicket", S2C))
        s.open_game_socket()
        return s

    def test_replayed_orderly_close_drives_guest_4005(self) -> None:
        """The recorded close is not just diffable — the GUEST decision
        it drives is identical to the live socket's: the replay's frames
        (welcome then the teardown close) through RealmSession land
        GAME_CLOSED with the end-fact-selected code."""
        grant = self._mint()
        peer = "127.0.0.1:51024"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, grant, peer=peer)
            log.closesocket(0x53000002)
        tap = self._write_host_log("guest-bye.jsonl", build)
        outcome = replay_connection(self.host, tap.connection("53000002"))
        session = self._machine_to_joining()
        welcome, _snap, close = outcome.frames_out
        session.on_game_envelope(welcome.json())
        self.assertIs(session.state, SessionState.IN_GAME)
        session.on_game_envelope(close.json())
        self.assertIs(session.state, SessionState.GAME_CLOSED)
        self.assertEqual([t["code"] for t in session.teardowns], [4005])
        self.assertIsNone(session.ticket)
        self.assertEqual(session.reconnect_plan(), {
            "action": "refetch-and-rejoin", "freshTicket": True,
            "reuseTicket": False, "code": 4005, "saved": True})

    def test_replayed_truncation_drives_guest_1006(self) -> None:
        """Same for the lost fact: the replay's 1006 close tells the
        guest machine the save may have rolled back (saved=False) —
        the recorded bytes and the live socket are ONE vocabulary."""
        grant = self._mint()
        peer = "127.0.0.1:51025"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, grant, peer=peer)
            self._recv(log, 0x53000002, b"\x02\x40\x00", peer)
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=peer)
        tap = self._write_host_log("guest-lost.jsonl", build)
        outcome = replay_connection(self.host, tap.connection("53000002"))
        session = self._machine_to_joining()
        welcome, _snap, close = outcome.frames_out
        session.on_game_envelope(welcome.json())
        session.on_game_envelope(close.json())
        self.assertIs(session.state, SessionState.GAME_CLOSED)
        self.assertEqual([t["code"] for t in session.teardowns], [1006])
        plan = session.reconnect_plan()
        self.assertIs(plan["saved"], False)
        self.assertIs(plan["reuseTicket"], False)

    # -- fault: stale tickets over the recorded traffic (slice 6) --------
    def test_expired_ticket_refuses_expired_over_the_tap(self) -> None:
        """A STALE grant (past its TTL on the gate's clock) presented
        over perfectly formed recorded traffic: the ticket leg refuses
        `expired`, nothing goes back, membership never moves, and the
        grant was never consumed (a refusal burns nothing)."""
        stale = self._mint()
        self.now[0] += 61.0         # past the mint's 60 s TTL
        peer = "127.0.0.1:51024"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, stale, peer=peer)
            log.closesocket(0x53000002)
        tap = self._write_host_log("stale.jsonl", build)
        outcome = replay_connection(self.host,
                                    tap.connection("53000002"))
        self.assertIs(outcome.decision_admitted, False)
        self.assertEqual(outcome.frames_out, ())
        self.assertEqual(self.host.refusals[-1]["reason"], "expired")
        self.assertEqual(self.host.teardowns, [])   # never a session
        self.assertEqual(self.reports, [])
        # A refusal consumes nothing: the stale grant still refuses
        # `expired` on a direct validator read (never turned `replay`).
        with self.assertRaises(tickets.TicketRefused) as caught:
            self.validator.validate(stale.token, game="g1")
        self.assertEqual(caught.exception.reason, "expired")

    def test_consumed_then_stale_represent_refuses_expired(self) -> None:
        """Refusal VOCABULARY order, pinned at the boundary: a grant
        consumed by an ADMISSION and re-presented after its TTL refuses
        `expired`, not `replay` — the validator's check order
        (unknown -> expired -> replay -> wrong-game) is the gate's."""
        grant = self._mint()
        peer = "127.0.0.1:51025"
        token_1, token_2 = 0x53000002, 0x53000003

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, token_1, local=HOST_LOCAL, peer=peer)
            self._presentation(log, token_1, grant, peer=peer)   # admits
            log.closesocket(token_1)
            log.accept(LISTENER, token_2, local=HOST_LOCAL, peer=peer)
            self._presentation(log, token_2, grant, peer=peer)   # stale now
            log.closesocket(token_2)
        tap = self._write_host_log("stale_replay.jsonl", build)
        conns = tap.host_connections()
        # The FIRST attempt is evaluated while the grant is fresh; only
        # the SECOND attempt happens past the TTL (the stale-ness is a
        # fact about attempt 2's evaluation, not attempt 1's).
        first = replay_connection(self.host, conns[0])
        self.assertIs(first.decision_admitted, True)
        self.now[0] += 61.0         # the re-presentation is past the TTL
        second = replay_connection(self.host, conns[1])
        self.assertIs(second.decision_admitted, False)
        entries = self._gate_log()
        self.assertEqual([e["reason"] for e in entries], [None, "expired"])

    def test_three_way_interleave_with_a_stale_ticket(self) -> None:
        """Three tokens strictly interleaved — fresh, stale, forged:
        three independent decisions in accept order, only the fresh one
        admitted, the stale one `expired`, the forged one `unknown`."""
        stale = self._mint(char="stale")
        self.now[0] += 61.0
        fresh = self._mint(char="fresh")
        peer_a, peer_b, peer_c = ("127.0.0.1:51026", "127.0.0.1:51027",
                                  "127.0.0.1:51028")
        tok_a, tok_b, tok_c = 0x53000002, 0x53000003, 0x53000004
        join = frame_encode(Frame.binary(
            d2net_join.build_join_packet(PAL_CLASS)))

        def open_(ticket: str) -> bytes:
            return frame_encode(Frame.from_json({"t": "open",
                                                 "ticket": ticket}))

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, tok_a, local=HOST_LOCAL, peer=peer_a)
            log.accept(LISTENER, tok_b, local=HOST_LOCAL, peer=peer_b)
            log.accept(LISTENER, tok_c, local=HOST_LOCAL, peer=peer_c)
            self._recv(log, tok_a, open_(fresh.token), peer_a)
            self._recv(log, tok_b, open_(stale.token), peer_b)
            self._recv(log, tok_c, open_("f" * 32), peer_c)
            self._recv(log, tok_b, join, peer_b)
            self._recv(log, tok_a, join, peer_a)
            self._recv(log, tok_c, join, peer_c)
            for tok in (tok_a, tok_b, tok_c):
                log.closesocket(tok)
        tap = self._write_host_log("three.jsonl", build)
        outcomes = replay_log(self.host, tap)
        self.assertEqual([o.decision_admitted for o in outcomes],
                         [True, False, False])
        self.assertEqual([o.end_fact for o in outcomes],
                         ["close", "close", "close"])
        entries = self._gate_log()
        self.assertEqual([e["admitted"] for e in entries],
                         [True, False, False])
        self.assertEqual([e["reason"] for e in entries],
                         [None, "expired", "unknown"])
        # Exactly one live member existed: one join, one leave, one 4005.
        self.assertEqual([r.players for r in self.reports], [1, 0])
        self.assertEqual([t["code"] for t in self.host.teardowns], [4005])

    # -- fault: truncated carrier ---------------------------------------------

    def test_truncated_join_frame_refuses_with_nothing_back(self) -> None:
        grant = self._mint()                       # a real, unused grant
        peer = "127.0.0.1:51002"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, grant, peer=peer,
                               join_cut=20)      # 20 of the 42 framed bytes
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=peer)
        tap = self._write_host_log("cut.jsonl", build)
        conn = tap.connection("53000002")
        self.assertTrue(conn.carrier_truncated)
        self.assertEqual(conn.carrier_tail, 20)
        outcome = replay_connection(self.host, conn)
        self.assertIsNone(outcome.decision_admitted)   # the gate never spoke
        self.assertEqual(outcome.frames_out, ())
        self.assertTrue(outcome.truncation_hit)
        self.assertEqual(self.host.refusals[-1]["reason"],
                         REASON_BAD_PRESENTATION)
        # A refusal NEVER tears down (§5: no session, no close code).
        self.assertEqual(self.host.teardowns, [])
        entries = self._gate_log()
        self.assertEqual([e["reason"] for e in entries],
                         [REASON_BAD_PRESENTATION])
        self.assertEqual(self.reports, [])         # membership never moved

    def test_truncated_open_frame_never_reaches_the_ticket_leg(self) -> None:
        """Fault: truncation MID-TICKET — the OPEN frame (the ticket's
        carrier) dies mid-frame. The gate refuses bad-presentation with
        nothing back, and the grant is UNBURNT: the same ticket admits
        on the retry, whole (a carrier fault never spends a grant)."""
        grant = self._mint()
        peer = "127.0.0.1:51029"
        open_raw = frame_encode(Frame.from_json({"t": "open",
                                                 "ticket": grant.token}))

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._recv(log, 0x53000002, open_raw[:len(open_raw) // 2],
                       peer)                              # dies mid-open
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=peer)
        tap = self._write_host_log("cut_open.jsonl", build)
        conn = tap.connection("53000002")
        self.assertTrue(conn.carrier_truncated)
        outcome = replay_connection(self.host, conn)
        self.assertIsNone(outcome.decision_admitted)
        self.assertEqual(outcome.frames_out, ())
        self.assertEqual(self.host.refusals[-1]["reason"],
                         REASON_BAD_PRESENTATION)
        self.assertEqual(self.host.teardowns, [])
        # The teeth: the very same grant admits on a whole presentation.
        peer2 = "127.0.0.1:51030"

        def build2(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000003, local=HOST_LOCAL, peer=peer2)
            self._presentation(log, 0x53000003, grant, peer=peer2)
            log.closesocket(0x53000003)
        tap2 = self._write_host_log("cut_open_retry.jsonl", build2)
        retry = replay_connection(self.host, tap2.connection("53000003"))
        self.assertIs(retry.decision_admitted, True)
        self.assertEqual(retry.frames_out[0].json()["t"], "welcome")

    def test_short_header_refuses(self) -> None:
        grant = self._mint()
        peer = "127.0.0.1:51003"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._recv(log, 0x53000002, frame_encode(Frame.from_json(
                {"t": "open", "ticket": grant.token})), peer)
            self._recv(log, 0x53000002, b"\x02\x25\x00", peer)  # 3 of 5
            log.closesocket(0x53000002)
        tap = self._write_host_log("head.jsonl", build)
        conn = tap.connection("53000002")
        self.assertEqual(conn.carrier_tail, 3)
        outcome = replay_connection(self.host, conn)
        self.assertEqual(outcome.frames_out, ())
        self.assertEqual(self.host.refusals[-1]["reason"],
                         REASON_BAD_PRESENTATION)

    def test_torn_log_tail_loses_only_the_torn_record(self) -> None:
        grant = self._mint()
        path = Path(self.tmp.name) / "torn.jsonl"
        peer = "127.0.0.1:51004"
        with AdapterLog(path) as log:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._presentation(log, 0x53000002, grant, peer=peer)
        # The writer crashed mid-final-record: the join's recv line is
        # half-written. The tap invents NO bytes: the record is lost, the
        # stream ends at the last whole record, and the gate refuses a
        # presentation that never carried its 0x68.
        whole = path.read_text()
        last = whole.rstrip("\n").rsplit("\n", 1)[-1]
        path.write_text(whole[:whole.rindex(last)] + last[:len(last) // 2])
        tap = AdapterTap()
        tap.feed_path(path)
        self.assertEqual(tap.torn_tail, 1)
        conn = tap.connection("53000002")
        # The stream ends at the last whole record: the open frame is in,
        # the torn join record contributed nothing.
        self.assertFalse(conn.carrier_truncated)
        self.assertEqual([f.kind for f in conn.frames_in],
                         [FRAME_KIND_TEXT])
        outcome = replay_connection(self.host, conn)
        self.assertIsNone(outcome.decision_admitted)
        self.assertEqual(outcome.frames_out, ())
        self.assertEqual(self.host.refusals[-1]["reason"],
                         REASON_BAD_PRESENTATION)

    def test_text_frame_where_the_0x68_belongs_refuses(self) -> None:
        grant = self._mint()
        peer = "127.0.0.1:51005"

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL, peer=peer)
            self._recv(log, 0x53000002, frame_encode(Frame.from_json(
                {"t": "open", "ticket": grant.token})), peer)
            self._recv(log, 0x53000002, frame_encode(
                Frame.text('{"t": "join"}')), peer)   # carrier text, not 0x68
            log.closesocket(0x53000002)
        tap = self._write_host_log("kind.jsonl", build)
        outcome = replay_connection(self.host,
                                    tap.connection("53000002"))
        self.assertEqual(outcome.frames_out, ())
        self.assertEqual(self.host.refusals[-1]["reason"],
                         REASON_BAD_PRESENTATION)

    # -- fault: interleaved clients --------------------------------------------

    def test_interleaved_clients_demux_by_token(self) -> None:
        good, forged = self._mint(), None
        peer_a, peer_b = "127.0.0.1:51006", "127.0.0.1:51007"
        token_a, token_b = 0x53000002, 0x53000003

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, token_a, local=HOST_LOCAL, peer=peer_a)
            log.accept(LISTENER, token_b, local=HOST_LOCAL, peer=peer_b)
            # Strictly interleaved, record by record: A open, B open,
            # A join, B join — and B's ticket is a forgery.
            open_a = frame_encode(Frame.from_json({"t": "open",
                                                   "ticket": good.token}))
            open_b = frame_encode(Frame.from_json({"t": "open",
                                                   "ticket": "f" * 32}))
            join = frame_encode(Frame.binary(
                d2net_join.build_join_packet(PAL_CLASS)))
            self._recv(log, token_a, open_a, peer_a)
            self._recv(log, token_b, open_b, peer_b)
            self._recv(log, token_a, join, peer_a)
            self._recv(log, token_b, join, peer_b)
            log.closesocket(token_a)
            log.closesocket(token_b)
        tap = self._write_host_log("interleaved.jsonl", build)
        outcomes = replay_log(self.host, tap)
        self.assertEqual([o.decision_admitted for o in outcomes],
                         [True, False])
        conn_b = tap.connection(AdapterLog.token(token_b))
        self.assertEqual(self.host.refusals[-1]["reason"], "unknown")
        self.assertEqual(conn_b.frames_in[0].json()["ticket"], "f" * 32)
        entries = self._gate_log()
        self.assertEqual([e["peer"] for e in entries], [peer_a, peer_b])
        self.assertEqual([e["admitted"] for e in entries], [True, False])

    def test_byte_fragments_interleave_across_tokens(self) -> None:
        """The hard demux: A's open frame is split across recv calls with
        B's WHOLE presentation arriving between the halves. Carrier
        reassembly is per token — A still admits, B (forged) still not."""
        good = self._mint()
        peer_a, peer_b = "127.0.0.1:51008", "127.0.0.1:51009"
        token_a, token_b = 0x53000002, 0x53000003
        open_a = frame_encode(Frame.from_json({"t": "open",
                                               "ticket": good.token}))
        open_b = frame_encode(Frame.from_json({"t": "open",
                                               "ticket": "f" * 32}))
        join = frame_encode(Frame.binary(
            d2net_join.build_join_packet(PAL_CLASS)))

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, token_a, local=HOST_LOCAL, peer=peer_a)
            log.accept(LISTENER, token_b, local=HOST_LOCAL, peer=peer_b)
            self._recv(log, token_a, open_a[:4], peer_a)
            self._recv(log, token_b, open_b, peer_b)
            self._recv(log, token_b, join, peer_b)
            self._recv(log, token_a, open_a[4:], peer_a)   # A completes late
            self._recv(log, token_a, join, peer_a)
        tap = self._write_host_log("frag.jsonl", build)
        outcomes = replay_log(self.host, tap)
        self.assertEqual([o.decision_admitted for o in outcomes],
                         [True, False])
        conn_a = tap.connection(AdapterLog.token(token_a))
        self.assertEqual([f.kind for f in conn_a.frames_in],
                         [FRAME_KIND_TEXT, FRAME_KIND_BINARY])
        self.assertEqual(len(conn_a.frames_in[0].payload),
                         len(open_a) - 5)          # reassembled whole

    # -- fault: the guest-side reconnect mapping -------------------------------

    def test_reconnect_is_a_new_token_with_a_fresh_ticket(self) -> None:
        """A truncated attempt dies with ITS token; the retry is a NEW
        token with a NEW mint (tickets.py §5.4: every join mints fresh).
        Nothing of the dead attempt's stream reaches the retry."""
        first = self._mint(char="first")
        second = self._mint(char="second")
        self.assertNotEqual(first.token, second.token)
        peer_1, peer_2 = "127.0.0.1:51010", "127.0.0.1:51011"
        token_1, token_2 = 0x53000002, 0x53000003

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, token_1, local=HOST_LOCAL, peer=peer_1)
            self._presentation(log, token_1, first, peer=peer_1,
                               join_cut=12)           # the attempt dies mid-0x68
            log.closesocket(token_1)                  # the boundary closed it
            log.accept(LISTENER, token_2, local=HOST_LOCAL, peer=peer_2)
            self._presentation(log, token_2, second, peer=peer_2)
            log.closesocket(token_2)
        tap = self._write_host_log("reconnect.jsonl", build)
        conn_1 = tap.connection(AdapterLog.token(token_1))
        conn_2 = tap.connection(AdapterLog.token(token_2))
        # The streams are distinct all the way down.
        self.assertNotEqual(bytes(conn_1.inbound), bytes(conn_2.inbound))
        self.assertNotIn(bytes(conn_1.inbound), bytes(conn_2.inbound))
        outcomes = replay_log(self.host, tap)
        self.assertEqual([o.decision_admitted for o in outcomes],
                         [None, True])     # refused carrier, then admitted
        # Exactly one refusal (the dead attempt); the retry ADMITTED.
        self.assertEqual([r["reason"] for r in self.host.refusals],
                         [REASON_BAD_PRESENTATION])
        self.assertEqual(self.host.gate.decisions[-1].grant.char, "second")
        # The retry presented the FRESH ticket, never the dead attempt's.
        self.assertEqual(
            conn_2.frames_in[0].json()["ticket"], second.token)
        entries = self._gate_log()
        self.assertEqual([e["peer"] for e in entries], [peer_1, peer_2])
        self.assertEqual([e["admitted"] for e in entries], [False, True])

    def test_unconsumed_token_retry_admits_single_use_is_the_only_lock(self) \
            -> None:
        """The mapping's honest edge: a carrier refusal never reaches the
        ticket leg, so the dead attempt's grant is UNCONSUMED. A retry
        that re-presents it therefore admits — the gate holds no
        freshness state; §5.4's every-join-mints-fresh is the MINT's
        rule (the realm refetches), single-use is the gate's only lock."""
        first = self._mint(char="first")
        peer = "127.0.0.1:51012"
        token_1, token_2 = 0x53000002, 0x53000003

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, token_1, local=HOST_LOCAL, peer=peer)
            self._presentation(log, token_1, first, peer=peer,
                               join_cut=12)
            log.closesocket(token_1)
            log.accept(LISTENER, token_2, local=HOST_LOCAL, peer=peer)
            self._presentation(log, token_2, first, peer=peer)  # SAME ticket
            log.closesocket(token_2)
        tap = self._write_host_log("reuse.jsonl", build)
        outcomes = replay_log(self.host, tap)
        self.assertEqual([o.decision_admitted for o in outcomes],
                         [None, True])
        self.assertEqual([r["reason"] for r in self.host.refusals],
                         [REASON_BAD_PRESENTATION])

    def test_replay_after_admission_is_refused_across_reconnects(self) \
            -> None:
        """The teeth that DO exist at the boundary: a token consumed by an
        ADMISSION cannot win again, even on a brand-new connection with a
        well-formed presentation (single-use across reconnect attempts,
        D2NET_JOIN.md §2)."""
        first = self._mint(char="first")
        peer = "127.0.0.1:51019"
        token_1, token_2 = 0x53000002, 0x53000003

        def build(log: AdapterLog) -> None:
            log.accept(LISTENER, token_1, local=HOST_LOCAL, peer=peer)
            self._presentation(log, token_1, first, peer=peer)  # admits
            log.closesocket(token_1)
            log.accept(LISTENER, token_2, local=HOST_LOCAL, peer=peer)
            self._presentation(log, token_2, first, peer=peer)  # same token
            log.closesocket(token_2)
        tap = self._write_host_log("double.jsonl", build)
        outcomes = replay_log(self.host, tap)
        # False = the gate DECIDED the refusal; None = it never decided.
        self.assertEqual([o.decision_admitted for o in outcomes],
                         [True, False])
        self.assertEqual([r["reason"] for r in self.host.refusals],
                         ["replay"])

    def test_pairing_maps_joiner_reconnects_by_4_tuple(self) -> None:
        """The joiner-side view (connect records) pairs to the host-side
        view by inverted endpoints; attempts stay separate pairs."""
        grant = self._mint()
        host_tap, joiner_tap = AdapterTap(), AdapterTap()
        host_path = Path(self.tmp.name) / "pair_host.jsonl"
        joiner_path = Path(self.tmp.name) / "pair_joiner.jsonl"
        with AdapterLog(host_path) as log:
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51013")
            log.accept(LISTENER, 0x53000003, local=HOST_LOCAL,
                       peer="127.0.0.1:51014")
        with AdapterLog(joiner_path) as log:
            log.t = 1.0
            log.connect(0x530000F1, addr=HOST_LOCAL,
                        local="127.0.0.1:51013", peer=HOST_LOCAL)
            log.closesocket(0x530000F1)               # attempt 1 died
            log.connect(0x530000F2, addr=HOST_LOCAL,
                        local="127.0.0.1:51014", peer=HOST_LOCAL)
        host_tap.feed_path(host_path)
        joiner_tap.feed_path(joiner_path)
        pairs = pair_connections(host_tap.host_connections(),
                                 joiner_tap.client_connections())
        self.assertEqual(
            [(s.token, c.token) for (s, c) in pairs],
            [("53000002", "530000f1"), ("53000003", "530000f2")])
        # The pairing is endpoint-strict: no cross-attempt leakage.
        self.assertEqual(len(pairs), 2)

    # -- tap discipline ---------------------------------------------------------

    def test_orphan_traffic_is_flagged_not_served(self) -> None:
        path = Path(self.tmp.name) / "orphan.jsonl"
        with AdapterLog(path) as log:
            log.t = 1.0
            log.transfer("recv", 0x53000099, b"\x68", local=HOST_LOCAL,
                         peer="127.0.0.1:51015")   # no accept in this log
        tap = AdapterTap()
        tap.feed_path(path)
        conn = tap.connection("53000099")
        self.assertIsNone(conn.side)               # headless: kept, flagged
        self.assertEqual(tap.host_connections(), [])
        with self.assertRaises(TapError):
            replay_connection(self.host, conn)

    def test_replay_refuses_client_side_connections(self) -> None:
        path = Path(self.tmp.name) / "client.jsonl"
        with AdapterLog(path) as log:
            log.t = 1.0
            log.connect(0x530000F3, addr=HOST_LOCAL,
                        local="127.0.0.1:51016", peer=HOST_LOCAL)
        tap = AdapterTap()
        tap.feed_path(path)
        (conn,) = tap.client_connections()
        with self.assertRaises(TapError):
            replay_connection(self.host, conn)

    def test_tokens_never_reuse(self) -> None:
        path = Path(self.tmp.name) / "reuse_token.jsonl"
        with AdapterLog(path) as log:
            log.t = 1.0
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51017")
            log.accept(LISTENER, 0x53000002, local=HOST_LOCAL,
                       peer="127.0.0.1:51018")     # the adapters never do this
        with self.assertRaises(TapError):
            AdapterTap().feed_path(path)


class EndFactTests(unittest.TestCase):
    """The tap's end-of-stream facts — the teardown mapping's raw
    material (D2NET_JOIN.md §5, slice 6): the adapter log ALONE decides
    whether an admitted session ended orderly (close 4005) or lost
    (close 1006), and the ReplayPort raises exactly what the matching
    live socket would have raised."""

    PEER = "127.0.0.1:51020"

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def _tap(self, name: str, build) -> AdapterTap:
        path = Path(self.tmp.name) / name
        with AdapterLog(path) as log:
            build(log)
        tap = AdapterTap()
        tap.feed_path(path)
        return tap

    def _opened(self, log: AdapterLog, token: int = 0x53000002) -> None:
        log.accept(LISTENER, token, local=HOST_LOCAL, peer=self.PEER)

    def test_closesocket_is_the_orderly_close_fact(self) -> None:
        tap = self._tap("close.jsonl", lambda log: (
            self._opened(log),
            log.closesocket(0x53000002)))
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "close")
        self.assertTrue(conn.orderly)

    def test_peer_fin_without_close_is_still_orderly(self) -> None:
        tap = self._tap("eof.jsonl", lambda log: (
            self._opened(log),
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=self.PEER)))
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "eof")
        self.assertTrue(conn.orderly)
        self.assertFalse(conn.closed)     # the guest never said closesocket

    def test_failed_recv_is_the_reset_fact(self) -> None:
        tap = self._tap("reset.jsonl", lambda log: (
            self._opened(log),
            log.recv(0x53000002, b"", local=HOST_LOCAL, peer=self.PEER,
                     err=10054)))         # WSAECONNRESET
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "reset")
        self.assertFalse(conn.orderly)

    def test_truncated_tail_is_the_most_severe_fact(self) -> None:
        """A mid-frame tail beats a later closesocket: the carrier never
        completed, so the end is truncated whatever the close record
        says (the log's severity order, documented on end_fact)."""
        tap = self._tap("cut.jsonl", lambda log: (
            self._opened(log),
            log.recv(0x53000002, b"\x02\x25\x00", local=HOST_LOCAL,
                     peer=self.PEER),     # 3 of a 5-byte header + payload
            log.closesocket(0x53000002)))
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "truncated")
        self.assertFalse(conn.orderly)

    def test_log_window_ending_on_an_open_stream_is_no_fault(self) -> None:
        tap = self._tap("open.jsonl", lambda log: self._opened(log))
        conn = tap.connection("53000002")
        self.assertEqual(conn.end_fact, "open")
        self.assertTrue(conn.orderly)     # no fault was ever observed

    def test_replay_port_raises_what_the_live_socket_would(self) -> None:
        """End-of-frames: reset raises ConnectionResetError, truncated
        raises FramingError (and flags the hit), orderly ends clean."""
        reset = self._tap("p_reset.jsonl", lambda log: (
            self._opened(log, 0x530000A1),
            log.recv(0x530000A1, b"", local=HOST_LOCAL, peer=self.PEER,
                     err=10054)))
        cut = self._tap("p_cut.jsonl", lambda log: (
            self._opened(log, 0x530000A2),
            log.recv(0x530000A2, b"\x02", local=HOST_LOCAL,
                     peer=self.PEER)))
        fine = self._tap("p_fine.jsonl", lambda log: (
            self._opened(log, 0x530000A3),
            log.closesocket(0x530000A3)))
        with self.assertRaises(ConnectionResetError):
            ReplayPort(reset.connection("530000a1")).recv_frame()
        truncated = ReplayPort(cut.connection("530000a2"))
        with self.assertRaises(FramingError):
            truncated.recv_frame()
        self.assertTrue(truncated.truncation_hit)
        self.assertIsNone(ReplayPort(fine.connection("530000a3"))
                          .recv_frame())


if __name__ == "__main__":
    unittest.main()
