#!/usr/bin/env python3
"""Tests for the guest-side teardown close consumer (realm slice 7).

D2NET_JOIN/SLICE6's next-slice item 2: the guest machine reads
{"t":"close","code":N} on the game socket and maps 4005/1006 onto the
§5.4 reconnect decision — refetch-and-rejoin, NEVER a reused token.

Pinned here:

  * the close is legal only from IN_GAME — the gate's vocabulary (§5)
    is that a pre-join refusal emits NOTHING, so welcome precedes any
    teardown; a close before it is a protocol violation;
  * the code rides the pinned pair (the registry shape check refuses
    anything else at the same layer the emitter pinned it);
  * the close BURNS the ticket in hand (§5.4: every join mints FRESH;
    a reconnecting peer never re-presents a spent token) — open_game_
    socket refuses until a fresh gameTicket re-arms the machine;
  * reconnect_plan() states the decision and the save truth: 4005
    "saved up to the last moment" / 1006 "saved up to the last few
    seconds", `reuseTicket` False for EVERY code;
  * the close is GAME-socket vocabulary: on the realm socket it is an
    unexpected opcode like any other protocol violation.

Run:  python3 tests/realm/session_close_test.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import tickets  # noqa: E402
from realm.messages import (GAME, S2C, CLOSE_CONNECTION_LOST,  # noqa: E402
                            CLOSE_SERVER_STOPPED, MessageError, spec_sample)
from realm.loopback import GameEntry, LoopbackDriver, LoopbackRealm  # noqa: E402
from realm.session import RealmSession, SessionError, SessionState  # noqa: E402

SPENT_TOKEN = "a" * 32
FRESH_TOKEN = "b" * 32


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
        session.on_envelope(_ticket(SPENT_TOKEN))
    if state.value >= SessionState.JOINING.value:
        session.open_game_socket()
    if state.value >= SessionState.IN_GAME.value:
        session.on_game_envelope(spec_sample("welcome", S2C, GAME))
    return session


def _ticket(token: str) -> dict:
    env = spec_sample("gameTicket", S2C)
    env["ticket"] = token
    return env


def _close(code: int) -> dict:
    return {"t": "close", "code": code}


class CloseConsumerTests(unittest.TestCase):
    """IN_GAME -> GAME_CLOSED, the §5.4 facts recorded."""

    def test_orderly_close_4005_lands_game_closed_saved(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        out = s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
        self.assertEqual(out, {"t": "close", "code": 4005})
        self.assertIs(s.state, SessionState.GAME_CLOSED)
        self.assertEqual(s.teardowns, [{"t": "close", "code": 4005}])
        self.assertEqual(s.reconnect_plan(), {
            "action": "refetch-and-rejoin", "freshTicket": True,
            "reuseTicket": False, "code": 4005, "saved": True})

    def test_lost_close_1006_records_the_unsaved_truth(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        s.on_game_envelope(_close(CLOSE_CONNECTION_LOST))
        self.assertIs(s.state, SessionState.GAME_CLOSED)
        # 1006: "connection lost, saved up to the last few seconds" —
        # the guest must expect possible rollback (ADOPTION §5.5).
        self.assertEqual(s.reconnect_plan()["saved"], False)
        self.assertEqual(s.reconnect_plan()["code"], 1006)

    def test_close_burns_the_ticket_in_hand(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        self.assertEqual(s.ticket["ticket"], SPENT_TOKEN)
        s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
        # §5.4: the machine has NO spent token to re-present — the
        # close burned it; the game socket cannot reopen on it.
        self.assertIsNone(s.ticket)
        with self.assertRaises(SessionError):
            s.open_game_socket()

    def test_close_requires_in_game(self):
        # A pre-join refusal emits NOTHING (§5): welcome precedes any
        # teardown, so a close in JOINING/TICKETED cannot be one.
        for state in (SessionState.TICKETED, SessionState.JOINING):
            s = walk_to(driven_session(), state)
            with self.assertRaises(SessionError, msg=state.name):
                s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
            self.assertIs(s.state, state)

    def test_nothing_but_a_fresh_ticket_speaks_after_game_closed(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
        with self.assertRaises(SessionError):  # a second welcome: garbage
            s.on_game_envelope(spec_sample("welcome", S2C, GAME))
        with self.assertRaises(SessionError):  # a second close: garbage
            s.on_game_envelope(_close(CLOSE_CONNECTION_LOST))

    def test_malformed_close_is_a_shape_violation(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        with self.assertRaises(MessageError):    # no code at all
            s.on_game_envelope({"t": "close"})
        with self.assertRaises(MessageError):    # outside the vocabulary
            s.on_game_envelope({"t": "close", "code": 4004})
        with self.assertRaises(MessageError):    # not even an int
            s.on_game_envelope({"t": "close", "code": "4005"})

    def test_close_is_game_socket_vocabulary_only(self):
        s = walk_to(driven_session(), SessionState.REALM_READY)
        with self.assertRaises(SessionError):
            s.on_envelope(_close(CLOSE_SERVER_STOPPED))
        self.assertIs(s.state, SessionState.REALM_READY)

    def test_reconnect_plan_needs_a_teardown(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        with self.assertRaises(SessionError):
            s.reconnect_plan()


class RefetchRejoinTests(unittest.TestCase):
    """§5.4: the fresh mint re-arms the machine; the spent token is gone."""

    def test_fresh_ticket_rearms_and_the_walk_repeats(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
        # The lobby still has the selected char: the rejoin request is
        # legal straight from GAME_CLOSED.
        s.join_game("g1")
        s.on_envelope(_ticket(FRESH_TOKEN))
        self.assertIs(s.state, SessionState.TICKETED)
        self.assertEqual(s.ticket["ticket"], FRESH_TOKEN)  # the FRESH mint
        s.open_game_socket()
        s.on_game_envelope(spec_sample("welcome", S2C, GAME))
        self.assertIs(s.state, SessionState.IN_GAME)

    def test_stale_resend_is_the_gates_teeth_not_the_machines(self):
        # Honest layering: the machine cannot tell a stale realm resend
        # from a fresh mint (freshness is the MINT's rule, single-use is
        # the GATE's lock — tickets.py §5.4). The machine layer's pinned
        # contribution is the BURN (no in-hand token survives a close)
        # and the plan (fresh-only); the replay refusal itself is proven
        # at the boundary over the live gate in the slice-7 socket legs.
        s = walk_to(driven_session(), SessionState.IN_GAME)
        s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
        self.assertIsNone(s.ticket)          # the burn: nothing in hand
        s.join_game("g1")
        s.on_envelope(_ticket(SPENT_TOKEN))  # a stale realm resend...
        self.assertEqual(s.ticket["ticket"], SPENT_TOKEN)  # ...is held...
        s.open_game_socket()                 # ...and presented; the GATE
        # refuses it (nothing back) — proven live in the gatehost legs.

    def test_second_close_appends_and_the_plan_reads_the_last(self):
        s = walk_to(driven_session(), SessionState.IN_GAME)
        s.on_game_envelope(_close(CLOSE_SERVER_STOPPED))
        s.join_game("g1")
        s.on_envelope(_ticket(FRESH_TOKEN))
        s.open_game_socket()
        s.on_game_envelope(spec_sample("welcome", S2C, GAME))
        s.on_game_envelope(_close(CLOSE_CONNECTION_LOST))
        self.assertIs(s.state, SessionState.GAME_CLOSED)
        self.assertEqual([t["code"] for t in s.teardowns], [4005, 1006])
        self.assertEqual(s.reconnect_plan()["code"], 1006)  # the LAST one


class LoopbackCloseFlowTests(unittest.TestCase):
    """The full flow on the both-sides harness (slice 7): the loopback
    boundary now carries the SAME teardown shim as the winsock-lane gate
    (loopback.close_game emits {"t":"close","code":N} on the game wire),
    so the machine consumes the teardown exactly as it would past the
    live boundary — and the refetch walk re-admits on a FRESH grant."""

    def _walk_in(self) -> tuple[LoopbackDriver, str]:
        d = LoopbackDriver(LoopbackRealm())
        d.realm.add_account("tester", "pw3", char_names=("chara",))
        d.realm.add_game(GameEntry(name="g1"))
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
        return d, spent

    def test_close_crosses_the_wire_and_the_machine_consumes_it(self):
        d, _spent = self._walk_in()
        code = d.close_game(saved=True)
        self.assertEqual(code, CLOSE_SERVER_STOPPED)
        self.assertIs(d.session.state, SessionState.GAME_CLOSED)
        self.assertEqual([t["code"] for t in d.session.teardowns], [4005])
        # The burn happened as a WIRE event: the machine holds nothing.
        self.assertIsNone(d.session.ticket)
        self.assertFalse(d.realm.game_open)   # no world state after it
        # The leave rode the same close: the registry is the boundary's.
        self.assertEqual(d.realm.games["g1"].players, 0)
        self.assertFalse(d.realm.membership.in_game("tester"))
        self.assertEqual(d.session.reconnect_plan(), {
            "action": "refetch-and-rejoin", "freshTicket": True,
            "reuseTicket": False, "code": 4005, "saved": True})

    def test_lost_close_1006_records_unsaved_full_flow(self):
        d, _spent = self._walk_in()
        self.assertEqual(d.close_game(saved=False), CLOSE_CONNECTION_LOST)
        self.assertIs(d.session.state, SessionState.GAME_CLOSED)
        self.assertEqual([t["code"] for t in d.session.teardowns], [1006])
        self.assertIs(d.session.reconnect_plan()["saved"], False)

    def test_refetch_rejoins_on_a_fresh_grant_never_the_spent_token(self):
        d, spent = self._walk_in()
        d.close_game(saved=True)
        # §5.4 reconnect: the refetch. The realm mints a NEW grant; the
        # machine re-arms and the walk repeats to IN_GAME.
        d.session.join_game("g1")
        self.assertTrue(d.run_until(SessionState.TICKETED))
        fresh = d.session.ticket["ticket"]
        self.assertNotEqual(fresh, spent)
        self.assertEqual(len(d.realm.authority.issued), 2)
        d.open_game_socket()
        self.assertIs(d.session.state, SessionState.IN_GAME)
        self.assertEqual(d.realm.games["g1"].players, 1)   # re-admitted
        # And the SPENT token is dead at the boundary: a forced open with
        # it is a replay refusal (single-use — the gate's only lock).
        with self.assertRaises(tickets.TicketRefused) as caught:
            d.realm.open_game_socket(spent)
        self.assertEqual(caught.exception.reason, "replay")

    def test_close_before_pumped_welcome_still_walks_in_order(self):
        # The queued pair [welcome, close] drains in wire order: a session
        # that never saw its welcome IN-process is a harness-misuse case,
        # but the machine walks the frames truthfully if it happens.
        d, _spent = self._walk_in()
        d.realm.close_game(saved=True)         # direct: no driver drain
        d.pump()                               # welcome first, then close
        self.assertIs(d.session.state, SessionState.GAME_CLOSED)


if __name__ == "__main__":
    unittest.main(verbosity=2)
