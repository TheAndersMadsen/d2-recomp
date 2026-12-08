# WP_ACTIVATION_RCA — why the act-1 bitfield stayed 0x00000001 (runs 56-64)

2026-10-15, read-only research over `build/w82-run3/` (archive/runs/run1..run63
+ run64 in-flight). Question: runs 61/62/63 reportedly reached the Cold Plains
waypoint cell (5714,5149) and ran the ARMER(0x45bf40)+DRAINER(0x47d470)
interact, yet the save's act-1 bitfield stayed `0x00000001` (bit0 only; bit1
never flipped). Root cause: **the premise is wrong at step one — no interact
was ever issued.** The hero never crossed the moor→Cold Plains seam; the bit
never flipped because the claim chain never started. The interact mechanic
itself needs no fix (§4): the gap is a ROUTE problem with two layers —
off-screen click pins in the moor (root-caused, fixed in walker v10) and a
physical fence on the seam that the offline walkability mask does not model
(still open).

## 1. The controlling evidence: the interact never fired

The FIFO audit (`gamectl.sent.jsonl` — every line the driver sent, with
gamectl's write-failure audit) and the logs are authoritative:

```
grep -c 45bf40 run61/run62/run63/gamectl.sent.jsonl  ->  0 / 0 / 0
grep -c "45bf40|47d470" run56..run60/gamectl.log     ->  0 everywhere
```

In `wp_coldplains.py` the ARMER is reachable ONLY from `claim()`, which runs
ONLY after `discover()` returns a non-town waypoint-class unit from a census.
No census in runs 56-64 ever saw one — the stone's room never loaded, so no
class-119 unit ever entered the client hash at 0x79def8:

| run | progress | end state |
|---|---|---|
| run56 | banked at r12 | "no non-town waypoint unit discovered; banking", rc -15 @ 1520 s |
| run57-59 | pinned on the town SE inner-fence band (5538-5561, 4722-4769) | never out of the camp's shadow |
| run60 | E-edge pin at (5820,4628) | banking |
| run61 | **the deepest run**: r08 ARRIVED (5654,5053) on the seam face; r09 aimed the certified crossing (5627,5107) — 6 tries, ALL refused (deepest click (5651,5080), hero y frozen at 5053); r10-r12 marched the fence E (5645→5672→5677→5683, y=5053), every S/E step refused; final pose (5683,5053) = **101 subtiles from the stone, 27 N of the seam** | rc -15 @ 913.7 s; censuses r01-r12: `waypoints []` |
| run62 | corridor-mouth pin (5663-5670, 4713-4740), 349 subtiles short of the seam-face target | rc -15 @ 555.8 s |
| run63 | same mouth pin (5663,4722) | rc -15 @ 544.7 s |
| run64 | HARD-PINNED at (5676,4741) since r03 (11:05:33Z) — 12+ consecutive legs, ~13 min, zero movement, all 12 STEP_JITTERS refused; census frozen at `classes [37,83]` (no rooms load); hover flag 0; **20 of its 110 `queued=input-click` walkto replies computed to pixels OUTSIDE the 800x600 client (sx<0 / sy>600) — an off-screen click is a silent no-op, the pin's root cause (the lane's v10 finding; see §5.A.2)** | archived; run65 adopted on the v10 walker |

All three archived runs were also killed externally (rc = -15, SIGTERM at
544-914 s — before the driver's own 1450 s banking deadline and the runner's
`guest_timeout_s` = 2400) while the ladder was being iterated (v7/v8/v9
comments in `wp_coldplains.py`). The saves that read bit0-only are the plain
banking saves of runs that never arrived — they committed correctly and
recorded "never activated".

## 2. DIFF — camp-era success chain (runs 47-54) vs runs 61-63

Camp era = the Rogue Encampment waypoint (class 119, **uid 10**, (5499,4689),
bit0 pre-set — panel-open witnessable, bit flip not).

