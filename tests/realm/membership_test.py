#!/usr/bin/env python3
"""Tests for tools/realm/membership.py (realm slice 3: the §9 Q10 report).

The membership/heartbeat report makes the registry's `players` count and
the InGame presence bit (§1.7.3) the HOSTING process's word instead of the
mint-time increment. These tests pin the wire shape, the seq rule, the
presence semantics, the ack, and the staleness report.

Run:  python3 tests/realm/membership_test.py
"""
from __future__ import annotations

import sys
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import membership  # noqa: E402
from realm.membership import (HEARTBEAT_INTERVAL_S, HEARTBEAT_STALE_S,  # noqa: E402
                              LANE_MEMBERSHIP, LANE_MEMBERSHIP_ACK,
                              MembershipBoard, MembershipError,
                              MembershipReporter, MembershipReport)
from realm.messages import PRESENCE_AWAY, PRESENCE_IN_GAME


def report(seq: int, *members: tuple[str, str], game: str = "g1"):
    return MembershipReport(game=game, seq=seq, members=tuple(members))


class ReportWireTests(unittest.TestCase):
    def test_wire_round_trip_preserves_the_full_state(self):
        rep = report(7, ("tester", "chara"), ("ally", "sor"))
        wire = rep.to_wire()
        self.assertEqual(wire["lane"], LANE_MEMBERSHIP)
        self.assertEqual(wire["game"], "g1")
        self.assertEqual(wire["seq"], 7)
        self.assertEqual(wire["members"],
                         [{"account": "tester", "char": "chara"},
                          {"account": "ally", "char": "sor"}])
        back = MembershipReport.from_wire(wire)
        self.assertEqual(back, rep)

    def test_players_is_the_member_count(self):
        self.assertEqual(report(1).players, 0)
        self.assertEqual(report(1, ("a", "x")).players, 1)
        self.assertEqual(report(1, ("a", "x"), ("b", "y")).players, 2)

    def test_malformed_reports_refuse_at_the_source(self):
        bad = [
            {"lane": "ticket"},                            # wrong lane kind
            {"lane": LANE_MEMBERSHIP},                     # no game
            {"lane": LANE_MEMBERSHIP, "game": "", "seq": 1,
             "members": []},                               # empty game
            {"lane": LANE_MEMBERSHIP, "game": "g1", "seq": 0,
             "members": []},                               # seq < 1
            {"lane": LANE_MEMBERSHIP, "game": "g1", "seq": True,
             "members": []},                               # bool is not seq
            {"lane": LANE_MEMBERSHIP, "game": "g1", "seq": 1},  # no members
            {"lane": LANE_MEMBERSHIP, "game": "g1", "seq": 1,
             "members": "nope"},                           # not a list
            {"lane": LANE_MEMBERSHIP, "game": "g1", "seq": 1,
             "members": [{"account": "a"}]},               # missing char
            {"lane": LANE_MEMBERSHIP, "game": "g1", "seq": 1,
             "members": [{"account": "a", "char": 3}]},    # non-str char
        ]
        for wire in bad:
            with self.subTest(wire=wire):
                with self.assertRaises(MembershipError):
                    MembershipReport.from_wire(wire)


