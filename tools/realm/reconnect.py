#!/usr/bin/env python3
"""reconnect.py — the guest reconnect driver (realm slice 8).

SLICE7.md's next-slice item 2: the machine-side rules were proven there
(the close consumer, the burn, `reconnect_plan()`'s decision); THIS is
the harness loop that ACTS on the decision — what a boot-lane guest
would run when its game socket tears down:

    refetch-and-rejoin, with a retry budget:
      1. refetch  — request the FRESH gameTicket (§5.4: every join —
                    first or reconnect — mints anew); the machine
                    re-arms GAME_CLOSED -> TICKETED;
      2. present  — carry that ONE fresh token to the boundary and
                    re-walk to IN_GAME (the same §1.7.4 handoff as the
                    first join).

Layering (pinned honestly, slice 7): the machine holds whatever the
realm sends — it cannot tell a fresh mint from a stale resend. The
DRIVER does not vet mints either; its discipline is structural — every
presentation is preceded by its own refetch, so each attempt carries a
different token, and the ledger records what each attempt met. A stale
resend that reaches the boundary is still the GATE's teeth (`replay`,
nothing back — proven live, SLICE7); the driver's budget simply spends
an attempt and refetches again.

The budget counts ATTEMPTS, not seconds — deterministic like every
driver in this tree (session.py owns timers the same way). `delay` is
the injectable timer slot a boot-lane guest fills with real backoff;
the default never waits. The ledger is decisions-only: tokens never
enter it (the gate log's contract, gatehost.py).

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

from typing import Callable, Optional

from .session import RealmSession, SessionError, SessionState

# Attempts per close (our pin — the spec pins none; revisit with real
# RTT data, the same TODO row as tickets.TICKET_TTL_S).
RECONNECT_BUDGET = 3


class ReconnectError(Exception):
    """The driver could not run where it was asked to, or the harness
    refetch failed structurally (no gameTicket after the request)."""


class ReconnectDriver:
    """Acts on `reconnect_plan()`'s decision: refetch-and-rejoin with a
    retry budget.

    `refetch()` performs the fresh-mint request and leaves the machine
    TICKETED (it raises when the realm refuses — the error envelope has
    already rewound the machine to where the request was made);
    `present(token)` carries that token to the boundary and re-walks to
    IN_GAME (it raises on a refusal — adapters rewind the machine
    JOINING -> TICKETED first, the LoopbackDriver contract). The driver
    itself touches no machine state: it reads `session.ticket` after
    each refetch, counts attempts, and records the ledger.
    """

    def __init__(self, session: RealmSession, *, refetch: Callable[[], None],
                 present: Callable[[str], None],
                 budget: int = RECONNECT_BUDGET,
                 delay: Optional[Callable[[int], None]] = None) -> None:
        if budget < 1:
            raise ValueError(f"budget must be >= 1, got {budget}")
        self.session = session
        self._refetch = refetch
        self._present = present
        self.budget = budget
        self._delay = delay
        self.attempts: list[dict] = []   # decisions-only: NO tokens

    def run(self) -> dict:
        """Drive the plan until IN_GAME or the budget is out.

        Legal ONLY from GAME_CLOSED — the one stage a teardown leaves
        the machine in. From IN_GAME (plan still readable from the LAST
        teardown) a run would be a spurious reconnect; anywhere else
        has no teardown to act on. The returned decision:

            {"action": "rejoined", "attempts": n, "code": C, "saved": B}
            {"action": "give-up",  "attempts": n, "stage": S,
             "reason": R, "code": C, "saved": B}

        where code/saved ride the plan (the close we reconnected FROM).
        A give-up leaves the machine where the walk rested (TICKETED
        holding the last — refused, dead — mint, or GAME_CLOSED after a
        refetch refusal): the next fresh gameTicket re-arms it exactly
        as always; the decision is the ledger's word, not a new lock.
        """
        if self.session.state is not SessionState.GAME_CLOSED:
            raise ReconnectError(
                f"reconnect runs from GAME_CLOSED, machine is "
                f"{self.session.state.name}")
        plan = self.session.reconnect_plan()   # raises without a teardown
        code, saved = plan["code"], plan["saved"]
        last: Optional[dict] = None
        for attempt in range(1, self.budget + 1):
            if attempt > 1 and self._delay is not None:
                self._delay(attempt)
            try:
                self._refetch()
            except Exception as exc:                      # noqa: BLE001
                last = self._record(attempt, "refetch", exc)
                continue
            token = self._fresh_token()
            try:
                self._present(token)
            except Exception as exc:                      # noqa: BLE001
                last = self._record(attempt, "present", exc)
                continue
            last = self._record(attempt, "present", None)
            return {"action": "rejoined", "attempts": attempt,
                    "code": code, "saved": saved}
        assert last is not None                            # budget >= 1
        return {"action": "give-up", "attempts": last["attempt"],
                "stage": last["stage"], "reason": last["reason"],
                "code": code, "saved": saved}

    # -- internals ----------------------------------------------------------

    def _fresh_token(self) -> str:
        """The token in hand after the refetch — the FRESH mint by
        construction (the close burned the spent one; the gameTicket
        replaced whatever the realm sent)."""
        ticket = self.session.ticket
        if not (ticket and ticket.get("ticket")):
            raise ReconnectError("refetch left no token in hand")
        return ticket["ticket"]

    def _record(self, attempt: int, stage: str,
                exc: Optional[Exception]) -> dict:
        entry = {"attempt": attempt, "stage": stage,
                 "reason": None if exc is None
                 else str(getattr(exc, "reason", None) or exc)}
        self.attempts.append(entry)
        return entry


def over_loopback(driver, *, game: str, budget: int = RECONNECT_BUDGET,
                  delay: Optional[Callable[[int], None]] = None) \
        -> ReconnectDriver:
    """Wire the driver to the LoopbackDriver harness (loopback.py): the
    refetch is the realm-socket joinGame round trip, the present the
    §1.7.4 handoff (a refusal rewinds the machine JOINING -> TICKETED
    and raises — the LoopbackDriver contract)."""
    from .loopback import LoopbackDriver   # import cycle: keep it lazy
    if not isinstance(driver, LoopbackDriver):
        raise TypeError("over_loopback needs a LoopbackDriver")

    def _in_hand() -> Optional[str]:
        return (driver.session.ticket or {}).get("ticket")

    def refetch() -> None:
        # Pump until the machine is TICKETED on a NEW token: the §5.4
        # re-arm transition is TICKETED -> TICKETED — the STATE does not
        # move, so a state-wait alone cannot see the fresh mint; the
        # token is the signal. A realm refusal rewinds and the token
        # never changes: the bound reports the error envelope's code.
        before = _in_hand()
        driver.session.join_game(game)
        for _ in range(64):                # the run_until step bound
            driver.pump()
            if driver.session.state is SessionState.TICKETED:
                token = _in_hand()
                if token is not None and token != before:
                    return
        err = driver.session.last_error
        raise ReconnectError("refetch refused: "
                             f"{err.get('code') if err else 'no fresh gameTicket'}")

    def present(token: str) -> None:
        if _in_hand() != token:
            raise ReconnectError("the token in hand is not the one this "
                                 "attempt mint-checked (the machine "
                                 "moved mid-attempt)")
        driver.open_game_socket()   # the REAL handoff: JOINING, then walk

    return ReconnectDriver(driver.session, refetch=refetch, present=present,
                           budget=budget, delay=delay)


if __name__ == "__main__":
    # Deterministic dry run: the close lands GAME_CLOSED, the driver
    # refetches, re-presents the FRESH token, and the machine is back
    # IN_GAME — one attempt, the ledger token-free.
    # Run:  cd tools && python3 -m realm.reconnect
    from realm.loopback import GameEntry, LoopbackDriver, LoopbackRealm
    from realm.messages import CLOSE_SERVER_STOPPED

    d = LoopbackDriver(LoopbackRealm())
    d.realm.add_account("tester", "pw3", char_names=("chara",))
    d.realm.add_game(GameEntry(name="g1"))
    d.connect()
    assert d.run_until(SessionState.REALM_READY)
    d.session.login("tester", "pw3")
    assert d.run_until(SessionState.AUTHENTICATED)
    d.session.select_char("chara")
    assert d.run_until(SessionState.CHAR_SELECTED)
    d.session.join_game("g1")
    assert d.run_until(SessionState.TICKETED)
    d.open_game_socket()
    assert d.session.state is SessionState.IN_GAME
    assert d.close_game(saved=True) == CLOSE_SERVER_STOPPED
    rd = over_loopback(d, game="g1")
    result = rd.run()
    assert result == {"action": "rejoined", "attempts": 1,
                      "code": CLOSE_SERVER_STOPPED, "saved": True}, result
    assert d.session.state is SessionState.IN_GAME
    assert rd.attempts == [{"attempt": 1, "stage": "present",
                            "reason": None}]
    print("reconnect: self-check ok — the close, the refetch, the "
          "re-present, back IN_GAME in one attempt")
