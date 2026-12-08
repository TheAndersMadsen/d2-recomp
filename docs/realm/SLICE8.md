# REALM SLICE 8 — the guest reconnect driver (2026-10-15)

Eighth vertical slice of the realm-protocol multiplayer path: SLICE7's
next-slice list named three items. Item 1 — the C-side gate hook and
teardown emitter — stays chartered separately (its proof needs the
guest-boot lane; this remains a research-only round, so
`runtime/src/winsock_adapters.c` is untouched). Item 3 — presence
PUSH — rides a slice-2 TODO surface (the realm `welcome` payload is
still unpinned). Item 2 is THIS slice:

* **the guest reconnect driver** (`reconnect.py`): the harness loop
  that ACTS on `reconnect_plan()`'s §5.4 decision — fresh mint →
  re-present → re-walk — with a retry budget. The machine-side rules
  were done in slice 7 (the close consumer, the burn, the decision);
  the driver is what a boot-lane guest would run when its game socket
  tears down.

The full-flow sentence this slice closes: the guest consumes the REAL
teardown close, and a driver loop — not a test's hand-written next
three calls — refetches a FRESH grant, re-presents it, re-walks to
IN_GAME, spends one budget step per refusal, and gives up honestly
when the budget is out.

Clean-room per `docs/LEGAL.md`: the driver is our own harness loop; the
§5.4 refetch rule and the close vocabulary are the tree's own pins.
**No code or data was imported from d2o/diablo.red/D2MOO/D2
Survivors.** Research-only round: no guest boots, no run numbers
consumed, `build/w82-run3/` untouched, `tools/mpq.py` and
`tools/fleet/wp_coldplains.py` untouched (other workers own them).

## What is implemented

