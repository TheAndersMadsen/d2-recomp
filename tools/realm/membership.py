#!/usr/bin/env python3
"""membership.py — the gameserver->realm membership/heartbeat report (slice 3).

ADOPTION §9 Q10: "the InGame presence bit (§1.7.3) requires the realm to
learn game membership from hosts — that is the realm↔gameserver channel of
Q2; the heartbeat/report schema is ours to define." This module defines it.

Slice 2's gap: the registry's `players` count was a MINT-TIME increment
(`entry.players + 1` inside createGame/joinGame) — the realm guessing what
the host would admit, and a minted-but-never-admitted ticket still counted.
Slice 3 replaces the guess with the hosting process's word:

  * The HOST side (`MembershipReporter`) tracks who its boundary actually
    admitted (ticket validated, game welcome sent) and who left, and emits
    a FULL-STATE report on every change plus a periodic heartbeat — the
    report is idempotent truth, so a lost frame self-heals on the next one.
  * The REALM side (`MembershipBoard`) applies reports in seq order,
    mirrors the count into the registry's GameEntry.players, and manages
    the InGame presence bit (§1.7.3's PRESENCE_IN_GAME) for member
    accounts — set on join, cleared on leave, never touched otherwise.
  * The lane frame (server-private, never a client registry opcode):

        {"lane": "membership", "game": "g1", "seq": 3,
         "members": [{"account": "tester", "char": "chara"}, ...]}

    and the realm answers an applied report with

        {"lane": "membership-ack", "game": "g1", "seq": 3, "players": 2}

    — the ack closes the loop so the host can see what the REGISTRY now
    holds (the twoprocess lane test asserts exactly that).

Cadence (ours, like the TTL): HEARTBEAT_INTERVAL_S between beats,
HEARTBEAT_STALE_S before the realm may treat a game's view as stale —
three missed beats. Staleness is REPORTED (`stale()`), not acted on: the
slice-3 registry keeps the last host truth (eviction policy is §9 Q3's
scale-out question, still open).

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import threading
import time
from dataclasses import dataclass
from typing import Callable, Optional

from .messages import PRESENCE_IN_GAME

# The lane frame kinds (server-private; the client registry never sees
# these — same rule as the slice-2 "host"/"hosted"/"ticket" lanes).
LANE_MEMBERSHIP = "membership"
LANE_MEMBERSHIP_ACK = "membership-ack"

# Our adoption choices (§9 Q10 — the spec pins no cadence).
HEARTBEAT_INTERVAL_S = 5.0   # one beat per report even when unchanged
HEARTBEAT_STALE_S = 15.0     # three missed beats = stale view


class MembershipError(ValueError):
    """A membership report violates the pinned shape."""


@dataclass(frozen=True)
class MembershipReport:
    """One full-state membership report from a hosting process. `seq` is
    per-game monotonic from the host (1, 2, 3, ...); the realm ignores
    anything it has already applied (a late or duplicated frame is stale,
    not an error). `members` is the boundary's truth: the (account, char)
    pairs it admitted and has not seen leave."""
    game: str
    seq: int
    members: tuple = ()          # ((account, char), ...)

    @property
    def players(self) -> int:
        return len(self.members)

    def to_wire(self) -> dict:
        return {"lane": LANE_MEMBERSHIP, "game": self.game, "seq": self.seq,
                "members": [{"account": a, "char": c}
                            for a, c in self.members]}

    @staticmethod
    def from_wire(data: dict) -> "MembershipReport":
        if data.get("lane") != LANE_MEMBERSHIP:
            raise MembershipError(
                f"expected lane {LANE_MEMBERSHIP!r}, got {data.get('lane')!r}")
        game = data.get("game")
        seq = data.get("seq")
        raw = data.get("members")
        if not isinstance(game, str) or not game:
            raise MembershipError("membership report needs a game name")
        if not isinstance(seq, int) or isinstance(seq, bool) or seq < 1:
            raise MembershipError(
                f"membership seq must be a positive int, got {seq!r}")
        if not isinstance(raw, list):
            raise MembershipError("membership report needs members[]")
        members = []
        for entry in raw:
            if (not isinstance(entry, dict)
                    or not isinstance(entry.get("account"), str)
                    or not isinstance(entry.get("char"), str)):
                raise MembershipError(
                    f"membership member must be {{account, char}}, got "
                    f"{entry!r}")
            members.append((entry["account"], entry["char"]))
        return MembershipReport(game=game, seq=seq, members=tuple(members))


class MembershipReporter:
    """The HOST side: the join boundary's word about its own game.

    `join`/`leave` record admissions/departures the boundary OBSERVED (a
    validated ticket + sent welcome — never a mint) and each emits a
    report; `beat` re-emits the current state on the heartbeat cadence.
    `send` receives the MembershipReport object — the lane sink decides
    its form (a FramePort frame cross-process, a direct board call
    co-located). Thread-safe: the boundary's serve thread mutates while a
    heartbeat thread beats.
    """

    def __init__(self, send: Callable[[MembershipReport], None], *,
                 clock: Callable[[], float] = time.time,
                 game: str = "") -> None:
        self._send = send
        self._clock = clock
        self.game = game
        self._members: dict[str, str] = {}   # account -> char (insertion ord.)
        self._seq = 0
        self._lock = threading.Lock()

    def bind(self, game: str) -> None:
        """Name the game this boundary hosts (one reporter per game)."""
        with self._lock:
            self.game = game

    def join(self, account: str, char: str) -> MembershipReport:
        """The boundary admitted this (account, char) — report it. A
        re-join of an already-present account (reconnect after a missed
        leave) updates the char in place: full-state truth, self-healing."""
        with self._lock:
            self._members[account] = char
            return self._emit_locked()

    def leave(self, account: str) -> Optional[MembershipReport]:
        """The boundary's client went away — report the smaller truth."""
        with self._lock:
            if account not in self._members:
                return None
            del self._members[account]
            return self._emit_locked()

    def beat(self) -> MembershipReport:
        """The heartbeat: same truth, fresh seq (liveness, §9 Q10)."""
        with self._lock:
            return self._emit_locked()

    def _emit_locked(self) -> MembershipReport:
        self._seq += 1
        report = MembershipReport(game=self.game, seq=self._seq,
                                  members=tuple(self._members.items()))
        self._send(report)
        return report


