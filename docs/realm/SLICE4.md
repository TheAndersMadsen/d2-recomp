# REALM SLICE 4 — the D2Net join boundary over a real socket (2026-10-15)

Fourth vertical slice of the realm-protocol multiplayer path: D2NET_JOIN.md
§7's items 1-2 delivered in full — the slice-3 ticket gate stops being a
skeleton hook and hosts a boundary a REAL TCP peer walks, CROSS-PROCESS.
This is the first real integration of the realm path: a joining client
walks realm session -> ticket -> game-socket welcome -> first 0x53
snapshot decode, every hop over loopback TCP on 127.0.0.1 (the containment
domain the wave-80 lane already pins, TCPIP_SESSION.md), with the gate,
the realm, and the client in three different processes.

§7's items 3 (teardown close-code emission through the real shim) and 4
(multi-peer admission in one host process) are NOT in this slice and stay
owed — the list at the bottom.

Clean-room per `docs/LEGAL.md`: the 0x68 layout is byte-pinned by THIS
tree (packet_sizes_114b.json's cs table + tools/net/dissect.py describe());
the corpora are the MARKED synthetic fixtures. **No code or data was
imported from d2o/diablo.red/D2MOO/D2 Survivors.** Research-only round:
no guest boots, no run numbers consumed, `build/w82-run3/` untouched.

## What is implemented

| Module | Contents |
|---|---|
| `d2net_join.py` | **The REAL 0x68 parse (§7 item 1).** `D2NET_JOIN_PACKET_SIZE=37`, `JOIN_CLASS_OFFSET=7`, `JOIN_VERSION_OFFSET=8` (u32 LE), `JOIN_LOCALE_OFFSET=20` — the wave-80 wire shape, cross-checked in the test against the tree's own dissector (`dissect.describe`/`packet_size` decode OUR builder's bytes to JoinGame/37 B/v14). `parse_join_packet` is strict on size + opcode (a guest whose first packet is anything else is not our peer) and reads only the pinned fields, exactly like the dissector — no names/credentials are copied anywhere. `build_join_packet` is OUR clean-room builder of that layout (unexamined bytes stay zero), so the lane analog synthesizes the real shape end to end. `D2NetJoinGate.evaluate_bytes` is the byte-level entry: an unparseable packet refuses `bad-join-info` BEFORE the ticket leg — a malformed peer burns no grant (test: the same token admits with the real packet right after). |
| `gatehost.py` | **NEW (§7 item 2).** `GateHost` — the join boundary hosted on a real socket: `listen_local()` listener, accept loop on a thread, one peer at a time (§7 item 4 still owed). Grants are learned ONLY from the realm↔gameserver lane; every decision goes through the ONE `D2NetJoinGate` (join-info shape -> game-bound `TicketValidator`, single-use in exactly one place); every decision is persisted to the GATE LOG (JSONL, one record per decision: t/peer/admitted/reason/detail — §1's "gate log + traffic log" operator surface; tokens never enter it). `D2NetJoinClient` — the joining client's side of the presentation carrier. `run_gatehost_process` — the P2 process: registers `{"lane":"host", game, port}` (naming the gate's real socket), prints `{"port": N}` as the client's sync point, serves joins until its lane dies (a gameserver hosts nothing alone), then prints one JSON status line and exits 0. The welcome context is published BEFORE the grant (REVIEW_SLICE2-3 finding 16's ordering, applied at the source); a validated grant without context refuses clean `unknown` — never a KeyError into the accept loop. |
| `loopback.py` | **Wired.** `ticket_ttl` moves the mint budget (default `tickets.TICKET_TTL_S`); `lane_hosts` is the registry of hosts that registered on the lane — `createGame` routes `GameEntry.host` from it, so the registry's address is the hosting boundary's REAL socket (the SLICE2 ledger's address-routing TODO, closed). A co-located game keeps `"loopback"`; a pre-existing entry keeps its own address on joinGame. |
| `hosting.py` | **Wired.** The realm role reads the registration's `port` into `realm.lane_hosts`; `--ticket-ttl` exposes the mint budget (the expiry fault leg runs 3 s); `read_lane` publishes the welcome context before the grant (finding 16's one-line hardening, applied since the file was touched); `_walk` gained `join=` (joinGame for an already-hosted game — the fault legs re-request tickets). |

Tests: `tests/realm/gatehost_test.py` NEW (15);
`d2net_join_test.py` +7 (the byte parse, dissector cross-check, gate
byte-entry); `loopback_test.py` +2 (lane-host routing). Stdlib
`unittest`, `*_test.py` collection pattern, unchanged runners.

**Count at slice close: 252 passed + 4 skipped (256 total), 0 failures.**
Per-suite: d2net_join 21; d2s_meta 15; datahash 8; dataprofile 17+1 skip;
framing 16+1 skip; gatehost 15; loopback 37; membership 21; messages
40+1 skip; session 26; snapshot 19+1 skip; tickets 12; twoprocess 1;
wire 8. (d2s_meta 15 and membership 21 include the slice-3 review-fix
tests — SLICE3.md's ledger predates those commits.) Every pinned opcode
row still round-trips encode → JSON wire → decode.

## The presentation carrier (D2NET_JOIN.md §4's open point, decided)

D2's own 0x68 has no ticket field, and the adoption rejects carrying the
ticket inside D2's join-info fields. The token crosses in OUR host-side
pre-join exchange on the game connection — two frames on the framing shim
(the TODO(offsets) carrier, ADOPTION §9 Q13, replaced wholesale when a
real endpoint is chartered):

    C>S  1. TEXT   {"t": "open", "ticket": ...}  — the §1.7.4 ?ticket=
                                                    stand-in (slice 2's
                                                    first-frame shape);
    C>S  2. BINARY payload = the RAW 37-byte 0x68 join packet
                   (the wave-80 wire shape; the gate parses the real
                   bytes out of the payload).

The gate then decides — join-info shape, then the ticket, before anything
else crosses:

* **REFUSED**: the socket closes with NO bytes back. The joiner sees what
  any failed D2 TCP/IP join looks like (wave 80's own "Failed to join
  game" screen); no close code — a pre-join refusal never had a session
  (§5's mapping unchanged). The reason lands in the gate log.
* **ADMITTED**: the §1.7.4 game welcome (`cls` is blob-derived, delivered
  over the lane at mint time — the account-scoped vouch, slice 2), then
  the FIRST 0x53 snapshot as a BINARY frame whose payload is the raw
  world-state bytes (§1.7.4), then the §9-Q10 membership join report. A
  refused join reports nothing — the registry never moves for a peer the
  boundary rejected.

Carrier-malformations (no parsable open/join frames, a TEXT frame where
the 0x68 belongs) are a distinct gate-log-only reason,
`bad-presentation`: no decision state exists for them, so the ticket
vocabulary is not touched.

## What is proven over a real socket

Cross-process (P1 realm + P2 gatehost as OS processes, the client in the
test process — `tests/realm/gatehost_test.py::CrossProcessJoinTests`):

* **The full walk**: hello -> login -> selectChar -> createGame ->
  gameTicket over the realm socket; `open + 0x68` presentation to the
  gate; welcome (`cls` "pal", seed, game shape) -> IN_GAME on the pinned
  machine; first 0x53 decoded (tick 0, the joiner's unit).
* **Address routing**: the gameTicket envelope's registry shape names the
  gate's real socket (`game.host == "127.0.0.1:<gate port>"`) — the
  registry's `host` field is the hosting boundary's listener, learned
  from the lane registration.
* **Membership is the host's word, cross-process**: the registry's
  players count reads 1 only after the boundary admitted (never at
  mint), and 0 again after the peer leaves; the lane carries the reports
  and the acks BOTH ways (`membership` / `membership-ack` opcodes on
  both lane logs, seq contiguous).
* **Fault: wrong-game ticket** — a fresh ticket minted for a game the
  gate does not host (delivered over the same lane, published by the
  same validator): refused `wrong-game`; clean close, nothing back.
* **Fault: expired ticket** — a fresh g1 ticket presented after its TTL
  (the realm ran `--ticket-ttl 3.0`): refused `expired`.
* **Fault: host killed mid-join** — the presentation half-done (open
  sent, no 0x68 yet: the gate can never admit), the host SIGKILLed: the
  client gets a clean connection error — never a hang, never a welcome —
  and the registry never moved for the killed peer.
* **The operator surface**: the gate log records exactly
  `[(admitted), (wrong-game), (expired)]` for the three presentations —
  readable after the kill (flush per line); tokens never appear in it.
* **The traffic-log precedent**: JSONL, contiguous seq from 0, on the
  realm socket, the game socket (both ends), and the lane; the raw 0x68
  rode 37-byte binary frames; exactly ONE first-snapshot (23 B) crossed.

In-process over the same socket classes (`GateHostSocketTests`): every
refusal leg at the socket — forged (`unknown`), replayed (`replay`),
wrong-game, expired (injected clock), bad 0x68 bytes
(`bad-join-info`, grant NOT burned, admits right after with the real
packet), wrong pinned version (`bad-join-info`), carrier-malformed
(`bad-presentation`), validated-grant-without-context (clean `unknown`,
the finding-16 posture), client vanishing mid-presentation (gate-log
record, grant never evaluated); plus single-use through the ONE
validator and the §1.7.4 URL form resolving against the gate.

## The delta to a native host (the honest gap)

What separates this from the wave-80 lane (TCPIP_SESSION.md) — each item
is the next work, not a surprise:

1. **The transport is our Python lane analog, not the corpus guest's
   winsock calls.** The real intercept is `runtime/src/
   winsock_adapters.c` (containment + per-call JSONL with exact bytes);
   our gate reads the same SHAPE of stream one level up, over plain
   loopback TCP. Wiring the gate into the adapter layer is the winsock
   slice's work.
2. **The peer is not D2Net.** The 0x68 comes from OUR builder of the
   pinned layout; a real corpus client speaks the whole protocol — the
   S>C `0xAF` compression greeting + Huffman stream, `0x6D` keepalives,
   `0x6C` save upload, `0x6B` join-act — none of which our shim carries
   yet. The gate only needs the FIRST packet, which is exactly the part
   pinned.
3. **The client is our RealmSession + D2NetJoinClient, not D2Client** —
   no guest UI, no "Failed to join game" screen; the refusal surfaces as
   a clean connection error in the harness.
4. **The carrier is the framing shim**: the 0x68 rides INSIDE a binary
   frame, not as raw stream bytes at a socket read (§9 Q13). The bytes
   the gate parses are the real packet; the envelope around them is
   ours, replaced when a network endpoint is chartered.
5. **Teardown close codes** (4005/1006) are still loopback-harness-only
   (§7 item 3) — the gate emits none (pre-join refusal carries none by
   design; an ADMITTED session's teardown through THIS shim is owed).
6. **One peer at a time** (§7 item 4): the gate is per-connection
   already; concurrent admissions in one host process are owed, with
   them the multi-game registry.
7. **`GameEntry.host` is loopback truth** — the routing exists (registry
   names the boundary), the address is always 127.0.0.1.

## Pinned vs TODO (delta from SLICE3.md)

**Newly pinned (adoption-level, under test):** the 0x68 wire layout
(37 B; class @+7, version u32 LE @+8..11, locale @+20) and its
parse/build; the gate's byte-level entry (`bad-join-info` before any
ticket consumption); the presentation carrier (two-frame handshake) and
its refusal semantics (close with nothing back, no close code);
`bad-presentation` as a gate-log-only reason; the gate-log record shape
(decision, peer, reason — never tokens); the first-snapshot truth
(tick 0, the joiner's unit, motion/life only); lane registration naming
the gate port; registry `host` routing from `lane_hosts`; `ticket_ttl`
as a realm knob (the pinned default unchanged).

**Still TODO (carried honestly):**

| Where | Field | Note |
|---|---|---|
| framing | carrier header (kind @+0, u32 LE len @+1..4) | our WS shim; replaced when a network endpoint is chartered (§9 Q13) |
| snapshot | record byte +15; hp rounding; subtile fractions | §9 Q1/Q5 |
| messages | realm `welcome` payload | "'held as the connect() result" — content unpinned |
| messages | `channel`/`channels`/`ladder`/presence-push payloads; game-socket error codes; `badCredentials`-family codes | only `dataMismatch`/`serverBusy` named |
| messages | client→server game commands | §1.7.4 open-set verbs, no pinned envelope |
| d2s_meta | the ladder bit in the .d2s status byte; `convertChar` rewrite | §9 Q7 — still deferred |
| session | hello.client for OTHER clients | ours is frozen; the override knob remains |
| membership | stale-view eviction | reported, not acted on (§9 Q3's scale-out question) |
| tickets | TICKET_TTL_S value | ours (60 s); revisit with real RTT data |
| d2net_join | teardown close-code emission through THIS shim (4005/1006) | §7 item 3 — owed |
| d2net_join | multi-peer admission in one host process | §7 item 4 — owed (the gate is per-connection already) |
| d2net_join | the winsock-adapter intercept (exact-bytes reads at the C layer) | the native-host delta, item 1 above |

## Test ledger

Slice 3 closed at 225 passed + 4 skipped. Slice 4:

* NEW suite: `gatehost_test` (15: 12 socket-level gate legs — admit,
  single-use, URL form, and every refusal reason proven at the socket —
  plus the first-snapshot shape, the cross-process walk with all three
  fault legs, and the clean lane-EOF exit).
* `d2net_join_test` +7 (layout round trip, dissector cross-check,
  size/opcode/range refusals, `from_packet`, `evaluate_bytes` admit +
  packet-leg-before-ticket with the unburned-grant proof).
* `loopback_test` +2 (lane-host routing; co-located literal preserved).
* Skipped (4, unchanged): the three slice-2 TODOs (framing carrier
  header, snapshot +15, realm welcome payload) + the real-corpus
  end-to-end when no run lane artifact exists.

Slice 3's ledger said 225+4; the slice-3 review fixes (ce7244f5,
ec99cf9f, bf4d8b4f) grew d2s_meta/membership before slice 4 started, so
this slice's base was 228+4.

## Not in slice 4 (the honest boundaries)

§7 items 3-4 (close codes through the real shim, multi-peer admission);
the winsock-adapter intercept; presence PUSH to clients; `convertChar`/
ladder verification (§9 Q7); scale-out/stale eviction (§9 Q3); no
WebSocket endpoint, no account store (§7 of the adoption); no in-game
client->server commands; the host's own 0x67 create-game path (the gate
admits joiners; the HOST's own client is the D2Net speaker a later lane
wires). Research-only: no guest boots, no run numbers, `build/w82-run3/`
untouched, `tools/mpq.py` untouched (another worker owns it).

## Reproduction (repository root)

```sh
python3 -m unittest discover -s tests/realm -p "*_test.py"   # 252+4 skip
python3 tests/realm/gatehost_test.py                         # the socket gate, alone
python3 tests/realm/twoprocess_test.py                       # the slice-2 lane, alone
for m in datahash dataprofile d2s_meta tickets framing snapshot \
         messages session loopback wire membership d2net_join gatehost; do
  (cd tools && python3 -m realm.$m); done                    # self-checks
python3 tools/repo_guard.py tree                             # clean
```