| Module | Contents |
|---|---|
| `reconnect.py` | **The driver (NEW).** `ReconnectDriver(session, refetch=…, present=…, budget=RECONNECT_BUDGET, delay=…)` — transport-agnostic: the two injected hooks are the harness (refetch: the fresh-mint round trip, machine ends TICKETED; present: the §1.7.4 handoff with the token in hand, machine ends IN_GAME; refusals raise after the adapter rewinds JOINING→TICKETED). `run()` is legal ONLY from GAME_CLOSED — from IN_GAME a run would be a spurious reconnect even with the last teardown still readable; anywhere else has no teardown to act on. Each attempt = one refetch→present cycle: a refusal (expired/replayed token at the boundary, or a refused refetch) spends exactly ONE budget step, lands in the ledger (`{"attempt", "stage", "reason"}` — TOKEN-FREE, the gate log's contract), and the next attempt refetches anew. Budget out → `{"action":"give-up","attempts","stage","reason","code","saved"}` with the machine resting where the walk left it (TICKETED holding the last dead mint, or GAME_CLOSED after a refetch refusal) — the next fresh gameTicket re-arms it exactly as always; give-up is the ledger's word, not a new lock. Success → `{"action":"rejoined","attempts","code","saved"}`. `budget` counts ATTEMPTS, deterministic, no wall clock (the tree's driver style); `delay(attempt)` is the injectable timer slot, called between attempts only — the default never waits. `over_loopback(driver, game=…)` wires it to the loopback harness. |

## The discipline (what the driver adds to slice 7's rules)

* **Refetch before EVERY present.** The driver never carries the
  burned token and never carries one token twice — structurally, by
  putting a refetch in front of each attempt. The layering stays
  honest (slice 7's pin): the driver does NOT vet mints — it cannot
  tell a fresh mint from a stale realm resend any better than the
  machine can; a stale resend that reaches the boundary is still the
  GATE's `replay` teeth, and the budget simply spends an attempt.
* **The token is the re-arm signal, not the state.** The §5.4 re-arm
  transition is TICKETED → TICKETED — the STATE does not move, so a
  state-wait alone cannot see the fresh mint. The loopback refetch
  pumps until the TOKEN IN HAND is new. (Found live: a `run_until
  (TICKETED)` after a failed attempt is a NO-OP — the machine already
  rests TICKETED on the dead mint — and the driver re-presents the
  DEAD token; the boundary answers `replay`. Pinned as the adapter's
  contract, proven then fixed.)
* **One machine touch, zero machine reach-ins.** The driver reads
  `session.ticket` after each refetch and counts attempts; it writes
  no machine state. The rewind on refusal is the ADAPTER's job (the
  LoopbackDriver contract), exactly as for a first join.

## What is proven (15 new tests)

`tests/realm/reconnect_test.py` (NEW, 15) — three layers:

* **the budget loop, machine level (9)** — one attempt rejoins
  (result shape exact, ledger `[{"attempt":1,"stage":"present",
  "reason":None}]`); the presented tokens are ONLY the scripted fresh
  mints — the burned token never carried, none carried twice, one
  refetch per attempt; `run()` refuses from IN_GAME (with a prior
  teardown still readable — a spurious reconnect) and from TICKETED;
  nothing runs without a teardown (GAME_CLOSED is reachable only
  through a close, so the state guard stands first; `reconnect_plan`'s
  own guard is defense in depth); the expired first mint spends one
  attempt and attempt 2 rejoins (`reason:"expired"` in the ledger);
  persistent refusal exhausts budget 3 → give-up naming stage+reason,
  delays fired exactly `[2, 3]`, machine rests TICKETED on the last
  dead mint; budget 1 gives up after a single attempt; a REFUSED
  REFETCH (stage `refetch`) spends its attempt and the retry rejoins —
  attempt 1 never presented; the ledger is token-free (decisions
  only);
* **the full flow over the loopback boundary (5)** — close 4005 →
  driver rejoins on a FRESH grant (token ≠ spent, 2 mints issued,
  players back to 1, InGame bit set, ledger one clean attempt); close
  1006 → the rejoin carries `saved=False, code=1006`; a REAL TTL lapse
  (injectable clock past the fresh grant's expiry before the present)
  → `expired` refusal, attempt spent, the fresh second mint admitted
  — and the first token is still dead at the boundary (`expired` on a
  forced re-present); EVERY mint lapsed → give-up over the real
  boundary (2 attempts, 3 mints total, players 0, no InGame); the
  game gone → every refetch refused `noGame`, give-up at stage
  `refetch`, the machine rewound to GAME_CLOSED both times;
* **the live gate (1)** — the driver over a REAL socket: the gate's
  teardown close drives the machine to GAME_CLOSED (ticket burned),
  the driver's refetch mints FRESH over the authority, the
  presentation re-walks the live boundary to IN_GAME (rejoined,
  attempts 1, ledger token-free), the SPENT token re-presented by a
  zombie connection is refused `replay` with nothing back (the gate's
  teeth, never needed), and the second session's orderly end is the
  host's word (decisions `[T,T,F]`, teardowns 4005+4005, membership
  1,0,1,0).

## Pinned vs TODO (delta from SLICE7.md)

**Newly pinned (under test):** `run()`'s legality (GAME_CLOSED only);
the refetch-before-every-present discipline (the burn never re-carried,
no token twice, one refetch per attempt); attempt-budget semantics (a
refusal — expired, replayed, refused refetch — spends exactly one
step); the give-up shape (stage + reason + the code/saved truth of the
close being recovered FROM) and the resting state after it; the
token-free ledger; the TICKETED→TICKETED trap (the re-arm signal is
the TOKEN; a state-wait re-presents the dead mint — `replay`); the
`delay` hook fires between attempts only; `budget >= 1`.

**Still TODO (carried honestly):**

| Where | Field | Note |
|---|---|---|
| winsock_adapters.c | the LIVE C-side gate hook + teardown emitter | unchanged — needs the guest-boot lane, chartered separately; the guest contract it must satisfy is now proven TWICE harness-side (slice 7's consumer, slice 8's driver) — a boot-lane C guest's reconnect loop must mirror THIS discipline (fresh mint per attempt, never a spent token) |
| reconnect | wall-clock backoff | `delay` is the slot; the default never waits — deterministic drivers own no clock; fill with real RTT data on the boot lane |
| reconnect | `RECONNECT_BUDGET` value | ours (3 attempts per close, the TICKET_TTL_S-style TODO row); revisit with real RTT data |
| reconnect | the driver over the FULL cross-process realm | the live-gate leg still stages the realm-socket half synthetically (slice 7's shape); the refetch across a REAL realm process (hosting.py) is the remaining full-process leg |
| messages | realm `welcome` payload; channel/ladder/presence; game-socket error codes | slice-2 TODOs unchanged |
| framing | carrier header (kind @+0, u32 LE len @+1..4) | our WS shim; §9 Q13 unchanged |
| snapshot | record byte +15; hp rounding; subtile fractions | §9 Q1/Q5 unchanged |
| tickets | TICKET_TTL_S value | ours (60 s); revisit with real RTT data |
| hosting | several realm CLIENTS in one process | unchanged (the pinned topology; not needed for the boot lane) |

## Next slice (dependency order)

1. **The C-side gate hook + teardown emitter** (unchanged from
   SLICE5/6/7's list, still chartered separately): `d2r_winsock` grows
   the gate callback the pinned schema already contracts (adopt-time,
   first-read-time, close-time) and emits the close through the real
   shim — the guest side it must satisfy is the slice-7 consumer AND
   the slice-8 driver; the emitter only has to match the vocabulary
   and the boot-lane guest only has to mirror the driver's
   discipline.
2. **Multi-game REGISTRY visibility** (SLICE7 item 3, carried): the
   cross-game InGame overlap was proven in-process (slice 6), per-game
   counts cross-process (slice 7); the remaining delta is the
   realm-side PUSH of presence to clients (userUpdate) — a slice-2
   TODO surface, blocked on the realm `welcome` payload pin.
3. **The driver's full-process leg**: `over_loopback` + the live gate
   are proven; reconnecting across the REAL realm process (the
   twoprocess topology — refetch over a real realm socket, mint
   delivered over the real lane) is the remaining harness delta the
   boot lane would otherwise meet first.

## Test ledger

Slice 7 closed at 327 passed + 4 skipped (331 total). Slice 8: +15
(reconnect 15 NEW). **Count at slice close: 342 passed + 4 skipped
(346 total), 0 failures.**

Per-suite: adapter_tap 40; d2net_join 21; d2s_meta 15; datahash 8;
dataprofile 17+1 skip; framing 16+1 skip; gatehost 15;
gatehost_concurrency 3; gatehost_teardown 6; loopback 37; membership
21; messages 45+1 skip; multilane 1; reconnect 15 (NEW); session_close
15; session 26; snapshot 19+1 skip; tickets 13; twoprocess 1; wire 8.
Every pinned opcode row still round-trips encode → JSON wire → decode
(48 rows).

## Not in slice 8 (the honest boundaries)

No C changes (`runtime/src/winsock_adapters.c` untouched — the live
intercept and emitter need the guest-boot lane, chartered separately);
no guest boots, no run numbers, `build/w82-run3/` untouched;
`tools/mpq.py` and `tools/fleet/wp_coldplains.py` untouched (other
workers own them); no wall-clock backoff (the `delay` slot is pinned,
unfilled); no mint vetting in the driver (stale resends remain the
gate's teeth — the honest layering, unchanged); no presence PUSH, no
realm welcome payload, no WebSocket endpoint, no account store, no
in-game client->server commands, no convertChar/ladder (§9 Q7), no
scale-out (§9 Q3), no multi-client realm serving; the driver over the
full cross-process realm is named as the next harness delta.

## Reproduction (repository root)

```sh
python3 -m unittest discover -s tests/realm -p "*_test.py"   # 342+4 skip
python3 tests/realm/reconnect_test.py                        # the budget loop + flows
cd tools && python3 -m realm.reconnect                       # self-check (rejoined, 1 attempt)
python3 tools/repo_guard.py tree                             # clean
```