class MembershipBoard:
    """The REALM side: the registry's window on what hosts actually hold.

    `apply` validates and applies reports in per-game seq order (a stale
    or duplicate seq is ignored, reported in the outcome). On apply it
    mirrors the count into `on_apply` (the caller wires GameEntry.players
    to it) and maintains the InGame presence bit for member accounts —
    set on join, cleared on leave, other bits untouched.
    """

    def __init__(self, *, clock: Callable[[], float] = time.time,
                 on_apply: Optional[Callable[[MembershipReport], None]] = None
                 ) -> None:
        self._clock = clock
        self._on_apply = on_apply
        self._views: dict[str, dict] = {}    # game -> {seq, members, seen}
        self.presence: dict[str, int] = {}   # account -> flags WE manage

    def apply(self, report: MembershipReport) -> dict:
        """Apply one report; returns {"applied": bool, "reason": str?}."""
        view = self._views.get(report.game)
        if view is not None and report.seq <= view["seq"]:
            return {"applied": False, "reason": "stale"}
        now = self._clock()
        previous = set(view["members"]) if view is not None else set()
        current = set(report.members)
        self._views[report.game] = {"seq": report.seq,
                                    "members": report.members,
                                    "seen": now}
        # §1.7.3 presence: the InGame bit is the HOSTS' word now. The diff
        # legs are ACCOUNT-level, because presence is account-keyed: a
        # same-account char-swap rejoin ("pal" -> "sor" in one full-state
        # report) appears in BOTH pair-diff legs, which would set the bit
        # and then clear it again in the same apply (and no heartbeat heals
        # it — the truth no longer changes). Diffing accounts keeps the bit
        # set across the swap; a real departure drops the account from the
        # members and clears it as before.
        #
        # Account-keyed also means ACROSS games: the board holds per-game
        # views of one registry, so the bit clears only when the account's
        # LAST membership goes away — a leave report from g1 must not
        # darken an account g2 still holds (the departed account is
        # re-checked against every view before its bit is cleared).
        previous_accounts = {a for a, _c in previous}
        current_accounts = {a for a, _c in current}
        for account in current_accounts - previous_accounts:
            self.presence[account] = \
                self.presence.get(account, 0) | PRESENCE_IN_GAME
        for account in previous_accounts - current_accounts:
            if any(account == a for v in self._views.values()
                   for a, _c in v["members"]):
                continue  # still a member of another game — bit stays lit
            flags = self.presence.get(account, 0)
            if flags & PRESENCE_IN_GAME:
                self.presence[account] = flags & ~PRESENCE_IN_GAME
        if self._on_apply is not None:
            self._on_apply(report)
        return {"applied": True}

    def ack(self, report: MembershipReport) -> dict:
        """The lane ack for an applied report — tells the host what the
        registry now holds for its game (the closed loop)."""
        return {"lane": LANE_MEMBERSHIP_ACK, "game": report.game,
                "seq": report.seq, "players": self.players(report.game)}

    def players(self, game: str) -> int:
        view = self._views.get(game)
        return len(view["members"]) if view is not None else 0

    def members(self, game: str) -> tuple:
        view = self._views.get(game)
        return view["members"] if view is not None else ()

    def in_game(self, account: str) -> bool:
        return bool(self.presence.get(account, 0) & PRESENCE_IN_GAME)

    def presence_flags(self, account: str) -> int:
        return self.presence.get(account, 0)

    def last_seen(self, game: str) -> Optional[float]:
        view = self._views.get(game)
        return view["seen"] if view is not None else None

    def stale(self, now: Optional[float] = None) -> list[str]:
        """Games whose last heartbeat is older than HEARTBEAT_STALE_S —
        reported, not acted on (eviction is §9 Q3's open question)."""
        current = self._clock() if now is None else now
        return sorted(name for name, view in self._views.items()
                      if current - view["seen"] > HEARTBEAT_STALE_S)


