#!/usr/bin/env python3
"""Tests for tools/realm/loopback.py (realm slice 1: the both-sides harness).

Pure stdlib unittest, mirroring tests/glm_wave2/ style. The harness speaks
BOTH sides over the framing layer on in-memory pipes, so these tests are the
first vertical slice of the realm path end to end: hello dataHash gate ->
welcome/ready -> login -> chars -> game ticket -> ticket validation at the
game boundary -> game welcome -> 0x53 snapshot frames — no network anywhere.

Run:  python3 tests/realm/loopback_test.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2s_meta, snapshot as snap, tickets  # noqa: E402
from realm.loopback import (CharRecord, GameEntry, LoopbackDriver,  # noqa: E402
                            LoopbackRealm)
from realm.messages import (CLOSE_CONNECTION_LOST, CLOSE_SERVER_STOPPED,  # noqa: E402
                            GAME, S2C, spec_sample)
from realm.session import SessionState  # noqa: E402
from realm.snapshot import UnitState  # noqa: E402


def make_driver(*, char: bool = True) -> LoopbackDriver:
    d = LoopbackDriver(LoopbackRealm())
    d.realm.add_account("tester", "pw3", char_names=("chara",) if char else ())
    return d


class HandshakeTests(unittest.TestCase):
    def test_connect_through_ready(self):
        d = make_driver()
        d.connect()
        self.assertTrue(d.run_until(SessionState.REALM_READY))
        self.assertEqual(d.session.realm_info["realm"], "loopback")
        self.assertIsNotNone(d.session.welcome)

    def test_datahash_mismatch_is_refused_with_dataMismatch(self):
        # §1.7.1: refuse mismatched peers BEFORE they meet.
        d = make_driver()
        d.connect_mismatched("fedcba98")
        d.pump()
        self.assertIs(d.session.state, SessionState.FAILED)
        self.assertEqual(d.session.last_error["code"], "dataMismatch")

    def test_version_mismatch_is_refused_and_names_the_target(self):
        # Slice 3 (§9 Q9's 1.14b-meets-1.14d policy): the same hash with a
        # foreign version string still refuses, and the refusal names the
        # realm's corpus — the operator's recompile target.
        d = make_driver()
        from realm.dataprofile import PROFILE_VERSION, default_data_profile
        foreign = {**default_data_profile(), "version": "1.14b"}
        d.session.start_connect(d.realm.data_hash, data=foreign)
        d.pump()
        self.assertIs(d.session.state, SessionState.FAILED)
        self.assertEqual(d.session.last_error["code"], "dataMismatch")
        self.assertIn(PROFILE_VERSION, d.session.last_error["msg"])

    def test_mpq_set_mismatch_is_refused(self):
        d = make_driver()
        from realm.dataprofile import PROFILE_MPQ_SET, default_data_profile
        foreign = {**default_data_profile(), "mpq": "lod-114b"}
        d.session.start_connect(d.realm.data_hash, data=foreign)
        d.pump()
        self.assertIs(d.session.state, SessionState.FAILED)
        self.assertEqual(d.session.last_error["code"], "dataMismatch")
        self.assertIn(PROFILE_MPQ_SET, d.session.last_error["msg"])

    def test_ping_pong_round_trip(self):
        d = make_driver()
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.ping(55.5)
        d.pump()
        # Pong is push traffic: the transcript must show the echo.
        pongs = [env for side, env in d.realm.transcript
                 if side == "s2c" and env["t"] == "pong"]
        self.assertEqual(pongs, [{"t": "pong", "n": 55.5}])


class AuthAndCharsTests(unittest.TestCase):
    def test_login_success_reaches_authenticated(self):
        d = make_driver()
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.login("tester", "pw3")
        self.assertTrue(d.run_until(SessionState.AUTHENTICATED))

    def test_login_failure_rewinds_and_transcripts_error(self):
        d = make_driver()
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.login("tester", "wrong")
        d.pump()
        self.assertIs(d.session.state, SessionState.REALM_READY)
        errors = [env for side, env in d.realm.transcript
                  if side == "s2c" and env["t"] == "error"]
        self.assertEqual(errors[0]["req"], "login")

    def test_chars_listed_from_the_account(self):
        d = make_driver()
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.login("tester", "pw3")
        d.run_until(SessionState.AUTHENTICATED)
        d.session.request_chars()
        d.pump()
        chars = [env for side, env in d.realm.transcript
                 if side == "s2c" and env["t"] == "chars"]
        # Slice 2: the element is blob-derived (ADOPTION §6) — the fixture
        # blob is a level-1 expansion Paladin.
        self.assertEqual(chars[0]["chars"],
                         [{"name": "chara", "cls": "pal", "level": 1,
                           "hardcore": False, "expansion": True,
                           "ladder": False}])

    def test_select_char_reaches_char_selected(self):
        d = make_driver()
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.login("tester", "pw3")
        d.run_until(SessionState.AUTHENTICATED)
        d.session.select_char("chara")
        self.assertTrue(d.run_until(SessionState.CHAR_SELECTED))
        self.assertEqual(d.session.char,
                         {"name": "chara", "cls": "pal", "level": 1,
                          "hardcore": False, "expansion": True,
                          "ladder": False})


class GameJoinTests(unittest.TestCase):
    def test_join_game_mints_ticket(self):
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("g1")
        self.assertTrue(d.run_until(SessionState.TICKETED))
        ticket = d.session.ticket
        self.assertEqual(ticket["url"], "/game")
        self.assertEqual(ticket["game"]["name"], "g1")
        # ADOPTION §5.1 registry shape on the ticket's game entry.
        for key in ("difficulty", "expansion", "hardcore", "players",
                    "maxPlayers", "host"):
            self.assertIn(key, ticket["game"])

    def test_create_then_join_via_fresh_ticket(self):
        # §1.7.4 reconnect rule: a FRESH ticket is fetched per join.
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.create_game("brand-new")
        d.run_until(SessionState.TICKETED)
        first = d.session.ticket["ticket"]
        d.session.join_game("brand-new")  # reconnect: refetch
        d.pump()
        second = d.session.ticket["ticket"]
        self.assertNotEqual(first, second)

    def test_join_unknown_game_errors(self):
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("nope")
        d.pump()
        self.assertIs(d.session.state, SessionState.CHAR_SELECTED)

    def test_full_handoff_to_in_game_with_pinned_welcome(self):
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("g1")
        d.run_until(SessionState.TICKETED)
        d.open_game_socket()
        self.assertIs(d.session.state, SessionState.IN_GAME)
        game = d.session.game
        self.assertEqual(game["game"]["name"], "g1")
        self.assertEqual(game["seed"], 123456789)
        for key in ("name", "difficulty", "expansion", "hardcore"):
            self.assertIn(key, game["game"])

    def test_ticket_validated_out_of_band_at_game_boundary(self):
        # ADOPTION §5.2: the check lives at the D2Net-join-analog boundary;
        # an uninvited peer with a bogus ticket is refused and the machine
        # rewinds to TICKETED (the handoff failed, not the identity).
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("g1")
        d.run_until(SessionState.TICKETED)
        with self.assertRaises(PermissionError):
            d.open_game_socket(token_override="forged-ticket")
        self.assertIs(d.session.state, SessionState.TICKETED)

    def test_tickets_are_single_use_in_slice_1(self):
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("g1")
        d.run_until(SessionState.TICKETED)
        token = d.session.ticket["ticket"]
        d.realm.open_game_socket(token)
        with self.assertRaises(PermissionError):
            d.realm.open_game_socket(token)  # replay refused

    def test_ticket_tokens_are_adoption_pinned_32_hex(self):
        # Slice 2 (ADOPTION §9 Q2): opaque 32-hex tokens replaced the
        # slice-1 `ticket-N-<game>` placeholder.
        import re
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("g1")
        d.run_until(SessionState.TICKETED)
        self.assertRegex(d.session.ticket["ticket"], r"^[0-9a-f]{32}$")
        self.assertTrue(re.match(r"^[0-9a-f]{32}$",
                                 d.realm.authority.issued[0].token))

    def test_ticket_grant_is_delivered_before_the_gameTicket_reply(self):
        # ADOPTION §5.2's ordering: the game boundary holds the grant
        # BEFORE the client learns its token — a presentation can never
        # outrun the delivery that authorizes it.
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("g1")
        d.pump()
        self.assertEqual(d.realm.validator.published, 1)
        self.assertEqual(d.realm.validator._used, set())
        self.assertEqual(d.session.ticket["ticket"],
                         d.realm.authority.issued[0].token)

    def test_expired_tickets_are_refused_at_the_game_boundary(self):
        now = [1000.0]
        d = LoopbackDriver(LoopbackRealm(clock=lambda: now[0]))
        d.realm.add_account("tester", "pw3", char_names=("chara",))
        self._walk_to_char_selected(d)
        d.session.join_game("g1")       # minted at now=1000, ttl 60
        d.run_until(SessionState.TICKETED)
        token = d.session.ticket["ticket"]
        now[0] = 1061.0                 # TTL passed, never presented
        with self.assertRaises(PermissionError) as caught:
            d.realm.open_game_socket(token)
        self.assertEqual(caught.exception.reason, "expired")
        # A refused ticket never opened the game socket, so the client
        # machine can keep operating (rewind-to-TICKETED territory).
        d.pump()
        self.assertIs(d.session.state, SessionState.TICKETED)

    def test_refusal_reasons_are_machine_readable(self):
        d = make_driver()
        self._walk_to_char_selected(d)
        d.session.join_game("g1")
        d.run_until(SessionState.TICKETED)
        with self.assertRaises(PermissionError) as caught:
            d.realm.open_game_socket("0" * 32)  # forged: never minted
        self.assertEqual(caught.exception.reason, "unknown")

    def _walk_to_char_selected(self, d: LoopbackDriver) -> None:
        d.realm.add_game(GameEntry(name="g1"))
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.login("tester", "pw3")
        d.run_until(SessionState.AUTHENTICATED)
        d.session.select_char("chara")
        d.run_until(SessionState.CHAR_SELECTED)


class SnapshotPlaneTests(unittest.TestCase):
    def test_snapshot_frames_cross_the_loopback(self):
        d = make_driver()
        self._walk_and_join(d)
        units = [UnitState.of(7, snap.subtiles_to_fixed(3),
                              snap.subtiles_to_fixed(4), 12, "RN", 5,
                              anim_rate=32, hp=200, flags=0)]
        d.realm.emit_snapshot(42, units)
        d.pump()
        self.assertEqual(d.snapshots, [(42, units)])

    def test_close_code_truthfulness(self):
        # ADOPTION §5.5: the close code tells the truth about the save.
        d = LoopbackDriver(LoopbackRealm())
        self.assertEqual(d.realm.close_game(saved=True), CLOSE_SERVER_STOPPED)
        self.assertEqual(d.realm.close_game(saved=False),
                         CLOSE_CONNECTION_LOST)

    def _walk_and_join(self, d: LoopbackDriver) -> None:
        d.realm.add_game(GameEntry(name="g1"))
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.login("tester", "pw3")
        d.run_until(SessionState.AUTHENTICATED)
        d.session.select_char("chara")
        d.run_until(SessionState.CHAR_SELECTED)
        d.session.join_game("g1")
        d.run_until(SessionState.TICKETED)
        d.open_game_socket()


class TranscriptTests(unittest.TestCase):
    def test_every_envelope_is_transcripted_both_ways(self):
        # The wave-80 traffic-log precedent (TCPIP_SESSION.md).
        d = make_driver()
        d.connect()
        d.run_until(SessionState.REALM_READY)
        directions = {side for side, _ in d.realm.transcript}
        self.assertIn("c2s", directions)
        self.assertIn("s2c", directions)
        for side, env in d.realm.transcript:
            self.assertIsInstance(env, dict)
            self.assertIn("t", env)

    def test_welcome_ready_ordering_on_the_wire(self):
        d = make_driver()
        d.connect()
        d.run_until(SessionState.REALM_READY)
        s2c_types = [env["t"] for side, env in d.realm.transcript
                     if side == "s2c"]
        self.assertEqual(s2c_types[:2], ["welcome", "ready"])


class CharBlobLifecycleTests(unittest.TestCase):
    """Slice 2 (ADOPTION §6): createChar/deleteChar over .d2s blobs; the
    wire element is derived FROM the blob (d2s_meta), never from the
    request text."""

    def _authenticated(self) -> LoopbackDriver:
        d = make_driver(char=False)
        d.connect()
        d.run_until(SessionState.REALM_READY)
        d.session.login("tester", "pw3")
        d.run_until(SessionState.AUTHENTICATED)
        return d

    def _list_chars(self, d: LoopbackDriver) -> list[dict]:
        d.session.request_chars()
        d.pump()
        chars = [env for side, env in d.realm.transcript
                 if side == "s2c" and env["t"] == "chars"]
        return chars[-1]["chars"]

    def test_create_char_builds_a_blob_and_derives_the_element(self):
        d = self._authenticated()
        d.session.create_char("HCBarb", "bar", hardcore=True,
                              ladder=True)
        d.pump()
        listing = self._list_chars(d)
        self.assertEqual(listing, [{"name": "HCBarb", "cls": "bar",
                                    "level": 1, "hardcore": True,
                                    "expansion": True, "ladder": True}])
        record = d.realm.chars["tester"][0]
        # The blob is a real v96 .d2s carrier: it parses back with the
        # oracle-consistent header facts (name/class/status derived).
        self.assertEqual(record.meta.name, "HCBarb")
        self.assertEqual(record.meta.class_code, "bar")
        self.assertTrue(record.meta.hardcore)
        self.assertTrue(record.blob.startswith(
            bytes.fromhex("55aa55aa")))  # 0xAA55AA55 little-endian
        self.assertEqual(len(record.blob), 765)

    def test_create_char_rejects_unknown_class_and_duplicates(self):
        d = self._authenticated()
        d.session.create_char("Ok", "bar")
        d.session.create_char("Bad", "bard")
        d.session.create_char("Ok", "pal")
        d.pump()
        errors = [env for side, env in d.realm.transcript
                  if side == "s2c" and env["t"] == "error"]
        self.assertEqual([e["code"] for e in errors], ["badClass",
                                                       "charExists"])
        self.assertEqual([c.name for c in d.realm.chars["tester"]], ["Ok"])

    def test_delete_char_removes_the_blob(self):
        d = self._authenticated()
        d.session.create_char("Doomed", "nec")
        d.pump()
        d.session.select_char("Doomed")
        d.run_until(SessionState.CHAR_SELECTED)
        d.session.delete_char("Doomed")
        d.pump()
        self.assertEqual(self._list_chars(d), [])
        self.assertIsNone(d.realm.conn.char)  # selection cleared too
        d.session.delete_char("Doomed")
        d.pump()
        errors = [env for side, env in d.realm.transcript
                  if side == "s2c" and env["t"] == "error"]
        self.assertEqual(errors[-1]["code"], "noChar")

    def test_game_welcome_cls_derives_from_the_selected_blob(self):
        d = self._authenticated()
        d.session.create_char("Sorc", "sor")
        d.pump()
        d.session.select_char("Sorc")
        d.run_until(SessionState.CHAR_SELECTED)
        d.realm.add_game(GameEntry(name="g1"))
        d.session.join_game("g1")
        d.run_until(SessionState.TICKETED)
        d.open_game_socket()
        self.assertIs(d.session.state, SessionState.IN_GAME)
        self.assertEqual(d.session.game["cls"], "sor")

    def test_welcome_cls_vouches_only_the_tickets_account_blob(self):
        # The vouch is scoped to the GRANT's account: two accounts may hold
        # the same char name (createChar's uniqueness check is per-account),
        # and the welcome must derive cls from the ticket holder's blob —
        # never from whichever account happens to be scanned first (the
        # hosted lane scopes identically: hosting.py reads
        # realm.chars[grant.account]).
        realm = LoopbackRealm()
        realm.add_account("a", "pw", char_names=("hero",))        # pal blob
        realm.add_account("b", "pw")
        realm.create_char("b", CharRecord(
            blob=d2s_meta.synthetic_save("hero", 0)))             # ama blob
        realm.add_game(GameEntry(name="g1"))
        grant = realm.authority.mint("g1", "b", "hero")
        envs = realm.open_game_socket(grant.token)
        self.assertEqual(envs[0]["cls"], "ama")

    def test_char_deleted_after_mint_refuses_clean(self):
        # deleteChar between the mint and the presentation: the realm can
        # no longer vouch the join, so the boundary refuses with a
        # machine-readable reason — not a raw StopIteration — and the
        # game socket closes unopened (game_open does not stay set).
        realm = LoopbackRealm()
        realm.add_account("tester", "pw", char_names=("hero",))
        realm.add_game(GameEntry(name="g1"))
        grant = realm.authority.mint("g1", "tester", "hero")
        realm.chars["tester"] = []
        with self.assertRaises(tickets.TicketRefused) as caught:
            realm.open_game_socket(grant.token)
        self.assertEqual(caught.exception.reason, "unknown")
        self.assertFalse(realm.game_open)


class MembershipFromBoundaryTests(unittest.TestCase):
    """Slice 3 (§9 Q10): the registry's players count and the InGame
    presence bit are the HOSTING process's word — the boundary reports
    admissions, the mint guesses nothing."""

    def _walk_to_ticketed(self, d: LoopbackDriver) -> str:
        d.realm.add_game(GameEntry(name="g1"))
        d.connect()
        self.assertTrue(d.run_until(SessionState.REALM_READY))
        d.session.login("tester", "pw3")
        self.assertTrue(d.run_until(SessionState.AUTHENTICATED))
        d.session.select_char("chara")
        self.assertTrue(d.run_until(SessionState.CHAR_SELECTED))
        d.session.join_game("g1")
        self.assertTrue(d.run_until(SessionState.TICKETED))
        return d.session.ticket["ticket"]

    def test_mint_no_longer_touches_the_players_count(self):
        d = make_driver()
        self._walk_to_ticketed(d)
        # The ticket is a promise, not a member: the registry still holds
        # the host's count — zero, because the boundary admitted nobody.
        self.assertEqual(d.session.ticket["game"]["players"], 0)
        self.assertEqual(d.realm.games["g1"].players, 0)

    def test_admission_is_the_host_report_that_makes_players_one(self):
        d = make_driver()
        self._walk_to_ticketed(d)
        d.open_game_socket()
        self.assertIs(d.session.state, SessionState.IN_GAME)
        # The boundary's word moved the registry AND the InGame bit.
        self.assertEqual(d.realm.games["g1"].players, 1)
        self.assertTrue(d.realm.membership.in_game("tester"))
        self.assertEqual(d.realm.membership.members("g1"),
                         (("tester", "chara"),))

    def test_heartbeat_reports_land_in_the_lane_transcript(self):
        d = make_driver()
        self._walk_to_ticketed(d)
        d.open_game_socket()
        lane_frames = [env for side, env in d.realm.transcript
                       if side == "lane"]
        self.assertTrue(lane_frames)
        self.assertEqual(lane_frames[-1]["lane"], "membership")
        self.assertEqual(lane_frames[-1]["members"],
                         [{"account": "tester", "char": "chara"}])
        # The co-located host beats on demand; the registry follows.
        d.realm.host_reporter.beat()
        lane_frames = [env for side, env in d.realm.transcript
                       if side == "lane"]
        self.assertEqual(lane_frames[-1]["seq"], 2)

    def test_leave_follows_the_boundary_teardown(self):
        d = make_driver()
        self._walk_to_ticketed(d)
        d.open_game_socket()
        self.assertEqual(d.realm.games["g1"].players, 1)
        code = d.realm.close_game(saved=True)
        self.assertEqual(code, CLOSE_SERVER_STOPPED)
        self.assertEqual(d.realm.games["g1"].players, 0)
        self.assertFalse(d.realm.membership.in_game("tester"))

    def test_double_admission_reports_two_members(self):
        # A second account's admission: the report carries the full state
        # (the reporter is account-keyed — one live char per account, as
        # D2 plays; a same-account rejoin replaces its char in place).
        d = make_driver()
        d.realm.add_account("ally", "pw4", char_names=("allychar",))
        self._walk_to_ticketed(d)
        d.open_game_socket()
        realm = d.realm
        grant = realm.authority.mint("g1", "ally", "allychar")
        realm.open_game_socket(grant.token)
        self.assertEqual(realm.games["g1"].players, 2)
        self.assertEqual(realm.membership.members("g1"),
                         (("tester", "chara"), ("ally", "allychar")))
        self.assertTrue(realm.membership.in_game("ally"))


class LaneHostRoutingTests(unittest.TestCase):
    """Slice 4: a host that registered on the realm↔gameserver lane names
    its REAL game-socket address; createGame routes the registry's `host`
    from it (the SLICE2 ledger's address-routing TODO, unblocked by the
    D2Net presentation carrier landing in gatehost.py)."""

    def _walk_to_ticketed(self, d: LoopbackDriver, request) -> str:
        d.connect()
        self.assertTrue(d.run_until(SessionState.REALM_READY))
        d.session.login("tester", "pw3")
        self.assertTrue(d.run_until(SessionState.AUTHENTICATED))
        d.session.select_char("chara")
        self.assertTrue(d.run_until(SessionState.CHAR_SELECTED))
        request()
        self.assertTrue(d.run_until(SessionState.TICKETED))
        return d.session.ticket["ticket"]

    def test_lane_registered_host_routes_the_registry_address(self):
        d = make_driver()
        d.realm.lane_hosts["g1"] = "127.0.0.1:4321"
        token = self._walk_to_ticketed(
            d, lambda: d.session.create_game("g1"))
        # The gameTicket envelope's registry shape carries the gate's
        # socket — a client resolves the join address from the registry.
        self.assertEqual(d.session.ticket["game"]["host"],
                         "127.0.0.1:4321")
        self.assertEqual(d.realm.games["g1"].host, "127.0.0.1:4321")
        self.assertEqual(token, d.session.ticket["ticket"])

    def test_unregistered_game_keeps_the_co_located_literal(self):
        d = make_driver()
        self._walk_to_ticketed(d, lambda: d.session.create_game("g3"))
        self.assertEqual(d.session.ticket["game"]["host"], "loopback")
        # A pre-existing entry keeps its own fixture address on joinGame;
        # only createGame routes (and only from the lane registry).
        d.realm.add_game(GameEntry(name="g4", host="10.0.0.9:4000"))
        d.session.join_game("g4")
        d.pump()   # the machine is already TICKETED; pump the reply in
        self.assertEqual(d.session.ticket["game"]["host"],
                         "10.0.0.9:4000")


class SampleReuseTests(unittest.TestCase):
    def test_spec_samples_feed_the_server_shapes(self):
        # The registry's spec_sample() and the harness agree on the pinned
        # shapes (e.g. game welcome), keeping one source of truth.
        env = spec_sample("welcome", S2C, GAME)
        self.assertEqual(env["game"],
                         {"name": "g1", "difficulty": 0, "expansion": True,
                          "hardcore": False})


if __name__ == "__main__":
    unittest.main(verbosity=2)
