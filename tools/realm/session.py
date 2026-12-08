#!/usr/bin/env python3
"""session.py — client session state machine (realm slice 1).

The handshake stages the spec details, as one explicit table-driven machine.
Stage mapping (BUNDLES §1.7.1-§1.7.4):

    connect      DISCONNECTED -> CONNECTING (hello sent) -> CONNECTED
                 (welcome "held as the connect() result", §1.7.1)
    realm select (gateway choice is client-side config, §1.7.3; the realm's
                 identity arrives with) CONNECTED -> REALM_READY (ready:
                 realm name, motd/news, ladder/mail, §1.7.1)
    auth         REALM_READY -> AUTH_PENDING (login) -> AUTHENTICATED
                 (loggedIn), with AUTH_PENDING -> QUEUED when the realm is
                 full ({t:"queue", position, etaSec}; leaveQueue aborts,
                 loggedIn admits later, §1.7.2)
    game join    AUTHENTICATED -> CHAR_SELECTED (selectChar/charSelected,
                 §1.7.3) -> TICKETED (createGame/joinGame -> gameTicket,
                 §1.7.4) -> JOINING (game socket opened with
                 ?ticket=) -> IN_GAME (game-socket welcome: you, game, cls,
                 seed, §1.7.4)
    teardown     IN_GAME -> GAME_CLOSED (game-socket close:
                 {"t":"close","code":N}, the slice-6 emitter's envelope —
                 4005 "saved up to the last moment" / 1006 "connection
                 lost, saved up to the last few seconds"). The close BURNS
                 the ticket in hand (ADOPTION §5.4: every join mints a
                 FRESH grant; a reconnecting peer never re-presents a
                 spent token), and reconnect_plan() states the decision:
                 refetch-and-rejoin — a fresh gameTicket re-arms the
                 machine (GAME_CLOSED -> TICKETED) and the walk repeats.

`error` envelopes reject the pending request (any error whose req matches —
or is absent, §1.7.1) and rewind the machine to the pre-request state; a
connect-stage error (e.g. dataMismatch) is fatal -> FAILED. Push messages
(pong, chat, presence, game lists) never change state. The driver owns all
timers (CONNECT_TIMEOUT_S 8, RPC_TIMEOUT_S 10, PING_INTERVAL_S 10 — slice 1
is deterministic, no wall clock).

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

from enum import Enum, auto
from typing import Callable, Optional

from .messages import (C2S, CLOSE_CONNECTION_LOST, CLOSE_SERVER_STOPPED,
                       GAME, REALM, S2C, default_data_profile,
                       encode_message, error_rejects, reply_type_for,
                       spec_sample)

# Client name we send in hello: d2o sends the documented "d2web"; OURS was
# an open adoption choice at slice 1 and is FROZEN as "d2recomp" at slice 2
# (ADOPTION §6, proposal item 4). start_connect() keeps the override knob
# for tests; production identity is this constant.
CLIENT_NAME_TODO = "d2recomp"


class SessionError(Exception):
    """Invalid transition, request out of state, or unexpected message."""


class SessionState(Enum):
    DISCONNECTED = auto()
    CONNECTING = auto()      # hello sent, welcome pending (8 s budget)
    CONNECTED = auto()       # welcome received (held as the connect result)
    REALM_READY = auto()     # ready received: realm selected/identified
    AUTH_PENDING = auto()    # login sent
    QUEUED = auto()          # realm full; awaiting admission
    AUTHENTICATED = auto()   # loggedIn
    CHAR_SELECTED = auto()   # charSelected
    TICKETED = auto()        # gameTicket in hand
    JOINING = auto()         # game socket open, game welcome pending
    IN_GAME = auto()         # game-socket welcome received
    GAME_CLOSED = auto()     # teardown close consumed; refetch to rejoin
    FAILED = auto()          # connect refused / unrecoverable


# Opcodes that may arrive in any post-hello state without changing state
# (push traffic; §1.7.1 RTT pong, §1.7.3 lobby presence, §1.7.4 in-game chat).
_PUSH = frozenset({
    "pong", "chatMsg", "userJoin", "userLeave", "userUpdate",
    "games", "gameDetail", "channel", "channels",
})

# Reply opcodes legal from any authenticated lobby state (chars lists refresh
# after create/delete/convert; account flows answer accountInfo/done).
_LOBBY_REPLIES = frozenset({"chars", "accountInfo", "done"})

# (state, opcode) -> next state. Absent (state, opcode) pairs are errors.
_TRANSITIONS: dict[tuple, SessionState] = {
    # connect (§1.7.1)
    (SessionState.CONNECTING, "welcome"): SessionState.CONNECTED,
    (SessionState.CONNECTED, "ready"): SessionState.REALM_READY,
    # auth (§1.7.2)
    (SessionState.REALM_READY, "loggedIn"): SessionState.AUTHENTICATED,
    (SessionState.AUTH_PENDING, "loggedIn"): SessionState.AUTHENTICATED,
    (SessionState.AUTH_PENDING, "queue"): SessionState.QUEUED,
    (SessionState.QUEUED, "loggedIn"): SessionState.AUTHENTICATED,
    # characters (§1.7.3)
    (SessionState.AUTHENTICATED, "charSelected"): SessionState.CHAR_SELECTED,
    # game join (§1.7.4)
    (SessionState.CHAR_SELECTED, "gameTicket"): SessionState.TICKETED,
    (SessionState.AUTHENTICATED, "gameTicket"): SessionState.TICKETED,
    # reconnect refetches a FRESH ticket (§1.7.4, ADOPTION §5.4)
    (SessionState.TICKETED, "gameTicket"): SessionState.TICKETED,
    # §5.4 reconnect from a closed game: the fresh mint re-arms the
    # machine (the close itself burned the spent ticket — see _on_close).
    (SessionState.GAME_CLOSED, "gameTicket"): SessionState.TICKETED,
}

# error-envelope rewind: a rejected request returns the machine to the state
# it was in when the request was sent (tracked in _pending per §1.7.1's
# request() rejection rule). Connect-stage errors are fatal (see _on_error).


class RealmSession:
    """Client-side realm session. Transport-agnostic: `sender` receives every
    validated envelope the machine emits (dict); `on_envelope` consumes every
    server envelope. Slice 1 runs in-process (see loopback.py)."""

    def __init__(self, sender: Optional[Callable[[dict], None]] = None) -> None:
        self._sender = sender
        self.state = SessionState.DISCONNECTED
        self.last_error: Optional[dict] = None
        self.welcome: Optional[dict] = None      # realm welcome payload (TODO)
        self.realm_info: Optional[dict] = None   # the ready envelope
        self.account: Optional[dict] = None      # login name used
        self.char: Optional[dict] = None         # charSelected.char (TODO)
        self.ticket: Optional[dict] = None       # the gameTicket envelope
        self.game: Optional[dict] = None         # game-socket welcome payload
        self.teardowns: list[dict] = []          # game-socket close envelopes
        self._pending: Optional[tuple[str, SessionState]] = None
        self._queue: Optional[dict] = None

    # -- outbound (client requests) -----------------------------------------

    def _send(self, envelope: dict, socket: str = REALM) -> dict:
        out = encode_message(envelope, C2S, socket)
        if self._sender is not None:
            self._sender(out)
        return out

    def _request(self, envelope: dict, min_state: SessionState,
                 socket: str = REALM) -> dict:
        """Send a request (allowed once the machine reached `min_state`) and
        arm reply/error tracking for it."""
        if self.state is SessionState.FAILED:
            raise SessionError("session has FAILED")
        if self.state.value < min_state.value:
            raise SessionError(
                f"{envelope.get('t')} needs state >= {min_state.name}, "
                f"machine is {self.state.name}")
        t = envelope["t"]
        if reply_type_for(t) is not None:
            self._pending = (t, self.state)
        return self._send(envelope, socket)

    def start_connect(self, data_hash: str, data: Optional[dict] = None,
                      client: str = CLIENT_NAME_TODO) -> dict:
        """DISCONNECTED -> CONNECTING: send hello (§1.7.1). `data` is the
        dataProfile — our frozen schema (slice 3, ADOPTION §9 Q9 + §6):
        {"policy", "tables", "bytes", "mpq", "version"}; default is the
        zero-count profile under the canonical pins."""
        if self.state is not SessionState.DISCONNECTED:
            raise SessionError(f"connect needs DISCONNECTED, "
                               f"machine is {self.state.name}")
        out = self._send({"t": "hello", "version": 1, "dataHash": data_hash,
                          "client": client,
                          "data": data if data is not None
                          else default_data_profile()})
        self.state = SessionState.CONNECTING
        return out

    def login(self, name: str, password: str) -> dict:
        out = self._request({"t": "login", "name": name, "password": password},
                            SessionState.REALM_READY)
        self.state = SessionState.AUTH_PENDING  # reply: loggedIn | queue | error
        return out

    def leave_queue(self) -> dict:
        """Abort the login queue (§1.7.2); back to the pre-login state."""
        if self.state is not SessionState.QUEUED:
            raise SessionError(f"leaveQueue needs QUEUED, "
                               f"machine is {self.state.name}")
        out = self._send({"t": "leaveQueue"})
        self.state = SessionState.REALM_READY
        self._pending = None
        return out

    def request_chars(self) -> dict:
        return self._request({"t": "listChars"}, SessionState.AUTHENTICATED)

    def create_char(self, name: str, cls: str, *, hardcore: bool = False,
                    expansion: bool = True, ladder: bool = False) -> dict:
        """§1.7.3 createChar — slice 2: the realm builds the .d2s carrier
        from these flags; the reply (chars) carries blob-derived elements."""
        return self._request({"t": "createChar", "name": name, "cls": cls,
                              "hardcore": hardcore, "expansion": expansion,
                              "ladder": ladder},
                             SessionState.AUTHENTICATED)

    def delete_char(self, name: str) -> dict:
        return self._request({"t": "deleteChar", "name": name},
                             SessionState.AUTHENTICATED)

    def select_char(self, name: str) -> dict:
        return self._request({"t": "selectChar", "name": name},
                             SessionState.AUTHENTICATED)

    def list_games(self) -> dict:
        return self._request({"t": "listGames"}, SessionState.AUTHENTICATED)

    def create_game(self, name: str, password: str = "", description: str = "",
                    difficulty: int = 0, max_players: int = 8,
                    level_diff: int = 0) -> dict:
        return self._request(
            {"t": "createGame", "name": name, "password": password,
             "description": description, "difficulty": difficulty,
             "maxPlayers": max_players, "levelDiff": level_diff},
            SessionState.CHAR_SELECTED)

    def join_game(self, name: str, password: str = "") -> dict:
        return self._request({"t": "joinGame", "name": name,
                              "password": password},
                             SessionState.CHAR_SELECTED)

    def ping(self, now_ms: float) -> dict:
        """RTT ping, every 10 s per §1.7.1 (driver paces; any state)."""
        return self._send({"t": "ping", "n": now_ms})

    def open_game_socket(self) -> dict:
        """TICKETED -> JOINING. The DRIVER opens the game WebSocket at
        `game_socket_url(ticket.url, ticket.ticket)` (§1.7.4); the machine
        records the stage and validates the ticket is in hand."""
        if self.state is not SessionState.TICKETED:
            raise SessionError(f"game join needs TICKETED, "
                               f"machine is {self.state.name}")
        if not (self.ticket and self.ticket.get("ticket")):
            raise SessionError("no ticket in hand")
        self.state = SessionState.JOINING
        return self.ticket

    # -- inbound ------------------------------------------------------------

    def on_envelope(self, envelope: dict) -> dict:
        """Consume one realm-socket server envelope; update state; return it.
        Raises SessionError on unexpected messages (protocol violations)."""
        t = envelope.get("t")
        if not isinstance(t, str):
            raise SessionError("envelope missing 't'")
        if t == "error":
            return self._on_error(envelope)
        if t in _PUSH or t == "pong":
            return envelope  # never changes state
        if self.state is SessionState.FAILED:
            raise SessionError(f"{t} after FAILED session")

        # Replies legal from any authenticated lobby state.
        if t in _LOBBY_REPLIES and self.state in (
                SessionState.AUTHENTICATED, SessionState.CHAR_SELECTED,
                SessionState.TICKETED):
            self._clear_pending(t)
            return envelope

        key = (self.state, t)
        if t == "welcome" and self.state is SessionState.CONNECTING:
            self.welcome = envelope
            self.state = SessionState.CONNECTED
            return envelope
        if key in _TRANSITIONS:
            self._apply(envelope, _TRANSITIONS[key])
            return envelope
        raise SessionError(f"unexpected {t!r} in state {self.state.name}")

    def on_game_envelope(self, envelope: dict) -> dict:
        """Consume one GAME-socket server envelope (§1.7.4)."""
        t = envelope.get("t")
        if t == "welcome":
            if self.state is not SessionState.JOINING:
                raise SessionError(f"game welcome needs JOINING, "
                                   f"machine is {self.state.name}")
            encode_message(envelope, S2C, GAME)  # shape check (pinned keys)
            self.game = envelope
            self.state = SessionState.IN_GAME
            return envelope
        if t == "close":
            return self._on_close(envelope)
        raise SessionError(f"unexpected game-socket opcode {t!r} "
                           f"(commands are a later slice; see SLICE1.md)")

    def _on_close(self, envelope: dict) -> dict:
        """The teardown close consumer (slice 7): IN_GAME -> GAME_CLOSED.

        The gate's vocabulary (D2NET_JOIN.md §5, the slice-6 emitter) is
        strict: an ADMITTED session's end emits exactly one close — a
        pre-join refusal emits NOTHING — so a close is legal only from
        IN_GAME (welcome precedes any teardown), and its code must be
        the pinned pair (the shape check below enforces both the keys
        and the vocabulary). The close BURNS the ticket in hand: the
        grant it carried was consumed at admission, and §5.4's rule is
        that a reconnecting peer never re-presents a spent token — the
        fresh gameTicket re-arms the machine instead."""
        if self.state is not SessionState.IN_GAME:
            raise SessionError(f"game close needs IN_GAME (a pre-join "
                               f"refusal emits nothing), machine is "
                               f"{self.state.name}")
        encode_message(envelope, S2C, GAME)  # shape + vocabulary check
        self.teardowns.append(envelope)
        self.ticket = None
        self.state = SessionState.GAME_CLOSED
        return envelope

    def reconnect_plan(self) -> dict:
        """§5.4's reconnect decision from the LAST observed teardown
        (ADOPTION §5.4: EVERY join — first or reconnect — mints a FRESH
        ticket; the registry remembers membership). The code's truth
        about the save rides along: 4005 "saved up to the last moment",
        1006 "saved up to the last few seconds" — either way the answer
        is refetch-and-rejoin, and `reuseTicket` is False for EVERY
        code: the machine has no spent token to re-present (the close
        burned it), so the rule is enforced, not just advised."""
        if not self.teardowns:
            raise SessionError("no teardown observed; nothing to "
                               "reconnect from")
        code = self.teardowns[-1]["code"]
        return {"action": "refetch-and-rejoin",   # §5.4: the refetch rule
                "freshTicket": True,              # the realm mints anew
                "reuseTicket": False,             # never a spent token
                "code": code,
                "saved": code == CLOSE_SERVER_STOPPED}

    # -- internals ----------------------------------------------------------

    def _apply(self, envelope: dict, next_state: SessionState) -> None:
        t = envelope["t"]
        if t == "ready":
            self.realm_info = envelope
        elif t == "loggedIn":
            self._pending = None
            self._queue = None
        elif t == "queue":
            self._queue = envelope
        elif t == "charSelected":
            self.char = envelope.get("char")
        elif t == "gameTicket":
            self.ticket = envelope
        self.state = next_state

    def _on_error(self, envelope: dict) -> dict:
        """§1.7.1: any error whose req matches — or is absent — rejects the
        pending request; connect-stage errors kill the session."""
        self.last_error = envelope
        if self.state is SessionState.CONNECTING:
            self.state = SessionState.FAILED
            return envelope
        pending = self._pending
        if pending is not None and error_rejects(envelope, pending[0]):
            self.state = pending[1]
            self._pending = None
        return envelope

    def _clear_pending(self, reply_type: str) -> None:
        if self._pending is not None and reply_type_for(self._pending[0]) == reply_type:
            self._pending = None


if __name__ == "__main__":
    # Deterministic dry walk: connect -> ready -> login -> select -> ticket.
    s = RealmSession(sender=lambda env: None)
    s.start_connect("00112233")
    s.on_envelope(spec_sample("welcome", S2C))
    s.on_envelope(spec_sample("ready", S2C))
    s.login("tester", "pw3")
    s.on_envelope(spec_sample("loggedIn", S2C))
    s.select_char("chara")
    s.on_envelope(spec_sample("charSelected", S2C))
    s.join_game("g1")
    s.on_envelope(spec_sample("gameTicket", S2C))
    s.open_game_socket()
    s.on_game_envelope(spec_sample("welcome", S2C, GAME))
    assert s.state is SessionState.IN_GAME
    s.on_game_envelope(spec_sample("close", S2C, GAME))
    assert s.state is SessionState.GAME_CLOSED
    assert s.reconnect_plan() == {
        "action": "refetch-and-rejoin", "freshTicket": True,
        "reuseTicket": False, "code": CLOSE_SERVER_STOPPED, "saved": True}
    assert s.ticket is None   # the close burned the spent token (§5.4)
    print("session: self-check ok — DISCONNECTED -> IN_GAME -> GAME_CLOSED "
          "walk clean; reconnect_plan refetches fresh")