if __name__ == "__main__":
    now = [1000.0]
    seen: list[MembershipReport] = []
    entries: list[MembershipReport] = []
    reporter = MembershipReporter(seen.append, clock=lambda: now[0],
                                  game="g1")
    board = MembershipBoard(clock=lambda: now[0],
                            on_apply=entries.append)
    # Admission is the boundary's word, not a mint-time increment.
    reporter.join("tester", "chara")
    assert seen[-1].players == 1 and seen[-1].seq == 1
    outcome = board.apply(seen[-1])
    assert outcome["applied"] and board.players("g1") == 1
    assert board.in_game("tester") and board.presence_flags("tester") == 16
    reporter.join("ally", "sor")
    board.apply(seen[-1])
    assert board.players("g1") == 2 and board.in_game("ally")
    # A duplicate/late seq is stale, not an error.
    again = board.apply(MembershipReport(game="g1", seq=2,
                                         members=(("tester", "chara"),)))
    assert not again["applied"] and board.players("g1") == 2
    # Malformed shapes refuse at the source.
    for bad in ({"lane": "membership", "game": "g1", "seq": 0, "members": []},
                {"lane": "membership", "game": "g1", "seq": 9,
                 "members": [{"account": "x"}]},
                {"lane": "ticket", "game": "g1", "seq": 9, "members": []}):
        try:
            MembershipReport.from_wire(bad)
            raise SystemExit(f"malformed report accepted: {bad}")
        except MembershipError:
            pass
    # Leave clears exactly the InGame bit; the ack mirrors the registry.
    reporter.leave("tester")
    board.apply(seen[-1])
    assert not board.in_game("tester") and board.players("g1") == 1
    ack = board.ack(seen[-1])
    assert ack == {"lane": LANE_MEMBERSHIP_ACK, "game": "g1",
                   "seq": seen[-1].seq, "players": 1}
    # Heartbeats keep the view fresh; silence goes stale.
    now[0] = 1005.0
    board.apply(reporter.beat())
    assert board.stale() == []
    now[0] = 1021.0
    assert board.stale() == ["g1"]
    print(f"membership: self-check ok (heartbeat {HEARTBEAT_INTERVAL_S}s, "
          f"stale {HEARTBEAT_STALE_S}s, InGame bit {PRESENCE_IN_GAME})")
