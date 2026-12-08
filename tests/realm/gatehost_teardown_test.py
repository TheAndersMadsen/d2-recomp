#!/usr/bin/env python3
"""Tests for the gatehost teardown surface (realm slice 6): the close
code an ADMITTED session ends with, over a REAL socket.

D2NET_JOIN.md §7 item 3, delivered: the teardown close codes ride the
SAME framing shim as the presentation carrier — a TEXT
{"t":"close","code":N} frame emitted when the session ends:

  * 4005 CLOSE_SERVER_STOPPED — an ORDERLY end: the peer's own goodbye
    (a clean EOF at a frame boundary; in adapter terms a closesocket or
    FIN). The session's truth was already on the membership lane, so
    the code says "saved up to the last moment".
  * 1006 CLOSE_CONNECTION_LOST — the link died under the session (a
    truncated tail, a reset, the read deadline giving up on a silent
    peer): "connection lost, saved up to the last few seconds".
  * a pre-join REFUSAL emits NOTHING — it never had a session (§5);
    the socket simply closes with no bytes back.

The emission is best-effort on the wire (the peer may be gone — the
send failure is swallowed); the machine-readable record always lands in
`host.teardowns`, and the gate LOG stays decisions-only (slice 4's
contract: one record per DECISION).

No guest boots, no Blizzard bytes: the 0x68 bytes are OUR clean-room
builder of the wave-80 layout.

Run:  python3 tests/realm/gatehost_teardown_test.py
"""
from __future__ import annotations

import json
import socket
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2net_join, d2s_meta, membership, tickets  # noqa: E402
from realm.gatehost import (D2NetJoinClient, TEARDOWN_LOST,  # noqa: E402
                            TEARDOWN_SAVED, GateHost)
from realm.messages import GAME, S2C, spec_sample  # noqa: E402
from realm.session import RealmSession, SessionState  # noqa: E402
from realm.wire import TrafficLog  # noqa: E402

PAL_CLASS_ID = d2s_meta.CLASS_CODES.index("pal")


def _read_jsonl(path: Path) -> list[dict]:
    return [json.loads(line) for line in
            path.read_text().splitlines() if line.strip()]


