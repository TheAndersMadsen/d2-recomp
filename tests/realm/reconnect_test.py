#!/usr/bin/env python3
"""Tests for the guest reconnect driver (realm slice 8).

SLICE7.md's next-slice item 2: the machine-side rules were proven with
the close consumer (the burn, `reconnect_plan()`); THIS pins the harness
loop that ACTS on the decision — refetch-and-rejoin with a retry budget,
what a boot-lane guest would run:

  * the driver runs ONLY from GAME_CLOSED — the one stage a teardown
    leaves the machine in (from IN_GAME a run would be a spurious
    reconnect, even with a prior teardown's plan readable);
  * every presentation is preceded by its own refetch — the driver
    never presents the burned token and never presents one token twice
    (the structural §5.4 discipline; mint vetting stays the realm's,
    replay teeth stay the gate's — slice 7's honest layering);
  * the re-arm transition is TICKETED -> TICKETED: the STATE does not
    move, so the loopback refetch pumps until the TOKEN is new (the
    no-op-wait trap, pinned here as the adapter's contract);
  * a refused attempt (expired/replayed token, refused refetch) spends
    exactly one attempt and the driver refetches anew — the budget
    counts ATTEMPTS, deterministic, no wall clock; `delay` is the
    injectable timer slot, called between attempts only;
  * budget out -> give-up: the decision names stage + reason, the
    machine rests where the walk left it, and the LEDGER IS TOKEN-FREE
    (the gate log's contract — decisions only).

Run:  python3 tests/realm/reconnect_test.py
"""
from __future__ import annotations

import json
import socket
import sys
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2net_join, d2s_meta, membership, tickets  # noqa: E402
from realm.gatehost import D2NetJoinClient, TEARDOWN_SAVED  # noqa: E402
from realm.messages import (GAME, S2C, CLOSE_CONNECTION_LOST,  # noqa: E402
                            CLOSE_SERVER_STOPPED, spec_sample)
from realm.loopback import GameEntry, LoopbackDriver, LoopbackRealm  # noqa: E402
from realm.reconnect import ReconnectDriver, ReconnectError  # noqa: E402
from realm.reconnect import over_loopback  # noqa: E402
from realm.session import RealmSession, SessionError, SessionState  # noqa: E402

SPENT_TOKEN = "a" * 32
MINT_ONE = "c" * 32
MINT_TWO = "d" * 32
MINT_THREE = "e" * 32

PAL_CLASS_ID = d2s_meta.CLASS_CODES.index("pal")


def driven_session() -> RealmSession:
    return RealmSession(sender=lambda env: None)


def walk_to(session: RealmSession, state: SessionState) -> RealmSession:
    """Drive a fresh session deterministically to a given stage."""
    if state.value >= SessionState.CONNECTING.value:
        session.start_connect("00112233")
    if state.value >= SessionState.CONNECTED.value:
        session.on_envelope(spec_sample("welcome", S2C))
    if state.value >= SessionState.REALM_READY.value:
        session.on_envelope(spec_sample("ready", S2C))
    if state.value >= SessionState.AUTHENTICATED.value:
        session.login("tester", "pw3")
        session.on_envelope(spec_sample("loggedIn", S2C))
    if state.value >= SessionState.CHAR_SELECTED.value:
        session.select_char("chara")
        session.on_envelope(spec_sample("charSelected", S2C))
    if state.value >= SessionState.TICKETED.value:
        session.join_game("g1")
        session.on_envelope({**spec_sample("gameTicket", S2C),
                             "ticket": SPENT_TOKEN})
    if state.value >= SessionState.JOINING.value:
        session.open_game_socket()
    if state.value >= SessionState.IN_GAME.value:
        session.on_game_envelope(spec_sample("welcome", S2C, GAME))
    return session


def _close(code: int) -> dict:
    return {"t": "close", "code": code}


def _ticket(token: str) -> dict:
    return {**spec_sample("gameTicket", S2C), "ticket": token}


