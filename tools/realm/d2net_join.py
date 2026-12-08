#!/usr/bin/env python3
"""d2net_join.py — the D2Net join-boundary gate (realm slices 3+4).

ADOPTION §5.2's real target is not our JSON game socket — it is the wave-80
winsock lane, where the corpus D2Net speaks its own packet protocol and the
host's adapters already intercept every winsock call (TCPIP_SESSION.md). A
TCP/IP joiner's FIRST client-to-server packet on the game connection is the
0x68 join packet (dissected in wave 80: game_version 14, class, locale —
the host's own client opens with 0x67 create-game). The adoption's rule:
the ticket check lives HERE — a join whose ticket does not validate is
refused before the guest's join path engages, exactly the layer where wave
80 already intercepts; unpatched D2Game never sees an uninvited peer.

Slice 3 delivered the DESIGN (docs/realm/D2NET_JOIN.md) and the skeleton:
the gate's interface, its decision shape, and the refusal semantics, proven
against the same TicketValidator the co-located harness and the cross-
process lane already use. Slice 4 delivers D2NET_JOIN.md §7's items 1-2:
the REAL 0x68 byte parse (parse_join_packet / build_join_packet — the
wave-80 layout: 37-byte packet, opcode @+0, class @+7, game_version u32 LE
@+8..11, locale @+20, exactly the bytes tools/net/dissect.py decodes) and
the host-side gate on a REAL socket transport (gatehost.py — loopback TCP,
cross-process, with the presentation carrier decided there). The gate's
decision rules are unchanged: join-info shape first, then the ticket
through the one validator.

Refusal semantics (the design's teeth):
  * a refused join never reaches D2Game — the boundary closes the
    connection before the join path engages (the harness analog: no game
    welcome, TicketRefused with a machine-readable reason);
  * the WS-style close codes stay TEARDOWN-side (§1.7.4): 4005 "saved up
    to the last moment" vs 1006 "connection lost" — a pre-join refusal is
    neither; the peer simply never gets a game session. See D2NET_JOIN.md
    §6 for the quiescing-teardown mapping.

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import time
from dataclasses import dataclass, field
from typing import Callable, Optional

from . import tickets

# Wave-80 dissected constants (TCPIP_SESSION.md §b) — the packet facts the
# gate checks. The 0x68 join packet's game_version field carried 14 on the
# proven session.
D2NET_CREATE_OPCODE = 0x67   # host's own client: create-game
D2NET_JOIN_OPCODE = 0x68     # joiner's first C>S packet on the game conn
D2NET_GAME_VERSION = 14      # the 0x68 join-info game_version (1.14b)

# The 0x68 wire layout, byte-pinned by THIS tree: the fixed size is
# packet_sizes_114b.json's cs table ("68": 37) and the field offsets are
# tools/net/dissect.py describe() (character_class @+7, game_version u32
# LE @+8..11, locale @+20). The unexamined bytes stay zero in OUR builder;
# parse_join_packet reads only the pinned fields (deliberately, like the
# dissector: no credentials/names are copied anywhere).
D2NET_JOIN_PACKET_SIZE = 37
JOIN_CLASS_OFFSET = 7        # character_class byte
JOIN_VERSION_OFFSET = 8      # u32 LE game_version
JOIN_LOCALE_OFFSET = 20      # locale byte

# Gate-only refusal reason (ticket refusal reasons are pinned in
# tickets.TicketRefused.REASONS and pass through unchanged).
REASON_BAD_JOIN_INFO = "bad-join-info"


class BadJoinPacket(ValueError):
    """These bytes are not a well-formed 0x68 join packet (wrong size or
    opcode) — the gate's join-info leg refuses them bad-join-info."""


