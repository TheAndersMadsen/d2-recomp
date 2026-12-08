# REALM SLICE 6 — the teardown close codes + concurrent admissions (2026-10-15)

Sixth vertical slice of the realm-protocol multiplayer path: SLICE5's
closing ledger named three next items. Item 1 — the C-side gate hook —
is chartered separately (its proof needs the guest-boot lane; this
remains a research-only round, so `runtime/src/winsock_adapters.c` is
untouched). Items 2-3 are THIS slice, D2NET_JOIN.md §7's last two owed
rows:

* **§7 item 3 — the teardown close codes through THIS shim** (4005
  saved / 1006 lost) on an admitted session's end, adapter-facts in
  hand: the tap's own close facts select the code, and the replay's
  host half is diffable end to end (welcome → first 0x53 → close);
* **§7 item 4 — concurrent admissions in one live host process**, with
  the multi-game registry the lane registration already names — which
  forced the one validator's single-use to become ATOMIC;
* the **fault legs the fuller surface owes**: truncation mid-ticket
  (the OPEN frame dies; the grant must survive), interleaved clients
  with a stale ticket in the mix, and replayed STALE grants (expired;
  expiry preempts replay in the refusal vocabulary).

The adapter-tap replay now drives the FULL join flow on recorded
traffic: records → per-token streams → `GateHost.serve_frames` → ticket
gate → game welcome → first 0x53 → the session's teardown close code.

Clean-room per `docs/LEGAL.md`: the close codes are the tree's own pins
(`messages.py`, §1.7.4; the same codes `loopback.py`'s `close_game`
already returns); the 0x68 bytes are OUR clean-room builder of the
wave-80 layout. **No code or data was imported from
d2o/diablo.red/D2MOO/D2 Survivors.** Research-only round: no guest
boots, no run numbers consumed, `build/w82-run3/` untouched,
`tools/mpq.py` and `tools/fleet/wp_coldplains.py` untouched (other
workers own them).

## What is implemented

| Module | Contents |
|---|---|
| `gatehost.py` | **Teardown + concurrency.** `_teardown` — §5's close-code emission: when an admitted session ends, the SAME shim as the handshake carries a TEXT `{"t":"close","code":N}` frame; best-effort on the wire (the peer may be gone — a send failure is swallowed), but the machine-readable record ALWAYS lands in `host.teardowns` (peer/code/char/detail — tokens never enter it). `TEARDOWN_SAVED=4005` on an orderly end; `TEARDOWN_LOST=1006` when the link died (truncated tail, reset, read deadline) or the welcome/snapshot send failed — in which case membership NEVER joined (the registry never counts a peer that got nothing). A refusal never reaches `_teardown` (§5: a pre-join refusal never had a session, so no close code). `_serve` — every accepted connection served on its OWN thread (§7 item 4); `shutdown` quiesces: workers joined with the read deadline as the budget, each ending at its own session's truth. `_log_decision` serialized (the gate log stays one-record-per-DECISION; teardowns are not decisions). Process status gains `teardown_codes`. |
| `adapter_tap.py` | **The end facts.** `TappedConnection.end_fact` — the adapter log's own end-of-stream fact, most severe first: `truncated` (carrier bytes buffered; a frame never completed) > `reset` (a recv/send call failed) > `close` (the guest's closesocket) > `eof` (a FIN with no close after) > `open` (the log window ended on a live stream — no fault ever observed); `orderly` is the 4005/1006 polarity. `ReplayPort` honors the facts: a `reset` stream raises `ConnectionResetError` — exactly what the matching live socket would have raised; `truncated` still raises `FramingError`; orderly ends clean. `ReplayOutcome.end_fact` records which fact the replay's end rode. |
| `tickets.py` | **Atomic single-use.** `TicketValidator.validate` runs check-and-consume under ONE lock: the concurrent boundary shares this validator across per-connection threads, so N simultaneous presentations of the same token yield exactly ONE admission and N-1 `replay` refusals — §2's "single-use in exactly one place", now under concurrency. |

## The teardown mapping (adapter facts in hand)

`TappedConnection.end_fact` → the code the boundary emits:

| end_fact | what the log saw | code |
|---|---|---|
| `truncated` | the stream died mid-frame (bytes buffered, never a whole frame) | **1006** |
| `reset` | a recv/send call failed (`rc -1` + `err`) — the link died between calls | **1006** |
| `close` | the guest's own `closesocket`/`shutdown` | **4005** |
| `eof` | the peer's FIN (`recv` rc 0) with no close after | **4005** |
| `open` | the log window ended while the stream was live — no fault observed | **4005** |

Asymmetries pinned with it: a pre-join REFUSAL emits nothing (§5 — no
session, no code, `teardowns` untouched); the read deadline is the
QUIESCE bound (a silent peer ends 1006; `shutdown` joins live workers
with the same budget instead of abandoning them mid-save); the gate log
stays decisions-only — the teardown's machine-readable record is
`host.teardowns` (and the diffable `send` record of the close frame in
a replay).

## What is proven (21 new tests)

`tests/realm/adapter_tap_test.py` (+13):

* **End-fact suite (6)** — closesocket → `close` (orderly); a FIN with
  no close → `eof` (still orderly, and `closed` stays false — the tap
  distinguishes the guest's goodbye from the stack's); a failed recv
  (WSAECONNRESET) → `reset`; a truncated tail BEATS a later
  closesocket (severity order); a log window ending on a live stream →
  `open`; and the ReplayPort raises exactly what the matching live
  socket would (reset → `ConnectionResetError`, truncated →
  `FramingError` + the hit flag, orderly → clean `None`).
* **Teardown replay legs (3)** — the admitted walk's close re-emits as
  an adapter-schema `send` record (hex/n/rc == the whole framed close
  frame — the host half diffable end to end); truncation AFTER
  admission ends 1006 with the membership leave still reporting;
  a recorded RESET ends 1006 with "link lost" in the teardown detail.