class ScriptedGate:
    """A canned refetch/present pair at the machine level: refetch
    delivers the next scripted gameTicket (the fresh mint the realm
    would send); present walks JOINING -> IN_GAME or raises the
    scripted refusal — rewinding JOINING -> TICKETED first, the
    LoopbackDriver adapter contract."""

    def __init__(self, session: RealmSession, mints: list[str]):
        self.session = session
        self.mints = list(mints)
        self.refetches = 0
        self.presented: list[str] = []
        self.refetch_failures: list[Exception] = []
        self.present_failures: dict[str, Exception] = {}

    def refetch(self) -> None:
        self.refetches += 1
        if self.refetch_failures:
            raise self.refetch_failures.pop(0)
        self.session.join_game("g1")
        self.session.on_envelope(_ticket(self.mints.pop(0)))

    def present(self, token: str) -> None:
        self.presented.append(token)
        self.session.open_game_socket()               # -> JOINING
        exc = self.present_failures.pop(token, None)
        if exc is not None:
            if self.session.state is SessionState.JOINING:
                self.session.state = SessionState.TICKETED   # the rewind
            raise exc
        self.session.on_game_envelope(spec_sample("welcome", S2C, GAME))


def closed_session(mints: list[str]) -> tuple[RealmSession, ScriptedGate]:
    """IN_GAME -> GAME_CLOSED (4005, the spent token burned), with a
    scripted gate carrying the realm's next mints."""
    s = walk_to(driven_session(), SessionState.IN_GAME)
    s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
    return s, ScriptedGate(s, mints)