class ReporterTests(unittest.TestCase):
    def test_admission_is_reported_not_minted(self):
        seen = []
        rep = MembershipReporter(seen.append, game="g1")
        rep.join("tester", "chara")
        # The report is the boundary's word: exactly the admitted peer.
        self.assertEqual(seen[-1], report(1, ("tester", "chara")))

    def test_seq_is_monotonic_across_join_leave_and_beats(self):
        seen = []
        rep = MembershipReporter(seen.append, game="g1")
        rep.join("a", "x")
        rep.join("b", "y")
        rep.leave("a")
        rep.beat()
        rep.beat()
        self.assertEqual([r.seq for r in seen], [1, 2, 3, 4, 5])
        self.assertEqual(seen[2].members, (("b", "y"),))
        self.assertEqual(seen[4].members, (("b", "y"),))  # heartbeat: same
        # truth, fresh seq

    def test_leave_unknown_account_is_a_noop(self):
        seen = []
        rep = MembershipReporter(seen.append, game="g1")
        self.assertIsNone(rep.leave("ghost"))
        self.assertEqual(seen, [])

    def test_rejoin_updates_the_char_in_place(self):
        # Reconnect after a missed leave: full-state truth, self-healing.
        seen = []
        rep = MembershipReporter(seen.append, game="g1")
        rep.join("a", "old")
        rep.join("a", "new")
        self.assertEqual(seen[-1].members, (("a", "new"),))

    def test_join_and_beat_are_thread_safe(self):
        seen = []
        lock = threading.Lock()

        def sink(r):
            with lock:
                seen.append(r)

        rep = MembershipReporter(sink, game="g1")
        threads = [threading.Thread(target=rep.beat) for _ in range(8)]
        threads += [threading.Thread(target=rep.join, args=(f"t{i}", "x"))
                    for i in range(8)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        seqs = sorted(r.seq for r in seen)
        self.assertEqual(seqs, list(range(1, 17)))  # no lost/dup seq


class BoardTests(unittest.TestCase):
    def setUp(self):
        self.now = [1000.0]
        self.applied = []
        self.board = MembershipBoard(clock=lambda: self.now[0],
                                     on_apply=self.applied.append)

    def test_apply_mirrors_the_host_count_and_the_ingame_bit(self):
        out = self.board.apply(report(1, ("tester", "chara")))
        self.assertEqual(out, {"applied": True})
        self.assertEqual(self.board.players("g1"), 1)
        self.assertEqual(self.board.members("g1"), (("tester", "chara"),))
        self.assertTrue(self.board.in_game("tester"))
        self.assertEqual(self.board.presence_flags("tester"),
                         PRESENCE_IN_GAME)
        self.assertEqual(self.applied, [report(1, ("tester", "chara"))])

    def test_leave_clears_exactly_the_ingame_bit(self):
        self.board.presence["tester"] = 0  # some other bit source exists
        self.board.apply(report(1, ("tester", "chara")))
        self.assertEqual(self.board.presence_flags("tester"),
                         PRESENCE_IN_GAME)
        self.board.apply(report(2))
        self.assertEqual(self.board.presence_flags("tester"), 0)
        self.assertEqual(self.board.players("g1"), 0)

    def test_same_account_char_swap_keeps_the_ingame_bit(self):
        # A reconnect that swaps the char in place ("pal" -> "sor", the
        # reporter's documented same-account rejoin) arrives as ONE
        # full-state report whose member PAIR changed while the ACCOUNT
        # stayed: the pair-level diff would set the bit and clear it again
        # in the same apply, and no heartbeat heals it (the truth stops
        # changing). Presence is account-keyed, so the diff legs are too.
        self.board.apply(report(1, ("tester", "pal")))
        self.assertTrue(self.board.in_game("tester"))
        out = self.board.apply(report(2, ("tester", "sor")))
        self.assertEqual(out, {"applied": True})
        self.assertTrue(self.board.in_game("tester"))
        self.assertEqual(self.board.players("g1"), 1)
        self.assertEqual(self.board.members("g1"), (("tester", "sor"),))
        self.board.apply(report(3, ("tester", "sor")))   # heartbeat: same truth
        self.assertTrue(self.board.in_game("tester"))

    def test_stale_seq_is_ignored_not_applied(self):
        self.board.apply(report(3, ("a", "x")))
        for late in (report(3, ("a", "x")),   # duplicate
                     report(2, ("b", "y")),   # reordered
                     report(1, ("c", "z"))):  # ancient
            with self.subTest(late=late):
                out = self.board.apply(late)
                self.assertEqual(out, {"applied": False, "reason": "stale"})
        self.assertEqual(self.board.players("g1"), 1)
        self.assertFalse(self.board.in_game("b"))
        self.assertEqual(self.applied, [report(3, ("a", "x"))])

    def test_unknown_game_reports_zero_without_inventing_one(self):
        self.assertEqual(self.board.players("never-hosted"), 0)
        self.assertEqual(self.board.members("never-hosted"), ())
        self.assertIsNone(self.board.last_seen("never-hosted"))

    def test_ack_tells_the_host_what_the_registry_holds(self):
        rep = report(9, ("a", "x"), ("b", "y"))
        self.board.apply(rep)
        self.assertEqual(self.board.ack(rep),
                         {"lane": LANE_MEMBERSHIP_ACK, "game": "g1",
                          "seq": 9, "players": 2})

    def test_silence_goes_stale_after_three_missed_beats(self):
        self.board.apply(report(1, ("a", "x")))
        self.now[0] = 1000.0 + HEARTBEAT_INTERVAL_S * 2
        self.assertEqual(self.board.stale(), [])      # within the window
        self.now[0] = 1000.0 + HEARTBEAT_STALE_S + 0.5
        self.assertEqual(self.board.stale(), ["g1"])
        # A fresh beat revives it.
        self.board.apply(report(2))
        self.assertEqual(self.board.stale(), [])

    def test_staleness_is_per_game(self):
        self.board.apply(report(1, game="g1"))
        self.board.apply(report(1, game="g2"))
        self.now[0] = 1000.0 + HEARTBEAT_STALE_S + 0.5
        self.board.apply(report(2, game="g2"))
        self.assertEqual(self.board.stale(), ["g1"])

    def test_presence_bits_are_per_account_across_members(self):
        self.board.apply(report(1, ("a", "x"), ("b", "y")))
        self.board.apply(report(2, ("b", "y")))     # a left
        self.assertFalse(self.board.in_game("a"))
        self.assertTrue(self.board.in_game("b"))

    def test_ingame_bit_survives_leaving_one_of_two_games(self):
        # REVIEW_SLICE2-3 finding 2 (proven fix): the bit is account-GLOBAL
        # but the leave diff was per-report — a g1 leave report cleared the
        # bit while g2's view still held the account, so lobby presence
        # went dark for a member the boundary never lost. The departure leg
        # now re-checks every view before clearing.
        self.board.apply(report(1, ("tester", "a")))            # g1
        self.board.apply(report(1, ("tester", "b"), game="g2"))  # g2 too
        self.assertTrue(self.board.in_game("tester"))
        self.board.apply(report(2, game="g1"))                   # left g1
        self.assertTrue(self.board.in_game("tester"))            # still in g2
        self.assertEqual(self.board.players("g2"), 1)
        # The last membership going away still clears it.
        self.board.apply(report(2, game="g2"))
        self.assertFalse(self.board.in_game("tester"))

    def test_cross_game_rejoin_keeps_one_bit_not_two(self):
        # The join leg re-set is idempotent across games (flags |= bit), and
        # a two-game member who leaves one game keeps InGame with the other
        # game's OTHER bits untouched.
        self.board.presence["tester"] = PRESENCE_AWAY
        self.board.apply(report(1, ("tester", "a")))
        self.assertEqual(self.board.presence_flags("tester"),
                         PRESENCE_AWAY | PRESENCE_IN_GAME)
        self.board.apply(report(1, ("tester", "b"), game="g2"))
        self.assertEqual(self.board.presence_flags("tester"),
                         PRESENCE_AWAY | PRESENCE_IN_GAME)
        self.board.apply(report(2, game="g1"))
        self.assertEqual(self.board.presence_flags("tester"),
                         PRESENCE_AWAY | PRESENCE_IN_GAME)
        self.board.apply(report(2, game="g2"))
        self.assertEqual(self.board.presence_flags("tester"), PRESENCE_AWAY)


class ConstantsTests(unittest.TestCase):
    def test_lane_kinds_are_server_private(self):
        # Membership frames are LANE frames, never client-registry opcodes:
        # the registry's opcode namespace must not know they exist.
        from realm.messages import C2S_OPCODES, GAME_S2C_OPCODES, S2C_OPCODES
        for table in (C2S_OPCODES, S2C_OPCODES, GAME_S2C_OPCODES):
            self.assertNotIn(LANE_MEMBERSHIP, table)
            self.assertNotIn(LANE_MEMBERSHIP_ACK, table)

    def test_cadence_constants_are_ours(self):
        self.assertEqual(HEARTBEAT_INTERVAL_S, 5.0)
        self.assertEqual(HEARTBEAT_STALE_S, HEARTBEAT_INTERVAL_S * 3)


if __name__ == "__main__":
    unittest.main(verbosity=2)
