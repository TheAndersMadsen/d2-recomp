#!/usr/bin/env python3
"""Tests for tools/realm/session.py (realm slice 1: client state machine).

Pure stdlib unittest, mirroring tests/glm_wave2/ style. Covers the staged
handshake the spec details — connect -> realm ready -> auth (incl. the
login-QUEUE branch) -> char select -> game ticket -> game-socket welcome —
plus every error/rewind rule (§1.7.1: error req-match rejects; connect-stage
errors are fatal), push-traffic transparency, and transition violations.

Run:  python3 tests/realm/session_test.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm.messages import GAME, REALM, S2C, spec_sample  # noqa: E402
from realm.session import (CLIENT_NAME_TODO, RealmSession, SessionError,  # noqa: E402
                           SessionState)


def driven_session(sender_log: list) -> RealmSession:
    return RealmSession(sender=sender_log.append)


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
        session.on_envelope(spec_sample("gameTicket", S2C))
    if state.value >= SessionState.JOINING.value:
        session.open_game_socket()
    if state.value >= SessionState.IN_GAME.value:
        session.on_game_envelope(spec_sample("welcome", S2C, GAME))
    return session


class HappyPathTests(unittest.TestCase):
    def test_full_walk_disconnected_to_in_game(self):
        log: list = []
        s = driven_session(log)
        self.assertIs(s.state, SessionState.DISCONNECTED)
        walk_to(s, SessionState.IN_GAME)
        self.assertIs(s.state, SessionState.IN_GAME)
        # The driver observed every outbound envelope in order.
        sent = [e["t"] for e in log]
        self.assertEqual(sent, ["hello", "login", "selectChar", "joinGame"])

    def test_hello_envelope_shape(self):
        log: list = []
        s = driven_session(log)
        s.start_connect("0badc0de",
                        data={"policy": "compiled-bin-v1", "tables": 36,
                              "bytes": 4096, "mpq": "lod-114d",
                              "version": "1.14d"})
        self.assertEqual(log[-1], {"t": "hello", "version": 1,
                                   "dataHash": "0badc0de",
                                   "client": CLIENT_NAME_TODO,
                                   "data": {"policy": "compiled-bin-v1",
                                            "tables": 36, "bytes": 4096,
                                            "mpq": "lod-114d",
                                            "version": "1.14d"}})
        self.assertIs(s.state, SessionState.CONNECTING)

    def test_hello_default_data_is_the_frozen_zero_profile(self):
        # Slice 2: the dataProfile schema is adoption-frozen; a driver that
        # passes none sends the zero-count profile under our policy.
        # Slice 3: the frozen schema gained the MPQ-set/version pins.
        log: list = []
        s = driven_session(log)
        s.start_connect("0badc0de")
        self.assertEqual(log[-1]["data"],
                         {"policy": "compiled-bin-v1", "tables": 0,
                          "bytes": 0, "mpq": "lod-114d",
                          "version": "1.14d"})

    def test_welcome_and_ready_are_held(self):
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        self.assertEqual(s.welcome["t"], "welcome")
        self.assertEqual(s.realm_info["realm"], "loopback")

    def test_char_and_ticket_are_held(self):
        s = walk_to(driven_session([]), SessionState.TICKETED)
        # Slice 2: the char element is the ADOPTION-§6 shape; the ticket
        # token is the ADOPTION-§9-Q2 32-hex format.
        self.assertEqual(s.char, {"name": "chara", "cls": "pal", "level": 1,
                                  "hardcore": False, "expansion": True,
                                  "ladder": False})
        self.assertEqual(s.ticket["t"], "gameTicket")
        self.assertRegex(s.ticket["ticket"], r"^[0-9a-f]{32}$")

    def test_game_welcome_held_at_in_game(self):
        s = walk_to(driven_session([]), SessionState.IN_GAME)
        self.assertEqual(s.game["cls"], "pal")
        self.assertEqual(s.game["seed"], 123456789)

    def test_create_game_path_reaches_ticket(self):
        s = walk_to(driven_session([]), SessionState.CHAR_SELECTED)
        s.create_game("newgame", max_players=4)
        s.on_envelope(spec_sample("gameTicket", S2C))
        self.assertIs(s.state, SessionState.TICKETED)

    def test_ping_is_state_neutral(self):
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        s.ping(42.0)  # must not raise or change state
        self.assertIs(s.state, SessionState.REALM_READY)


class QueueTests(unittest.TestCase):
    def test_login_queue_branch(self):
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        s.login("tester", "pw3")
        s.on_envelope(spec_sample("queue", S2C))
        self.assertIs(s.state, SessionState.QUEUED)
        self.assertEqual(s._queue["position"], 1)

    def test_queue_then_admission(self):
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        s.login("tester", "pw3")
        s.on_envelope(spec_sample("queue", S2C))
        s.on_envelope(spec_sample("loggedIn", S2C))
        self.assertIs(s.state, SessionState.AUTHENTICATED)

    def test_leave_queue_aborts_to_pre_login(self):
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        s.login("tester", "pw3")
        s.on_envelope(spec_sample("queue", S2C))
        s.leave_queue()
        self.assertIs(s.state, SessionState.REALM_READY)
        # And a fresh login is possible afterwards.
        s.login("tester", "pw3")
        s.on_envelope(spec_sample("loggedIn", S2C))
        self.assertIs(s.state, SessionState.AUTHENTICATED)


class ErrorRewindTests(unittest.TestCase):
    def test_connect_stage_error_is_fatal(self):
        s = walk_to(driven_session([]), SessionState.CONNECTING)
        s.on_envelope({"t": "error", "req": "hello",
                       "code": "dataMismatch", "msg": "game files differ"})
        self.assertIs(s.state, SessionState.FAILED)
        self.assertEqual(s.last_error["code"], "dataMismatch")

    def test_login_error_rewinds_to_realm_ready(self):
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        s.login("tester", "pw3")
        s.on_envelope({"t": "error", "req": "login", "code": "noUser",
                       "msg": "bad credentials"})
        self.assertIs(s.state, SessionState.REALM_READY)
        s.login("tester", "pw3")  # retry permitted
        s.on_envelope(spec_sample("loggedIn", S2C))
        self.assertIs(s.state, SessionState.AUTHENTICATED)

    def test_error_without_req_rejects_pending(self):
        s = walk_to(driven_session([]), SessionState.CHAR_SELECTED)
        s.join_game("g1")
        s.on_envelope({"t": "error", "code": "serverBusy", "msg": "full"})
        self.assertIs(s.state, SessionState.CHAR_SELECTED)

    def test_unrelated_error_leaves_state(self):
        s = walk_to(driven_session([]), SessionState.AUTHENTICATED)
        s.on_envelope({"t": "error", "req": "ladder", "code": "x", "msg": "y"})
        self.assertIs(s.state, SessionState.AUTHENTICATED)


class PushTrafficTests(unittest.TestCase):
    def test_pushes_never_change_state(self):
        for t in ("pong", "chatMsg", "userJoin", "userLeave", "userUpdate",
                  "games", "gameDetail", "channel", "channels"):
            s = walk_to(driven_session([]), SessionState.REALM_READY)
            env = spec_sample(t, S2C)
            s.on_envelope(env)
            self.assertIs(s.state, SessionState.REALM_READY, t)

    def test_lobby_replies_refresh_without_state_change(self):
        s = walk_to(driven_session([]), SessionState.CHAR_SELECTED)
        s.request_chars()
        s.on_envelope(spec_sample("chars", S2C))
        self.assertIs(s.state, SessionState.CHAR_SELECTED)


class TransitionViolationTests(unittest.TestCase):
    def test_requests_reject_wrong_states(self):
        s = driven_session([])
        with self.assertRaises(SessionError):
            s.login("tester", "pw3")  # DISCONNECTED
        walk_to(s, SessionState.REALM_READY)
        with self.assertRaises(SessionError):
            s.select_char("chara")    # not authenticated yet
        with self.assertRaises(SessionError):
            s.join_game("g1")         # not char-selected yet

    def test_double_connect_rejected(self):
        s = walk_to(driven_session([]), SessionState.CONNECTING)
        with self.assertRaises(SessionError):
            s.start_connect("00112233")

    def test_out_of_order_server_messages_rejected(self):
        s = driven_session([])
        s.start_connect("00112233")
        with self.assertRaises(SessionError):
            s.on_envelope(spec_sample("ready", S2C))  # no welcome yet
        with self.assertRaises(SessionError):
            s.on_envelope(spec_sample("loggedIn", S2C))  # no login sent

    def test_game_welcome_requires_joining(self):
        s = walk_to(driven_session([]), SessionState.TICKETED)
        with self.assertRaises(SessionError):
            s.on_game_envelope(spec_sample("welcome", S2C, GAME))

    def test_open_game_socket_needs_ticket(self):
        s = walk_to(driven_session([]), SessionState.AUTHENTICATED)
        with self.assertRaises(SessionError):
            s.open_game_socket()

    def test_unknown_inbound_opcode_rejected(self):
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        with self.assertRaises(SessionError):
            s.on_envelope({"t": "nonsense"})

    def test_game_socket_commands_deferred(self):
        # §1.7.4 client->server game commands have no pinned envelope in the
        # spec — explicitly out of slice 1 (see SLICE1.md).
        s = walk_to(driven_session([]), SessionState.IN_GAME)
        with self.assertRaises(SessionError):
            s.on_game_envelope({"t": "move", "x": 1, "y": 2})


class StageOrderTests(unittest.TestCase):
    def test_stage_enum_covers_the_documented_handshake(self):
        # Slice 7 added GAME_CLOSED between IN_GAME and FAILED: the close
        # consumed but the session neither failed nor re-joined yet.
        expected = ["DISCONNECTED", "CONNECTING", "CONNECTED", "REALM_READY",
                    "AUTH_PENDING", "QUEUED", "AUTHENTICATED", "CHAR_SELECTED",
                    "TICKETED", "JOINING", "IN_GAME", "GAME_CLOSED", "FAILED"]
        self.assertEqual([s.name for s in SessionState], expected)

    def test_auth_pending_only_via_login(self):
        # AUTH_PENDING is transient (login in flight); walk_to skips it, so
        # verify it directly.
        s = walk_to(driven_session([]), SessionState.REALM_READY)
        s.login("tester", "pw3")
        self.assertIs(s.state, SessionState.AUTH_PENDING)


if __name__ == "__main__":
    unittest.main(verbosity=2)