class DriverBudgetTests(unittest.TestCase):
    """The budget loop at the machine level (scripted refetch/present)."""

    def test_run_from_game_closed_rejoins_in_one_attempt(self):
        s, gate = closed_session([MINT_ONE])
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present)
        with self.assertRaises(ValueError):
            ReconnectDriver(s, refetch=gate.refetch,
                            present=gate.present, budget=0)
        result = rd.run()
        self.assertEqual(result, {"action": "rejoined", "attempts": 1,
                                  "code": 4005, "saved": True})
        self.assertIs(s.state, SessionState.IN_GAME)
        self.assertEqual(gate.presented, [MINT_ONE])
        self.assertEqual(rd.attempts,
                         [{"attempt": 1, "stage": "present",
                           "reason": None}])

    def test_driver_presents_only_fresh_tokens_never_the_spent_one(self):
        s, gate = closed_session([MINT_ONE, MINT_TWO])
        gate.present_failures[MINT_ONE] = tickets.TicketRefused(
            "expired", MINT_ONE)
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present)
        self.assertEqual(rd.run()["attempts"], 2)
        # Every presentation rode its own refetch: the burned token was
        # never carried, no token was carried twice.
        self.assertEqual(gate.presented, [MINT_ONE, MINT_TWO])
        self.assertNotIn(SPENT_TOKEN, gate.presented)
        self.assertEqual(gate.refetches, 2)

    def test_driver_acts_only_from_game_closed(self):
        # From IN_GAME the plan may still READ (the last teardown), but
        # a run would be a spurious reconnect: the driver refuses.
        s = walk_to(driven_session(), SessionState.IN_GAME)
        s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
        gate = ScriptedGate(s, [MINT_ONE])
        gate.refetch()
        gate.present(MINT_ONE)                 # back IN_GAME by hand
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present)
        with self.assertRaises(ReconnectError):
            rd.run()
        # And from TICKETED (no teardown in the stage at all): refused.
        s2 = walk_to(driven_session(), SessionState.TICKETED)
        rd2 = ReconnectDriver(s2, refetch=gate.refetch, present=gate.present)
        with self.assertRaises(ReconnectError):
            rd2.run()

    def test_nothing_runs_without_a_teardown(self):
        # GAME_CLOSED is reachable ONLY through a close (which records a
        # teardown), so the state guard always stands first for a
        # teardown-less machine; underneath it, reconnect_plan()'s own
        # guard (session_close_test) is defense in depth. Either way:
        # the harness never runs.
        s = walk_to(driven_session(), SessionState.IN_GAME)
        gate = ScriptedGate(s, [MINT_ONE])
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present)
        with self.assertRaises(ReconnectError):
            rd.run()
        self.assertEqual(gate.refetches, 0)
        self.assertEqual(gate.presented, [])
        self.assertEqual(rd.attempts, [])

    def test_expired_first_mint_spends_one_attempt_then_rejoins(self):
        s, gate = closed_session([MINT_ONE, MINT_TWO])
        gate.present_failures[MINT_ONE] = tickets.TicketRefused(
            "expired", MINT_ONE)
        delays: list[int] = []
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present,
                             delay=delays.append)
        self.assertEqual(rd.run(), {"action": "rejoined", "attempts": 2,
                                    "code": 4005, "saved": True})
        self.assertEqual(rd.attempts, [
            {"attempt": 1, "stage": "present", "reason": "expired"},
            {"attempt": 2, "stage": "present", "reason": None}])
        self.assertEqual(delays, [2])           # between attempts only

    def test_persistent_refusal_exhausts_budget_gives_up(self):
        s, gate = closed_session([MINT_ONE, MINT_TWO, MINT_THREE])
        for token in (MINT_ONE, MINT_TWO, MINT_THREE):
            gate.present_failures[token] = tickets.TicketRefused(
                "expired", token)
        delays: list[int] = []
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present,
                             delay=delays.append)
        result = rd.run()
        self.assertEqual(result, {
            "action": "give-up", "attempts": 3, "stage": "present",
            "reason": "expired", "code": 4005, "saved": True})
        self.assertEqual([a["attempt"] for a in rd.attempts], [1, 2, 3])
        self.assertEqual(delays, [2, 3])
        # The machine rests where the walk left it: TICKETED, holding
        # the last — refused, dead — mint. The next fresh gameTicket
        # re-arms it exactly as always; give-up is the ledger's word.
        self.assertIs(s.state, SessionState.TICKETED)
        self.assertEqual(s.ticket["ticket"], MINT_THREE)

    def test_budget_one_gives_up_after_single_attempt(self):
        s, gate = closed_session([MINT_ONE])
        gate.present_failures[MINT_ONE] = tickets.TicketRefused(
            "replay", MINT_ONE)
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present,
                             budget=1)
        self.assertEqual(rd.run(), {
            "action": "give-up", "attempts": 1, "stage": "present",
            "reason": "replay", "code": 4005, "saved": True})
        self.assertEqual(gate.refetches, 1)     # no second refetch

    def test_refetch_refusal_spends_the_attempt_and_retries(self):
        s, gate = closed_session([MINT_ONE])
        gate.refetch_failures.append(
            ReconnectError("refetch refused: noGame"))
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present)
        self.assertEqual(rd.run(), {"action": "rejoined", "attempts": 2,
                                    "code": 4005, "saved": True})
        self.assertEqual(rd.attempts, [
            {"attempt": 1, "stage": "refetch",
             "reason": "refetch refused: noGame"},
            {"attempt": 2, "stage": "present", "reason": None}])
        self.assertEqual(gate.presented, [MINT_ONE])  # attempt 1 never did

    def test_ledger_is_token_free(self):
        s, gate = closed_session([MINT_ONE, MINT_TWO])
        gate.present_failures[MINT_ONE] = tickets.TicketRefused(
            "expired", MINT_ONE)
        rd = ReconnectDriver(s, refetch=gate.refetch, present=gate.present)
        rd.run()
        # The ledger (what an operator surface would print) carries the
        # decision, the stage, and the reason — never a token.
        self.assertNotIn(SPENT_TOKEN, json.dumps(rd.attempts))
        self.assertNotIn(MINT_ONE, json.dumps(rd.attempts))
        self.assertNotIn(MINT_TWO, json.dumps(rd.attempts))


