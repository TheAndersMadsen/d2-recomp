#!/usr/bin/env python3
"""Tests for tools/realm/d2net_join.py + the harness hook (slices 3+4).

The D2Net join-boundary gate (ADOPTION §5.2's real target — the wave-80
winsock lane): the gate's decision semantics, the LoopbackRealm hook that
installs it at the game boundary, and (slice 4) the REAL 0x68 byte
parse/build — the wave-80 layout, cross-checked against the tree's own
dissector. The host-side socket integration lives in gatehost.py
(tests/realm/gatehost_test.py).

Run:  python3 tests/realm/d2net_join_test.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2net_join, tickets  # noqa: E402
from realm.d2net_join import (D2NET_CREATE_OPCODE, D2NET_GAME_VERSION,  # noqa: E402
                              D2NET_JOIN_OPCODE, D2NET_JOIN_PACKET_SIZE,
                              BadJoinPacket, D2NetJoinGate, JoinRequest,
                              REASON_BAD_JOIN_INFO, build_join_packet,
                              parse_join_packet)
from realm.loopback import GameEntry, LoopbackDriver, LoopbackRealm  # noqa: E402
from realm.session import SessionState  # noqa: E402


def minted(now=1000.0, *, game="g1", ttl=60.0):
    """(validator, grant) with one published grant for the game."""
    seen = []
    authority = tickets.TicketAuthority(deliver=seen.append,
                                        clock=lambda: now, ttl=ttl)
    validator = tickets.TicketValidator(clock=lambda: now)
    grant = authority.mint(game, "tester", "chara")
    validator.publish(grant)
    return validator, grant


class JoinPacketBytesTests(unittest.TestCase):
    """Slice 4 — the REAL 0x68 byte parse (D2NET_JOIN.md §7 item 1).

    The layout is pinned by THIS tree: packet_sizes_114b.json's cs table
    (fixed 37 B) and tools/net/dissect.py describe() (class @+7,
    game_version u32 LE @+8..11, locale @+20). The strongest check: the
    tree's own dissector must decode OUR builder's bytes to the wave-80
    facts (game_version 14, class, locale)."""

    def test_layout_round_trip(self):
        pkt = build_join_packet(1, locale=0)   # wave 80: class 1, locale 0
        self.assertEqual(len(pkt), D2NET_JOIN_PACKET_SIZE)
        self.assertEqual(len(pkt), 37)
        self.assertEqual(pkt[0], D2NET_JOIN_OPCODE)
        self.assertEqual(parse_join_packet(pkt),
                         {"opcode": 0x68, "character_class": 1,
                          "game_version": 14, "locale": 0})

    def test_tree_dissector_decodes_our_bytes_identically(self):
        sys.path.insert(0, str(ROOT / "tools" / "net"))
        import dissect  # the tree's own 1.14b dissector (stdlib only)
        pkt = build_join_packet(3, locale=5)
        self.assertEqual(dissect.packet_size(pkt, "cs"), 37)
        event = dissect.describe(pkt, "cs", 0)
        self.assertEqual(event["opcode"], "0x68")
        self.assertEqual(event["name"], "JoinGame")
        facts = parse_join_packet(pkt)
        self.assertEqual(event["character_class"],
                         facts["character_class"])
        self.assertEqual(event["game_version"], facts["game_version"])
        self.assertEqual(event["locale"], facts["locale"])
        # And the byte-offsets really are where both tools say:
        self.assertEqual(pkt[7], 3)
        self.assertEqual(int.from_bytes(pkt[8:12], "little"), 14)
        self.assertEqual(pkt[20], 5)

    def test_rejects_wrong_size_and_opcode(self):
        for bad in (b"", b"\x68", b"\x68" + bytes(35),      # short
                    b"\x68" + bytes(37),                    # long
                    b"\x67" + bytes(36)):                   # create, not join
            with self.assertRaises(BadJoinPacket):
                parse_join_packet(bad)

    def test_builder_range_checks(self):
        with self.assertRaises(BadJoinPacket):
            build_join_packet(256)
        with self.assertRaises(BadJoinPacket):
            build_join_packet(0, game_version=1 << 32)
        with self.assertRaises(BadJoinPacket):
            build_join_packet(0, locale=300)

    def test_from_packet_fills_the_parsed_facts(self):
        req = JoinRequest.from_packet("a" * 32, "127.0.0.1:9",
                                      build_join_packet(2, locale=1))
        self.assertEqual(req.join_info,
                         {"opcode": 0x68, "character_class": 2,
                          "game_version": 14, "locale": 1})

    def test_evaluate_bytes_admits_a_real_packet(self):
        validator, grant = minted()
        gate = D2NetJoinGate(validator, game="g1")
        decision = gate.evaluate_bytes(build_join_packet(1),
                                       grant.token, peer="127.0.0.1:2")
        self.assertTrue(decision.admitted)
        self.assertIs(decision.grant, grant)
        self.assertIn(grant.token, validator._used)  # noqa: SLF001

    def test_evaluate_bytes_packet_leg_short_circuits_the_ticket(self):
        # Unparseable bytes + a FORGED token: the packet leg refuses first
        # (bad-join-info, not unknown) and no grant could burn — but the
        # real proof is a VALID token staying unconsumed.
        validator, grant = minted()
        gate = D2NetJoinGate(validator, game="g1")
        decision = gate.evaluate_bytes(b"\x67" + bytes(36),
                                       grant.token, peer="p")
        self.assertEqual((decision.admitted, decision.reason),
                         (False, REASON_BAD_JOIN_INFO))
        self.assertNotIn(grant.token, validator._used)  # noqa: SLF001
        # A well-formed packet with the WRONG pinned game_version: same leg.
        v13 = gate.evaluate_bytes(build_join_packet(1, game_version=13),
                                  grant.token, peer="p")
        self.assertEqual((v13.admitted, v13.reason),
                         (False, REASON_BAD_JOIN_INFO))
        self.assertNotIn(grant.token, validator._used)  # noqa: SLF001
        # The unburned grant still admits through the same gate.
        ok = gate.evaluate_bytes(build_join_packet(1), grant.token, peer="p")
        self.assertTrue(ok.admitted)


class GateTests(unittest.TestCase):
    def test_wave80_packet_constants_are_pinned(self):
        # TCPIP_SESSION.md §b: the joiner's first C>S packet was 0x68 with
        # game_version 14; the host's own client opened with 0x67.
        self.assertEqual(D2NET_JOIN_OPCODE, 0x68)
        self.assertEqual(D2NET_CREATE_OPCODE, 0x67)
        self.assertEqual(D2NET_GAME_VERSION, 14)

    def test_from_presentation_fills_the_pinned_join_info(self):
        req = JoinRequest.from_presentation("a" * 32, peer="127.0.0.1:1")
        self.assertEqual(req.join_info,
                         {"game_version": D2NET_GAME_VERSION})
        overridden = JoinRequest.from_presentation(
            "a" * 32, peer="p", join_info={"cls": "sor"})
        self.assertEqual(overridden.join_info,
                         {"game_version": D2NET_GAME_VERSION, "cls": "sor"})

    def test_admits_a_valid_ticket_and_consumes_it(self):
        validator, grant = minted()
        gate = D2NetJoinGate(validator, game="g1")
        decision = gate.evaluate(
            JoinRequest.from_presentation(grant.token, peer="127.0.0.1:1"))
        self.assertTrue(decision.admitted)
        self.assertIsNone(decision.reason)
        self.assertIs(decision.grant, grant)
        # Single-use lives in the ONE validator, wherever the gate rides.
        self.assertIn(grant.token, validator._used)  # noqa: SLF001
        self.assertEqual([d.admitted for d in gate.decisions], [True])

    def test_join_info_leg_fires_before_the_ticket_leg(self):
        validator, grant = minted()
        gate = D2NetJoinGate(validator, game="g1")
        decision = gate.evaluate(JoinRequest(
            token=grant.token, peer="p", join_info={"game_version": 13}))
        self.assertFalse(decision.admitted)
        self.assertEqual(decision.reason, REASON_BAD_JOIN_INFO)
        # The ticket was NOT consumed: the packet leg short-circuits.
        self.assertNotIn(grant.token, validator._used)  # noqa: SLF001

    def test_wrong_game_binding_refused(self):
        validator, grant = minted(game="g1")
        gate = D2NetJoinGate(validator, game="g2")
        decision = gate.evaluate(
            JoinRequest.from_presentation(grant.token, peer="p"))
        self.assertEqual((decision.admitted, decision.reason),
                         (False, "wrong-game"))

    def test_replay_refused_at_the_gate(self):
        validator, grant = minted()
        gate = D2NetJoinGate(validator, game="g1")
        first = gate.evaluate(
            JoinRequest.from_presentation(grant.token, peer="p"))
        second = gate.evaluate(
            JoinRequest.from_presentation(grant.token, peer="p"))
        self.assertTrue(first.admitted)
        self.assertEqual((second.admitted, second.reason),
                         (False, "replay"))

    def test_forged_token_refused_unknown(self):
        validator, _grant = minted()
        gate = D2NetJoinGate(validator, game="g1")
        decision = gate.evaluate(
            JoinRequest.from_presentation("f" * 32, peer="p"))
        self.assertEqual((decision.admitted, decision.reason),
                         (False, "unknown"))

    def test_expired_ticket_refused_at_the_gate(self):
        now = [1000.0]
        seen = []
        authority = tickets.TicketAuthority(deliver=seen.append,
                                            clock=lambda: now[0], ttl=5.0)
        validator = tickets.TicketValidator(clock=lambda: now[0])
        grant = authority.mint("g1", "tester", "chara")
        validator.publish(grant)
        gate = D2NetJoinGate(validator, game="g1", clock=lambda: now[0])
        now[0] = 1006.0
        decision = gate.evaluate(
            JoinRequest.from_presentation(grant.token, peer="p"))
        self.assertEqual((decision.admitted, decision.reason),
                         (False, "expired"))

    def test_every_decision_is_logged(self):
        validator, grant = minted()
        gate = D2NetJoinGate(validator, game="g1")
        gate.evaluate(JoinRequest.from_presentation(grant.token, peer="p"))
        gate.evaluate(JoinRequest.from_presentation(grant.token, peer="p"))
        gate.evaluate(JoinRequest(
            token=grant.token, peer="p", join_info={"game_version": 99}))
        self.assertEqual([(d.admitted, d.reason) for d in gate.decisions],
                         [(True, None), (False, "replay"),
                          (False, REASON_BAD_JOIN_INFO)])


class HarnessHookTests(unittest.TestCase):
    """The skeleton hook in the loopback harness: `join_gate=` installs the
    gate at the game boundary — BEFORE the join path engages."""

    def _walk_to_ticketed(self, d: LoopbackDriver) -> str:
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
        return d.session.ticket["ticket"]

    def _gated_realm(self) -> LoopbackRealm:
        realm = LoopbackRealm()
        realm.join_gate = D2NetJoinGate(realm.validator, game="g1")
        return realm

    def test_installed_gate_admits_the_same_walk(self):
        d = LoopbackDriver(self._gated_realm())
        self._walk_to_ticketed(d)
        d.open_game_socket()
        self.assertIs(d.session.state, SessionState.IN_GAME)
        # The GATE did the validating: exactly one admit decision.
        gate = d.realm.join_gate
        self.assertEqual([(dec.admitted, dec.reason)
                          for dec in gate.decisions], [(True, None)])

    def test_installed_gate_refuses_and_rewinds(self):
        d = LoopbackDriver(self._gated_realm())
        self._walk_to_ticketed(d)
        with self.assertRaises(PermissionError) as caught:
            d.open_game_socket(token_override="f" * 32)
        self.assertEqual(caught.exception.reason, "unknown")
        # Identity was never lost: the machine rewinds to TICKETED.
        self.assertIs(d.session.state, SessionState.TICKETED)

    def test_gate_decisions_are_observable_on_the_realm(self):
        d = LoopbackDriver(self._gated_realm())
        self._walk_to_ticketed(d)
        with self.assertRaises(PermissionError):
            d.open_game_socket(token_override="0" * 32)
        self.assertEqual([dec.reason for dec in d.realm.join_gate.decisions],
                         ["unknown"])

    def test_default_boundary_is_still_the_bare_validator(self):
        realm = LoopbackRealm()
        self.assertIsNone(realm.join_gate)
        d = LoopbackDriver(realm)
        self._walk_to_ticketed(d)
        d.open_game_socket()
        self.assertIs(d.session.state, SessionState.IN_GAME)

    def test_refused_gate_join_never_reports_membership(self):
        # A refusal is not an admission: the host's membership word moves
        # only when the boundary actually welcomed a peer.
        realm = self._gated_realm()
        d = LoopbackDriver(realm)
        self._walk_to_ticketed(d)
        with self.assertRaises(PermissionError):
            d.open_game_socket(token_override="f" * 32)
        self.assertEqual(realm.membership.players("g1"), 0)
        # No report ever left the boundary: the reporter's seq is untouched.
        self.assertEqual(realm.host_reporter._seq, 0)  # noqa: SLF001


if __name__ == "__main__":
    unittest.main(verbosity=2)
