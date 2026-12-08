#!/usr/bin/env python3
"""loopback.py — in-memory realm+game server harness (realm slice 1).

Speaks BOTH sides of the protocol in one process so the client session
machine (session.py) can be driven end-to-end in tests without any network —
the transport is the framing layer (framing.py) over in-memory byte buffers,
so the byte-level carrier, the JSON envelopes, and the binary snapshot plane
are all exercised exactly as a real socket would carry them.

What the harness implements server-side (the staged flows of BUNDLES
§1.7.1-§1.7.4, as adopted by ADOPTION §5-§6):

  hello dataHash gate (mismatch -> dataMismatch, §1.7.1), ready push,
  login (+ loggedIn / error; plaintext over the wire per §1.7.2 — scrypt
  stays server-side and is OUT of scope), chars list/create/delete/select
  over .d2s BLOBS with blob-derived metadata (ADOPTION §6, slice 2, via
  d2s_meta), game registry + createGame/joinGame -> gameTicket (ADOPTION
  §5.1 entry shape) with REAL ticket grants (tickets.py: 32-hex opaque
  tokens, single-use, TTL expiry, delivered to the game boundary over the
  realm↔gameserver channel — co-located here, cross-process in hosting.py),
  ticket validation at the game-socket boundary out-of-band (ADOPTION
  §5.2), game welcome {you, game, cls, seed} (§1.7.4; cls derived from the
  ticket's selected character's blob), and the binary snapshot plane (0x53
  frames, §1.7.4).

Slice 3: (a) the hello gate is the FULL profile gate — dataHash equality
plus the pinned mpq/version identity legs (dataprofile.mismatch_leg; the
refusal names the realm's recompile target); (b) the registry's players
count and the InGame presence bit are the HOSTING process's word — the
membership/heartbeat report (membership.py, §9 Q10) replaces the mint-time
players increment (admissions are reported by the boundary that admitted
them, never guessed at mint); (c) the D2Net join-boundary gate has a
SKELETON hook: pass join_gate= (d2net_join.D2NetJoinGate) and the boundary
evaluates the gate BEFORE the join path engages — the default stays the
bare ticket validator.

Everything unpinned the harness must fill in (realm welcome payload,
game-socket error codes) is marked TODO here and in docs/realm/SLICE2.md.
Every envelope both ways lands in `transcript` — the wave-80 per-call
traffic-log precedent (TCPIP_SESSION.md).

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import time
from dataclasses import dataclass, field
from typing import Callable, Optional

from . import datahash, d2s_meta, membership, tickets
from .dataprofile import default_data_profile, gate_refusal, mismatch_leg
from .d2net_join import JoinRequest
from .framing import FRAME_KIND_TEXT, Frame, StreamFramer
from .messages import (ERROR_DATA_MISMATCH, GAME, MAX_PLAYERS, S2C,
                       encode_message)
from .session import RealmSession, SessionState
from .snapshot import UnitState, decode_snapshot, encode_snapshot


# ---------------------------------------------------------------------------
# Transport: two in-memory byte pipes joined end to end
# ---------------------------------------------------------------------------

class _End:
    """One end of an in-memory socket: bytes out, framed frames in."""

    def __init__(self) -> None:
        self._inbox: list[Frame] = []
        self._rx = StreamFramer()
        self.peer: Optional["_End"] = None
        self.open = True

    def attach(self, peer: "_End") -> None:
        self.peer = peer

    def send_bytes(self, data: bytes) -> None:
        if not self.open or self.peer is None or not self.peer.open:
            raise ConnectionError("pipe closed")
        # Bytes land in the peer's framer; every frame it completes joins
        # the peer's inbox (StreamFramer returns frames as they close).
        self.peer._inbox.extend(self.peer._rx.feed(data))  # noqa: SLF001

    def send_frame(self, frame: Frame) -> None:
        from .framing import encode
        self.send_bytes(encode(frame))

    def recv_frames(self) -> list[Frame]:
        out, self._inbox = self._inbox, []
        return out

    def close(self) -> None:
        self.open = False


class LoopbackWire:
    """A joined pair of _Ends (one logical socket)."""

    def __init__(self) -> None:
        self.client = _End()
        self.server = _End()
        self.client.attach(self.server)
        self.server.attach(self.client)

    def close(self) -> None:
        self.client.close()
        self.server.close()


# ---------------------------------------------------------------------------
# Server side
# ---------------------------------------------------------------------------

@dataclass
class CharRecord:
    """Server-side char record (ADOPTION §6, slice 2): the .d2s BLOB is the
    character; the wire element is derived FROM the blob via d2s_meta.
    `ladder` is the creation-intent flag (createChar pins it; no .d2s status
    bit is pinned in this tree — TODO §9 Q7)."""
    blob: bytes
    ladder: bool = False

    def __post_init__(self) -> None:
        self.meta = d2s_meta.parse_meta(self.blob)  # refuse broken blobs

    @property
    def name(self) -> str:
        return self.meta.name

    def envelope(self) -> dict:
        return self.meta.envelope(ladder=self.ladder)


@dataclass
class GameEntry:
    """ADOPTION §5.1 registry shape (the corpus facts that matter)."""
    name: str
    difficulty: int = 0
    expansion: bool = True
    hardcore: bool = False
    players: int = 0
    max_players: int = MAX_PLAYERS
    host: str = "127.0.0.1:0"

    def envelope(self) -> dict:
        return {"name": self.name, "difficulty": self.difficulty,
                "expansion": self.expansion, "hardcore": self.hardcore,
                "players": self.players, "maxPlayers": self.max_players,
                "host": self.host}


@dataclass
class ServerConn:
    """One server-side connection's stage (mirrors the client machine)."""
    hello_ok: bool = False
    account: Optional[str] = None
    char: Optional[str] = None
    ticket: Optional[tickets.TicketGrant] = None