class LoopbackRejoinTests(unittest.TestCase):
    """The full flow on the both-sides harness: close -> driver run ->
    re-admitted on a fresh grant over the REAL boundary."""

    def _realm(self, now: list[float] | None = None,
               ttl: float = tickets.TICKET_TTL_S) -> LoopbackDriver:
        if now is not None:
            realm = LoopbackRealm(clock=lambda: now[0], ticket_ttl=ttl)
        else:
            realm = LoopbackRealm(ticket_ttl=ttl)
        d = LoopbackDriver(realm)
        d.realm.add_account("tester", "pw3", char_names=("chara",))
        d.realm.add_game(GameEntry(name="g1"))
        return d

    def _walk_in(self, d: LoopbackDriver) -> str:
        d.connect()
        self.assertTrue(d.run_until(SessionState.REALM_READY))
        d.session.login("tester", "pw3")
        self.assertTrue(d.run_until(SessionState.AUTHENTICATED))
        d.session.select_char("chara")
        self.assertTrue(d.run_until(SessionState.CHAR_SELECTED))
        d.session.join_game("g1")
        self.assertTrue(d.run_until(SessionState.TICKETED))
        spent = d.session.ticket["ticket"]
        d.open_game_socket()
        self.assertIs(d.session.state, SessionState.IN_GAME)
        return spent

    def test_full_flow_close_4005_driver_rejoins(self):
        d = self._realm()
        spent = self._walk_in(d)
        self.assertEqual(d.close_game(saved=True), CLOSE_SERVER_STOPPED)
        self.assertEqual(d.realm.games["g1"].players, 0)   # the leave rode it
        rd = over_loopback(d, game="g1")
        self.assertEqual(rd.run(), {"action": "rejoined", "attempts": 1,
                                    "code": 4005, "saved": True})
        self.assertIs(d.session.state, SessionState.IN_GAME)
        fresh = d.session.ticket["ticket"]
        self.assertNotEqual(fresh, spent)                  # the FRESH mint
        self.assertEqual(len(d.realm.authority.issued), 2)
        self.assertEqual(d.realm.games["g1"].players, 1)   # re-admitted
        self.assertTrue(d.realm.membership.in_game("tester"))
        self.assertEqual(rd.attempts,
                         [{"attempt": 1, "stage": "present",
                           "reason": None}])

    def test_full_flow_close_1006_rejoin_carries_unsaved(self):
        d = self._realm()
        self._walk_in(d)
        self.assertEqual(d.close_game(saved=False), CLOSE_CONNECTION_LOST)
        rd = over_loopback(d, game="g1")
        self.assertEqual(rd.run(), {"action": "rejoined", "attempts": 1,
                                    "code": 1006, "saved": False})

    def test_expired_grant_retries_with_a_fresh_mint_over_the_boundary(self):
        now = [1000.0]
        d = self._realm(now, ttl=50.0)
        self._walk_in(d)                       # mint@1000, expires 1050
        self.assertEqual(d.close_game(saved=True), CLOSE_SERVER_STOPPED)
        rd = over_loopback(d, game="g1")

        # Attempt 1 stalls past the fresh mint's TTL (the guest took
        # too long): the boundary refuses `expired` and the attempt is
        # spent. Attempt 2 refetches anew and is admitted in time.
        stalled = [True]

        def refetch_with_one_stall() -> None:
            rd._refetch()                      # noqa: SLF001
            if stalled[0]:
                stalled[0] = False
                now[0] += 50.0                 # mint -> present, TTL gone

        rd2 = ReconnectDriver(d.session, refetch=refetch_with_one_stall,
                              present=rd._present)  # noqa: SLF001
        self.assertEqual(rd2.run(), {"action": "rejoined", "attempts": 2,
                                     "code": 4005, "saved": True})
        self.assertIs(d.session.state, SessionState.IN_GAME)
        self.assertEqual(rd2.attempts, [
            {"attempt": 1, "stage": "present", "reason": "expired"},
            {"attempt": 2, "stage": "present", "reason": None}])
        # Two post-close mints; the first is still dead at the boundary
        # (never consumed, now expired) — only the fresh one admits.
        first, fresh = d.realm.authority.issued[1:]
        self.assertNotEqual(first.token, fresh.token)
        with self.assertRaises(tickets.TicketRefused) as caught:
            d.realm.open_game_socket(first.token)
        self.assertEqual(caught.exception.reason, "expired")

    def test_give_up_on_persistent_expiry_over_the_boundary(self):
        now = [1000.0]
        d = self._realm(now, ttl=50.0)
        self._walk_in(d)
        self.assertEqual(d.close_game(saved=True), CLOSE_SERVER_STOPPED)
        rd = over_loopback(d, game="g1")

        # EVERY attempt stalls past its mint's TTL: budget out, and the
        # give-up names the stage and the boundary's reason.
        def refetch_with_stall() -> None:
            rd._refetch()                      # noqa: SLF001
            now[0] += 50.0

        rd2 = ReconnectDriver(d.session, refetch=refetch_with_stall,
                              present=rd._present,  # noqa: SLF001
                              budget=2)
        self.assertEqual(rd2.run(), {
            "action": "give-up", "attempts": 2, "stage": "present",
            "reason": "expired", "code": 4005, "saved": True})
        self.assertEqual(len(d.realm.authority.issued), 3)  # walk + 2
        self.assertIs(d.session.state, SessionState.TICKETED)
        self.assertEqual(d.realm.games["g1"].players, 0)
        self.assertFalse(d.realm.membership.in_game("tester"))

    def test_refetch_refusal_gives_up_when_the_game_is_gone(self):
        d = self._realm()
        self._walk_in(d)
        self.assertEqual(d.close_game(saved=True), CLOSE_SERVER_STOPPED)
        d.realm.games.clear()                  # the game vanished
        rd = over_loopback(d, game="g1", budget=2)
        self.assertEqual(rd.run(), {
            "action": "give-up", "attempts": 2, "stage": "refetch",
            "reason": "refetch refused: noGame", "code": 4005,
            "saved": True})
        self.assertEqual(d.session.last_error["code"], "noGame")
        # The machine rewound to where the request was made, both times.
        self.assertIs(d.session.state, SessionState.GAME_CLOSED)


