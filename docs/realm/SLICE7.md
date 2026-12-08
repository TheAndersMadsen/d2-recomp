# REALM SLICE 7 — the guest-side close consumer + multi-game lane registrations (2026-10-15)

Seventh vertical slice of the realm-protocol multiplayer path: SLICE6's
next-slice list named three items. Item 1 — the C-side gate hook and
teardown emitter — stays chartered separately (its proof needs the
guest-boot lane; this remains a research-only round, so
`runtime/src/winsock_adapters.c` is untouched). Items 2-3 are THIS
slice, the harness deltas SLICE6's ledger carried:

* **the guest-side close-code consumer** (the remaining gap to the
  live guest adapter, guest half): `session.py` reads
  `{"t":"close","code":N}` on the game socket and maps 4005/1006 onto
  the §5.4 reconnect decision — refetch-and-rejoin, never a reused
  token;
* **multi-game lane registrations**: several gatehost processes (one
  per game) registering on ONE realm lane — `lane_hosts` routing
  already named the mechanism; the realm-side proof was the remaining
  harness delta before the boot lane.

The full-flow sentence this slice closes: the guest walks in over a
REAL socket, consumes the boundary's REAL teardown close, burns its
spent ticket, refetches, and rejoins — hosted the second time by a
DIFFERENT process's boundary on the same lane — and the registry
follows the account per game.

Clean-room per `docs/LEGAL.md`: the close envelope and vocabulary are
the tree's own pins (`messages.py` §1.7.4 + ADOPTION §5.5); the 0x68
bytes are OUR clean-room builder of the wave-80 layout. **No code or
data was imported from d2o/diablo.red/D2MOO/D2 Survivors.**
Research-only round: no guest boots, no run numbers consumed,
`build/w82-run3/` untouched, `tools/mpq.py` and
`tools/fleet/wp_coldplains.py` untouched (other workers own them).

## What is implemented

