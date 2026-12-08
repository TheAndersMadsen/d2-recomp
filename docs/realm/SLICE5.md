# REALM SLICE 5 — the winsock-adapter stream tap + gate replay (2026-10-15)

Fifth vertical slice of the realm-protocol multiplayer path: SLICE4's
honest-gap item 1, reader half. Slice 4 proved the join boundary over a
real loopback socket, but said so honestly: the transport was our Python
lane analog, while "the real intercept is `runtime/src/winsock_adapters.c`
(containment + per-call JSONL with exact bytes)". The design rule the
boundary was already built on (D2NET_JOIN.md §3): *the traffic log already
records exact bytes per call — the gate reads the same stream the log
observes.* This slice makes that sentence LITERAL at the adapter layer:

* a **stream-tap interface** speaking the EXACT per-call JSONL framing the
  adapters write — reassembling per-socket-token byte streams and the
  carrier frames inside them;
* a **replay harness** feeding recorded adapter traffic through
  `GateHost.serve_frames` — the ONE serving path a live socket walks —
  with no socket and no guest;
* the **fault legs** the tap surface must survive: truncated carrier
  frames, interleaved clients, the guest-side reconnect mapping.

Clean-room per `docs/LEGAL.md`: the record schema pinned here is THIS
tree's own (`winsock_adapters.c`'s writers, wave-80 proven; the same
records `tools/mp/wslog.py` analyzes); the 0x68 bytes are OUR clean-room
builder of the wave-80 layout. **No code or data was imported from
d2o/diablo.red/D2MOO/D2 Survivors.** Research-only round: no guest boots,
no run numbers consumed, `build/w82-run3/` untouched, `tools/mpq.py`
untouched (another worker owns it).

## What is implemented

| Module | Contents |
|---|---|
| `adapter_tap.py` | **NEW.** `AdapterLog` — writes winsock-adapter-shaped JSONL: `{"seq":N,` + body + `}\n`, one WHOLE line per call, `seq` contiguous from 0, socket tokens rendered `"%08x"`, field order mirroring the C call sites; the fixture writer any future lane tool shares. `AdapterTap` — the reader: demuxes strictly by guest socket token (`accept`'s `new` adopts a SERVER-side connection; `connect` rc=0 a CLIENT-side one; `recv`/`send` append exact bytes, `recv` rc=0 is peer EOF; `closesocket`/`shutdown` end the stream), validating the log's own invariants (seq contiguity, `n == rc == len(hex)/2`) and reconstructing carrier frames through the ONE `StreamFramer`. `TappedConnection` — one token's stream: inbound/outbound bytes, frames, close/EOF facts, and the truncation probe (`carrier_tail`/`carrier_truncated`, from the new `StreamFramer.pending_bytes()`). `pair_connections` — the wslog 4-tuple pairing of host-side and joiner-side views. `ReplayPort` + `replay_connection`/`replay_log` — the harness. |
| `gatehost.py` | **Wired.** `serve_frames(port, peer)` — the join boundary on ANY `FramePort`-shaped source; the live socket path and the replay harness share this ONE code path (no parallel gate implementation to drift). Plus the one-line carrier hardening: an open frame without a `ticket` field refuses `bad-presentation` (never a KeyError out of `_join`). |
| `framing.py` | **+3 lines.** `StreamFramer.pending_bytes()` — bytes buffered but not yet a whole frame; the tap's truncation probe, so framing stays single-sourced. |

## The stream-tap interface (the exact framing the adapters log)

One JSON object per line, whole lines, `seq` contiguous from 0 — the
shape `winsock_adapters.c`'s `log_begin`/`log_end` write and wslog.py
already consumes:

    {"seq":0,"t":<monotonic s>,"tid":<thread>,"api":"<call>"
           [,"sock":"%08x" guest socket token] ... call body ... }

| api | body the tap reads |
|---|---|
| `accept` | `"local"`,`"peer"` endpoints of the adopted fd, `"new":"%08x"`, `"rc":<token>` — a SERVER-side connection begins (recv = C>S, send = S>C) |
| `connect` | `"addr"`, `"rc":0` — a CLIENT-side connection begins (send = C>S); rc != 0 is a refused attempt, no stream exists |
| `recv`/`send` (+`recvfrom`/`sendto`) | `"len"`,`"flags"[,"peek":1]`,`"rc"` (`-1`+`"err"` on failure), endpoints, `"n":<moved>`,`"hex":"<exact bytes>"` — `n == rc == len(hex)/2` is the C writer's invariant; MSG_PEEK moves no bytes; recv rc==0 is peer EOF |
| `closesocket`/`shutdown` | the token's stream ends |
| everything else | counted, ignored (`listen`, `socket`, `WSAStartup`, `reset`, `block`, …) |

Demux rule: ONE token is ONE connection (the adapters never reuse a
token, WINSOCK.md); `seq` order is the only time order. A reconnecting
joiner therefore appears as a NEW token — nothing of a dead attempt, not
even a truncated carrier frame, can leak into the next attempt's stream.

## What is proven (25 new tests, `tests/realm/adapter_tap_test.py`)

**Schema (AdapterLogSchemaTests):** the recv record's exact field order
(`seq,t,tid,api,sock,len,flags,rc,local,peer,n,hex`) and the accept
record's (`...,"sock","local","peer","new","rc"` with rc the token as a
number); `"%08x"` tokens; seq contiguous from 0 with the ignore-counter
for non-connection records; the corruption surface — a seq GAP, a
payload-length MISMATCH, and a torn line MID-file are hard `TapError`
refusals (a gate never decides from a suspect stream), while a torn
FINAL line is the flagged crash case (`torn_tail`, the writer died
mid-record, no bytes invented); MSG_PEEK and failed calls move no bytes;
recv rc==0 is peer EOF, distinct from a guest `closesocket`.