class LiveGateRejoinTests(unittest.TestCase):
    """The driver over a REAL socket: the gate's teardown close drives
    the machine to GAME_CLOSED, the driver's refetch mints fresh, the
    presentation re-walks the live boundary — and the spent token's
    replay teeth stay idle (the driver never needed them)."""

    def setUp(self) -> None:
        self.now = [3000.0]
        self.clock = lambda: self.now[0]  # noqa: E731
        self.validator = tickets.TicketValidator(clock=self.clock)
        self.seen: list[tickets.TicketGrant] = []
        self.authority = tickets.TicketAuthority(
            deliver=self.seen.append, clock=self.clock, ttl=60.0)
        self.reports: list[membership.MembershipReport] = []

    def _wait_for(self, predicate, timeout: float = 5.0) -> None:
        deadline = time.monotonic() + timeout
        while not predicate() and time.monotonic() < deadline:
            time.sleep(0.02)
        self.assertTrue(predicate())

    def _make_host(self):
        from realm.gatehost import GateHost
        host = GateHost(
            game="g1", validator=self.validator,
            reporter=membership.MembershipReporter(self.reports.append,
                                                   game="g1",
                                                   clock=self.clock),
            clock=self.clock, read_deadline=5.0)
        host.start()
        self.addCleanup(host.shutdown)
        return host

    def _mint(self, host) -> tickets.TicketGrant:
        grant = self.authority.mint("g1", "tester", "chara")
        host.welcome_ctx[grant.token] = {
            "cls": "pal",
            "game": {"name": "g1", "difficulty": 0, "expansion": True,
                     "hardcore": False},
            "seed": 123456789}
        self.validator.publish(grant)
        return grant

    def _machine_to_joining(self) -> RealmSession:
        """The realm-socket half staged synthetically (slice 7's shape):
        this slice's subject is what happens AFTER the teardown."""
        s = RealmSession(sender=lambda env: None)
        s.start_connect("00112233")
        s.on_envelope(spec_sample("welcome", S2C))
        s.on_envelope(spec_sample("ready", S2C))
        s.login("tester", "pw3")
        s.on_envelope(spec_sample("loggedIn", S2C))
        s.select_char("chara")
        s.on_envelope(spec_sample("charSelected", S2C))
        s.join_game("g1")
        s.on_envelope(_ticket("f" * 32))
        s.open_game_socket()                       # -> JOINING
        return s

    def _walk_in(self, host, grant: tickets.TicketGrant,
                 session: RealmSession) -> D2NetJoinClient:
        client = D2NetJoinClient("127.0.0.1", host.port)
        client.present(grant.token,
                       d2net_join.build_join_packet(PAL_CLASS_ID))
        session.on_game_envelope(client.recv_welcome())
        self.assertIs(session.state, SessionState.IN_GAME)
        self.assertTrue(client.recv_snapshot())
        return client

    def test_driver_rejoins_over_the_live_socket_after_the_real_close(self):
        host = self._make_host()
        grant = self._mint(host)
        session = self._machine_to_joining()
        first = self._walk_in(host, grant, session)
        # The guest says goodbye; the gate's REAL teardown close lands
        # the machine in GAME_CLOSED with the ticket burned.
        first._port.sock.shutdown(socket.SHUT_WR)  # noqa: SLF001
        close = first._port.recv_frame(5.0)  # noqa: SLF001
        first.close()
        session.on_game_envelope(close.json())
        self.assertIs(session.state, SessionState.GAME_CLOSED)
        self.assertIsNone(session.ticket)
        self._wait_for(lambda: len(host.teardowns) == 1)

        # The driver: refetch mints FRESH over the authority; present
        # re-walks the live boundary with the machine in the loop.
        holder: list[D2NetJoinClient] = []

        def refetch() -> None:
            fresh = self._mint(host)
            session.join_game("g1")
            session.on_envelope(_ticket(fresh.token))

        def present(token: str) -> None:
            session.open_game_socket()             # -> JOINING
            client = D2NetJoinClient("127.0.0.1", host.port)
            try:
                client.present(token,
                               d2net_join.build_join_packet(PAL_CLASS_ID))
                session.on_game_envelope(client.recv_welcome())
            except Exception:
                if session.state is SessionState.JOINING:
                    session.state = SessionState.TICKETED   # the rewind
                client.close()
                raise
            holder.append(client)

        rd = ReconnectDriver(session, refetch=refetch, present=present)
        self.assertEqual(rd.run(), {"action": "rejoined", "attempts": 1,
                                    "code": TEARDOWN_SAVED, "saved": True})
        self.assertIs(session.state, SessionState.IN_GAME)
        self.assertNotEqual(session.ticket["ticket"], grant.token)
        # The ledger stays token-free over the live gate too.
        self.assertNotIn(grant.token, json.dumps(rd.attempts))
        # The SPENT token, re-presented by a zombie connection, is
        # refused with nothing back: the gate's teeth, never needed.
        zombie = D2NetJoinClient("127.0.0.1", host.port)
        zombie.present(grant.token,
                       d2net_join.build_join_packet(PAL_CLASS_ID))
        with self.assertRaises(ConnectionError):
            zombie.recv_welcome()
        zombie.close()
        # The second session ends orderly: the leave is the host's word.
        holder[0]._port.sock.shutdown(socket.SHUT_WR)  # noqa: SLF001
        holder[0].close()
        self._wait_for(lambda: len(host.teardowns) == 2)
        self._wait_for(lambda: len(self.reports) == 4)
        self.assertEqual([d.admitted for d in host.gate.decisions],
                         [True, True, False])
        self.assertEqual(host.gate.decisions[-1].reason, "replay")
        self.assertEqual([t["code"] for t in host.teardowns],
                         [TEARDOWN_SAVED, TEARDOWN_SAVED])
        self.assertEqual([r.players for r in self.reports], [1, 0, 1, 0])


if __name__ == "__main__":
    unittest.main(verbosity=2)
