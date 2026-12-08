# REALM_PROTOCOL_ADOPTION — mapping the d2o realm architecture onto our
# loader+corpus multiplayer (2026-10-14)

Research + design only: no implementation, no corpus or code changes.

Sources: `RESEARCH_BROWSER_D2_BUNDLES.md` §1.6–§1.8 (the d2o.realm protocol,
read as a spec — "implementable as documented"), our wave-80 TCP/IP proof
(`TCPIP_SESSION.md`), the game-control API (`GAME_CONTROL_API.md`), the
scope checkpoint (`RECOMP_STATE.md`), and `ROADMAP.md` M6. Every d2o fact
below cites the BUNDLES section it came from; every claim about our tree
cites the fleet doc that pinned it.

## 0. Thesis

**Adopt the d2o realm architecture's SHAPE, not a wire replacement.** The
d2o stack (§1.7) is a five-layer shape — version-gated hello → account/login
→ characters/lobby → ticket-based game-server handoff → an authoritative
25 tps sim that speaks JSON semantic events plus a ~16 B/unit binary
position snapshot, with prediction for the local player only. d2o owns its
engine, so its server can run that engine headless and choose any wire
format it likes. **We do not own the sim**: our authority is the lifted
D2Game corpus inside a hosting recomp process, our client is the lifted
D2Client, and they already speak D2's own binary packet protocol through
D2Net over real native Winsock — proven recomp↔recomp in wave 80
(`TCPIP_SESSION.md`: two processes, one game, party invite/accept, join and
drop notices, all frames root-viewed).

The adoption therefore splits by consumer:

- **Corpus peer ↔ corpus peer (the M6 lane)**: in-game state keeps D2's own
  protocol. What we adopt from d2o is everything AROUND the game socket:
  the realm/lobby layer, the account/login flows, the ticket handoff, and
  the fixed-step loop discipline (Track A, §8).
- **Non-corpus consumers (the horizon)**: the 0x53 snapshot codec and the
  JSON event/command surface are how a thin client (observer, tooling,
  automation, a future native/browser viewer) rides on our hosted game
  without the corpus client — our host encodes snapshots from the live
  unit hash it already knows how to walk (Track B, §8).

The snapshot codec is the shared artifact: it is cheap for our host to
emit (the fields are already pinned corpus addresses) and it is the one
piece of d2o's wire format worth freezing verbatim.

## 1. What we adopt, layer by layer (the summary)

| d2o layer (§1.7) | Adopted as | Carrier in our tree |
|---|---|---|
| hello/version/dataHash gate (§1.7.1) | yes, verbatim shape | new realm endpoint; dataHash = FNV over OUR compiled excel corpus |
| login/accounts, scrypt server-side (§1.7.2) | flows yes; store stays server-side | realm-side account store; chars are .d2s blobs, not JSON |
| char CRUD / lobby channels / presence (§1.7.3) | flows yes; char payload = .d2s | realm layer |
| gameTicket handoff (§1.7.4) | yes — this is the cleanest win | realm issues tickets; our host validates at the D2Net join boundary |
| JSON semantic events (§1.7.4) | Track B only | host-side projection of D2Game state; NOT a corpus-peer wire |
| 0x53 binary snapshot, 16 B/unit (§1.7.4) | yes, freeze the shape | host-side encoder over the client unit hash + pinned accessors |
| 25 tps fixed-step loop, ≤4 catch-up, 400 ms snap (§1.6) | yes — as a HOST scheduler discipline | our loader's present/message pump grows a tick gate |
| client prediction for the local player only (§1.7.4) | already true structurally | the corpus IS predict-local/reconcile-remote (walk_to evidence) |
| server-built map layouts via enterLevel (§1.7.4) | **NOT adopted** | both corpus peers run D2's own seeded DRLG; the seed is shared, not the layout |

## 2. Our multiplayer scope today (the grounding facts)

- Scope checkpoint: "Single-player first; TCP/IP milestone remains in
  scope. Battle.net and unmodified Windows-client multiplayer remain
  excluded by architecture" (`RECOMP_STATE.md`). M6 exit criterion: "two
  machines play one game" (`ROADMAP.md` M6). Multiplayer is named a
  differentiator for the product (`RECOMP_STATE.md` w80 entry block).