class LoopbackRealm:
    """The realm + (first) game server, in one process (ADOPTION §5.3's
    co-located topology).

    Slice 2: tickets are real grants (tickets.py) — the realm mints and
    DELIVERS each grant to the game boundary over the realm↔gameserver
    channel, which here degenerates to a direct call (co-located); the same
    authority/validator pair runs cross-process over the framing lane in
    hosting.py (`ticket_deliver` overrides the delivery sink). `clock` is
    injectable so tests drive expiry deterministically.

    Slice 3: the boundary that admits a client REPORTS membership (§9 Q10)
    — `host_reporter` (membership.MembershipReporter) is the co-located
    host's word, delivered to `membership` (membership.MembershipBoard),
    which mirrors players into the registry and owns the InGame presence
    bit. `co_located_host=False` builds a PURE realm (a hosting topology's
    P1: the host is another process, hosting.py wires its own reporter).
    `join_gate` (d2net_join.D2NetJoinGate) installs the D2Net-join-boundary
    gate at the game socket; None keeps the bare ticket validator.

    Slice 4: `ticket_ttl` moves the mint budget (the expiry fault legs
    need a short one; the pinned default is tickets.TICKET_TTL_S), and
    `lane_hosts` is the registry of hosts that registered over the
    realm↔gameserver lane ({"lane":"host", game, port} — gatehost.py):
    createGame routes GameEntry.host from it, so the registry's address is
    the hosting boundary's REAL socket (the SLICE2 ledger's address-routing
    TODO; a co-located harness has no lane host and keeps "loopback").
    """

    def __init__(self, *, realm_name: str = "loopback",
                 data_hash: str = "00112233",
                 seed: int = 123456789,
                 clock: Callable[[], float] = time.time,
                 ticket_deliver: Optional[Callable[[tickets.TicketGrant],
                                                   None]] = None,
                 join_gate=None,
                 ticket_ttl: float = tickets.TICKET_TTL_S,
                 co_located_host: bool = True) -> None:
        self.realm_name = realm_name
        self.data_hash = datahash.data_hash([data_hash.encode()])
        self.data_profile = default_data_profile()
        self.seed = seed
        self.clock = clock
        self.accounts: dict[str, str] = {}          # name -> password
        self.chars: dict[str, list[CharRecord]] = {}
        self.games: dict[str, GameEntry] = {}
        self.lane_hosts: dict[str, str] = {}        # game -> "ip:port"
        self.validator = tickets.TicketValidator(clock=clock)
        self.authority = tickets.TicketAuthority(
            deliver=ticket_deliver if ticket_deliver is not None
            else self.validator.publish,            # co-located lane
            clock=clock, ttl=ticket_ttl)
        self.membership = membership.MembershipBoard(
            clock=clock, on_apply=self._sync_entry)
        self.host_reporter: Optional[membership.MembershipReporter] = None
        if co_located_host:
            self.host_reporter = membership.MembershipReporter(
                self._host_report, clock=clock)
        self.join_gate = join_gate
        self._admitted: Optional[tuple[str, str]] = None  # boundary truth
        self.wire = LoopbackWire()                  # realm socket
        self.game_wire = LoopbackWire()             # game socket (§1.7.4)
        self.game_open = False
        self.transcript: list[tuple[str, object]] = []
        self.conn = ServerConn()

    def _sync_entry(self, report: membership.MembershipReport) -> None:
        """Registry mirror of the host's word: players is the REPORTED
        count (§9 Q10) — the mint no longer touches it."""
        entry = self.games.get(report.game)
        if entry is not None:
            entry.players = self.membership.players(report.game)

    def _host_report(self, report: membership.MembershipReport) -> None:
        """The co-located lane: the host's report crosses as a direct call
        (the same degenerate channel tickets.py uses), but it still lands
        in the transcript as a lane frame — the traffic-log precedent."""
        self.transcript.append(("lane", report.to_wire()))
        self.membership.apply(report)

    # -- account/char/game fixtures (test setup helpers) --------------------

    def add_account(self, name: str, password: str,
                    char_names: tuple = ()) -> None:
        self.accounts[name] = password
        # Fixture chars: synthetic v96 carriers, Paladin level 1 expansion
        # (d2s_meta.synthetic_save — NOT game-loadable saves; real blobs
        # come from the game's own writer).
        self.chars[name] = [
            CharRecord(blob=d2s_meta.synthetic_save(n, d2s_meta.CLASS_CODES.index("pal")))
            for n in char_names]

    def create_char(self, account: str, record: CharRecord) -> None:
        self.chars.setdefault(account, []).append(record)

    def add_game(self, entry: GameEntry) -> None:
        self.games[entry.name] = entry

    # -- realm socket handling ----------------------------------------------

    def serve_realm(self) -> list[dict]:
        """Drain the realm wire; return envelopes produced for the client."""
        replies: list[dict] = []
        for frame in self.wire.server.recv_frames():
            if frame.kind != FRAME_KIND_TEXT:
                raise RuntimeError("realm socket: unexpected binary frame")
            env = frame.json()
            self.transcript.append(("c2s", env))
            replies += self._handle_realm(env)
        for env in replies:
            self._emit(env)
        return replies

    def _emit(self, env: dict) -> None:
        env = encode_message(env, S2C)
        self.transcript.append(("s2c", env))
        self.wire.server.send_frame(Frame.from_json(env))

    def _error(self, req: str, code: str, msg: str) -> dict:
        return {"t": "error", "req": req, "code": code, "msg": msg}

    def _handle_realm(self, env: dict) -> list[dict]:
        t = env["t"]
        out: list[dict] = []
        if t == "hello":
            # Slice 3: the FULL profile gate — hash equality (§1.7.1) plus
            # the pinned mpq/version identity legs; the refusal names the
            # realm's corpus (the operator's recompile target).
            leg = mismatch_leg(self.data_hash, self.data_profile,
                               env["dataHash"], env["data"])
            if leg is not None:
                code, msg = gate_refusal(leg, self.data_profile)
                return [self._error("hello", ERROR_DATA_MISMATCH, msg)]
            self.conn.hello_ok = True
            out.append({"t": "welcome"})       # payload TODO (§1.7.1)
            out.append({"t": "ready", "motd": [], "news": [],
                        "realm": self.realm_name, "ladder": False,
                        "mail": False})
        elif t == "ping":
            out.append({"t": "pong", "n": env["n"]})
        elif not self.conn.hello_ok:
            return [self._error(t, "serverBusy", "handshake not complete")]
        elif t == "login":
            name, password = env["name"], env["password"]
            if self.accounts.get(name) == password:
                self.conn.account = name
                out.append({"t": "loggedIn"})
            else:
                out.append(self._error("login", "badCredentials",
                                       "unknown account or wrong password"))
        elif t == "listChars":
            out.append({"t": "chars",
                        "chars": [c.envelope() for c in
                                  self.chars.get(self.conn.account or "", [])]})
        elif t == "createChar":
            out.append(self._handle_create_char(env))
        elif t == "deleteChar":
            out.append(self._handle_delete_char(env))
        elif t == "selectChar":
            rec = next((c for c in self.chars.get(self.conn.account or [], [])
                        if c.name == env["name"]), None)
            if rec is None:
                return [self._error("selectChar", "noChar",
                                    f"no char named {env['name']!r}")]
            self.conn.char = rec.name
            out.append({"t": "charSelected", "char": rec.envelope()})
        elif t == "listGames":
            out.append({"t": "games",
                        "games": [g.envelope() for g in
                                  self.games.values()]})
        elif t in ("createGame", "joinGame"):
            out += self._handle_game_request(env)
        else:
            raise RuntimeError(f"loopback realm: unrouted opcode {t!r} "
                               f"(convertChar is deferred: status-flag "
                               f"semantics unverified, ADOPTION §9 Q7)")
        return out

    def _account_chars(self) -> list[CharRecord]:
        return self.chars.get(self.conn.account or "", [])

    def _chars_reply(self) -> dict:
        return {"t": "chars",
                "chars": [c.envelope() for c in self._account_chars()]}

    def _handle_create_char(self, env: dict) -> dict:
        """§1.7.3 createChar: the realm builds the .d2s carrier from the
        request's flags (real deployments store the game writer's blob;
        the carrier here is d2s_meta.synthetic_save)."""
        if not self.conn.account:
            return self._error("createChar", "noAuth", "login first")
        account = self.conn.account
        try:
            cls_id = d2s_meta.CLASS_CODES.index(env["cls"])
        except ValueError:
            return self._error("createChar", "badClass",
                               f"unknown class code {env['cls']!r}")
        if any(c.name == env["name"] for c in self._account_chars()):
            return self._error("createChar", "charExists",  # TODO: unpinned
                               f"char {env['name']!r} exists")
        try:
            blob = d2s_meta.synthetic_save(
                env["name"], cls_id, level=1,
                hardcore=bool(env["hardcore"]),
                expansion=bool(env["expansion"]))
        except d2s_meta.D2sMetaError as exc:
            return self._error("createChar", "badChar", str(exc))
        self.create_char(account, CharRecord(blob=blob,
                                             ladder=bool(env["ladder"])))
        return self._chars_reply()

    def _handle_delete_char(self, env: dict) -> dict:
        account = self.conn.account or ""
        remaining = [c for c in self._account_chars()
                     if c.name != env["name"]]
        if len(remaining) == len(self._account_chars()):
            return self._error("deleteChar", "noChar",
                               f"no char named {env['name']!r}")
        if self.conn.char == env["name"]:
            self.conn.char = None
        self.chars[account] = remaining
        return self._chars_reply()

    def _handle_game_request(self, env: dict) -> list[dict]:
        t = env["t"]
        name = env["name"]
        if t == "createGame":
            if name in self.games:
                return [self._error(t, "gameExists",  # TODO: code unpinned
                                    f"game {name!r} exists")]
            if not self.conn.char:
                return [self._error(t, "noChar", "select a character first")]
            # Slice 3 (§9 Q10): players starts at 0 — the host's first
            # membership report (not the mint) is what makes it 1.
            # Slice 4: the registry's address is the hosting boundary's
            # REAL socket when one registered on the lane (gatehost.py's
            # {"lane":"host", game, port}); a co-located game keeps the
            # loopback literal (the SLICE2 ledger's routing TODO, closed).
            entry = GameEntry(name=name, players=0,
                              host=self.lane_hosts.get(name, "loopback"))
            self.games[name] = entry
        else:  # joinGame
            entry = self.games.get(name)
            if entry is None:
                return [self._error(t, "noGame", f"no game {name!r}")]
            if entry.envelope()["players"] >= entry.max_players:
                return [self._error(t, "serverBusy", "game is full")]
        # §1.7.4: answer with a ticket; the game server validates out-of-band.
        # Slice 2: a REAL grant (tickets.py) — 32-hex token, bound to
        # (game, account, char), single-use, TTL'd — and DELIVERED to the
        # game boundary (here: the co-located validator) BEFORE the client
        # sees its gameTicket (ADOPTION §5.2's ordering).
        # Slice 3 (§9 Q10): the mint NO LONGER touches entry.players — a
        # minted ticket is a promise, not a member. The count moves when
        # the hosting boundary reports the admission (open_game_socket ->
        # host_reporter.join), and the registry reflects the host's word.
        grant = self.authority.mint(name, self.conn.account or "",
                                    self.conn.char or "")
        self.conn.ticket = grant
        return [{"t": "gameTicket", "ticket": grant.token, "url": "/game",
                 "game": entry.envelope()}]

    # -- game socket handling (§1.7.4) ---------------------------------------

    def _admit(self, ticket_token: str) -> tickets.TicketGrant:
        """The join boundary's check, BEFORE the join path engages
        (ADOPTION §5.2). Default: the bare ticket validator. With a
        join_gate installed (d2net_join.D2NetJoinGate — the slice-3
        skeleton for the wave-80 winsock lane), the gate evaluates the
        presentation — its ticket leg drives the same validator, so the
        single-use consumption stays in exactly one place."""
        if self.join_gate is not None:
            decision = self.join_gate.evaluate(
                JoinRequest.from_presentation(ticket_token,
                                              peer="loopback"))
            if not decision.admitted:
                raise tickets.TicketRefused(decision.reason, ticket_token)
            return decision.grant
        return self.validator.validate(ticket_token)

    def open_game_socket(self, ticket_token: str) -> list[dict]:
        """The driver 'connects' the game WebSocket with ?ticket=...; the
        server validates the ticket OUT-OF-BAND (ADOPTION §5.2) — slice 2:
        single-use, TTL'd, bound to the minted game — and answers with the
        pinned game welcome. Refusals raise TicketRefused (a
        PermissionError) BEFORE the join path engages.

        Slice 3: an ADMITTED join is the hosting boundary's membership
        event — the co-located host reports it (§9 Q10) and the registry's
        players count / the InGame presence bit become the host's word."""
        self.game_open = True
        try:
            grant = self._admit(ticket_token)
        except tickets.TicketRefused:
            self.game_open = False
            raise
        entry = self.games.get(grant.game)
        if entry is None:
            self.game_open = False
            raise tickets.TicketRefused("unknown", ticket_token)
        # The welcome's `cls` comes from the ticket's OWN account's blob
        # (slice 2: blob-derived, no longer a literal) — the lookup is
        # SCOPED to the grant's account so a same-named char under ANOTHER
        # account can never vouch here (the hosted lane scopes identically:
        # hosting.py's deliver reads realm.chars[grant.account]).
        char_meta = next((c.meta for c in self.chars.get(grant.account, [])
                          if c.name == grant.char), None)
        if char_meta is None:
            # The selected char vanished between mint and present
            # (deleteChar after createGame): the realm vouches nothing —
            # the same posture as the missing game above; the socket
            # closes unopened with a machine-readable refusal (never a
            # raw StopIteration, and game_open does not stay set).
            self.game_open = False
            raise tickets.TicketRefused("unknown", ticket_token)
        welcome = {"t": "welcome", "you": 1,
                   "game": {"name": entry.name,
                            "difficulty": entry.difficulty,
                            "expansion": entry.expansion,
                            "hardcore": entry.hardcore},
                   "cls": char_meta.class_code,
                   "seed": self.seed}
        env = encode_message(welcome, S2C, GAME)
        self.transcript.append(("game-s2c", env))
        self.game_wire.server.send_frame(Frame.from_json(env))
        if self.host_reporter is not None:
            # The boundary ADMITTED this peer: the host's word moves the
            # registry (players=1) and sets the InGame presence bit. The
            # reporter names its game from the grant it validated.
            if self.host_reporter.game != grant.game:
                self.host_reporter.bind(grant.game)
            self._admitted = (grant.account, grant.char)
            self.host_reporter.join(grant.account, grant.char)
        return [env]

    def emit_snapshot(self, tick: int, units: list[UnitState]) -> None:
        """Binary plane: one 0x53 frame per tick (§1.7.4)."""
        if not self.game_open:
            raise RuntimeError("game socket not open")
        self.game_wire.server.send_frame(
            Frame.binary(encode_snapshot(tick, units)))

    def close_game(self, *, saved: bool) -> int:
        """Teardown with a close-code-true reason (ADOPTION §5.5): 4005 when
        the save reached the last moment, 1006 when the link died. The CODE
        is returned for the driver to surface.

        Slice 3: a closed game session is the host's LEAVE — the boundary
        reports it (§9 Q10), so players and the InGame bit follow the
        boundary's truth, not the mint's.

        Slice 7: the close now also RIDES THE WIRE — the same
        {"t":"close","code":N} envelope the winsock-lane gate emits on the
        SAME shim as the handshake (gatehost.py's teardown), so the guest
        machine consumes the teardown exactly as it would past the live
        boundary. The game socket ends here: no world state crosses after
        the teardown spoke."""
        if self._admitted is not None and self.host_reporter is not None:
            account, _char = self._admitted
            self._admitted = None
            self.host_reporter.leave(account)
        code = 4005 if saved else 1006
        if self.game_open:
            env = encode_message({"t": "close", "code": code}, S2C, GAME)
            self.transcript.append(("game-s2c", env))
            self.game_wire.server.send_frame(Frame.from_json(env))
            self.game_open = False
        return code