| dimension | camp era (run48 18:50Z; same chain in 50/51/52/54) | runs 61/62/63 |
|---|---|---|
| hash walk (0x79def8, type-2 chains) | 11-19 objects every census; class **119 present** (uid 10 @ (5499,4689)) | spawn/campwp: 17-19 objects incl. 119 uid 10; every later census 2-13 objects, **no 119** (classes 2/37/56/83/130/139/155/174/175/242/248) |
| unit/class/uid the interact targeted | class 119, uid 10 — hover-verified (flag=1 type=2 id=10 at (480,284)) | **nothing — claim() never ran** |
| gates (rec+0xC0, 16 B) | +0xC4 = 0x03000030 (bit1 OPERABLE set), +0xC8 = 0x80000002 (bit7 SELECTABLE set) — run48 @ 0x7e1c5ec0 | never read |
| parking | walk_to parks adjacent — final pose 6.1 subtiles, parking ladder 6/6 (51/52/54) | never parked at a waypoint |
| ARMER `callf 0x45bf40 0x13 pPlayer 2 uid` | 52/54: in-range arm consumed between two fifo lines (eax=2, next read zeros); 53: armed FROM SPAWN (eax=2), queue `{1,0x13,2,10}` stayed armed through 4 polls + an explicit drain while the frame loop walked the hero — the panel opened anyway | **0 sends** |
| DRAINER `callf 0x47d470 pPlayer` | 53 only (eax=0; bounded escalation — the frame loop at 0x44a855 drains per frame regardless) | 0 calls |
| game's visible response | **waypoint panel OPENS** ("No Other Waypoints Activated", "Rogue Encampment" lit) — runs 48/50/51/52/54 (panel-region brightness 28.70-28.91) | none; run61's face censuses saw 2-5 objects — Cold Plains rooms never loaded at 27+ subtiles out |
| queue as completion signal | UNRELIABLE either way: in-range it drains between lines (reads zeros — once mis-scored "the armer refused", cost 52/54 a cycle); out-of-range the mode ticker (0x45eb90) keeps it armed while walking (run53) | n/a |
| save vs interact timing | run48: arm 18:50:30 → drained 18:50:31 → panel shots 18:50:33-36 → save tail 18:50:36-43 ("save CHANGED" = the any-save-rewrites-bit0 effect, the run55 control) — save ~10 s AFTER a completed interact, minutes-separated from any claim in the driver's structure | save tail ran 9-15 min after attach with NO interact ever; bitfield = seed baseline + bit0 |

## 3. Ranked hypotheses

**H0 — the interact never executed (CONFIRMED, the actual cause).** Zero
ARMER/DRAINER sends in every audit; zero waypoint discoveries in every census;
run61 — the only run to reach the seam face — had every crossing click
refused by the fence (§1). FOR: nothing in the archive contradicts it; the
brief's symptom paragraph does (it recounts an interact that is not in the
logs — likely a mis-summary of the ladder AIMs: run61's r09/r12 aimed
(5627,5107)/(5714,5149) while pinned 101 subtiles short).

**H1 — wrong unit uid/class at Cold Plains (UNTESTED, low risk if handled).**
The driver never probed anything there. The prestudy (`COLDPLAINS_CELL.md`)
names the stone: **class 119** (the same DS1-id-52 → classId-119 chain as the
live-verified town anchor), world (5714,5149), level-local (314,69). The uid
is a dynamic per-game id, NOT a per-class constant — the town's "uid 10" was
never a pattern to replicate; `discover()` accepts any waypoint-class unit ≠
the town triple and `claim()` uses the census rec/uid verbatim, so the
criteria are sound. What the driver probed vs the prestudy: identical targets
(the failure was execution — the fence — not targeting). The one real trap
for the eventual claim: the DRAINER's hard gate — FUN_0047d410 dispatches
type 2 only when the unit's **+0xC4 bit1 (OPERABLE)** is set. READ
`rec+0xC0 16` on discovery (camp values above); if bit1 is clear, chunk-write
it (`write rec+0xC4 <u32|0x2>`, ≤15 B — the run47 tokenizer cap) before
draining, else the queue keeps armed forever and nothing reaches the server.

**H2 — interact distance/facing (LOW; refuted as designed).** The armer arms
from any distance (run53) and the frame loop's walk-first (ticker 0x45eb90)
closes it; camp parked at 6.1 subtiles 6/6. Mitigation that makes it moot:
park within ~6 subtiles first so the claim never depends on walk-first
succeeding over unknown terrain. The server's ≤10-subtile travel gate
(0x49, §4) governs panel TRAVEL, not activation. Facing is not a D2 object-
interact concept.