def parse_join_packet(data: bytes) -> dict:
    """The REAL 0x68 parse: exactly D2NET_JOIN_PACKET_SIZE bytes opening
    with the join opcode -> the pinned join-info facts. Strict on size and
    opcode (a guest whose first packet is anything else is not our peer);
    the field reads mirror tools/net/dissect.py describe() so both tools
    decode the same bytes the same way."""
    raw = bytes(data)
    if len(raw) != D2NET_JOIN_PACKET_SIZE:
        raise BadJoinPacket(
            f"0x68 join packet must be exactly {D2NET_JOIN_PACKET_SIZE} B, "
            f"got {len(raw)}")
    if raw[0] != D2NET_JOIN_OPCODE:
        raise BadJoinPacket(f"first byte 0x{raw[0]:02x} != "
                            f"0x{D2NET_JOIN_OPCODE:02x}")
    return {"opcode": D2NET_JOIN_OPCODE,
            "character_class": raw[JOIN_CLASS_OFFSET],
            "game_version": int.from_bytes(
                raw[JOIN_VERSION_OFFSET:JOIN_VERSION_OFFSET + 4], "little"),
            "locale": raw[JOIN_LOCALE_OFFSET]}


def build_join_packet(character_class: int, *,
                      game_version: int = D2NET_GAME_VERSION,
                      locale: int = 0) -> bytes:
    """A wire-shaped 0x68 join packet for OUR harness client (the clean-
    room builder from the pinned layout — the real bytes come from the
    corpus D2Net; our lane analog synthesizes them so the gate parses the
    real shape end to end). Unexamined bytes stay zero."""
    for name, value, top in (("character_class", character_class, 0xFF),
                             ("game_version", game_version, 0xFFFFFFFF),
                             ("locale", locale, 0xFF)):
        if not 0 <= int(value) <= top:
            raise BadJoinPacket(f"{name} {value!r} out of range 0..{top}")
    pkt = bytearray(D2NET_JOIN_PACKET_SIZE)
    pkt[0] = D2NET_JOIN_OPCODE
    pkt[JOIN_CLASS_OFFSET] = character_class
    pkt[JOIN_VERSION_OFFSET:JOIN_VERSION_OFFSET + 4] = \
        int(game_version).to_bytes(4, "little")
    pkt[JOIN_LOCALE_OFFSET] = locale
    return bytes(pkt)


@dataclass(frozen=True)
class JoinRequest:
    """One presentation at the join boundary. `token` is the ticket from
    the presentation carrier (gatehost.py's two-frame handshake on the
    real socket; the JSON boundary's ?ticket=). `join_info` carries the
    0x68 packet facts: `from_presentation` fills the pinned game_version
    (a harness presentation without bytes), `from_packet` parses the REAL
    0x68 bytes — the wave-80 shape the winsock gate reads."""
    token: str
    peer: str
    join_info: dict = field(default_factory=dict)

    @staticmethod
    def from_presentation(token: str, peer: str,
                          join_info: Optional[dict] = None) -> "JoinRequest":
        facts = {"game_version": D2NET_GAME_VERSION}
        facts.update(join_info or {})
        return JoinRequest(token=token, peer=peer, join_info=facts)

    @staticmethod
    def from_packet(token: str, peer: str, raw: bytes) -> "JoinRequest":
        """Parse the REAL 0x68 bytes into the join-info facts (raises
        BadJoinPacket on wrong size/opcode — the caller's carrier decides
        whether that is a refusal or a protocol error; the gate's
        evaluate_bytes refuses it bad-join-info)."""
        return JoinRequest(token=token, peer=peer,
                           join_info=parse_join_packet(raw))


@dataclass(frozen=True)
class JoinDecision:
    """The gate's verdict. `admitted` decisions carry the consumed grant;
    refusals carry one machine-readable `reason` (ticket reasons passthrough
    plus REASON_BAD_JOIN_INFO) — the SAME reasons the JSON boundary already
    answers with, so the winsock gate needs no new vocabulary."""
    admitted: bool
    reason: Optional[str] = None
    detail: str = ""
    grant: Optional[tickets.TicketGrant] = None

    @staticmethod
    def refused(reason: str, detail: str = "") -> "JoinDecision":
        return JoinDecision(admitted=False, reason=reason, detail=detail)