# ---------------------------------------------------------------------------
# The driver: ties the client machine to the harness (test-facing)
# ---------------------------------------------------------------------------

class LoopbackDriver:
    """Drives a RealmSession against a LoopbackRealm, deterministically, in
    process. `run_until` pumps until the client machine reaches a stage."""

    def __init__(self, realm: Optional[LoopbackRealm] = None) -> None:
        self.realm = realm or LoopbackRealm()
        self.snapshots: list[tuple[int, list[UnitState]]] = []
        self.session = RealmSession(sender=self._client_send)

    def _client_send(self, env: dict) -> None:
        self.realm.wire.client.send_frame(Frame.from_json(env))

    def new_session(self) -> RealmSession:
        self.session = RealmSession(sender=self._client_send)
        return self.session

    def pump(self, times: int = 1) -> None:
        for _ in range(times):
            self.realm.serve_realm()
            # The game wire drains unconditionally (in-memory recv never
            # blocks): a teardown close must reach the machine even though
            # the boundary flipped game_open off in the same close (slice 7).
            for frame in self.realm.game_wire.client.recv_frames():
                self._client_game_frame(frame)
            for frame in self.realm.wire.client.recv_frames():
                if frame.kind != FRAME_KIND_TEXT:
                    raise RuntimeError("client: unexpected binary realm frame")
                self.session.on_envelope(frame.json())

    def _client_game_frame(self, frame: Frame) -> None:
        from .framing import FRAME_KIND_BINARY
        if frame.kind == FRAME_KIND_BINARY:
            self.snapshots.append(decode_snapshot(frame.payload))
        else:
            self.session.on_game_envelope(frame.json())

    def run_until(self, state: SessionState, max_steps: int = 64) -> bool:
        """Pump until the client machine reaches `state` (or steps out)."""
        for _ in range(max_steps):
            if self.session.state is state:
                return True
            self.pump()
        return self.session.state is state

    # convenience passthroughs ----------------------------------------------

    def open_game_socket(self, token_override: Optional[str] = None) -> None:
        """TICKETED -> game welcome: the full §1.7.4 handoff. A refusal at
        the game boundary (bad/replayed ticket) rewinds the machine to
        TICKETED — identity was never lost, only the handoff failed."""
        if token_override is None:
            token = self.session.open_game_socket()["ticket"]  # -> JOINING
        else:
            token = token_override  # forced join attempt; machine holds
        try:
            self.realm.open_game_socket(token)
        except Exception:
            if self.session.state is SessionState.JOINING:
                self.session.state = SessionState.TICKETED
            raise
        self.pump()

    def close_game(self, *, saved: bool) -> int:
        """Teardown passthrough (slice 7): the boundary emits the close
        envelope on the game wire and this drains it in the SAME step —
        the guest machine lands GAME_CLOSED here, never a teardown frame
        sitting queued for a later walk to misattribute."""
        code = self.realm.close_game(saved=saved)
        for frame in self.realm.game_wire.client.recv_frames():
            self._client_game_frame(frame)
        return code

    def connect(self) -> None:
        self.session.start_connect(self.realm.data_hash,
                                   data=self.realm.data_profile)

    def connect_mismatched(self, data_hash: str = "deadbeef") -> None:
        self.session.start_connect(datahash.data_hash([data_hash.encode()]))
