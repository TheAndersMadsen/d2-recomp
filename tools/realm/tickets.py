#!/usr/bin/env python3
"""tickets.py — game-ticket mint/validate with real semantics (slice 2).

ADOPTION §5: the ticket IS the auth — identity is pre-verified on the realm,
and the game server validates the ticket OUT-OF-BAND at its join boundary
before the join path engages (§5.2's D2Net-join-boundary gate).

Slice 1 carried a placeholder (`ticket-N-<game>`, single-use, in-memory,
no expiry). Slice 2 replaces it with the §9-Q2 decisions we adopt:

  * token format: 32 lowercase hex chars (16 random bytes, secrets) —
    opaque, unguessable, URL-safe for `url + "?ticket=" + enc(ticket)`
    (§1.7.4; the chars never need percent-encoding);
  * binding: each grant is bound to (game, account, char) at mint time;
  * single-use: one validation consumes the grant — a replay is refused;
  * expiry: TTL seconds from mint (our constant, spec pins none — TODO
    note below); an expired grant refuses even on first use;
  * reconnect (ADOPTION §5.4): EVERY join — first or reconnect — mints a
    FRESH ticket; a reconnecting peer never reuses a token. This is our
    mapping of d2o's refetch rule onto D2's rejoin/ghost semantics: the
    realm remembers membership (registry players count); the game server
    admits only on a never-used, unexpired, correctly-bound grant. D2's own
    ghost-save flow is corpus-side and untouched.

The realm↔gameserver channel (§9 Q2: "we must design ours") delivers each
grant to the hosting game server at mint time: in-process for the loopback
harness (a direct call), and a server-private framing lane for the
cross-process hosting topology (hosting.py). `TicketAuthority.deliver` is
that channel's realm-side hook; `TicketValidator.publish` its game side.

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import re
import secrets
import threading
import time
from dataclasses import dataclass
from typing import Callable, Optional

# Our adoption choices (§9 Q2) — spec pins neither.
TICKET_TTL_S = 60.0        # mint->validate budget; reconnect refetches anyway
TOKEN_BYTES = 16           # -> 32 hex chars

# §1.7.4 ticket shape: opaque token; ours is adoption-pinned 32-hex (below).
TICKET_TOKEN_RE = re.compile(r"^[0-9a-f]{32}$")


@dataclass(frozen=True)
class TicketGrant:
    """One minted grant, realm->gameserver delivered. `to_wire()` is the
    form that crosses the realm↔gameserver lane (JSON-safe)."""

    token: str
    game: str
    account: str
    char: str
    issued: float
    ttl: float = TICKET_TTL_S

    @property
    def expires_at(self) -> float:
        return self.issued + self.ttl

    def expired(self, now: float) -> bool:
        return now >= self.expires_at

    def to_wire(self) -> dict:
        return {"token": self.token, "game": self.game,
                "account": self.account, "char": self.char,
                "issued": self.issued, "ttl": self.ttl}

    @staticmethod
    def from_wire(data: dict) -> "TicketGrant":
        return TicketGrant(token=data["token"], game=data["game"],
                           account=data["account"], char=data["char"],
                           issued=float(data["issued"]),
                           ttl=float(data["ttl"]))


def mint_token() -> str:
    """32 lowercase hex chars (TICKET_TOKEN_RE) — the slice-2 token format."""
    return secrets.token_hex(TOKEN_BYTES)


class TicketRefused(PermissionError):
    """The game boundary refused this ticket (ADOPTION §5.2: refused BEFORE
    the join path engages). `reason` is one of REASONS."""

    REASONS = ("unknown", "expired", "replay", "wrong-game")

    def __init__(self, reason: str, token: str = "") -> None:
        if reason not in self.REASONS:
            raise ValueError(f"unknown refusal reason {reason!r}")
        self.reason = reason
        self.token = token
        super().__init__(f"ticket refused ({reason})")


class TicketAuthority:
    """Realm side: mints grants and delivers each one to the game server
    over the realm↔gameserver channel. The realm never validates — it only
    vouches (the ticket IS the auth, §5)."""

    def __init__(self, deliver: Callable[[TicketGrant], None],
                 *, clock: Callable[[], float] = time.time,
                 ttl: float = TICKET_TTL_S) -> None:
        self._deliver = deliver
        self._clock = clock
        self.ttl = ttl
        self.issued: list[TicketGrant] = []

    def mint(self, game: str, account: str, char: str) -> TicketGrant:
        grant = TicketGrant(token=mint_token(), game=game, account=account,
                            char=char, issued=self._clock(), ttl=self.ttl)
        self.issued.append(grant)
        self._deliver(grant)  # the grant must reach the game server before
        return grant          # the client sees its gameTicket (§5.2 ordering)


class TicketValidator:
    """Game-server side: the join boundary. Consumes each grant at most
    once, before any join path engages.

    Slice 6: consumption is ATOMIC — the check-and-consume runs under
    one lock, because the concurrent boundary (gatehost.py's thread per
    connection) shares this ONE validator across threads. Two
    simultaneous presentations of the same token race for one grant:
    exactly one wins, the others are refused `replay` (§2's single-use
    in exactly one place, now under concurrency too)."""

    def __init__(self, *, clock: Callable[[], float] = time.time) -> None:
        self._clock = clock
        self._grants: dict[str, TicketGrant] = {}
        self._used: set[str] = set()
        self._lock = threading.Lock()

    def publish(self, grant: TicketGrant) -> None:
        """Realm↔gameserver channel ingress (lane or direct call)."""
        self._grants[grant.token] = grant

    def publish_wire(self, data: dict) -> None:
        self.publish(TicketGrant.from_wire(data))

    def validate(self, token: str, *, game: Optional[str] = None,
                 now: Optional[float] = None) -> TicketGrant:
        """Admit one join. Raises TicketRefused (unknown/expired/replay/
        wrong-game); on success the grant is consumed (single-use,
        atomic — see the class docstring)."""
        with self._lock:
            grant = self._grants.get(token)
            if grant is None:
                raise TicketRefused("unknown", token)
            if grant.expired(self._clock() if now is None else now):
                raise TicketRefused("expired", token)
            if token in self._used:
                raise TicketRefused("replay", token)
            if game is not None and grant.game != game:
                raise TicketRefused("wrong-game", token)
            self._used.add(token)
            return grant

    @property
    def published(self) -> int:
        return len(self._grants)


if __name__ == "__main__":
    seen: list[TicketGrant] = []
    authority = TicketAuthority(deliver=seen.append, clock=lambda: 1000.0,
                                ttl=5.0)
    validator = TicketValidator(clock=lambda: 1000.0)
    g = authority.mint("g1", "tester", "chara")
    assert TICKET_TOKEN_RE.match(g.token) and len(seen) == 1
    validator.publish(seen[0])
    assert validator.validate(g.token, game="g1", now=1004.0) is seen[0]
    for reason, token, now in (("replay", g.token, 1004.0),
                               ("unknown", "0" * 32, 1004.0),
                               ("expired", None, 1006.0)):
        if token is None:
            g2 = authority.mint("g1", "tester", "chara")
            validator.publish(g2)
            token = g2.token
        try:
            validator.validate(token, now=now)
            raise SystemExit(f"{reason} ticket admitted")
        except TicketRefused as exc:
            assert exc.reason == reason, (exc.reason, reason)
    print(f"tickets: self-check ok (token {TICKET_TOKEN_RE.pattern}, "
          f"ttl {TICKET_TTL_S}s, single-use)")