class TeardownCloseCodeTests(unittest.TestCase):
    """The admitted session's end, live on loopback TCP."""

    def setUp(self) -> None:
        self.now = [1000.0]
        self.clock = lambda: self.now[0]  # noqa: E731
        self.validator = tickets.TicketValidator(clock=self.clock)
        self.seen: list[tickets.TicketGrant] = []
        self.authority = tickets.TicketAuthority(
            deliver=self.seen.append, clock=self.clock, ttl=60.0)
        self.reports: list[membership.MembershipReport] = []
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.gate_log_path = Path(self.tmp.name) / "gate.jsonl"
        self.gate_log = TrafficLog(self.gate_log_path)

    def _host(self, *, read_deadline: float = 5.0) -> GateHost:
        host = GateHost(
            game="g1", validator=self.validator,
            reporter=membership.MembershipReporter(self.reports.append,
                                                   game="g1",
                                                   clock=self.clock),
            gate_log=self.gate_log, clock=self.clock,
            read_deadline=read_deadline)
        host.start()
        self.addCleanup(self._teardown_host, host)
        return host

    @staticmethod
    def _teardown_host(host: GateHost) -> None:
        host.shutdown()
        host._thread.join(timeout=2)  # noqa: SLF001
        host.gate_log.close()

    def _mint(self, host: GateHost, *, account: str = "tester",
              char: str = "chara") -> tickets.TicketGrant:
        grant = self.authority.mint("g1", account, char)
        host.welcome_ctx[grant.token] = {
            "cls": "pal",
            "game": {"name": "g1", "difficulty": 0, "expansion": True,
                     "hardcore": False},
            "seed": 123456789}
        self.validator.publish(grant)
        return grant

    def _wait_for(self, predicate, timeout: float = 5.0) -> None:
        deadline = time.monotonic() + timeout
        while not predicate() and time.monotonic() < deadline:
            time.sleep(0.02)
        self.assertTrue(predicate())

    def _walk(self, host: GateHost, grant: tickets.TicketGrant,
              client: D2NetJoinClient) -> None:
        """The admitted walk: present, then the welcome + first 0x53."""
        client.present(grant.token,
                       d2net_join.build_join_packet(PAL_CLASS_ID))
        self.assertEqual(client.recv_welcome()["t"], "welcome")
        self.assertTrue(client.recv_snapshot())

    # -- the orderly end -------------------------------------------------------

    def test_orderly_end_emits_4005_the_client_can_read(self) -> None:
        host = self._host()
        grant = self._mint(host)
        client = D2NetJoinClient("127.0.0.1", host.port)
        self._walk(host, grant, client)
        # The client says goodbye on ITS half only (SHUT_WR): the gate
        # sees a clean EOF and emits the teardown while the peer can
        # still read it — 4005, "saved up to the last moment".
        client._port.sock.shutdown(socket.SHUT_WR)  # noqa: SLF001
        close = client._port.recv_frame(5.0)  # noqa: SLF001
        self.assertEqual(close.json(), {"t": "close", "code": TEARDOWN_SAVED})
        client.close()
        self._wait_for(lambda: len(host.teardowns) == 1)
        (teardown,) = host.teardowns
        self.assertEqual(teardown["code"], TEARDOWN_SAVED)
        self.assertEqual(teardown["char"], "chara")
        self.assertIn("orderly", teardown["detail"])
        # Membership joined on admission, left on the teardown.
        self._wait_for(lambda: len(self.reports) == 2)
        self.assertEqual([r.players for r in self.reports], [1, 0])
        # The gate log stays DECISIONS-only: exactly the one admission,
        # never the teardown, never the token.
        records = _read_jsonl(self.gate_log_path)
        self.assertEqual([(r["admitted"], r["reason"]) for r in records],
                         [(True, None)])
        self.assertNotIn(grant.token, json.dumps(records))
        self.assertIn("teardown:4005", host.events)

    # -- the lost ends -----------------------------------------------------------

    def test_silent_peer_deadline_emits_1006_the_client_can_read(self) \
            -> None:
        host = self._host(read_deadline=0.4)
        grant = self._mint(host)
        client = D2NetJoinClient("127.0.0.1", host.port)
        self._walk(host, grant, client)
        # The peer goes silent (no EOF, no close): the read deadline is
        # the quiesce bound — the gate gives up and emits 1006.
        close = client._port.recv_frame(5.0)  # noqa: SLF001
        self.assertEqual(close.json(), {"t": "close", "code": TEARDOWN_LOST})
        client.close()
        self._wait_for(lambda: len(host.teardowns) == 1)
        self.assertEqual(host.teardowns[0]["code"], TEARDOWN_LOST)
        self.assertIn("link lost", host.teardowns[0]["detail"])
        self._wait_for(lambda: len(self.reports) == 2)
        self.assertEqual([r.players for r in self.reports], [1, 0])

    def test_refused_join_never_tears_down(self) -> None:
        host = self._host()
        self._mint(host)
        client = D2NetJoinClient("127.0.0.1", host.port)
        client.present("f" * 32, d2net_join.build_join_packet(1))
        with self.assertRaises(ConnectionError):
            client.recv_welcome()
        client.close()
        self._wait_for(lambda: bool(host.refusals))
        self.assertEqual(host.refusals[-1]["reason"], "unknown")
        # §5: a pre-join refusal never had a session — no teardown, no
        # close code, and membership never moved.
        self.assertEqual(host.teardowns, [])
        self.assertEqual(self.reports, [])
        self.assertNotIn("teardown:", "".join(host.events))

    def test_replayed_ticket_never_tears_down_twice(self) -> None:
        """The admitted session's teardown is per SESSION: the replayed
        SECOND presentation of a consumed token is refused with nothing
        back and produces no second teardown record."""
        host = self._host()
        grant = self._mint(host)
        first = D2NetJoinClient("127.0.0.1", host.port)
        self._walk(host, grant, first)
        first.close()
        self._wait_for(lambda: len(host.teardowns) == 1)
        second = D2NetJoinClient("127.0.0.1", host.port)
        second.present(grant.token, d2net_join.build_join_packet(1))
        with self.assertRaises(ConnectionError):
            second.recv_welcome()
        second.close()
        self._wait_for(lambda: bool(host.refusals))
        self.assertEqual(host.refusals[-1]["reason"], "replay")
        self.assertEqual(len(host.teardowns), 1)
        self.assertEqual(host.teardowns[0]["code"], TEARDOWN_SAVED)


