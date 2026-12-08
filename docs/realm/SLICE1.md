# REALM SLICE 1 — the framing layer (2026-10-15)

First vertical slice of the realm-protocol multiplayer path
(`docs/fleet/REALM_PROTOCOL_ADOPTION.md`, "the adoption spec"). Clean-room
from the protocol map in `docs/fleet/RESEARCH_BROWSER_D2_BUNDLES.md`
§1.6–§1.8 ("BUNDLES" below): **no code or data was imported from
d2o/diablo.red/D2MOO/D2 Survivors** — the JS bundles were read as a spec,
and this package is written from that spec text only (per `docs/LEGAL.md`).

## What is implemented (`tools/realm/`)

| Module | Contents |
|---|---|
| `datahash.py` | FNV-1a-32 `data_hash()` over an ordered table list, 8-hex rendering; `dataMismatch` constant (BUNDLES §1.4, §1.7.1) |
| `framing.py` | length-prefixed text/binary frame carrier + incremental `StreamFramer` — our WebSocket-framing shim, since d2o inherits framing from RFC 6455 and the spec pins only frame *content* |
| `snapshot.py` | the byte-pinned 0x53 world-snapshot codec: 7 + 16N bytes, u32 LE tick, u16 unitCount, 16 B/unit (id, x/y /16 fixed, 64-dir, 23-name mode enum, frame, animRate<<2, hp 0..255, flags); strict decoder; hp quantizer; subtile→fixed helper |
| `messages.py` | the `{t: opcode}` envelope registry — **47 (socket, direction, opcode) rows**, every message type BUNDLES §1.7.1–§1.7.4 documents, with required/optional fields, per-row BUNDLES refs, pinned protocol constants (version 1; 8 s connect / 10 s RPC / 10 s ping / 20 s forgot / 5 s games-poll; maxPlayers ≤ 8; account-name regex; presence bitmask 1/2/4/8/16; close codes 4005/1006; `dataMismatch`/`serverBusy`; `__leaving__`), the request→reply pairing table, and §1.7.4 game-ticket URL resolution |
| `session.py` | client state machine: `DISCONNECTED → CONNECTING (hello) → CONNECTED (welcome) → REALM_READY (ready) → AUTH_PENDING → AUTHENTICATED` (incl. the login-QUEUE branch: `queue`/`leaveQueue`/admission) `→ CHAR_SELECTED → TICKETED (gameTicket, fresh-ticket reconnect refresh) → JOINING → IN_GAME (game-socket welcome)`; error envelopes rewind to the pre-request state, connect-stage errors are fatal |
| `loopback.py` | in-memory realm + (first) game server speaking both sides over the framing layer: hello dataHash gate, ready push, login, chars, game registry + tickets, out-of-band ticket validation at the game boundary, pinned game welcome `{you, game, cls, seed}`, 0x53 snapshot frames, close-code-true teardown, full both-way transcript (the wave-80 traffic-log precedent) |

Tests: `tests/realm/{datahash,framing,snapshot,messages,session,loopback}_test.py`
— stdlib `unittest`, glm_wave2 style, runnable standalone, via
`python3 -m unittest discover -s tests/realm -p "*_test.py"`, and under
pytest (`*_test.py` is a default pytest collection pattern; verified with
pytest 9).

**Count at slice close: 115 passed + 6 skipped (121 total) + 118 round-trip
subtests — 0 failures under both runners.** Per-suite: datahash 8; framing
15+1 skip; snapshot 18+1 skip; messages 32+4 skip (+118 subtests, one per
pinned opcode row); session 25; loopback 18. Every opcode the spec pins
gets an encode/decode round-trip (the registry itself is the checklist — a
new row without a sample fails the suite).

## Pinned vs TODO

**Pinned (byte- or field-exact from BUNDLES/adoption spec, under test):**
the 0x53 snapshot layout and its 23-name mode enum; FNV-1a-32 basis/prime
and 8-hex rendering; the `{t}` envelope shape and all 47 opcode rows'
required fields; hello `version=1` + `dataHash` 8-hex + the dataMismatch
refusal; the timers above; maxPlayers ≤ 8; the account-name regex and ≥3-char
passwords; presence bitmask; `__leaving__`; close codes 4005/1006; the
game-ticket URL form `url + "?ticket=" + enc(ticket)`; the game-socket
welcome's `{you, game{name,difficulty,expansion,hardcore}, cls, seed}`;
the games[]/gameDetail/ticket.game registry entry shape (adoption spec §5.1:
name, difficulty, expansion, hardcore, players ≤ 8, host). **No checksums
anywhere**: the spec says TLS is the only crypto layer (no message MACs) —
the carrier adds none, and the only checksum-shaped value is the dataHash.

**TODO (unpinned by either doc; encoded with explicit TODO offsets/paths,
their tests SKIPPED — never claimed as coverage):**

| Where | Field | Note |
|---|---|---|
| framing | header layout: kind @+0, u32 LE len @+1..+4 | OUR WS shim; replace wholesale when a network endpoint is chartered (adoption §9 Q13) |
| snapshot | record byte +15 | unnamed 16th byte — reserved=0 until confirmed (adoption §9 Q1) |
| snapshot | hp rounding mode; subtile fraction offsets | `quantize_hp` round-half; path-struct fraction offsets unpinned (adoption §9 Q5) |
| messages | `hello.data` (dataProfile schema) | §1.4 describes categories, pins no schema; ours = FNV over the COMPILED corpus, table set/order at the call site (adoption §9 Q9) |
| messages | realm `welcome` payload | "'held as the connect() result" — content unpinned |
| messages | `chars[]` / `charSelected.char` element schema | adoption §6 routes real chars through .d2s + metadata (slice 2) |
| messages | `gameTicket.ticket` token format; single-use/expiry; realm↔gameserver channel | harness mints `ticket-N-<game>`, single-use for now (adoption §9 Q2) |
| messages | `channel`/`channels`/`ladder`/presence-push payloads; game-socket error codes; `badCredentials`-family codes | only `dataMismatch`/`serverBusy` are named in the spec |
| session | `hello.client` value | we send `d2recomp` (adoption choice); d2o sends `d2web` |
| messages | client→server game commands (`move`, `cast`, `item`, …) | §1.7.4 lists open-set verbs, no pinned envelope — Track-B-sized, deferred |

## Not in slice 1 (the honest boundaries)

No network (loopback only — winsock/WSS endpoint is a later slice, and the
containment question is adoption §9 Q13); no account store/scrypt/presence
persistence (server-side realm, adoption §7); no .d2s char metadata; no
JSON event/command surface or snapshot *encoder over live game state*
(those need the host-side pins of adoption §4/§8, Track A diagnostic lane);
no timers enforced (constants pinned, the driver owns clocks); no login
queue on the harness (machine branch is under test; the server side ships
when scale-out exists).

## Next slice (proposal)

1. **Char surface**: .d2s blob storage + blob-derived metadata
   (name/class/level/HC/expansion/ladder flags — adoption §6, §9 Q7), chars
   elements become pinned-by-adoption, tests un-skipped.
2. **Ticket reality**: mint/validate between TWO processes over the existing
   wave-80 winsock lane (adoption §5.2's D2Net-join-boundary gate),
   expiry + reconnect mapping onto D2's rejoin/ghost semantics (§9 Q2).
3. **dataHash policy**: define table set/order over `excel_compile.c`
   output; wire the real hello gate into a hosting process (§9 Q9).
4. **dataProfile + client identity**: freeze ours; confirm the realm-side
   refusal UX (`dataMismatch` → import prompt analog).
