#!/usr/bin/env python3
"""messages.py — the {t: opcode} envelope registry (realm slice 1).

The realm control plane is JSON text frames whose envelope is
``{t: <opcode>, ...}`` both ways (BUNDLES §1.7.1). This module pins, in one
table, EVERY opcode the protocol spec documents (§1.7.1–§1.7.4), with:

  * direction (c2s/s2c) and which socket (realm/game) it belongs to,
  * the REQUIRED fields the spec pins per opcode,
  * the fields that are present-but-UNPINNED (``todo`` — schema not given
    by the spec; carried as TODO JSON-paths, tests skipped per the
    unpinned-field rule),
  * the BUNDLES section each row comes from (``ref``).

Pinned protocol constants live here too (version 1, the 8 s connect /
10 s RPC / 10 s ping / 5 s games-poll timers, maxPlayers ≤ 8, the account
name regex, presence bitmask, close codes 4005/1006, error codes,
"__leaving__") plus the request→reply pairing the spec's ``request()`` RPC
helper implies (§1.7.1) and the game-ticket URL resolution (§1.7.4).

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import json
import re
import urllib.parse
from dataclasses import dataclass, field as dc_field
from typing import Optional

from .d2s_meta import CLASS_CODES
from .dataprofile import PROFILE_POLICY, default_data_profile

PROTOCOL_VERSION = 1  # §1.7.1: "version is the protocol constant Fo = 1"

C2S = "c2s"
S2C = "s2c"
REALM = "realm"  # the lobby/account socket, BUNDLES §1.7.1-§1.7.3
GAME = "game"    # the ticketed game-server socket, §1.7.4

# ---------------------------------------------------------------------------
# Pinned protocol constants (each cites its BUNDLES section)
# ---------------------------------------------------------------------------

CONNECT_TIMEOUT_S = 8      # §1.7.1: "8 s connect timeout"
RPC_TIMEOUT_S = 10         # §1.7.1: request(msg, replyType, timeout=10 s)
PING_INTERVAL_S = 10       # §1.7.1: "C→S ping every 10 s"
FORGOT_TIMEOUT_S = 20      # §1.7.2: forgotPassword "(20 s timeout)"
GAMES_POLL_S = 5           # §1.7.3: listGames "(polled every 5 s)"
MAX_PLAYERS = 8            # §1.7.4: createGame "maxPlayers ≤ 8"
LEAVING_CHANNEL = "__leaving__"  # §1.7.3: the lobby-exit tombstone sentinel

ERROR_DATA_MISMATCH = "dataMismatch"  # §1.7.1: game files differ
ERROR_SERVER_BUSY = "serverBusy"      # §1.7.1: realm full / abnormal close

CLOSE_SERVER_STOPPED = 4005        # §1.7.4: "server stopped, saved up to the
CLOSE_CONNECTION_LOST = 1006       #  last moment" / "connection lost…"
TICKET_QUERY_PARAM = "ticket"      # §1.7.4: url + "?ticket=" + enc(ticket)

# §1.7.3 presence bitmask: Operator/Away/DoNotDisturb/Squelched/InGame.
PRESENCE_OPERATOR = 1
PRESENCE_AWAY = 2
PRESENCE_DND = 4
PRESENCE_SQUELCHED = 8
PRESENCE_IN_GAME = 16

# §1.7.2 account/password shapes (plaintext over WSS; scrypt+salt server-side).
ACCOUNT_NAME_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_\-.\[\]]{1,14}$")
PASSWORD_MIN_LEN = 3
DATA_HASH_RE = re.compile(r"^[0-9a-fA-F]{8}$")

# Slice 2 — fields adoption-pinned where the spec is silent:
# * chars[]/charSelected.char element (ADOPTION §6): .d2s-blob-derived
#   metadata (tools/realm/d2s_meta.py) plus the realm-side creation-intent
#   `ladder` flag (no pinned .d2s status bit — TODO §9 Q7).
# * gameTicket.ticket token format (ADOPTION §9 Q2, slice-2 decision):
#   32 lowercase hex chars — tickets.mint_token().
# * hello.data dataProfile schema (ADOPTION §9 Q9, slice-2 decision): ours
#   is PROFILE_POLICY's frozen shape; informational — the gate is the
#   dataHash equality. Slice 3 tightens it with the MPQ-set/version fields
#   ADOPTION §6 owed ("the dataProfile naming the MPQ set + version"):
#   {"policy", "tables", "bytes", "mpq", "version"} (dataprofile.py).
CHAR_ELEMENT_FIELDS = ("name", "cls", "level", "hardcore", "expansion",
                       "ladder")
DATA_PROFILE_KEYS = ("policy", "tables", "bytes", "mpq", "version")
TICKET_TOKEN_RE = re.compile(r"^[0-9a-f]{32}$")


def game_socket_url(realm_url: str, ticket_path: str, ticket: str) -> str:
    """Resolve the game WebSocket URL per §1.7.4: new URL(url, realmUrl).href
    + "?ticket=" + encodeURIComponent(ticket)."""
    base = ticket_path if "://" in ticket_path else urllib.parse.urljoin(
        realm_url, ticket_path)
    sep = "&" if "?" in base else "?"
    return f"{base}{sep}{TICKET_QUERY_PARAM}={urllib.parse.quote(ticket, safe='')}"


# ---------------------------------------------------------------------------
# The registry
# ---------------------------------------------------------------------------

@dataclass(frozen=True)
class MsgSpec:
    t: str
    direction: str                      # c2s | s2c
    socket: str                         # realm | game
    required: tuple = ()                # spec-pinned required fields
    optional: tuple = ()                # spec-pinned optional fields
    todo: tuple = ()                    # present but schema-UNPINNED (TODO)
    nested: dict = dc_field(default_factory=dict)  # field -> pinned sub-keys
    ref: str = ""                       # BUNDLES section


# ADOPTION §5.1: "our registry entries carry the corpus facts that matter
# (difficulty, expansion, hardcore, current players ≤8, the host process
# address)" — the games[]/gameDetail/game.game entry shape is pinned by OUR
# adoption doc, not by d2o.
GAME_ENTRY_FIELDS = ("name", "difficulty", "expansion", "hardcore",
                     "players", "maxPlayers", "host")

_T = lambda t, d, req, **kw: MsgSpec(t=t, direction=d, socket=REALM,
                                     required=req, **kw)

# --- realm socket, client -> server (§1.7.1-§1.7.3, §1.7.4) ----------------
REALM_C2S = (
    MsgSpec("hello", C2S, REALM,
            required=("version", "dataHash", "client", "data"),
            nested={"data": DATA_PROFILE_KEYS},  # OUR frozen dataProfile
            ref="§1.7.1 + ADOPTION §9 Q9"),
    _T("ping", C2S, ("n",), ref="§1.7.1"),
    _T("login", C2S, ("name", "password"), ref="§1.7.2"),
    MsgSpec("createAccount", C2S, REALM, ("name", "password"),
            optional=("email",), ref="§1.7.2"),
    _T("forgotPassword", C2S, ("name",), ref="§1.7.2"),
    _T("resetPassword", C2S, ("code", "password"), ref="§1.7.2"),
    _T("verifyEmail", C2S, ("code",), ref="§1.7.2"),
    _T("changePassword", C2S, ("oldPassword", "newPassword"), ref="§1.7.2"),
    MsgSpec("accountInfo", C2S, REALM, (), ref="§1.7.2"),
    _T("setEmail", C2S, ("password", "email"), ref="§1.7.2"),
    MsgSpec("leaveQueue", C2S, REALM, (), ref="§1.7.2"),
    MsgSpec("listChars", C2S, REALM, (), ref="§1.7.3"),
    _T("createChar", C2S, ("name", "cls", "hardcore", "expansion", "ladder"),
       ref="§1.7.3"),
    _T("deleteChar", C2S, ("name",), ref="§1.7.3"),
    _T("convertChar", C2S, ("name",), ref="§1.7.3"),
    _T("selectChar", C2S, ("name",), ref="§1.7.3"),
    MsgSpec("enterChat", C2S, REALM, (), ref="§1.7.3"),
    _T("joinChannel", C2S, ("name",), ref="§1.7.3"),
    MsgSpec("listChannels", C2S, REALM, (), ref="§1.7.3"),
    _T("chat", C2S, ("text",), ref="§1.7.3"),
    MsgSpec("listGames", C2S, REALM, (), ref="§1.7.3"),
    _T("gameDetail", C2S, ("name",), ref="§1.7.3"),
    MsgSpec("ladder", C2S, REALM, (), todo=("payload",), ref="§1.7.3"),
    _T("createGame", C2S,
       ("name", "password", "description", "difficulty", "maxPlayers",
        "levelDiff"), ref="§1.7.4"),
    MsgSpec("joinGame", C2S, REALM, ("name", "password"),
            optional=("description", "difficulty", "maxPlayers", "levelDiff"),
            ref="§1.7.4"),
)

# --- realm socket, server -> client (§1.7.1-§1.7.3, §1.7.4) ----------------
REALM_S2C = (
    MsgSpec("welcome", S2C, REALM, (), todo=("payload",),  # held as connect()
            ref="§1.7.1"),
    _T("ready", S2C, ("motd", "news", "realm", "ladder", "mail"), ref="§1.7.1"),
    _T("error", S2C, ("req", "code", "msg"), ref="§1.7.1"),
    _T("pong", S2C, ("n",), ref="§1.7.1"),
    MsgSpec("loggedIn", S2C, REALM, (), ref="§1.7.2"),
    MsgSpec("accountCreated", S2C, REALM, (), ref="§1.7.2"),
    _T("done", S2C, ("msg",), ref="§1.7.2"),
    MsgSpec("accountInfo", S2C, REALM, (), optional=("email", "msg"),
            ref="§1.7.2"),
    _T("queue", S2C, ("position", "etaSec"), ref="§1.7.2"),
    MsgSpec("chars", S2C, REALM, ("chars",),
            nested={"chars": CHAR_ELEMENT_FIELDS},   # ADOPTION §6 (slice 2)
            ref="§1.7.3 + ADOPTION §6"),
    MsgSpec("charSelected", S2C, REALM, ("char",),
            nested={"char": CHAR_ELEMENT_FIELDS},    # ADOPTION §6 (slice 2)
            ref="§1.7.3 + ADOPTION §6"),
    MsgSpec("channel", S2C, REALM, (), todo=("payload",), ref="§1.7.3"),
    MsgSpec("channels", S2C, REALM, (), todo=("payload",), ref="§1.7.3"),
    MsgSpec("chatMsg", S2C, REALM, ("from", "text"), optional=("color",),
            ref="§1.7.3"),
    MsgSpec("games", S2C, REALM, ("games",),
            nested={"games": GAME_ENTRY_FIELDS}, ref="§1.7.3 + ADOPTION §5.1"),
    MsgSpec("gameDetail", S2C, REALM, ("name",),
            nested={"game": GAME_ENTRY_FIELDS}, ref="§1.7.3 + ADOPTION §5.1"),
    MsgSpec("ladder", S2C, REALM, (), todo=("payload",), ref="§1.7.3"),
    MsgSpec("userJoin", S2C, REALM, ("name",), todo=("rest",), ref="§1.7.3"),
    MsgSpec("userLeave", S2C, REALM, ("name",), todo=("rest",), ref="§1.7.3"),
    MsgSpec("userUpdate", S2C, REALM, ("name", "flags"), todo=("rest",),
            ref="§1.7.3"),
    MsgSpec("gameTicket", S2C, REALM, ("ticket", "url", "game"),
            nested={"game": GAME_ENTRY_FIELDS},  # ticket format: §9 Q2 pin
            ref="§1.7.4 + ADOPTION §9 Q2"),
)

# --- game socket, server -> client (§1.7.4) --------------------------------
# (client->server game commands are JSON, but §1.7.4 lists them as open-set
# verbs without a pinned envelope — defer to a later slice; see SLICE1.md.)
GAME_S2C = (
    MsgSpec("welcome", S2C, GAME,
            required=("you", "game", "cls", "seed"),
            nested={"game": ("name", "difficulty", "expansion", "hardcore")},
            ref="§1.7.4"),
    # The quiescing teardown's close code, on the SAME shim as the
    # handshake (slice 6 emitter, slice 7 consumer; ADOPTION §5.5: the
    # code tells the truth about the save). The vocabulary is the pinned
    # pair — a close outside it is not a teardown this protocol speaks.
    MsgSpec("close", S2C, GAME, required=("code",),
            ref="§1.7.4 + ADOPTION §5.5 (slice 6/7 teardown shim)"),
)

C2S_OPCODES = {s.t: s for s in REALM_C2S}
S2C_OPCODES = {s.t: s for s in REALM_S2C}
GAME_S2C_OPCODES = {s.t: s for s in GAME_S2C}
# Registry key: (socket, direction, t). accountInfo exists in both directions.
OPCODES: dict[tuple, MsgSpec] = {}
for _spec in (*REALM_C2S, *REALM_S2C, *GAME_S2C):
    OPCODES[(_spec.socket, _spec.direction, _spec.t)] = _spec
del _spec


class MessageError(ValueError):
    """Envelope violates the pinned spec shape."""


def spec_for(t: str, direction: str, socket: str = REALM) -> MsgSpec:
    try:
        return OPCODES[(socket, direction, t)]
    except KeyError:
        raise MessageError(
            f"unknown opcode {socket}/{direction}:{t!r}") from None


# ---------------------------------------------------------------------------
# Encode / decode
# ---------------------------------------------------------------------------

def encode_message(envelope: dict, direction: str, socket: str = REALM) -> dict:
    """Validate an outgoing envelope against the registry; return a copy.

    The wire form is the JSON text of this dict (BUNDLES §1.7.1). Unknown
    EXTRA fields are passed through untouched (be liberal in what you
    accept); required pinned fields are enforced here.
    """
    if not isinstance(envelope, dict):
        raise MessageError("envelope must be a JSON object")
    t = envelope.get("t")
    if not isinstance(t, str):
        raise MessageError("envelope missing string field 't'")
    spec = spec_for(t, direction, socket)
    for name in spec.required:
        if name not in envelope:
            raise MessageError(f"{t}: missing required field {name!r} "
                               f"({spec.ref})")
    _validate_fields(spec, envelope)
    return dict(envelope)


def decode_message(payload, direction: str, socket: str = REALM) -> dict:
    """Decode an inbound control-plane payload (dict or JSON text/bytes)."""
    if isinstance(payload, (bytes, bytearray, str)):
        import json
        try:
            envelope = json.loads(payload)
        except json.JSONDecodeError as exc:
            raise MessageError(f"control frame is not JSON: {exc}") from None
    else:
        envelope = payload
    if not isinstance(envelope, dict):
        raise MessageError("control frame is not a JSON object")
    t = envelope.get("t")
    if not isinstance(t, str):
        raise MessageError("control frame missing string field 't'")
    if (socket, direction, t) not in OPCODES:
        raise MessageError(f"unknown inbound opcode {socket}/{direction}:{t!r}")
    # Inbound strictness mirrors outbound: pinned required fields must exist.
    return encode_message(envelope, direction, socket)


def _validate_fields(spec: MsgSpec, env: dict) -> None:
    t = spec.t
    if spec.socket == REALM and spec.t == "hello":
        if env["version"] != PROTOCOL_VERSION:
            raise MessageError(
                f"hello.version {env['version']!r} != protocol constant "
                f"{PROTOCOL_VERSION} (§1.7.1)")
        if not DATA_HASH_RE.match(str(env["dataHash"])):
            raise MessageError("hello.dataHash must be 8 hex chars (§1.7.1)")
        if env["data"].get("policy") != PROFILE_POLICY:
            raise MessageError(
                f"hello.data.policy must be {PROFILE_POLICY!r} (our frozen "
                f"dataProfile, ADOPTION §9 Q9)")
        for key in ("mpq", "version"):
            if not isinstance(env["data"].get(key), str) or \
                    not env["data"][key]:
                raise MessageError(
                    f"hello.data.{key} must be a non-empty string (the "
                    f"MPQ-set/version pins, ADOPTION §6 + slice 3)")
    elif spec.socket == REALM and spec.t in ("login", "createAccount"):
        if not ACCOUNT_NAME_RE.match(str(env.get("name", ""))):
            raise MessageError(
                f"{spec.t}.name violates the pinned account-name regex "
                f"(§1.7.2): {env.get('name')!r}")
        if spec.t == "createAccount" and len(env["password"]) < PASSWORD_MIN_LEN:
            raise MessageError(
                f"password must be ≥{PASSWORD_MIN_LEN} chars (§1.7.2)")
    elif t in ("ping", "pong"):
        if not isinstance(env["n"], (int, float)):
            raise MessageError(f"{t}.n must be a number (perf.now ms, §1.7.1)")
    elif t == "ready":
        if not isinstance(env["ladder"], bool) or not isinstance(env["mail"],
                                                                 bool):
            raise MessageError("ready.ladder/mail must be booleans (§1.7.1)")
    elif t == "error":
        if not isinstance(env["code"], str) or not env["code"]:
            raise MessageError("error.code must be a non-empty string (§1.7.1)")
    elif t == "queue":
        if not isinstance(env["position"], int) or env["position"] < 1:
            raise MessageError("queue.position must be a 1-based int (§1.7.2)")
    elif t in ("createGame",):
        players = env["maxPlayers"]
        if not isinstance(players, int) or not 1 <= players <= MAX_PLAYERS:
            raise MessageError(
                f"createGame.maxPlayers must be 1..{MAX_PLAYERS} (§1.7.4)")
    elif t == "gameTicket":
        # ADOPTION §9 Q2 (slice-2 pin): opaque 32-hex token, URL-safe.
        if not TICKET_TOKEN_RE.match(str(env["ticket"])):
            raise MessageError(
                "gameTicket.ticket must be 32 lowercase hex chars "
                "(ADOPTION §9 Q2)")
    elif t == "close":
        # The teardown vocabulary is the pinned pair (slice 6's mapping):
        # 4005 "saved up to the last moment" / 1006 "connection lost,
        # saved up to the last few seconds". A pre-join refusal emits
        # NOTHING, so any other code cannot be a teardown of this lane.
        if env["code"] not in (CLOSE_SERVER_STOPPED, CLOSE_CONNECTION_LOST):
            raise MessageError(
                f"close.code {env['code']!r} is outside the pinned teardown "
                f"vocabulary ({CLOSE_SERVER_STOPPED}/{CLOSE_CONNECTION_LOST}, "
                f"ADOPTION §5.5)")
    # Nested pinned shapes (games/gameDetail/gameTicket/chars/game welcome).
    for field_name, sub_keys in spec.nested.items():
        _validate_nested(t, env, field_name, sub_keys)


def _validate_nested(t: str, env: dict, field_name: str, sub_keys) -> None:
    value = env.get(field_name)
    if field_name in ("games", "chars") and value is not None:
        if not isinstance(value, list):
            raise MessageError(f"{t}.{field_name} must be a list")
        for i, entry in enumerate(value):
            _check_entry(t, f"{field_name}[{i}]", entry, sub_keys)
    else:
        _check_entry(t, field_name, value, sub_keys)


def _check_entry(t: str, path: str, entry, sub_keys) -> None:
    if not isinstance(entry, dict):
        raise MessageError(f"{t}.{path} must be an object")
    for key in sub_keys:
        if key not in entry:
            raise MessageError(f"{t}.{path} missing pinned key {key!r}")
    if "maxPlayers" in entry and isinstance(entry["maxPlayers"], int):
        if not 1 <= entry["maxPlayers"] <= MAX_PLAYERS:
            raise MessageError(f"{t}.{path}.maxPlayers exceeds {MAX_PLAYERS}")
    if "cls" in sub_keys and entry["cls"] not in CLASS_CODES:
        # ADOPTION §6 (slice 2): the char element's cls is one of the
        # 7 pinned D2 class codes (d2s_meta.CLASS_CODES).
        raise MessageError(
            f"{t}.{path}.cls {entry['cls']!r} is not a pinned class code")


# ---------------------------------------------------------------------------
# request() pairing — BUNDLES §1.7.1: send, await the named reply type; any
# error whose req matches (or is absent) rejects.
# ---------------------------------------------------------------------------

_REPLY_FOR: dict[str, str] = {
    "login": "loggedIn",
    "createAccount": "accountCreated",
    "forgotPassword": "done",
    "resetPassword": "done",
    "verifyEmail": "done",
    "changePassword": "chatMsg",   # §1.7.2: chatMsg "Password changed."
    "setEmail": "accountInfo",
    "accountInfo": "accountInfo",
    "listChars": "chars",
    "createChar": "chars",
    "deleteChar": "chars",
    "convertChar": "chars",
    "selectChar": "charSelected",
    "enterChat": "channel",
    "joinChannel": "channel",
    "listChannels": "channels",
    "listGames": "games",
    "gameDetail": "gameDetail",
    "createGame": "gameTicket",
    "joinGame": "gameTicket",
}


def reply_type_for(request_type: str) -> Optional[str]:
    """The reply opcode a request() RPC awaits (None = push-only/no reply)."""
    return _REPLY_FOR.get(request_type)


def error_rejects(error_env: dict, request_type: str) -> bool:
    """True when an `error` envelope rejects the pending request (§1.7.1):
    any error whose req matches the request — or is absent — rejects."""
    req = error_env.get("req")
    return req in (None, request_type)


# ---------------------------------------------------------------------------
# spec_sample() — a valid sample envelope per opcode (fixture helper)
# ---------------------------------------------------------------------------

# Opaque/placeholder values: `client` "d2web" is the spec-documented d2o
# value — OUR client string is "d2recomp" (session.py, frozen slice 2);
# the gameTicket token matches the adoption-pinned 32-hex format; the char
# element is the ADOPTION-§6 blob-derived shape (ladder = creation intent).
_SAMPLE_GAME_ENTRY = {
    "name": "g1", "difficulty": 0, "expansion": True, "hardcore": False,
    "players": 1, "maxPlayers": MAX_PLAYERS, "host": "127.0.0.1:4000",
}
_SAMPLE_CHAR_ELEMENT = {
    "name": "chara", "cls": "pal", "level": 1, "hardcore": False,
    "expansion": True, "ladder": False,
}
_SAMPLE_TICKET_TOKEN = "3f9a1c77e2b4d8f605a1c9e7d3b5f217"

_SAMPLES: dict[tuple, dict] = {
    (REALM, C2S, "hello"): {"t": "hello", "version": PROTOCOL_VERSION,
                            "dataHash": "00112233", "client": "d2web",
                            "data": default_data_profile()},
    (REALM, C2S, "ping"): {"t": "ping", "n": 123.5},
    (REALM, C2S, "login"): {"t": "login", "name": "tester", "password": "pw3"},
    (REALM, C2S, "createAccount"): {"t": "createAccount", "name": "tester",
                                    "password": "pw3"},
    (REALM, C2S, "forgotPassword"): {"t": "forgotPassword", "name": "tester"},
    (REALM, C2S, "resetPassword"): {"t": "resetPassword", "code": "c",
                                    "password": "pw3"},
    (REALM, C2S, "verifyEmail"): {"t": "verifyEmail", "code": "c"},
    (REALM, C2S, "changePassword"): {"t": "changePassword",
                                     "oldPassword": "pw", "newPassword": "pw2"},
    (REALM, C2S, "accountInfo"): {"t": "accountInfo"},
    (REALM, C2S, "setEmail"): {"t": "setEmail", "password": "pw3",
                               "email": "a@b.c"},
    (REALM, C2S, "leaveQueue"): {"t": "leaveQueue"},
    (REALM, C2S, "listChars"): {"t": "listChars"},
    (REALM, C2S, "createChar"): {"t": "createChar", "name": "chara",
                                 "cls": "pal", "hardcore": False,
                                 "expansion": True, "ladder": True},
    (REALM, C2S, "deleteChar"): {"t": "deleteChar", "name": "chara"},
    (REALM, C2S, "convertChar"): {"t": "convertChar", "name": "chara"},
    (REALM, C2S, "selectChar"): {"t": "selectChar", "name": "chara"},
    (REALM, C2S, "enterChat"): {"t": "enterChat"},
    (REALM, C2S, "joinChannel"): {"t": "joinChannel", "name": "chan"},
    (REALM, C2S, "listChannels"): {"t": "listChannels"},
    (REALM, C2S, "chat"): {"t": "chat", "text": "hello"},
    (REALM, C2S, "listGames"): {"t": "listGames"},
    (REALM, C2S, "gameDetail"): {"t": "gameDetail", "name": "g1"},
    (REALM, C2S, "ladder"): {"t": "ladder"},
    (REALM, C2S, "createGame"): {"t": "createGame", "name": "g1",
                                 "password": "", "description": "",
                                 "difficulty": 0,
                                 "maxPlayers": MAX_PLAYERS, "levelDiff": 0},
    (REALM, C2S, "joinGame"): {"t": "joinGame", "name": "g1",
                               "password": ""},
    (REALM, S2C, "welcome"): {"t": "welcome"},
    (REALM, S2C, "ready"): {"t": "ready", "motd": [], "news": [],
                            "realm": "loopback", "ladder": False,
                            "mail": False},
    (REALM, S2C, "error"): {"t": "error", "req": "login",
                            "code": ERROR_SERVER_BUSY, "msg": "busy"},
    (REALM, S2C, "pong"): {"t": "pong", "n": 123.5},
    (REALM, S2C, "loggedIn"): {"t": "loggedIn"},
    (REALM, S2C, "accountCreated"): {"t": "accountCreated"},
    (REALM, S2C, "done"): {"t": "done", "msg": "ok"},
    (REALM, S2C, "accountInfo"): {"t": "accountInfo"},
    (REALM, S2C, "queue"): {"t": "queue", "position": 1, "etaSec": 30},
    (REALM, S2C, "chars"): {"t": "chars",
                            "chars": [dict(_SAMPLE_CHAR_ELEMENT)]},
    (REALM, S2C, "charSelected"): {"t": "charSelected",
                                   "char": dict(_SAMPLE_CHAR_ELEMENT)},
    (REALM, S2C, "channel"): {"t": "channel"},
    (REALM, S2C, "channels"): {"t": "channels"},
    (REALM, S2C, "chatMsg"): {"t": "chatMsg", "from": "tester", "text": "hi"},
    (REALM, S2C, "games"): {"t": "games",
                            "games": [dict(_SAMPLE_GAME_ENTRY)]},
    (REALM, S2C, "gameDetail"): {"t": "gameDetail", "name": "g1",
                                 "game": dict(_SAMPLE_GAME_ENTRY)},
    (REALM, S2C, "ladder"): {"t": "ladder"},
    (REALM, S2C, "userJoin"): {"t": "userJoin", "name": "tester"},
    (REALM, S2C, "userLeave"): {"t": "userLeave", "name": "tester"},
    (REALM, S2C, "userUpdate"): {"t": "userUpdate", "name": "tester",
                                 "flags": PRESENCE_IN_GAME},
    (REALM, S2C, "gameTicket"): {"t": "gameTicket",
                                 "ticket": _SAMPLE_TICKET_TOKEN,
                                 "url": "/game",
                                 "game": dict(_SAMPLE_GAME_ENTRY)},
    (GAME, S2C, "welcome"): {"t": "welcome", "you": 1,
                             "game": {"name": "g1", "difficulty": 0,
                                      "expansion": True, "hardcore": False},
                             "cls": "pal", "seed": 123456789},
    (GAME, S2C, "close"): {"t": "close", "code": CLOSE_SERVER_STOPPED},
}


def spec_sample(t: str, direction: str, socket: str = REALM) -> dict:
    """A minimal valid sample envelope for one opcode (fixture helper for
    round-trip tests and the loopback harness). Opaque/TODO fields carry
    placeholder values documented above; the round-trip asserts SHAPE, not
    unpinned content. Deep copy: callers may mutate freely (tests delete
    fields to assert validation) without corrupting the table."""
    spec_for(t, direction, socket)  # raise on unknowns
    import copy
    return copy.deepcopy(_SAMPLES[(socket, direction, t)])


if __name__ == "__main__":
    n = len(OPCODES)
    missing = [key for key in OPCODES
               if (key[0], key[1], key[2]) not in _SAMPLES]
    assert not missing, f"no sample for {missing}"
    both = [t for t in C2S_OPCODES if t in S2C_OPCODES]
    todo = sorted({(s.socket, s.direction, s.t, f)
                   for s in OPCODES.values() for f in s.todo})
    print(f"messages: {n} (socket,direction,opcode) rows pinned, "
          f"{len(_SAMPLES)} samples; both-direction: {both}; "
          f"TODO fields: {todo}")
    env = encode_message(spec_sample("hello", C2S), C2S)
    assert decode_message(json.dumps(env), C2S) == env
    print("messages: self-check ok")
