#!/usr/bin/env python3
"""Tests for tools/realm/tickets.py (realm slice 2: real ticket semantics).

ADOPTION §5/§9 Q2: the ticket IS the auth; the game boundary validates
out-of-band; slice 2 pins our answers — 32-hex opaque tokens, single-use,
TTL expiry, per-join refetch for reconnects, realm-delivers-before-reply.

Run:  python3 tests/realm/tickets_test.py
"""
from __future__ import annotations

import re
import sys
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import messages, tickets  # noqa: E402
from realm.tickets import (TICKET_TOKEN_RE, TicketAuthority,  # noqa: E402
                           TicketRefused, TicketValidator, mint_token)


class TokenFormatTests(unittest.TestCase):
    def test_tokens_are_32_lowercase_hex(self):
        seen = {mint_token() for _ in range(64)}
        self.assertEqual(len(seen), 64)  # unguessable: never repeats
        for token in seen:
            self.assertRegex(token, TICKET_TOKEN_RE)
            self.assertRegex(token, r"^[0-9a-f]{32}$")

    def test_registry_agrees_on_the_format(self):
        # One source of truth: messages.py pins the same token shape.
        self.assertEqual(messages.TICKET_TOKEN_RE.pattern,
                         TICKET_TOKEN_RE.pattern)
        sample = messages.spec_sample("gameTicket", messages.S2C)
        self.assertRegex(sample["ticket"], TICKET_TOKEN_RE)


class WireRoundTripTests(unittest.TestCase):
    def test_grant_to_wire_and_back(self):
        grant = tickets.TicketGrant(token="ab" * 16, game="g1",
                                    account="tester", char="chara",
                                    issued=100.0, ttl=5.0)
        back = tickets.TicketGrant.from_wire(grant.to_wire())
        self.assertEqual(back, grant)
        self.assertEqual(back.expires_at, 105.0)
        self.assertTrue(grant.expired(105.0))
        self.assertFalse(grant.expired(104.999))


class AuthorityTests(unittest.TestCase):
    def test_mint_binds_and_delivers_before_returning(self):
        delivered = []
        order = []
        authority = TicketAuthority(deliver=lambda g: (delivered.append(g),
                                                       order.append("lane")),
                                    clock=lambda: 1000.0, ttl=30.0)
        grant = authority.mint("g1", "tester", "chara")
        order.append("returned")
        self.assertEqual(grant.token, delivered[0].token)
        self.assertEqual((grant.game, grant.account, grant.char),
                         ("g1", "tester", "chara"))
        self.assertEqual(grant.issued, 1000.0)
        self.assertEqual(grant.ttl, 30.0)
        # ADOPTION §5.2 ordering: delivery happens inside mint().
        self.assertEqual(order, ["lane", "returned"])


class ValidatorTests(unittest.TestCase):
    def _funded(self, now=1000.0, ttl=tickets.TICKET_TTL_S):
        delivered = []
        authority = TicketAuthority(deliver=delivered.append,
                                    clock=lambda: now, ttl=ttl)
        validator = TicketValidator(clock=lambda: now)
        return authority, validator, delivered

    def test_valid_ticket_admits_once(self):
        authority, validator, delivered = self._funded()
        grant = authority.mint("g1", "tester", "chara")
        validator.publish(delivered[0])
        admitted = validator.validate(grant.token, game="g1", now=1050.0)
        self.assertIs(admitted, delivered[0])

    def test_unknown_token_refused(self):
        _, validator, _ = self._funded()
        with self.assertRaises(TicketRefused) as caught:
            validator.validate("0" * 32)
        self.assertEqual(caught.exception.reason, "unknown")

    def test_expired_ticket_refused_on_first_use(self):
        authority, validator, delivered = self._funded(now=1000.0, ttl=60.0)
        grant = authority.mint("g1", "tester", "chara")
        validator.publish(delivered[0])
        with self.assertRaises(TicketRefused) as caught:
            validator.validate(grant.token, now=1060.0)  # issued + ttl
        self.assertEqual(caught.exception.reason, "expired")

    def test_replay_refused_after_consumption(self):
        authority, validator, delivered = self._funded()
        grant = authority.mint("g1", "tester", "chara")
        validator.publish(delivered[0])
        validator.validate(grant.token, now=1001.0)
        with self.assertRaises(TicketRefused) as caught:
            validator.validate(grant.token, now=1002.0)
        self.assertEqual(caught.exception.reason, "replay")

    def test_wrong_game_refused(self):
        authority, validator, delivered = self._funded()
        grant = authority.mint("g1", "tester", "chara")
        validator.publish(delivered[0])
        with self.assertRaises(TicketRefused) as caught:
            validator.validate(grant.token, game="other", now=1001.0)
        self.assertEqual(caught.exception.reason, "wrong-game")

    def test_unpublished_grant_is_unknown_at_the_boundary(self):
        # The lane IS the only path: a token minted but never delivered is
        # indistinguishable from a forgery at the game boundary.
        authority, validator, _ = self._funded()
        grant = authority.mint("g1", "tester", "chara")
        with self.assertRaises(TicketRefused) as caught:
            validator.validate(grant.token)
        self.assertEqual(caught.exception.reason, "unknown")

    def test_refusal_reasons_are_closed_set(self):
        with self.assertRaises(ValueError):
            TicketRefused("nonsense")

    def test_single_use_holds_under_concurrent_validation(self):
        """Slice 6: the concurrent boundary shares the ONE validator
        across per-connection threads — check-and-consume is atomic, so
        N simultaneous presentations of the same token yield exactly
        ONE admission and N-1 `replay` refusals. No interleaving wins a
        second grant."""
        authority, validator, delivered = self._funded()
        grant = authority.mint("g1", "tester", "chara")
        validator.publish(delivered[0])
        threads, won, replayed = [], [], []
        barrier = threading.Barrier(8)

        def attempt() -> None:
            barrier.wait()
            try:
                won.append(validator.validate(grant.token, game="g1",
                                              now=1001.0))
            except TicketRefused as exc:
                replayed.append(exc.reason)

        for _ in range(8):
            threads.append(threading.Thread(target=attempt))
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        self.assertEqual(len(won), 1)
        self.assertEqual(replayed, ["replay"] * 7)
        self.assertIs(won[0], delivered[0])


class RefusalIsPermissionErrorTests(unittest.TestCase):
    def test_refused_is_a_permission_error(self):
        # Loopback/boundary code raises PermissionError; TicketRefused must
        # stay in that family (the harness rewinds on it).
        self.assertTrue(issubclass(TicketRefused, PermissionError))


if __name__ == "__main__":
    unittest.main(verbosity=2)
