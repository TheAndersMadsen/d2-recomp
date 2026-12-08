# D2NET_JOIN — the ticket gate at the D2Net join boundary (realm slice 3)

Status: **DELIVERED for our lane analog (slices 4 + 6).** The gate's
semantics (slice 3) plus the REAL 0x68 byte parse and the host-side gate
on a real socket transport (slice 4 — `tools/realm/gatehost.py`, loopback
TCP, cross-process) are built and under test; slice 6 delivered §7's
items 3-4 (the teardown close codes through the shim; concurrent
admissions in one host process). What slice 4 proved and what
still separates it from a native host: `docs/realm/SLICE4.md`; slice 6's
ledger: `docs/realm/SLICE6.md`. Clean-room
per `docs/LEGAL.md`: every protocol fact cited here is one THIS tree
already pins — `TCPIP_SESSION.md` (wave 80's dissected TCP/IP session),
`REALM_PROTOCOL_ADOPTION.md` §5 (the adoption), `docs/research/formats.md`.
**No code or data was imported from d2o/diablo.red/D2MOO/D2 Survivors.**

## 1. Where the boundary really is

ADOPTION §5.2 is explicit: the ticket check must live **at the D2Net join
boundary as a host-side gate**, not inside D2Game — "a join whose ticket
does not validate is refused before the guest's join path engages, exactly
the layer where wave 80 already intercepts and logs every winsock call. No
corpus bytes change; unpatched D2Game never sees an uninvited peer."

The wave-80 session (`TCPIP_SESSION.md`) pins what that boundary looks
like on the real lane:

* The host process owns the listening socket: `bind 0.0.0.0:4000`,
  `listen(backlog 25)`, polling accept (the select backend) — the HOST
  accepts each game connection, so the host is where a gate can live
  without touching the guest.
* A joiner makes TWO connections: the probe (`S>C AF 01`) and the game
  connection. The game connection's FIRST client-to-server packet is the
  **0x68 join packet** — dissected to `game_version 14`, class, locale
  (1.14b). The host's own client opens with **0x67 create-game**.
* `runtime/src/winsock_adapters.c` already wraps every winsock call with
  containment (`D2R_WINSOCK_ALLOW`) and a per-call JSONL traffic log
  (`seq`, `api`, endpoints, exact bytes) — the intercept point exists, is
  proven, and is ours.

So the gate is a host-process component at the accept/first-packet layer:
before the 0x68 join is ever handed to the guest's join path, the host
asks one question — **does this presentation carry a ticket that
validates?** — and refuses otherwise. D2Game is never consulted and never
knows the peer existed.

## 2. The gate's semantics (`tools/realm/d2net_join.py`)

The gate pins the interface and the decision rules. They are
the SAME rules the JSON game boundary already enforces (slice 2), so the
winsock gate needs no new vocabulary:

* `JoinRequest` — one presentation: the ticket token, the peer, and the
  0x68 join-info facts (`game_version`, class, locale). `from_packet()`
  (slice 4) parses the REAL 0x68 bytes; `from_presentation()` fills the
  pinned `D2NET_GAME_VERSION = 14` so a harness presentation without
  bytes has the real packet's shape.
* `JoinDecision` — `admitted` + machine-readable `reason` + the consumed
  grant on admit.
* `D2NetJoinGate.evaluate(request)` — check order, each refusal
  short-circuiting:
  1. **join-info shape**: the bytes must parse (`evaluate_bytes`) and
     `game_version` must equal the pinned constant —
     a guest speaking another protocol version is not our peer;
  2. **the ticket**, through the SAME `TicketValidator` the JSON boundary
     uses — single-use consumption, TTL expiry, (game, account, char)
     binding; refusals pass through as `unknown` / `expired` / `replay` /
     `wrong-game`;
  3. one gate-specific reason joins the vocabulary:
     `bad-join-info` (leg 1 fired).

Single-use stays in exactly one place: whatever admits — the JSON
boundary or the D2Net gate — consumes the grant through the one
validator, so a ticket cannot be spent twice across boundaries.

## 3. Where the gate hooks into the real host (the integration design)

```
joiner                       HOST process (the recomp guest + our adapters)
  │  connect :4000               ┌────────────────────────────────────┐
  ├─────────────────────────────▶│ winsock adapters: accept           │
  │  C>S 0x68 join (v14, cls)    │  ▼                                 │
  ├─────────────────────────────▶│ D2NetJoinGate.evaluate             │
  │                              │   1. 0x68 facts vs pinned version  │
  │                              │   2. token vs TicketValidator      │
  │                              │  ▼ refused: close HERE             │
  │                              │  ▼ admitted: hand the peer on      │
  │                              │ guest join path (D2Game) ▶ 0x6B..  │
  │                              └────────────────────────────────────┘
```

* **Intercept point**: the accept path the winsock adapters already own
  (the host accepted every connection in wave 80), plus the first-packet
  read on the game connection. The traffic log already records exact
  bytes per call — the gate reads the same stream the log observes.
* **Refusal**: the host closes the connection before the join path
  engages. The joiner sees what any failed D2 TCP/IP join looks like —
  wave 80's smoke runs already showed the client's own "Failed to join
  game" screen when a connect was refused — so the guest needs NO new
  UI. The HOST side records the machine-readable reason (gate log +
  traffic log), which is what an operator debugs from.
* **No corpus changes**: the gate is host-side adapter/projection code
  (ADOPTION §7's host list, item 3). D2Game, D2Client, the packet
  protocol — untouched.

## 4. How the ticket reaches the boundary

The ticket IS the auth (ADOPTION §5): identity was pre-verified on the
realm, and the game server validates out-of-band. The delivery path is
slice 2's, already proven cross-process:

1. `createGame`/`joinGame` on the realm mints a grant (32-hex opaque
   token, bound to game/account/char, single-use, TTL 60 s — ours) and
   DELIVERS it to the hosting process over the server-private
   realm↔gameserver lane BEFORE the client sees its `gameTicket`
   (ordering guarantee, §5.2). A minted-but-undelivered token is
   indistinguishable from a forgery at the boundary.
2. The client presents the token at the game endpoint (§1.7.4's
   `?ticket=` query — our framing shim stands in for the WebSocket
   handshake today).
3. The gate validates against the published grants and the 0x68 facts.

**The open integration point (honest):** D2's own 0x68 join packet has no
ticket field, and ADOPTION §5.2 explicitly rejects carrying the ticket
inside D2's join-info fields ("touches the guest join path and buys
nothing"). The token therefore must cross in OUR host-side handshake —
the presentation shim that runs before the join path engages. **Slice 4
decided this for our lane analog**: a two-frame handshake on the framing
shim — TEXT `{"t":"open", ticket}` (the §1.7.4 ?ticket= stand-in) then a
BINARY frame whose payload is the raw 37-byte 0x68 — refused joins close
with nothing back, admitted ones answer welcome + first 0x53
(`tools/realm/gatehost.py`; SLICE4.md "The presentation carrier"). The
gate does not care WHERE the token came from — only that it validates.
The exact winsock-lane carrier (the C-adapter intercept) is still the
native-host slice's decision; the admission semantics are pinned here.

## 5. Close codes and the quiescing teardown

ADOPTION §5.5/§1.7.4: the close code tells the truth about the save.

* **Pre-join refusal** (this document's gate): no close code at all — the
  peer never had a game session; the connection simply closes before any
  join state exists. (The pinned 4005/1006 pair is about GAME teardown,
  not admission.)
* **Teardown of an admitted session**: wave 80's quiescing teardown is
  precisely "saved up to the last moment" — park imports at the import
  boundary → bounded quiesce (5 s) → `d2r_winsock_reset()` while the
  arena is alive. The mapping:
  * teardown reached the reset with the save flushed → **4005** ("server
    stopped, saved up to the last moment");
  * quiesce blocked/timed out (`TEARDOWN quiesce=blocked`, exit 7) or the
    link died under us → **1006** ("connection lost, saved up to the last
    few seconds").
* The harness already returns the pinned codes (`LoopbackRealm.close_game`
  — 4005 when saved, 1006 when not); the winsock gate's teardown emits the
  same codes through the shim that replaces the framing carrier (§9 Q13).

## 6. Membership tie-in (§9 Q10)

Admission and membership are the same event, seen from two sides: the
boundary that admits reports the join through the membership/heartbeat
lane (slice 3's `membership.py`), and the registry's `players` count plus
the InGame presence bit become the host's word. A REFUSED join reports
nothing — the registry never moves for a ticket the boundary rejected.
The slice-2 gap (a minted-but-never-admitted ticket incremented the
count) is closed at both boundaries by construction.

## 7. What slice 3 proved vs what the later slice owes

Proven (under test, `tests/realm/d2net_join_test.py`):

* gate check order and short-circuits; ticket reasons passthrough;
  single-use consumption through the one validator;
* the `join_gate=` hook in the loopback harness: the gate admits the same
  walk the bare validator admits, refuses forged/replayed/wrong-version
  presentations before any join state exists, and its decisions are
  observable on the realm;
* a refused join never reports membership.

Owed (in dependency order) — **items 1-2 delivered by slice 4, items
3-4 by slice 6**:

1. ~~parse the REAL 0x68 bytes at the winsock intercept~~ **DONE
   (slice 4):** `d2net_join.parse_join_packet`/`build_join_packet` pin the
   37-byte layout (class @+7, version u32 LE @+8..11, locale @+20),
   cross-checked against `tools/net/dissect.py`; `evaluate_bytes` is the
   gate's byte-level entry. The reader-side half arrived with slice 5
   (`tools/realm/adapter_tap.py`: the adapter traffic-log stream tap +
   gate replay harness, `docs/realm/SLICE5.md`); the LIVE C-adapter
   intercept (a gate hook at accept/first-read inside the host process)
   remains the native-host slice's work.
2. ~~the host-side presentation carrier at the lane~~ **DONE (slice 4):**
   the two-frame handshake (gatehost.py, SLICE4.md), and the
   address-routing TODO it unblocked — `GameEntry.host` now routes from
   the lane registration (`realm.lane_hosts`), so the registry names the
   hosting boundary's real socket (loopback truth today).
3. ~~teardown close-code emission through the real shim~~ **DONE
   (slice 6):** an admitted session's end emits TEXT
   `{"t":"close","code":N}` on the SAME shim as the handshake — 4005
   "saved up to the last moment" on an orderly end, 1006 "connection
   lost, saved up to the last few seconds" when the link died (a
   truncated tail, a reset, the read deadline) or a send failed; a
   refusal never emits (§5: no session, no code). The recorded-traffic
   form is `adapter_tap.py`'s `end_fact` — the tap's close facts select
   the identical code, so a replay's host half is diffable end to end
   (`docs/realm/SLICE6.md`).
4. ~~multi-peer admission in one host process~~ **DONE (slice 6):**
   `GateHost` serves every accepted connection on its own thread; the
   ONE validator's single-use is ATOMIC (one lock around check-and-
   consume — a same-token race admits exactly once, proven at the
   boundary over real sockets); the multi-game registry tracks
   concurrent admissions across two boundaries in one process, and
   `shutdown` quiesces the live sessions instead of abandoning them
   (`docs/realm/SLICE6.md`).

Slice 7 closed the two harness deltas SLICE6's ledger carried next:

* **the GUEST-side close-code consumer** — `session.py` reads
  `{"t":"close","code":N}` on the game socket (the envelope is now a
  PINNED registry opcode, vocabulary exactly 4005/1006), legal only
  from IN_GAME (§5: a refusal never emits, so welcome precedes any
  teardown); the close BURNS the ticket in hand and
  `reconnect_plan()` states §5.4's decision — refetch-and-rejoin,
  never a reused token (`docs/realm/SLICE7.md`).
* **multi-game lane registrations** — several gatehost processes (one
  per game) register on the ONE realm lane (`hosting.py --hosts N`);
  with several registrations each mint routes to its OWN game's
  boundary (a cross-game presentation is `unknown` at the other
  gate — the token never crossed to it), while the single-boundary
  topology stays that gate's private feed (`wrong-game` keeps its
  teeth); every boundary's membership reports feed the ONE registry.

## 8. Reproduction (repository root)

```sh
python3 tests/realm/d2net_join_test.py                       # the gate + hook
python3 tests/realm/gatehost_test.py                         # the REAL-socket gate (slice 4)
python3 -m realm.d2net_join                                  # self-check
python3 -m unittest discover -s tests/realm -p "*_test.py"   # full suite
```