- **Wave 80 proved the hard part**: two OS processes ran the statically
  translated 1.14b Game.exe, one hosting a TCP/IP game, one joining, over
  real BSD sockets behind the original WS2_32 ABI, contained by
  `D2R_WINSOCK_ALLOW` (default 127.0.0.0/8, ≤16 IPv4 rules), with a
  per-call JSONL traffic log and a quiescing teardown
  (`runtime/src/winsock_adapters.c`, `platform/host/boot_probe.c`
  `--winsock real|offline`; `TCPIP_SESSION.md`).
- D2Net.dll's census is fully closed — 136/136 non-thunk bodies verified
  (`D2NET_WIDEN2.md`) — and Bnclient.dll has a first verified round
  (bnclient-w1, 54 rows; `CANONICAL_CORPUS_REPORT.md`). The retail
  Battle.net service they targeted is excluded anyway; **a d2o-shaped realm
  REPLACES the dead service, not the corpus client**.
- The host is already inside the authority loop: D2Game runs as "the
  integrated server" in the same process as D2Client
  (`GAME_CONTROL_API.md` — the client order-queue drainer "send[s] the 0x13
  to the integrated server"). Hosting a TCP/IP game promotes that same
  D2Game to the network authority; wave 80 is the existence proof.
- Our instruments already read everything the snapshot codec needs: the
  client unit hash at 0x79def8 (record +0x00 type, +0x04 classid, +0x0c
  unit id, +0x2c path → +0xc/+0x10 x/y subtiles, +0xe4 next), GetUnitX/Y
  (0x456530/0x456560), the mode ticker 0x45eb90, hover identity 0x79eb00 —
  all pinned and run-verified (`GAME_CONTROL_API.md` tables).
- `runtime/src/d2s.c` writes real .d2s (v96, the rot32-left checksum); chars
  saved by our recomp are Blizzard-format — the deliberate opposite of
  d2o's JSON saves, which the BUNDLES report itself flags as a negative
  result for compatibility (§1.8 item 7).
- `runtime/src/excel_compile.c` is a schema-driven txt→bin compiler — the
  natural input to a dataHash.

## 3. The authoritative 25 tps loop

**d2o (§1.6):** fixed 40 ms timestep = 25 ticks/s ("D2's rate"), up to 4
catch-up steps per frame, snap if drift exceeds 400 ms; `game.step()` per
tick, `game.command(player, cmd)` for inputs; the sink gets
`{send(evJSON), sendBinary(snapshot)}`.

**Ours:** the guest paces itself through our time-API shims and our host
presents frames as fast as it can; the control FIFO executes between
frames on the guest thread (`GAME_CONTROL_API.md` Surface). We have no
host-owned tick grid — which is fine for single-player but leaves the
multiplayer loop implicit: "tick" is whatever the guest did between two
presents, and a snapshot or command has no well-defined tick number.

**The adoption — a host-side tick gate, not a host-side sim.**

- The host's present/message pump grants the guest up to N sim steps on a
  40 ms boundary: ≤4 catch-up steps per pump, hard snap (drop the drift)
  past 400 ms — d2o's exact numbers (§1.6), chosen because D2's logic is
  25 Hz anyway. The host owns the WALL CLOCK; the guest owns WHAT A TICK
  DOES (D2Game's own per-tick update). We implement scheduling; the corpus
  implements simulation.
- Payoff: (a) a host-side tick counter that numbers snapshots and paces
  the realm ping cadence; (b) render rate decoupled from sim rate (a 60 Hz
  shell on a 25 Hz authority, which is what a thin-client Track B assumes);
  (c) determinism gates for difftest stay possible because the schedule is
  host-controlled.
- **Risk to gate on**: the corpus already paces itself via the time APIs
  our shims answer. A host tick gate that ALSO lets the guest time itself
  is double pacing. The gate must own the pacing source it grants (or the
  shims must report granted ticks), and a difftest run must show boot
  progression unchanged with the gate in control. This is an open question
  (§9 Q4), not a design footnote.

## 4. The snapshot codec (0x53, 16 B/unit)

**d2o (§1.7.4):** every tick the server emits `7 + 16N` bytes: magic 0x53,
u32 tick LE, u16 unitCount, then 16 B per unit — id u32; x,y u16 fixed
/16 (subtile precision); direction u8 in D2's 64-dir space; mode u8
indexed into the D2 unit-mode enum (NU WL RN GH TN TW A1 A2 BL SC TH KK
S1 S2 S3 S4 DT DD SQ KB OP ON S5); anim frame u16; animRate<<2 u8; hp
fraction u8 (0..255); flags u8. ~200–600 B/tick for a typical screen.
Events carry everything semantic; snapshots carry only motion/life. The
client applies snapshots to all units EXCEPT its own while its predictor
is engaged.

**The field-by-field mapping onto OUR corpus addresses** (all pinned in
`GAME_CONTROL_API.md`; runs 41–55 verified):

| 0x53 field | our source | note |
|---|---|---|
| id u32 | unit-hash record +0x0c | the same unit id space the client already resolves (`GetUnitByTypeAndId` 0x45f190) |
| x,y /16 | GetUnitX/Y (0x456530/0x456560) → path +0xc/+0x10, subtiles | d2o stores 1/16-subtile fractions; our accessors return whole subtiles — the fraction lives in the path struct's fixed-point low bits; pin exact offsets at implementation time (§9 Q5) |
| dir u8 (64-dir) | the unit path/direction field | D2's own 64-dir space in both stacks — zero translation |
| mode u8 | the mode tables the ticker 0x45eb90 walks | the SAME D2 mode enum d2o indexes (their `NU WL RN … S5` string is the corpus's own mode space) |
| anim frame u16 | the unit's anim/frame state | needs one pinning pass (the anim struct offsets are not yet in the API table) — §9 Q5 |
| animRate<<2 | the unit's anim rate | same pinning pass |
| hp fraction u8 | life/maxLife quantized to 0..255 | host-side quantize |
| flags u8 | our own projection (visible/operable/selectable-style bits: the +0xc4/+0xc8 gate bytes are precedents) | d2o's flag semantics are client-private; we define ours |

The 16th byte of the record is **not named** in the report (the fields sum
to 15) — treat as reserved/padding and confirm against the JS before
freezing our encoder (§9 Q1).

**Who consumes it:**

- **Track A (corpus peers)**: nobody — D2Net packets already carry
  equivalent state (wave 80). The encoder is still worth building early as
  a DIAGNOSTIC: a 25 Hz JSONL of unit motion is a strictly better oracle
  for movement/desync questions than frame diffs, and it reuses only
  pinned reads (the hash walk is proven at 11–19 live objects per run,
  `GAME_CONTROL_API.md`).
- **Track B (thin consumers)**: the codec is the wire. An observer/thin
  client needs JSON events for semantics + 0x53 frames for motion — the
  d2o split (§1.7.4) exactly.
- **Prediction**: d2o's predictor (client-side pathfinding on the walk
  grid, replayed move path, correction offset + settle window, RTT
  smoothing 0.7·old + 0.3·new, §1.7.4) is CLIENT code we would only need
  for a thin client of our own. The corpus client is already structurally
  predict-local/reconcile-remote — the hero's walk is resolved by the
  client's own pathfinder and the server corrects (the whole walk_to
  campaign demonstrates client-authoritative local motion with server
  reconciliation, `GAME_CONTROL_API.md`). We adopt the RULE ("snapshots
  skip the local unit while it is self-driving") even where we don't need
  the smoother.

## 5. The gameTicket flow

**d2o (§1.7.4):** `createGame`/`joinGame` (name, password, description,
difficulty, maxPlayers ≤ 8, levelDiff) on the realm returns
`{t:"gameTicket", ticket, url, game}`; the client opens the game WebSocket
at `new URL(url, realmUrl) + "?ticket=" + enc(ticket)`. The ticket IS the
auth — identity was pre-verified on the realm, and the game server
validates the ticket out-of-band. Reconnects fetch a FRESH ticket. Close
codes carry save semantics: 4005 "server stopped, saved up to the last
moment"; 1006-after-open "connection lost, saved up to the last few
seconds".

**Ours:** today a TCP/IP join is host-address + game name + password in
D2's own join protocol, no lobby, no admission control. The adoption:

1. The realm holds the game registry (the `listGames`/`gameDetail` shapes,
   §1.7.3, polled every 5 s client-side) and answers createGame/joinGame
   with tickets — same envelope, our registry entries carry the corpus
   facts that matter (difficulty, expansion, hardcore, current players ≤8,
   the host process address).
2. Our host process — the one whose integrated D2Game is the authority —
   receives the ticket secret from the realm and validates joiners against
   it. **The check lives at the D2Net join boundary as a host-side gate**,
   not inside D2Game: a join whose ticket does not validate is refused
   before the guest's join path engages, exactly the layer where wave 80
   already intercepts and logs every winsock call. No corpus bytes change;
   unpatched D2Game never sees an uninvited peer. (The alternative —
   carrying the ticket inside D2's join-info fields — touches the guest
   join path and buys nothing; §9 Q2 covers the binding details.)
3. Same-origin path routing (§1.7.4) maps onto our process reality: realm
   and first game server CO-EXIST in one process (the path namespace is an
   in-process dispatch table). Scale-out is d2o's shape inverted-but-equal:
   their engine worker runs unmodified headless in Node (§1.7.5); OUR
   analog is a headless recomp guest process per game behind the same
   realm — if our loader can run without a surface at all (§9 Q3).
4. Reconnect: adopt the fresh-ticket rule. D2's own rejoin/ghost flow and
   d2o's refetch differ in who remembers the character; the mapping needs
   a decision (§9 Q2).
5. Close-code semantics transfer to our socket shim because our teardown
   already has the needed machinery: wave 80's quiescing teardown
   (park imports → bounded quiesce → reset) is precisely "saved up to the
   last moment" — the host saves the .d2s on teardown, and the close code
   it emits should tell the truth about how far that save reached (4005 vs
   1006, §1.7.4).

## 6. The account/login layer

**d2o (§1.7.1–§1.7.3):** realm hello `{t:"hello", version:1, dataHash,
client, data:<dataProfile>}` → `welcome` → `ready {motd, news, realm,
ladder, mail}`; ping/pong every 10 s for RTT; errors carry
`{req, code, msg}` with codes like `dataMismatch` (game files differ) and
`serverBusy`; a `request(msg, replyType, timeout=10 s)` RPC helper.
Accounts: login/createAccount/forgotPassword/resetPassword/verifyEmail/
changePassword/accountInfo/setEmail; passwords plaintext in JSON over WSS,
stored scrypt+salt server-side; a login QUEUE (`{t:"queue", position,
etaSec}`, `leaveQueue`) when the realm is full. Characters: list/create/
delete/convert/select — with `expansion`, `hardcore`, `ladder` flags.
Lobby: channels, chat, presence push with an Operator/Away/DND/Squelched/
InGame bitmask 1/2/4/8/16, the `"__leaving__"` tombstone, gateways as a
configured URL list (`d2web.gateway` + `VITE_GATEWAYS`).

**Ours, mapped:**

- **The version/dataHash gate is load-bearing for us, more than for d2o.**
  RECOMP_STATE pins an unresolved provenance split between the 1.14b
  corpus we boot and the 1.14d product target. A realm that gates on a
  dataHash refuses mismatched peers BEFORE they meet — `dataMismatch` is
  the code (§1.7.1). Our dataHash = FNV-8hex over the COMPILED excel
  corpus (the `excel_compile.c` output), with the dataProfile naming the
  MPQ set and game version. Open definition questions in §9 Q9.
- **Login flows**: adopt the envelope and the flow list verbatim — they
  are Battle.net-shaped but service-agnostic, which fits "Battle.net
  excluded by architecture" while giving our realm the same UX surface.
  The login queue matters only under process-per-game scale; ship it
  behind a flag or defer (§9 Q12).
- **scrypt+salt, presence, email/reset-code expiry stay server-side** —
  d2o keeps them there (§1.7.5) and so do we. Our runtime needs no crypto
  for this; it belongs to the realm process, not the guest (§9 Q8).
- **Characters are .d2s blobs.** d2o's realm stores JSON saves and its
  client rebuilds from them; our realm stores the .d2s our writer emits
  (`runtime/src/d2s.c`) plus metadata read FROM the blob (name, class,
  level, hardcore/expansion/ladder status flags) for listChars/charSelect.
  This is the compatibility differentiator §1.8 item 7 documents from the
  negative side. `convertChar` (SP↔HC) maps to rewriting the .d2s status
  flags we already checksum-rewrite — feasible, verify flag semantics
  first (§9 Q7).
- **Gateways**: `d2web.gateway` + gatewayNames (§1.7.3) become a realm
  list in our config (env/file, names-overrides included). Note the
  interaction with wave-80 containment: the winsock allowlist is IPv4-CIDR
  rules with loopback default, and a WSS realm is NAME-based — the
  allowlist needs a hostname exception story or realms stay
  loopback/LAN-only for M6 (§9 Q13).
- **Bnclient**: the lifted BNCS client stays dormant. The realm replaces
  the service it spoke to; nothing in the corpus is asked to speak the new
  protocol.

## 7. What our host implements vs what stays server-side

**Our host (the recomp process) implements** — all of it host-side
adapter/projection code; zero corpus-byte changes:

1. the 40 ms tick gate + tick counter (§3) and the pacing handoff with the
   time shims;
2. the 0x53 snapshot encoder reading the unit hash + pinned accessors at
   tick boundaries (§4);
3. the game socket endpoint: ticket validation at the D2Net join boundary,
   close-code-true teardown (§5), the JSON command/event surface IF/WHEN
   Track B is chartered (§8);
4. the realm client face of the host: game registration, membership
   heartbeat, ticket fetch;
5. winsock-allowlist policy for the realm endpoint (§6).

**The realm (server-side, NOT the guest, NOT the loader) implements** —
d2o's §1.7.5 list, adopted:

1. the account store: scrypt+salt, email flows, reset-code expiry;
2. the login queue and admission;
3. character persistence — .d2s blobs + blob-derived metadata;
4. the game registry, ticket minting, presence, channels/chat, motd/news;
5. ladder and mail — defer both (d2o ships them; M6 does not need them,
   §9 Q12).

**The corpus (the guest) implements** — unchanged, as in single-player and
wave 80: the authoritative simulation (D2Game), the client sim/prediction
(D2Client's own pathfinder + reconcile), DRLG on both peers from the
shared seed, D2Net's packet protocol over our winsock adapters, and the
.d2s save surface.

**Explicitly NOT adopted:** server-built map layouts (enterLevel layout
delivery, §1.7.4) — d2o needs it because their client never runs DRLG; our
peers both run the corpus DRLG from the shared seed, and reimplementing
DRLG outside the corpus to feed thin clients is a Track-B-sized project of
its own. Thin clients get layouts the same way observers get everything
else: streamed events/derived data, not a second DRLG (§9 Q6).

## 8. Two tracks (the scoping recommendation)

- **Track A — M6-aligned, corpus-faithful**: realm layer (hello/dataHash,
  accounts, chars, lobby, tickets) + tick gate + ticket-gated D2Net joins
  + snapshot encoder as a diagnostic. In-game wire stays D2's own. This
  delivers "two machines play one game, brokered by a realm, with accounts
  and a lobby" — the M6 exit criterion plus the d2o-shaped service layer
  around it. Every piece is host/realm-side; the corpus never changes.
- **Track B — the thin-client horizon**: our host becomes a d2o-shaped
  game server — JSON semantic events (the §1.7.4 event table mapped onto
  D2Game state), 0x53 snapshots, JSON commands resolved through the same
  guest-call machinery the control FIFO already uses (the client
  order-queue at C+0x150 — armer 0x45bf40, drainer 0x47d470 — is a
  working precedent for "a command channel into the corpus",
  `GAME_CONTROL_API.md`). Large surface (trade/store/NPC/item ops each
  need a D2-packet→JSON mapping); charter separately after A.
- The codec, the envelope, and the ticket shape are COMMON to both tracks
  — which is the argument for building them once, in A, to d2o's exact
  shapes (§1.7).

## 9. Open questions

1. **The snapshot record's 16th byte** (+15) is unnamed in the report —
   reserved or payload? Confirm against the JS before freezing our
   encoder (§4).
2. **Ticket binding details**: single-use vs session-bound; expiry;
   reconnect identity (d2o refetches a fresh ticket — how does that map
   onto D2's own rejoin/ghost semantics?); and what the realm↔gameserver
   channel actually is (d2o validates "out-of-band" — that channel is
   server-private and was NOT in the client bundle; we must design ours:
   ticket delivery + membership heartbeat).
3. **Realm topology**: realm+first game in one process (simplest), one
   headless guest process per game behind a realm (d2o's shape), or an
   external realm service. Sub-question: CAN our loader run a guest with
   no surface/video at all (the "engine worker headless" analog), or does
   a server lane need a null-present surface?
4. **Pacing handoff**: imposing a host 40 ms gate while the corpus still
   times itself through our shims risks double pacing; the gate must own
   (or be reported by) the granted-tick source, and a difftest must show
   boot progression unchanged under the gate.
5. **Snapshot source pins**: the anim frame/rate struct offsets are not in
   the API table yet; the /16 subtile fraction needs its exact path-struct
   offsets pinned; and the encoder should read the HOSTING side's truth —
   the client unit hash mirrors the server with client-side latency, so
   confirm whether D2Game-side tables are the better source for an
   authoritative snapshot (they are less pinned than the client hash).
6. **Track-B command surface phasing**: move/cast/interact are cheap (the
   order queue precedent); item ops imply the D2 item-byte/grid model in
   JSON; trade/store/NPC flows are the bulk. What is the minimum
   command set that makes a thin client PLAYABLE vs merely observable?
7. **Char metadata from .d2s**: name/class/level/status-flags reads are
   covered by d2s.c, but the hardcore/expansion/ladder flag semantics and
   `convertChar`'s rewrite need verification before listChars/charSelect
   ship.
8. **Auth posture**: d2o sends passwords plaintext over WSS (TLS is the
   only crypto layer, §1.7) and stores scrypt+salt. Accept TLS-only parity
   for M6, or require token auth from day one? And scrypt with no new
   dependency — portable C in the realm process?
9. **The dataHash definition**: over compiled .bin tables or raw .txt?
   Which tables, which order? How do mods move it? And the policy when a
   1.14b peer meets a 1.14d peer — `dataMismatch` refusal is the safe
   default given RECOMP_STATE's provenance caveat.
10. **Presence truth**: the InGame presence bit (§1.7.3) requires the realm
    to learn game membership from hosts — that is the realm↔gameserver
    channel of Q2; the heartbeat/report schema is ours to define.
11. **Lobby chat federation**: d2o bridges in-game and lobby chat over the
    same socket family (§1.7.4); our corpus peers chat via D2Net packets —
    do we bridge the two planes (host relays) or keep lobby chat
    realm-plane only for A?
12. **Feature deferment ladder**: motd/news are trivial; login queue only
    matters at process-per-game scale; ladder and mail are the natural
    defers. Confirm the M6 cut.
13. **Containment vs realms**: the wave-80 allowlist is IPv4-CIDR with a
    loopback default and name-based resolver answers dropped outside the
    list; a remote WSS realm needs either a hostname allow rule or stays
    loopback/LAN for M6. Decide before the realm endpoint exists.

## 10. Evidence

- d2o protocol spec: `RESEARCH_BROWSER_D2_BUNDLES.md` §1.6 (the 25 tps
  worker), §1.7 (realm socket, accounts, lobby, game servers, snapshot
  codec, commands, server notes), §1.8 (the transfer list this document
  operationalizes; item 7 = the JSON-save negative result).
- Our multiplayer floor: `TCPIP_SESSION.md` (wave 80; recomp↔recomp over
  real Winsock; containment; traffic log; teardown; `tools/mp/`).
- Corpus-side command/channel precedent and every pinned address cited in
  §4/§8: `GAME_CONTROL_API.md` (unit hash, GetUnitX/Y, mode ticker, hover,
  the order-queue armer/drainer, the integrated server).
- Scope + provenance constraints: `RECOMP_STATE.md` (TCP/IP in scope;
  Battle.net excluded; 1.14b-vs-1.14d caveat; w80 entry).
- M6 exit criterion: `ROADMAP.md` M6. Census status (D2Net 136/136;
  bnclient-w1): `CANONICAL_CORPUS_REPORT.md`, `D2NET_WIDEN2.md`.
- Save surface: `runtime/src/d2s.c` (v96 writer, rot32-left checksum).
- Data layer for dataHash: `runtime/src/excel_compile.c`.

Lane note: this session's run-lane marker is
`build/w82-run3/LANE-CLAIM-realm-protocol-research.md` (research-only;
zero guest boots; no run numbers consumed).