**H3 — panel opens WITHOUT activation; activation needs a panel-destination
click (REFUTED by the game's own code, §4).** The bit is set inside the
server-side operate function invoked by the stone interact itself, BEFORE the
panel packet; the 0x49 panel click REQUIRES the bit already set (it travels
only `if (WAYPOINTS_IsActivated(...))`). A lit entry is the readout of an
already-set bit (the camp panel lit "Rogue Encampment" with zero entry clicks
— the run52/53/54 entry clicks were post-open diagnostics). A panel-entry
click is a TRAVEL order — it would teleport the hero mid-claim;
`claim()`'s docstring already forbids it.

**H4 — the bit was set in memory but the save ran before the write committed
(REFUTED, two ways).** (a) Structurally: the bit is an OR into
`pWaypointData` executed synchronously on the server thread during the queue
drain (§4); there is no separate commit to race — the save-and-exit tail
serializes `pWaypointData` as it stands whenever it runs. (b) Empirically:
run48's timeline shows arm→drain→panel→save completing in ~12 s, and the
driver's tail runs at the very END of the run. Runs 61-63's saves committed
(hash changed) and correctly recorded bit1=0 because activation never
happened. The observed `0x00000001` is the seed baseline plus the
any-save-rewrites-bit0 effect (the run55 control), not a lost bit1.

## 4. Cross-check: how the game's own code sets the waypoint bit

Client chain (1.14b-pinned in the corpus binary /Game.exe-11e940,
`GAME_CONTROL_API.md` §interact): the click path (FUN_0045d520 far-interact)
or `0x45bf40` writes `client+0x150..0x15c = {queued=1, kind=0x13, type=2,
uid}` → the frame loop (FUN_0044a6d0, per-frame at 0x44a855) calls the
DRAINER `0x47d470` → FUN_0047d410 gates on the unit's +0xC4 bit1 →
FUN_0047d110 sends the 0x13 interact to the integrated server.

Server side (the 1.10-faithful translation, `reference/prior-art/D2MOO`;
same chain, 1.14b addresses differ — `CANONICAL_CORPUS_REPORT.md` is a
difftest roll-up and names no waypoint-set function):

- `OBJECTS_OperateFunction23_Waypoint` (D2Game.0x6FC79490,
  `D2Game/src/OBJECTS/ObjMode.cpp`): on the stone interact it (1) derives
  `nWpNo` from the stone's room level via
  `WAYPOINTS_GetWaypointNoFromLevelId`, (2) **immediately**
  `WAYPOINTS_ActivateWaypoint(pPlayerData->pWaypointData[difficulty], nWpNo)`
  — the bit flips HERE, (3) starts the OPERATING anim, and (4) on the next
  operate tick sends packet **0x63** carrying
  `WAYPOINTS_ValidateAndCopyWaypointData` — the whole ALREADY-updated
  bitfield. **The panel renders post-activation state: a frame showing
  "Cold Plains" lit IS a live activation witness.**
- `WAYPOINTS_ActivateWaypoint` (D2Common.0x6FDC3E80, export #11147,
  `D2Common/src/D2Waypoints.cpp`):
  `pData->nFlags[wField/16 + 1] |= 1 << (wField & 15)` — Cold Plains is
  wField 1 → bit1 of the act-1 word (.d2s u32 @0x283 Normal, @0x29B
  Nightmare, @0x2B3 Hell; `wp_check.py` parses these).
- `WAYPOINTS_IsActivated` (#11146) / `PlrMsg.cpp`
  `D2GAME_PACKETCALLBACK_Rcv0x49_TakeOrCloseWp`: the panel-entry click is
  TRAVEL only — it travels to `nLevelId` only if the bit is already set;
  `nLevelId==0` re-dispatches OperateFunction23 (activate + 0x63). It never
  activates anything by itself.
- `WAYPOINTS_AllocWaypointData` (#11148): fresh player waypoint data seeds
  `nFlags[0]=0x102; nFlags[1] |= 1` — **act-1 wp0 (Rogue Encampment) is
  pre-set at player-data allocation**, which is exactly the run55 control's
  mechanism (any in-world act-1 save writes bit0=1, no interact). bit1 has no
  such default; setting it requires the stone operate. The save cannot "miss"
  a set bit: `PlrSave2.cpp` serializes `pWaypointData` as it stands.

## 5. Fix recipe for the next run

The claim chain (`claim()`: armer/drainer callfs + the save tail) is sound —
DO NOT change it. What changes is the route and the witnesses.

### A. The actual gap: get the hero into Cold Plains

Two separate blockers, both navigation:

1. **The seam fence (killed run61 — the closest attempt).** The moor→cold
   seam is a PHYSICAL fence line at y≈5053 on the probed span; the r10-stall
   frame identifies it as **Flavie's post** (nameplate visible in the frame;
   `LANE-CLAIM-gamectl-run56.md` amendment). The offline router's walking
   mask is floor-only and lacks the wall — its own note says "the seam is
   open along the whole span", which is why `COLDPLAINS_CELL.md`'s certified
   crossing (5654,5054)→(5627,5107) is refused live. Trust live `hero_pos`
   deltas, never the offline mask, in this band.
   - **Crossing scan** (the probed span x 5632-5699 is WALL; the never-probed
     spans are x < 5632 and x > 5699): from each face pose (x, 5053) issue
     ONE full-budget south step `walkto x 5086` — the click target must land
     PAST the fence so the pathfinder plans to the far side; run61 never
     clicked past y=5080 (deepest (5651,5080), still inside the band), which
     is exactly why every step refused with zero movement. Scan x in
     {5627, 5620, 5613, 5606, 5660, 5667, 5674, 5681} (W-half first — the
     prestudy's crossing diagonal points there); zero-gain results advance x;
     the first pose whose y jumps past 5080 is the gap.
   - **Locate the sentry instead of guessing:** extend the census with a
     type-1 walk (same hash, buckets 128..255) at the face; read each hit's
     cell via `callf 0x456530/0x456560`; Flavie's cell anchors the gap — aim
     the S steps 4-6 subtiles beside it, never through it (unit cells block
     pathing; the hover guard protects click pixels only, not path targets).
2. **The corridor-mouth pin (killed run62/63; held run64) — ROOT-CAUSED, and
   it was NOT terrain:** the walker clamped the WORLD delta but never the
   final CLICK PIXEL. With the camera drifted, steps projected outside the
   800x600 client — run64: 20 of 110 walkto replies at sx=-96..-64 /
   sy=604..700 — and an off-screen click is a SILENT no-op
   (`queued=input-click` is the queue, not delivery). That is why all 12
   jitters "refused" from (5676,4741) with hover flag 0 (the cursor never
   rested anywhere real) and the census froze. Fix landed as driver v10
   (worktree, RUN3_SESSION runs 61-65): clamp in CLIENT-PIXEL space
   (project → clamp → unproject). If a pin persists even with v10, fall back
   to the angle-change unstick: walk NW onto the proven corridor line
   (e.g. (5668,4733)), then re-approach the S-entry gap (x 5677-5683 exact,
   the v9 finding) with the jitter cycle reset; run60 proved the latitude E
   of the mouth open moor ((5749,4668)/(5756,4659)) — the S-probe at
   x 5700-5760 remains the bypass.
3. **Driver mechanics (for the lane owner — not edited here, read-only lane):**
   - v10 (worktree, RUN3_SESSION runs 61-65) adds the pixel-space clamp that
     fixes §5.A.2. Still open in v10: the explore loop (`walk_to(lx, ly,
     tag)`) ignores `walk_to`'s return, so a pinned leg burns 6 tries and
     the next leg aims from the same pin (run64's 12 zero-gain legs). Fail
     fast: on a leg ending >3 subtiles short, re-aim once from the end pose,
     then backtrack before advancing.
   - Force a census the moment `hero_pos` reads `y > 5080` — the room load
     streams the stone into the hash within a few subtiles of entry.
   - Budget: the walk is ~30 legs at the observed ~65 s/leg; runs 61-63 were
     SIGTERM'd at 544-914 s mid-explore. Do not kill a run before one full
     seam-crossing scan completes; claim immediately on discovery.
4. **After the seam:** staged legs from the first y>5080 pose (all within the
   walker's clamp budget as single legs): (5668,5109) → (5673,5110) →
   (5683,5120) → (5685,5120) → (5714,5149). Discovery = the first census with
   a class-119 unit ≠ (uid 10, 5499, 4689).

### B. The claim chain (API-verbatim, once the stone is in the census)

```
callf 0x45f5f0                          # pPlayer (GetPlayerUnit)
<census: hash walk 0x79DEF8, type-2 chains>
                                        # rec = class-119 record, uid != 10;
                                        # pos via callf 0x456530/0x456560 rec
read 0x<rec+0xC0> 16                    # gates: +0xC4 bit1 OPERABLE,
                                        # +0xC8 bit7 SELECTABLE
                                        # camp ref: C4=03000030 C8=80000002
                                        # IF +0xC4 bit1 CLEAR:
write 0x<rec+0xC4> <u32 | 0x00000002>   # chunk-write (<=15 B) — the drainer's
                                        # FUN_0047d410 hard gate
walkto ...                              # park within ~6 subtiles of (5714,5149)
move <px> <py> ; read 0x79eb00 36       # hover verify: flag=1 type=2 id=<uid>
callf 0x45bf40 0x13 0x<pPlayer> 2 0x<uid>
wait presents 180 ; poll x4             # frame loop walks + drains (0x44a855)
callf 0x47d470 0x<pPlayer>              # bounded escalation ONLY (camp run53)
shot <tag>-panel                        # THE LIVE WITNESS: the 0x63 panel
                                        # data is sent AFTER ActivateWaypoint
                                        # — "Cold Plains" lit on that frame
                                        # proves bit1 already flipped
key ESCAPE ; click 355 255              # the proven save tail (+1 retry)
```

- Fallback if the armer arms nothing (its type-0 guard): the proven
  chunked-write equivalent (run48/50; each ≤ 15 bytes):
  `write <C+0x150> 0100000013000000` then `write <C+0x158> 02000000 <uid LE>`
  where `C = *(pPlayer+0x14)`.
- Do NOT read the queue as the completion signal (§2 camp race: in-range it
  drains between lines, out-of-range it stays armed while walking). The
  witnesses are the panel frame and the save.
- Do NOT click panel entries before the panel shot (a lit entry is a travel
  order; travel is irrelevant to the claim).
- Last-resort only (not pinned — do not guess): direct activation
  `WAYPOINTS_ActivateWaypoint(pData, 1)` is D2Common export #11147, merged
  into 1.14b Game.exe; its address must first be pinned in the Ghidra project
  (/Game.exe-11e940) via the `nFlags[wField/16+1] |= ...` body xref'd from the
  save writer, then `call <addr> <pWaypointData> 1`.

### C. Verification

```
python3 tools/fleet/run_postmortem.py build/w82-run3/runNN \
    --seed "build/impl-actexit/seed11/files/Diablo II/Save/FleetHero.d2s"
# expect waypoint.act1_set to gain "Cold Plains"
# and .d2s u32 @0x283 (Normal; likewise 0x29B/0x2B3): 0x00000001 -> 0x00000003
```

A change NO control reproduces: bit1 has no alloc/save default (§4). The
panel frame is the in-run corroboration; the three-difficulty flip is the
claim.

## 6. Evidence index

- FIFO audits: `build/w82-run3/archive/runs/run{61,62,63,64}/gamectl.sent.jsonl`
  (zero `45bf40`/`47d470`); `gamectl.log` censuses and leg-by-leg refusals as
  cited (run61 r08-r12 10:31:50-10:36:11Z; run64 r03+ 11:05:33Z+; run64's
  off-screen walkto replies: 20 of 110 at sx<0 / sy>600).
- Postmortems: `run{61,62,63}.postmortem.txt` — rc -15, waypoint IDENTICAL,
  `act1_set = ["Rogue Encampment"]`, exp_delta 0; saves re-verified
  bit0-only in `archive/runs/run6{1,2,3}/save/FleetHero.d2s`.
- Camp era: `archive/runs/run48/gamectl.log` 18:50:24-43Z (the full
  census→gates→hover→click→queue writes→drain→panel→save chain);
  `run47/50/51/52/53/54` (the ladder + the from-spawn ARMER).
- Lane narrative: `build/w82-run3/LANE-CLAIM-gamectl-run56.md` (the
  run61→64 amendments: the fence face, Flavie's post, the router-mask gap);
  `docs/fleet/RUN3_SESSION.md` runs 61-65 + the v10 walker (the
  off-screen-click pin root cause).
- Provenance note: this doc's §1-§6 reconcile landed twice due to a
  concurrent-index race with the lane worker — once under the lane's
  `wp_coldplains v10` commit message, once here; the content is identical
  except this paragraph and the v10 adoption above.
- Prestudy: `docs/fleet/COLDPLAINS_CELL.md` +
  `tools/fleet/coldplains_cell.py` (the stone class/cell, staged legs, bit1
  witness design).
- API + camp chain spec: `docs/fleet/GAME_CONTROL_API.md` (the pinned 1.14b
  table; §interact; §THE WAYPOINT CLAIM FINDING).
- Game code: `reference/prior-art/D2MOO/source/D2Game/src/OBJECTS/ObjMode.cpp`
  (OperateFunction23_Waypoint, D2Game.0x6FC79490),
  `D2Common/src/D2Waypoints.cpp` (#11146-#11148),
  `D2Game/src/PLAYER/PlrMsg.cpp` (0x49 travel-only).

Scope: this doc only. Read-only over `build/w82-run3/`; no boots, no writes
into run dirs, no lane-file edits.