* **Fault legs (4)** — truncation MID-TICKET: the OPEN frame cut in
  half refuses `bad-presentation` with nothing back and burns NO grant
  (the same ticket admits whole on the retry); a STALE grant (past TTL
  on the gate's clock) over perfectly formed traffic refuses `expired`,
  consumes nothing; a grant consumed by an ADMISSION then re-presented
  past its TTL refuses `expired`, not `replay` — the validator's check
  order is the boundary's refusal vocabulary; and a THREE-way
  interleave (fresh / stale / forged, records strictly interleaved)
  yields three independent decisions in accept order with exactly one
  join, one leave, one 4005.

`tests/realm/gatehost_teardown_test.py` (NEW, 4) — the live socket:

* an orderly end the client can READ: the client half-closes
  (SHUT_WR), the gate sees the clean EOF and the client receives
  `{"t":"close","code":4005}`; membership joined on admission, left on
  the teardown; the gate log holds exactly the one decision — never
  the teardown, never the token;
* the silent-peer deadline: with `read_deadline=0.4`, a peer that goes
  silent after its snapshot receives `{"t":"close","code":1006}`;
* a refused join NEVER tears down (no record, no close bytes, no
  membership, no `teardown:` event);
* a replayed second presentation of a consumed token adds no second
  teardown record — the teardown is per SESSION.

`tests/realm/gatehost_concurrency_test.py` (NEW, 3) — §7 item 4:

* three peers walk the FULL presentation concurrently in one process;
  the registry climbs 1 → 2 → 3 (full-state members), drains to 0, the
  gate log holds three admissions, all three grants consumed
  (`replay` on re-validate);
* the same-token RACE at the boundary: four simultaneous presentations
  of ONE grant over real sockets — exactly one welcome, three clean
  refusals, decisions `[F,F,F,T]`, refusals all `replay` (the
  unit-level lock test proven through the socket path);
* the MULTI-GAME registry: two boundaries (g1, g2) in one process feed
  one `MembershipBoard` under concurrent admissions — per-game player
  counts stay per-game, and the account-level InGame bit stays lit
  while ANY game holds the account (g1 drains, the account g2 still
  hosts keeps its bit; the last leave darkens it — §9 Q10's cross-game
  rule, live).

`tests/realm/tickets_test.py` (+1) — the unit-level race: 8 threads
validate one token behind a barrier → exactly 1 grant, 7 `replay`.

## Pinned vs TODO (delta from SLICE5.md)

**Newly pinned (under test):** the teardown close envelope
`{"t":"close","code":N}` on the framing shim, 4005-orderly / 1006-lost,
selected by the adapter end facts; the send-failure legs (1006,
membership never joined); refusals never tear down; teardowns ride
`host.teardowns` while the gate log stays decisions-only; the read
deadline as the quiesce bound (and `shutdown`'s worker join budget);
`TicketValidator.validate` atomic under concurrency; thread-per-
connection serving with concurrent full walks; the multi-game registry
under live concurrent admissions (cross-game InGame bit); the boundary's
refusal vocabulary order (unknown → expired → replay → wrong-game;
expiry preempts replay on a stale re-presentation); a carrier fault
never spends a grant (truncated open → the same ticket admits after).

**Still TODO (carried honestly):**

| Where | Field | Note |
|---|---|---|
| adapter_tap | the LIVE C-side gate hook (accept/first-read/close intercept) | unchanged — needs the guest-boot lane, chartered separately |
| gatehost | the GUEST-side session reading the close frame | `session.py`'s game-socket state machine does not yet consume `{"t":"close","code":N}` — the reconnect/refetch mapping (§5.4) on top of it is next-slice harness work |
| d2net_join | teardown close-code emission on the real C shim | the C emitter is part of the chartered hook; the harness contract it must satisfy is pinned HERE |
| framing | carrier header (kind @+0, u32 LE len @+1..4) | our WS shim; §9 Q13 unchanged |
| messages | realm `welcome` payload; channel/ladder/presence; game-socket error codes | slice-2 TODOs unchanged |
| snapshot | record byte +15; hp rounding; subtile fractions | §9 Q1/Q5 unchanged |
| tickets | TICKET_TTL_S value | ours (60 s); revisit with real RTT data |

## Next slice (dependency order)

1. **The C-side gate hook + teardown emitter**: `d2r_winsock` grows the
   gate callback the pinned schema already contracts (adopt-time,
   first-read-time, close-time), proven by the existing two-process
   winsock fixture feeding it OUR recorded presentation — the first
   slice that needs the boot lane, chartered separately (unchanged from
   SLICE5's list).
2. **The guest-side close-code consumer**: `session.py` reads
   `{"t":"close","code":N}` on the game socket and maps 4005/1006 onto
   the §5.4 reconnect decision (fresh mint, never a reused token) — a
   harness-only slice, no boot needed.
3. **Multi-game lane registrations**: several gatehost processes (one
   per game) registering on ONE realm lane — `lane_hosts` routing
   already names the mechanism; the realm-side proof is the remaining
   harness delta before the boot lane.

## Test ledger

Slice 5 closed at 277 passed + 4 skipped (281 total). Slice 6: +21
(adapter_tap +13, gatehost_teardown 4 NEW, gatehost_concurrency 3 NEW,
tickets +1). **Count at slice close: 302 passed + 4 skipped (306
total), 0 failures.**

Per-suite: adapter_tap 38 (+13); d2net_join 21; d2s_meta 15; datahash
8; dataprofile 17+1 skip; framing 16+1 skip; gatehost 15; 
gatehost_teardown 4 (NEW); gatehost_concurrency 3 (NEW); loopback 37;
membership 21; messages 40+1 skip; session 26; snapshot 19+1 skip;
tickets 13 (+1); twoprocess 1; wire 8. Every pinned opcode row still
round-trips encode → JSON wire → decode.

## Not in slice 6 (the honest boundaries)

No C changes (`runtime/src/winsock_adapters.c` untouched — the live
intercept and emitter need the guest-boot lane, chartered separately);
no guest boots, no run numbers, `build/w82-run3/` untouched;
`tools/mpq.py` and `tools/fleet/wp_coldplains.py` untouched (other
workers own them); the guest-side session does not yet READ the close
frame (next-slice item 2); no WebSocket endpoint, no account store, no
in-game client->server commands, no presence PUSH, no
convertChar/ladder (§9 Q7), no scale-out (§9 Q3); the D2Net protocol
beyond the first packet stays the corpus client's side.

## Reproduction (repository root)

```sh
python3 -m unittest discover -s tests/realm -p "*_test.py"   # 302+4 skip
python3 tests/realm/adapter_tap_test.py                      # the tap + replay legs
python3 tests/realm/gatehost_teardown_test.py                # live teardown codes
python3 tests/realm/gatehost_concurrency_test.py             # §7 item 4
python3 tests/realm/gatehost_test.py                         # the socket gate (slice 4)
cd tools && python3 -m realm.gatehost                        # self-check
python3 tools/repo_guard.py tree                             # clean
```