**Replay (TapReplayTests):** recorded traffic through the real gate —

* the **admitted walk** with the open frame split across THREE recv
  calls at odd offsets (the guest's receive loop owes the tap no frame
  boundaries): welcome (`cls` pal, blob-derived) + first 0x53 decoded
  (tick 0, the joiner's unit); the answers re-emit as adapter-schema
  `send` records (`n == rc == len(framed bytes)` — the diffable host
  half); membership join+leave around the peer's EOF; the gate log
  records the decision and never the token;
* both carrier frames merged into ONE recv record — same admission;
* **fault: truncated carrier** — a join frame cut at 20 of 42 bytes, a
  3-byte header, a TEXT frame where the 0x68 belongs: each refuses
  `bad-presentation` with NOTHING back, the gate never decided
  (`decision_admitted is None`), membership never moved, the reason is
  in the gate log — the identical carrier-malformation posture slice 4
  pinned at the socket, now proven from recorded bytes;
* **fault: interleaved clients** — two tokens' records strictly
  interleaved (A open, B open, A join, B forged join): A admitted, B
  refused `unknown`, distinct peers in the gate log; and the HARD demux
  — A's open split across recv calls with B's WHOLE presentation
  arriving between the halves: byte-stream reassembly is per token, A
  still admits;
* **fault: the guest-side reconnect mapping** — a truncated attempt dies
  with ITS token (closesocket, truncated carrier); the retry is a NEW
  token with a FRESH mint and admits; the gate log shows
  `[(refused bad-presentation), (admitted)]` with the two peers. The
  mapping's honest edge, pinned deliberately: an UNCONSUMED token's
  retry ADMITS — a carrier refusal never reaches the ticket leg, so the
  grant is unburned and single-use is the gate's ONLY lock (freshness is
  the MINT's rule, tickets.py §5.4 "every join mints fresh"); the teeth
  that DO exist: re-presenting a token already consumed by an ADMISSION
  refuses `replay` on a brand-new, well-formed connection;
* **pairing** — joiner-side `connect` records pair to host-side accepts
  by inverted endpoints, one pair per attempt, never merged;
* **tap discipline** — orphan traffic (recv for a token with no accept
  in the log) is kept and flagged `side=None`, never served; replay
  refuses client-side connections; a reused token is a `TapError`.

## The delta to the live guest adapter (the honest gap)

What separates this from a live gate inside the hosting guest — each item
the next work, not a surprise:

1. **The tap reads recorded traffic; the live intercept is in-process.**
   `replay_connection` feeds the gate AFTER the fact, from a file. The
   live form — the C adapters calling a gate hook as they adopt an
   `accept` and copy a `recv` — is a small C-side delta (a callback
   registration + two call sites in `ws_accept`/`transfer`'s receive
   path, all host-side, no corpus bytes), but it is UNPROVEN until a
   guest boots: research-only round, so the C file is untouched and the
   schema this slice pins is the contract that hook must satisfy.
2. **The carrier is still the framing shim** (kind @+0, u32 LE len
   @+1..4, ADOPTION §9 Q13) — replaced wholesale when a network endpoint
   is chartered; the tap reassembles whatever bytes the log carries.
3. **The stream's first packet is the only pinned protocol.** A real
   corpus D2Net continues with the 0xAF greeting + Huffman stream, 0x6D
   keepalives, 0x6B join-act — the tap carries raw bytes fine, but the
   gate reads only the first packet, exactly as in slice 4.
4. **Teardown close codes** (4005/1006) through the real shim — §7 item
   3, still owed. This slice's close facts are the adapter's
   (`closesocket`/`shutdown`/EOF); the close-CODE emission is not.
5. **One peer at a time** in the live host — §7 item 4, still owed; the
   replay harness itself already drives N independent connections
   (that is the interleaved-clients proof).
6. **`GameEntry.host` remains loopback truth** (unchanged from slice 4).

## Pinned vs TODO (delta from SLICE4.md)

**Newly pinned (under test):** the adapter traffic-log record schema
(field order, token form, seq contiguity, the `n == rc == len(hex)/2`
invariant) as the reader-side contract; per-token stream demux with
peek/failed-call/EOF semantics; the truncation facts
(`carrier_tail`/`carrier_truncated`, torn-final-line tolerance with no
invented bytes); the replay path `GateHost.serve_frames` shared by live
and recorded traffic; the reconnect mapping (new token per attempt;
carrier-refused grants stay consumable; admitted grants single-use
across attempts); the replay answers' re-emission as adapter-schema
`send` records.

**Still TODO (carried honestly):**

| Where | Field | Note |
|---|---|---|
| adapter_tap | the LIVE C-side gate hook (accept/first-read intercept) | the native-host delta, item 1 above — needs a guest boot lane |
| d2net_join | teardown close-code emission through THIS shim (4005/1006) | §7 item 3 — owed |
| d2net_join | multi-peer admission in one live host process | §7 item 4 — owed (the replay side already serves N) |
| framing | carrier header (kind @+0, u32 LE len @+1..4) | our WS shim; §9 Q13 unchanged |
| messages | realm `welcome` payload; channel/ladder/presence; game-socket error codes | slice-2 TODOs unchanged |
| snapshot | record byte +15; hp rounding; subtile fractions | §9 Q1/Q5 unchanged |
| tickets | TICKET_TTL_S value | ours (60 s); revisit with real RTT data |

## Next slice (dependency order)

1. **The C-side gate hook**: `d2r_winsock` grows the gate callback the
   schema above already contracts (adopt-time + first-read-time), proven
   by the existing two-process winsock fixture feeding it OUR recorded
   presentation — the first slice that may need the boot lane, so it is
   chartered separately.
2. **§7 item 3**: teardown close codes through the shim (4005 saved /
   1006 lost) on an ADMITTED session's teardown, adapter-facts in hand.
3. **§7 item 4**: concurrent admissions in one live host process, with
   the multi-game registry the lane registration already names.

## Test ledger

Slice 4 closed at 252 passed + 4 skipped (256 total). Slice 5: +25
(`adapter_tap_test`), gatehost +0 tests but +1 hardening line
(missing-ticket open frames; covered inside the new suite's
text-frame-where-the-0x68-belongs family). **Count at slice close: 277
passed + 4 skipped (281 total), 0 failures.**

Per-suite: adapter_tap 25 (NEW); d2net_join 21; d2s_meta 15; datahash 8;
dataprofile 17+1 skip; framing 16+1 skip; gatehost 15; loopback 37;
membership 21; messages 40+1 skip; session 26; snapshot 19+1 skip;
tickets 12; twoprocess 1; wire 8. Every pinned opcode row still
round-trips encode → JSON wire → decode.

## Not in slice 5 (the honest boundaries)

No C changes (`runtime/src/winsock_adapters.c` untouched — the live
intercept needs a guest boot to prove, item 1 above); no guest boots, no
run numbers, `build/w82-run3/` untouched; `tools/mpq.py` and
`tools/fleet/wp_coldplains.py` untouched (other workers own them); no
WebSocket endpoint, no account store, no in-game client->server commands,
no presence PUSH, no convertChar/ladder (§9 Q7), no scale-out (§9 Q3);
the D2Net protocol beyond the first packet stays the corpus client's
side.

## Reproduction (repository root)

```sh
python3 -m unittest discover -s tests/realm -p "*_test.py"   # 277+4 skip
python3 tests/realm/adapter_tap_test.py                      # this slice, alone
cd tools && python3 -m realm.adapter_tap                     # self-check
python3 tests/realm/gatehost_test.py                       # the socket gate (slice 4)
python3 tools/repo_guard.py tree                             # clean
```