class GuestCloseConsumerTests(unittest.TestCase):
    """Slice 7: the GUEST machine consumes the live close frame.

    The realm-socket half of the machine is staged synthetically (slice
    7's subject is the game-socket half); everything past the game open
    is REAL bytes off the loopback socket — the welcome, the first 0x53,
    and the teardown close — driven through RealmSession.on_game_
    envelope, then the §5.4 refetch walk re-admits on a FRESH grant
    while the spent token is dead at the gate."""

    def setUp(self) -> None:
        self.now = [2000.0]
        self.clock = lambda: self.now[0]  # noqa: E731
        self.validator = tickets.TicketValidator(clock=self.clock)
        self.seen: list[tickets.TicketGrant] = []
        self.authority = tickets.TicketAuthority(
            deliver=self.seen.append, clock=self.clock, ttl=60.0)
        self.reports: list[membership.MembershipReport] = []

    def _host(self, *, read_deadline: float = 5.0) -> GateHost:
        host = GateHost(
            game="g1", validator=self.validator,
            reporter=membership.MembershipReporter(self.reports.append,
                                                   game="g1",
                                                   clock=self.clock),
            clock=self.clock, read_deadline=read_deadline)
        host.start()
        self.addCleanup(host.shutdown)
        return host

    def _mint(self, host: GateHost) -> tickets.TicketGrant:
        grant = self.authority.mint("g1", "tester", "chara")
        host.welcome_ctx[grant.token] = {
            "cls": "pal",
            "game": {"name": "g1", "difficulty": 0, "expansion": True,
                     "hardcore": False},
            "seed": 123456789}
        self.validator.publish(grant)
        return grant

    @staticmethod
    def _wait_for(predicate, timeout: float = 5.0) -> None:
        deadline = time.monotonic() + timeout
        while not predicate() and time.monotonic() < deadline:
            time.sleep(0.02)
        assert predicate()

    @staticmethod
    def _machine_to_joining() -> RealmSession:
        """The machine staged to JOINING (realm envelopes synthetic)."""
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
        s.open_game_socket()                       # -> JOINING
        return s

    def _walk_in(self, host: GateHost, grant: tickets.TicketGrant,
                 session: RealmSession) -> D2NetJoinClient:
        """Present + the REAL welcome bytes into the machine -> IN_GAME."""
        client = D2NetJoinClient("127.0.0.1", host.port)
        client.present(grant.token,
                       d2net_join.build_join_packet(PAL_CLASS_ID))
        session.on_game_envelope(client.recv_welcome())
        self.assertIs(session.state, SessionState.IN_GAME)
        self.assertTrue(client.recv_snapshot())
        return client

    def test_orderly_4005_then_refetch_rejoins_fresh_never_the_spent(self) \
            -> None:
        host = self._host()
        grant = self._mint(host)
        session = self._machine_to_joining()
        client = self._walk_in(host, grant, session)
        # The guest says goodbye on its half; the gate's teardown close
        # is a REAL frame the machine consumes as-is.
        client._port.sock.shutdown(socket.SHUT_WR)  # noqa: SLF001
        close = client._port.recv_frame(5.0)  # noqa: SLF001
        client.close()
        session.on_game_envelope(close.json())
        self.assertIs(session.state, SessionState.GAME_CLOSED)
        self.assertEqual([t["code"] for t in session.teardowns],
                         [TEARDOWN_SAVED])
        self.assertIsNone(session.ticket)          # the burn, on the wire
        self.assertEqual(session.reconnect_plan(), {
            "action": "refetch-and-rejoin", "freshTicket": True,
            "reuseTicket": False, "code": TEARDOWN_SAVED, "saved": True})
        self._wait_for(lambda: len(host.teardowns) == 1)
        # §5.4 reconnect: a FRESH mint re-arms the machine and the gate
        # re-admits it — same account, same char, new grant.
        fresh = self._mint(host)
        session.join_game("g1")
        session.on_envelope({**spec_sample("gameTicket", S2C),
                             "ticket": fresh.token})
        session.open_game_socket()
        second = self._walk_in(host, fresh, session)
        # The SPENT token, re-presented over a NEW connection, is refused
        # with nothing back: replay — the gate's only lock, the teeth the
        # machine's burn exists to never need.
        zombie = D2NetJoinClient("127.0.0.1", host.port)
        zombie.present(grant.token, d2net_join.build_join_packet(PAL_CLASS_ID))
        with self.assertRaises(ConnectionError):
            zombie.recv_welcome()
        zombie.close()
        second.close()
        # The final leave report races the teardown record — wait for the
        # full joined/left/joined/left sequence before reading either.
        self._wait_for(lambda: len(self.reports) == 4)
        self._wait_for(lambda: len(host.teardowns) == 2)
        self.assertEqual([d.admitted for d in host.gate.decisions],
                         [True, True, False])
        self.assertEqual(host.gate.decisions[-1].reason, "replay")
        self.assertEqual([t["code"] for t in host.teardowns],
                         [TEARDOWN_SAVED, TEARDOWN_SAVED])
        # Membership: joined, left, joined, left — the boundary's truth.
        self.assertEqual([r.players for r in self.reports], [1, 0, 1, 0])

    def test_deadline_1006_drives_the_unsaved_guest_decision(self) -> None:
        host = self._host(read_deadline=0.4)
        grant = self._mint(host)
        session = self._machine_to_joining()
        client = self._walk_in(host, grant, session)
        # The guest goes silent; the deadline is the quiesce bound and
        # the close frame says the link was LOST, not saved.
        close = client._port.recv_frame(5.0)  # noqa: SLF001
        session.on_game_envelope(close.json())
        self.assertIs(session.state, SessionState.GAME_CLOSED)
        self.assertEqual([t["code"] for t in session.teardowns],
                         [TEARDOWN_LOST])
        self.assertIsNone(session.ticket)
        plan = session.reconnect_plan()
        self.assertEqual(plan["code"], TEARDOWN_LOST)
        self.assertIs(plan["saved"], False)   # rollback is possible
        self.assertIs(plan["reuseTicket"], False)  # for EVERY code
        client.close()


if __name__ == "__main__":
    unittest.main()