class D2NetJoinGate:
    """The host-side gate: evaluate() decides BEFORE the join path engages.

    Order of checks (each refusal short-circuits):
      1. the 0x68 join-info shape — the bytes must parse (evaluate_bytes)
         and game_version must be the pinned constant (a guest speaking a
         different protocol version is not our peer);
      2. the ticket, through the SAME TicketValidator the JSON boundary
         uses — single-use consumption, expiry, binding (unknown/expired/
         replay/wrong-game);
      3. (the game binding rides check 2 via `game=`).
    """

    def __init__(self, validator: tickets.TicketValidator, *,
                 game: Optional[str] = None,
                 clock: Callable[[], float] = time.time) -> None:
        self.validator = validator
        self.game = game
        self._clock = clock
        self.decisions: list[JoinDecision] = []

    def evaluate(self, request: JoinRequest) -> JoinDecision:
        version = request.join_info.get("game_version")
        if version != D2NET_GAME_VERSION:
            decision = JoinDecision.refused(
                REASON_BAD_JOIN_INFO,
                f"0x68 game_version {version!r} != {D2NET_GAME_VERSION}")
            self.decisions.append(decision)
            return decision
        try:
            grant = self.validator.validate(request.token, game=self.game,
                                            now=None)
        except tickets.TicketRefused as exc:
            decision = JoinDecision.refused(exc.reason, exc.args[0])
            self.decisions.append(decision)
            return decision
        decision = JoinDecision(admitted=True, grant=grant)
        self.decisions.append(decision)
        return decision

    def evaluate_bytes(self, raw: bytes, token: str, peer: str) -> JoinDecision:
        """The byte-level entry — the winsock-gate shape: parse the REAL
        0x68 bytes, then the pinned check order. A malformed packet
        refuses bad-join-info BEFORE the ticket leg (an unparseable peer
        burns no grant)."""
        try:
            request = JoinRequest.from_packet(token, peer, raw)
        except BadJoinPacket as exc:
            decision = JoinDecision.refused(REASON_BAD_JOIN_INFO, str(exc))
            self.decisions.append(decision)
            return decision
        return self.evaluate(request)


if __name__ == "__main__":
    seen: list[tickets.TicketGrant] = []
    authority = tickets.TicketAuthority(deliver=seen.append,
                                        clock=lambda: 1000.0, ttl=5.0)
    validator = tickets.TicketValidator(clock=lambda: 1000.0)
    gate = D2NetJoinGate(validator, game="g1", clock=lambda: 1000.0)
    grant = authority.mint("g1", "tester", "chara")
    validator.publish(grant)
    # The REAL 0x68 bytes: build -> parse round trip; the pinned shape.
    pkt = build_join_packet(1, locale=0)   # wave 80: class 1, locale 0
    facts = parse_join_packet(pkt)
    assert facts["opcode"] == D2NET_JOIN_OPCODE
    assert (facts["character_class"], facts["game_version"],
            facts["locale"]) == (1, D2NET_GAME_VERSION, 0)
    ok = gate.evaluate_bytes(pkt, grant.token, peer="127.0.0.1:1")
    assert ok.admitted and ok.grant is grant
    # The 0x68 shape leg fires before the ticket leg (bad bytes, forged
    # token: the PACKET leg refuses, no grant is burned).
    bad = gate.evaluate_bytes(b"\x67" + bytes(36), "f" * 32, peer="p")
    assert not bad.admitted and bad.reason == REASON_BAD_JOIN_INFO
    wrong_version = gate.evaluate_bytes(
        build_join_packet(1, game_version=13), grant.token, peer="p")
    assert not wrong_version.admitted and \
        wrong_version.reason == REASON_BAD_JOIN_INFO
    # Ticket legs passthrough (this token is consumed -> replay).
    replay = gate.evaluate_bytes(pkt, grant.token, peer="p")
    assert not replay.admitted and replay.reason == "replay"
    forged = gate.evaluate(JoinRequest.from_presentation("f" * 32,
                                                         peer="p"))
    assert not forged.admitted and forged.reason == "unknown"
    assert (D2NET_JOIN_OPCODE, D2NET_CREATE_OPCODE) == (0x68, 0x67)
    assert len(pkt) == D2NET_JOIN_PACKET_SIZE == 37
    print(f"d2net_join: self-check ok (0x{D2NET_JOIN_OPCODE:x} "
          f"game_version {D2NET_GAME_VERSION}, {D2NET_JOIN_PACKET_SIZE} B "
          f"packet parsed, reasons passthrough)")