| Module | Contents |
|---|---|
| `messages.py` | **The teardown envelope is a PINNED opcode.** `close` in GAME_S2C: required `code`; the vocabulary is exactly the pinned pair (4005 `CLOSE_SERVER_STOPPED` / 1006 `CLOSE_CONNECTION_LOST`) — anything else is refused at the shape layer, same place the constants live. A pre-join refusal emits NOTHING (§5), so no third code exists to speak. Registry-driven round-trip covers the row automatically; 48 rows now. |
| `session.py` | **The close consumer (slice 7's guest half).** `on_game_envelope({"t":"close",...})` — legal ONLY from IN_GAME (welcome precedes any teardown; a close in JOINING/TICKETED is a protocol violation because a refusal never emits), shape+vocabulary checked through the registry, recorded in `session.teardowns`. New stage **GAME_CLOSED** (between IN_GAME and FAILED). The close BURNS the ticket in hand (`session.ticket = None` — the machine has no spent token to re-present; `open_game_socket` refuses until a fresh `gameTicket` re-arms it via the new GAME_CLOSED→TICKETED transition). `reconnect_plan()` states §5.4's decision from the LAST teardown: `{"action":"refetch-and-rejoin","freshTicket":True,"reuseTicket":False,"code":N,"saved":bool}` — `reuseTicket` is False for EVERY code. |
| `loopback.py` | **The loopback boundary carries the SAME shim.** `close_game` now emits the `{"t":"close","code":N}` envelope on the game wire (transcripted `game-s2c`, the code still the truth about the save) and ends the game socket — no world state after the teardown spoke. `LoopbackDriver.close_game` drains it in the SAME step (the machine lands GAME_CLOSED here, never a teardown frame queued for a later walk to misattribute); `pump` drains the game wire unconditionally (in-memory recv never blocks). |
| `hosting.py` | **Multi-game lane registrations (item 3).** `run_realm_process --hosts N`: N sequential `{"lane":"host"}` registrations on the ONE lane listener before any client traffic (N=1 default = the slice-2 topology, unchanged — twoprocess_test rides it); duplicate game registrations refused (one boundary per game). Routing: with SEVERAL registrations each mint delivers to its OWN game's boundary (a g1 grant reaches g1's validator ONLY); with the single-boundary topology that boundary stays the lane's only addressee — an off-game grant is THAT gate's `wrong-game` refusal (the slice-4 fault leg's vocabulary keeps its teeth). `pump_lanes`: every boundary's membership reports feed the ONE registry, acked on the same port — all lane ports owned by the realm's serve loop (one owner thread), so the SHARED lane traffic log's seq stays contiguous. |

## The guest-side mapping (adapter facts in hand, guest half)

The boundary already selects the code from the tap's end facts
(SLICE6.md); the guest now consumes it. The pinned decision:

| close code | what it means (ADOPTION §5.5) | machine lands | reconnect_plan |
|---|---|---|---|
| `4005` | "server stopped, saved up to the last moment" (the peer's own goodbye) | `GAME_CLOSED`, ticket burned | `saved=True`, refetch-and-rejoin |
| `1006` | "connection lost, saved up to the last few seconds" (truncated tail / reset / deadline) | `GAME_CLOSED`, ticket burned | `saved=False` — expect possible rollback, refetch-and-rejoin |
| any other | not a teardown this lane speaks | `MessageError` at the shape layer | — |
| close before welcome | a refusal never emits — cannot happen honestly | `SessionError` | — |

The §5.4 rule is ENFORCED, not advised: the burn means the machine
cannot re-present a spent token even if it wanted to; the fresh
`gameTicket` re-arms it (GAME_CLOSED → TICKETED), and a stale realm
resend is the GATE's teeth anyway — re-presenting a consumed token at
the boundary refuses `replay` with nothing back (proven live, below).

## What is proven (25 new tests)

`tests/realm/session_close_test.py` (NEW, 15) — the machine + the
loopback full flow:

* **consumer legs (8)** — 4005 lands GAME_CLOSED with the plan
  `saved=True`; 1006 records the unsaved truth; the close BURNS the
  ticket in hand (`open_game_socket` refuses); close requires IN_GAME
  (TICKETED and JOINING reject — §5's asymmetry); nothing but a fresh
  ticket speaks after GAME_CLOSED (a second welcome, a second close:
  garbage); malformed closes (no code / 4004 / string code) are shape
  violations at the registry layer; close on the REALM socket is an
  unexpected opcode (game-socket vocabulary only); `reconnect_plan`
  needs a teardown;
* **refetch legs (3)** — the fresh mint re-arms and the walk repeats to
  IN_GAME; the stale-resend layering pinned honestly (the machine holds
  what a stale realm resends; the GATE's single-use is the teeth —
  proven live below); a second close appends and the plan reads the
  LAST teardown;
* **loopback full flow (4)** — the close crosses the wire and the
  machine consumes it (4005, registry leave rides the same close, no
  world state after); 1006 full flow; the refetch rejoins on a FRESH
  grant (2 mints, tokens differ, the SPENT token dead at the boundary =
  `replay`); the queued [welcome, close] pair walks in wire order.

`tests/realm/messages_test.py` (+5) — the teardown envelope pinned:
shape + round-trip; missing `code` refused; outside the vocabulary
(1000/4004/4006/"4005"/None) refused; both pinned codes encode;
game-socket-only (no `close` sample on the realm socket).

`tests/realm/gatehost_teardown_test.py` (+2) — the live socket, guest
side:

* the orderly 4005 leg: the REAL close frame drives the machine to
  GAME_CLOSED (teardown recorded, ticket burned, plan saved=True), then
  the §5.4 refetch re-arms on a FRESH mint and the gate re-admits it —
  while the SPENT token re-presented over a NEW connection is refused
  `replay` with nothing back (decisions `[T,T,F]`, teardowns
  4005+4005, membership joined/left/joined/left);
* the deadline 1006 leg: the unsaved decision lands (`saved=False`,
  `reuseTicket=False` for EVERY code).

`tests/realm/adapter_tap_test.py` (+2) — the replayed close drives the
SAME guest decision: the recorded welcome+teardown frames through
`RealmSession` land GAME_CLOSED with the end-fact-selected code — the
orderly (closesocket) replay says 4005/saved, the truncated-tail replay
says 1006/unsaved. Recorded bytes and live socket are ONE vocabulary,
guest side now proven like the host half already was.

`tests/realm/multilane_test.py` (NEW, 1) — item 3, cross-process:

* TWO gatehost PROCESSES register g1+g2 on the ONE lane (`--hosts 2`,
  both before any client traffic); ONE client session creates g1, and
  its grant presented at the g2 gate is refused with NOTHING back
  (`unknown` there — the token never crossed to that process);
  the right gate admits; the boundary's word crosses the lane to the
  ONE registry (`_await_players` polls the realm's own games list);
  the guest consumes the live 4005 teardown (GAME_CLOSED, burned) and
  the registry shows the leave; the §5.4 refetch creates g2 and rejoins
  — hosted by the OTHER process — on a FRESH grant (tokens differ);
  per-game counts stay per-game through one registry (g1 stayed 0
  through the g2 admission); gate statuses: g1 `[admitted]`, g2
  `[unknown, admitted]`, both teardown 4005, both saw registry acks 1
  and 0; gate logs decisions-only, tokens never enter; the SHARED lane
  log is seq-contiguous with 2×host, 2×hosted, 2×ticket and membership
  traffic from both games.

## Pinned vs TODO (delta from SLICE6.md)

**Newly pinned (under test):** the teardown close envelope as a
registry opcode (vocabulary exactly 4005/1006, refused at the shape
layer elsewhere); the guest-side close consumer legal only from
IN_GAME; the GAME_CLOSED stage; the burn (no in-hand token survives a
close; reopen needs a fresh gameTicket via GAME_CLOSED→TICKETED);
`reconnect_plan`'s decision shape (`refetch-and-rejoin`, `reuseTicket`
False for every code, the save truth riding the code); the loopback
boundary emitting the same shim as the winsock-lane gate; multi-game
lane registrations with per-game delivery routing (cross-game
presentation = `unknown` at the other process) and the single-boundary
fallback that keeps `wrong-game` reachable; one registry fed by every
boundary's reports over the one lane; duplicate registrations refused.

**Still TODO (carried honestly):**

| Where | Field | Note |
|---|---|---|
| winsock_adapters.c | the LIVE C-side gate hook + teardown emitter | unchanged — needs the guest-boot lane, chartered separately; the harness contract it must satisfy is pinned HERE (the guest consumer + the schema) |
| session | the reconnect DRIVER loop | `reconnect_plan()` states the decision; an automatic walk (timer, retry budget) is driver harness work, not machine work |
| messages | realm `welcome` payload; channel/ladder/presence; game-socket error codes | slice-2 TODOs unchanged |
| framing | carrier header (kind @+0, u32 LE len @+1..4) | our WS shim; §9 Q13 unchanged |
| snapshot | record byte +15; hp rounding; subtile fractions | §9 Q1/Q5 unchanged |
| tickets | TICKET_TTL_S value | ours (60 s); revisit with real RTT data |
| hosting | several realm CLIENTS in one process | the realm serves ONE client connection (the pinned topology); multi-client serving would need a select loop — not needed for the boot lane |

## Next slice (dependency order)

1. **The C-side gate hook + teardown emitter** (unchanged from
   SLICE5/6's list, still chartered separately): `d2r_winsock` grows
   the gate callback the pinned schema already contracts (adopt-time,
   first-read-time, close-time) and emits the close through the real
   shim; the guest-side consumer it must satisfy is now PROVEN end to
   end — the emitter only has to match the vocabulary this slice
   pinned.
2. **The guest reconnect driver**: a harness loop that acts on
   `reconnect_plan()` (fresh mint → re-present → re-walk) with a retry
   budget — the machine-side rules are done; the driver is what a boot-
   lane guest would run.
3. **Multi-game REGISTRY visibility**: the cross-game InGame overlap
   was proven in-process (slice 6) and the per-game counts cross-
   process (slice 7); the remaining delta is the realm-side PUSH of
   presence to clients (userUpdate), which is a slice-2 TODO surface.

## Test ledger

Slice 6 closed at 302 passed + 4 skipped (306 total). Slice 7: +25
(messages +5, session_close 15 NEW, gatehost_teardown +2, adapter_tap
+2, multilane 1 NEW). **Count at slice close: 327 passed + 4 skipped
(331 total), 0 failures.**

Per-suite: adapter_tap 40 (+2); d2net_join 21; d2s_meta 15; datahash
8; dataprofile 17+1 skip; framing 16+1 skip; gatehost 15;
gatehost_concurrency 3; gatehost_teardown 6 (+2); loopback 37;
membership 21; messages 45 (+5)+1 skip; multilane 1 (NEW);
session_close 15 (NEW); session 26; snapshot 19+1 skip; tickets 13;
twoprocess 1; wire 8. Every pinned opcode row still round-trips
encode → JSON wire → decode (48 rows).

## Not in slice 7 (the honest boundaries)

No C changes (`runtime/src/winsock_adapters.c` untouched — the live
intercept and emitter need the guest-boot lane, chartered separately);
no guest boots, no run numbers, `build/w82-run3/` untouched;
`tools/mpq.py` and `tools/fleet/wp_coldplains.py` untouched (other
workers own them); no automatic reconnect driver (the plan is stated,
the walk is the driver's); no WebSocket endpoint, no account store, no
in-game client->server commands, no presence PUSH, no
convertChar/ladder (§9 Q7), no scale-out (§9 Q3), no multi-client
realm serving; the D2Net protocol beyond the first packet stays the
corpus client's side.

## Reproduction (repository root)

```sh
python3 -m unittest discover -s tests/realm -p "*_test.py"   # 327+4 skip
python3 tests/realm/session_close_test.py                    # the guest consumer + loopback flow
python3 tests/realm/gatehost_teardown_test.py                # the live close the guest reads
python3 tests/realm/adapter_tap_test.py                      # the replayed close drives the same decision
python3 tests/realm/multilane_test.py                        # two gatehost processes, one lane
python3 tests/realm/twoprocess_test.py                       # the N=1 topology, unchanged
cd tools && python3 -m realm.session                         # self-check (walk ends GAME_CLOSED)
python3 tools/repo_guard.py tree                             # clean
```
