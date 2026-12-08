# GAME_CONTROL_API — the programmatic game-control layer (2026-10-14)

The DIRECTIVE (RUN3_SESSION.md, 2026-10-14): stop hand-playing the game;
drive it programmatically through our own loader. This document specifies
the API, pins every game address it uses, records the coordinate frames
(the campaign's blockers were all frame confusion), and reports the
demonstration runs (28-40).

## Surface

`platform/host/boot_probe.c` grows four `control.fifo` commands (also
usable in `--input` scripts). They execute on the guest thread that pumps
messages, between frames — the same reentrancy the user32 shim's wndproc
dispatch uses. Unlike the message steps they act on the guest directly:

    read ADDR LEN          guest memory read (LEN <= 96)
                           -> "MEM addr=%08x len=%u hex=<..>" (48 B/line)
    write ADDR HEXBYTES    guest memory write (<= 96 bytes)
                           -> "MEMW addr=%08x len=%u"
    call ADDR [ARGS...]    call a lifted guest function; up to 8 dwords
                           pushed on the guest stack (stdcall/cdecl shape)
                           -> "CALLGUEST addr=%08x args=%u eax=%08x"
    callf ADDR A1 [A2...]  the __fastcall shape: A1 -> ECX, A2 -> EDX,
                           A3.. on the stack (unit accessors need this)
                           -> "CALLGUESTF addr=%08x ecx=%08x args=%u eax=%08x"
    walkto WX WY           walk_to: stage (WX,WY) on the guest stack, call
                           the game's own D2COMMON_MapToAbsScreen through
                           d2r_call_guest (pointer args), make the point
                           viewport-relative with the game's viewport
                           globals, then queue an ordinary input click
                           (move + left down + 3 presents + left up) at
                           that point — the game's own WndProc click
                           pipeline resolves walk-vs-interact and its
                           pathfinder does the movement
                           -> "WALKTO wx= wy= sx= sy= queued=input-click"

A bad address is a reported error (`MEM-ERR` / `WALKTO-ERR`), never a
trap: every range is checked with `d2r_mem_can_access` first. A trapping
guest callee reports through the ordinary BLOCKER path (loud failure).

Driver: `tools/fleet/gamectl.py` — attach + audit (the steer18 lessons:
/proc liveness before every write, O_NONBLOCK line writes, per-line
records in `<run>/gamectl.sent.jsonl`), the read/write/call demo, and the
CLOSED-LOOP WALKER: `walk_to` steps toward the target with the click
clamped to the viewport (see §Coordinates), reads the hero's exact world
cell back through the game's own unit accessors each iteration, and
re-issues until arrival (±3 subtiles). The position read:

    callf 0x45f5f0              -> eax = pPlayerUnit  (GetPlayerUnit)
    callf 0x456530 0x<pUnit>    -> eax = posX         (GetUnitX, +0x38)
    callf 0x456560 0x<pUnit>    -> eax = posY         (GetUnitY, +0x3C)

The Cold Plains claim driver `tools/fleet/wp_coldplains.py` (run56-60)
builds on the same machinery: it POLLS for the manifest carrying a live
pid before opening the fifo (the run28 concurrent-attach fix — gamectl
reads it once and refuses), censuses the client unit hash after every
exploration leg (a waypoint-class unit != uid 10@(5499,4689) = the
discovery), and runs the interact ladder + the save-and-exit tail.

## The client unit hash — finding any live unit (runs 41-54)

`pPlayerUnit` covers the hero; every OTHER unit (the waypoint object,
NPCs, drops) lives in the CLIENT UNIT HASH, pinned this session against
the corpus binary and verified live in four runs (44/46/47/51+):

    base      DAT_0079def8              (0x79def8)
    bucket    (unit_id & 0x7f) + type * 0x80   dwords from the base
              (type: 0 player, 1 monster, 2 object, 3 item; 128 buckets
              per type, each a chain head; 0 = empty)
    record    +0x00 type, +0x04 classid, +0x0c unit id,
              +0x2c path (-> +0xc/+0x10 = x/y subtiles),
              +0xc0.. flags (see below), +0xe4 next

Enumerate by walking the type-2 (object) chains; fingerprint the
waypoint by classid 119 — the descriptor-table token "Waypoint"
(run45; the table itself, *(0x9654b0), stride 0x1c0, is the CLASS
descriptor table, not live units — run41's lesson). The Rogue
Encampment waypoint is **uid 10, class 119, at (5499,4689)**, flags
+0xc4 bit1 operable=1 and +0xc8 bit7 selectable=1 (the hover gate).
Its hover identity appears at DAT_0079eb00 (+0x00 id, +0x14 type,
+0x1c active flag) after resting the cursor on its sprite pixels —
exact pixels = the unit's own position through the pinned viewport
pair (ViewportY at 0x79d290, ViewportX at 0x79d294 — Y FIRST in
memory) and the MapToAbsScreen formula. THE RUN12 STAMP-FRAME BRIDGE
POINTED 11.5 CELLS S OF THE TRUE FOOTING (it said (5476,4746)): every
click-era walk died of that error; the game's own accessors are the
only coordinate truth.

## interact(unit) — the deferred-interact queue (runs 47-54)

The campaign's interact row, decompiled in the corpus binary
(priv/game/1.14b/PC/Game.exe = the Ghidra program /Game.exe-11e940)
and verified live:

    0x45bf40  the queue ARMER  __fastcall(kind->ECX, pPlayerUnit->EDX,
             type, uid [ESP+4]/[ESP+8], RET 0x8): guards EDX != 0,
             *pPlayerUnit == 0 (type 0 = player) and pPlayerUnit[5]
             (+0x14, the client struct) != 0, then writes
             {queued=1, kind, type, uid} to client+0x150..0x15c.
             The real click path calls it with kind=0x13, type=2.
    0x47d470  the queue DRAINER  __fastcall(pPlayerUnit->ECX): reads
             the queue, resolves the unit via 0x45f190
             (GetUnitByTypeAndId), dispatches type==2 to FUN_0047d410
             — which gates on the unit's +0xc4 bit1 (OPERABLE) and
             either executes the interaction (FUN_0047d110: the
             waypoint panel) or returns keep-armed so the frame loop
             (the mode ticker 0x45eb90, which re-arms +0x150 while the
             walk is in progress) walks the hero to the object and
             retries. This is byte-for-byte what a real waypoint click
             triggers.

    interact(waypoint) =
        callf 0x45bf40 0x13 0x<pPlayerUnit> 2 0x<wpUnitId>
    then let the frame loop drain it (the explicit
    `callf 0x47d470 0x<pPlayerUnit>` is the same function the loop
    calls, on the same thread — a bounded escalation, not a
    requirement). NO memory writes; the armer's own guards make a bad
    pPlayerUnit a silent no-op.

LIVE BEHAVIOUR (the runs 47/48/50/52/53/54 ladder):
  - a click ON the waypoint sprite from OUT of interact range arms the
    queue (run47: {1,0x13,2,10} appeared after the hover-verified
    click) and the walk-first machinery takes over; from IN range the
    click acts immediately and arms nothing (48/50/51/52/54 all read
    zeros after in-range clicks).
  - the callf armer works from any distance (run53: armed from spawn,
    the hero then walks on the frame loop); in range, the drain
    consumes it within a frame or two — a queue read >1 s later sees
    zeros, which reads as a "refusal" if you are not expecting the
    race (it cost runs 52/54 one diagnostic cycle each).
  - RESULT, every time: **the waypoint panel opens** ("No Other
    Waypoints Activated", the "Rogue Encampment" entry lit blue) —
    demonstrated in runs 48, 50 and 54.

## THE WAYPOINT CLAIM FINDING (the campaign's new floor)

The interact chain is SOLVED and PROVEN: the closed-loop walk_to parks
the hero adjacent (runs 51/52/54: the parking ladder 6/6, final pose
6.1 subtiles from the footing — the hover guard eliminated the run47
eaten-click failure class), the hash walk finds the waypoint unit, the
hover verifies the sprite pixel, and the armer+drainer (or the
equivalent chunked-write) OPENS THE WAYPOINT PANEL in four independent
runs (48, 50, 54; the concurrent session's 48/50 + this session's 54).
The panel reads "No Other Waypoints Activated" with the "Rogue
Encampment" entry lit.

**The save cannot witness this waypoint's activation — measured three
ways:**
  1. seed11 already carries act-I bit0 (Rogue Encampment) SET in all
     three difficulties: every run save is byte-identical to it in the
     waypoint section (0x279..0x2C9), including all four panel-opens.
     The 24-run "wp IDENTICAL" streak was an instrument blindness, not
     24 failures to activate.
  2. The seed11-nowp baseline (the concurrent session's clean seed,
     bitfields zeroed, checksum recomputed via runtime/src/d2s.c's
     rot-sum) does not rescue the verdict: run55 (THE CONTROL — nowp
     boot, load, immediate save-and-exit, ZERO interaction) writes
     act-I bit0 = 1 in all three difficulties (0x283/0x29b/0x2b3
     0x00 -> 0x01), byte-for-byte the change run50's milestone claim
     cited. The game sets the bit on ANY in-world act-1 save; it is
     not an activation witness.
  3. The sweep: every run save 1-54 carries bit0 set; the only zero is
     run49's pre-world corpse (a rejected save that never entered the
     game).

WHAT WOULD BE A REAL MILESTONE: activate a waypoint the seed LACKS —
**Cold Plains (act-I bit1, 0 in both seeds)**: cross the moor gate
(the solved mechanic), walk_to the Cold Plains waypoint's own cell
(the same hash walk reads it in the new level), run the same interact
chain, save, and expect bit1 0x00 -> 0x01 — a change NO control can
reproduce. Alternatively pin the live waypoint structure in memory and
diff it around the armer call (a state-level witness, no save needed).

## A KNOWN PROBE BUG, fixed in source (run47's fifo death)

`input_parse_line`'s sscanf token cap (`%31s` for a2) makes any
`write` payload >= 32 hex chars (16 bytes) spill into `extra`, so the
write branch's `n == 3` guard rejects a VALID line — and the fifo's
parse-failure path closes the stream PERMANENTLY. run47 died exactly
there (error-invalid-or-oversized line=187; the drainer callf never
fired). FIXED in platform/host/boot_probe.c (the write branch now
accepts n==3||n==4; payloads > 96 bytes still fail the length cap;
a 4th non-payload token still fails the strspn). UNTIL THE NEXT
REBUILD, the deployed 6d2acbc5 vintage keeps the bug: **keep every
write payload <= 15 bytes** (chunk; tools/fleet/wp_claim.py does).


## Pinned addresses (LoD 1.14b Game.exe — the verified corpus binary)

Every row pinned 2026-10-14 against `priv/game/1.14b/PC/Game.exe` (the
image the loader boots) in the Ghidra project, cross-checked against the
d2bs 1.14d pointers and the binary's own decompiled bodies:

| address   | symbol                          | evidence |
|-----------|---------------------------------|----------|
| 0x45e4a0  | D2CLIENT_ClickMap dispatcher    | d2bs 1.14d 0x462d00; identical case-switch shape decompiled in BOTH builds (1.14d Game114d.exe is in the same Ghidra project); in the lifted table (targets.o) |
| 0x456730  | ClickMap coordinate adjuster    | called first inside ClickMap; re-adds the viewport globals and calls AbsScreenToMap — inverting exactly the d2bs wrapper arithmetic (Core.cpp ClickMap), verified line-by-line |
| 0x6446c0  | D2COMMON_MapToAbsScreen         | body `x'=(x-y)*16; y'=(x+y)*8` decompiled in both builds; d2bs 1.14d 0x643260 |
| 0x644960  | D2COMMON_AbsScreenToMap         | names census; referenced by 0x456730 |
| 0x79d294  | ViewportX (camera)              | read by 0x456700 = d2bs GetMouseXOffset (1.14d 0x45afc0); d2bs 0x7a520c − delta |
| 0x79d290  | ViewportY (camera)              | read by 0x4566f0 = d2bs GetMouseYOffset (1.14d 0x45afb0); d2bs 0x7a5208 − delta |
| 0x79d29c  | camera Z                        | 0x456730 computes ViewportX − Z |
| 0x79eb38  | MouseX                          | mir-verified IngameMousePositionX; equals d2bs MouseX 0x7a6ab0 − delta |
| 0x79eb34  | MouseY                          | mir-verified IngameMousePositionY; d2bs 0x7a6aac − delta |
| 0x7986e8  | AlwaysRun                       | d2bs 0x7a0660 − delta; xref shape = the options toggle (1 writer, 3 UI readers) |
| 0x79d2ec  | ClickMap blocked-flag           | ClickMap's own guard flag (set per click, cleared per frame in the main loop by FUN_0045e0c0) |
| 0x79a848  | click-mode table                | FUN_0044eef0 = `table[flag]`; live value table[0]=1, table[1..5]=0 (run31 read) |
| 0x79eaf8  | pPlayerUnit                     | delta from d2bs 0x7a6a70; GetPlayerUnit (0x45f5e0/0x45f5f0) are `return DAT_0079eaf8` |
| 0x45f5f0  | D2CLIENT_GetPlayerUnit          | `return DAT_0079eaf8` (decompiled) |
| 0x456530  | D2CLIENT_GetUnitX               | `*(pUnit[11] + 0xC)` for player/monster types (decompiled) |
| 0x456560  | D2CLIENT_GetUnitY               | `*(pUnit[11] + 0x10)` (decompiled) |
| 0x79def8  | client unit hash base           | bucket = (id & 0x7f) + type*0x80 dwords; live-verified runs 44-54 (11-19 objects/chains walked per run) |
| 0x45f190  | GetUnitByTypeAndId              | __fastcall(id, type); called by the drainer 0x47d470 (decompiled) |
| 0x79eb00  | hover identity block            | +0x00 id, +0x14 type, +0x1c active flag; live-verified runs 42/43/47/51/52/54 |
| 0x45bf40  | deferred-interact queue ARMER   | __fastcall(kind ECX, pPlayer EDX, type/uid stack, RET 0x8); disassembly-verified in the corpus binary; live-verified run53 |
| 0x47d470  | deferred-interact queue DRAINER | __fastcall(pPlayer ECX); dispatches type 2 to FUN_0047d410 (+0xc4 bit1 gate -> FUN_0047d110); decompiled |
| 0x45eb90  | unit mode ticker (re-arms +0x150 during the interact walk) | decompiled; references the mode tables + GetPlayerUnit |
| 0x45f190  | D2CLIENT_GetUnitByTypeAndId     | __fastcall(id ECX, type EDX); hash walk (decompiled; the runs 44-50 unit lookup) |
| 0x79def8  | client unit hash table          | bucket = (id&0x7f) + type*0x80 dwords; record +0x00 type, +0x04 classid, +0x0c unit id, +0xe4 next (FUN_0045f190 body) |
| 0x9654b0  | object class descriptor array   | *(0x9654b0) base, *(0x9654b4) count (573); stride 0x1c0, Objects.txt name token at +0; FUN_00642220(id)=base+id*0x1c0 (decompiled; run41 scanned all 573 tokens) |
| 0x79eb00  | hover state                     | +0x00 hover unit id, +0x14 hover unit type, +0x1c hover active flag (FUN_00462620/FUN_00462960 writes; run42/43 reads) |
| 0x47d470  | client order-queue drainer      | __fastcall(ECX=pPlayerUnit); drains C=*(pUnit+0x14)+0x150 {queued,kind,a,b}; kind 0x13,a=2 -> send interact with object b (decompiled; called per frame at 0x44a855) |
| 0x45bf40  | client order-queue writer       | __fastcall(kind ECX, pPlayer EDX, a, b); writes C+0x150..0x15c (decompiled) |

The uniform .data shift 1.14d -> 1.14b is **−0x7f78**, anchored on
ClickMap's own blocked-flag pair (0x7a5264 -> 0x79d2ec) and confirmed by
five independent correspondences (the two viewport getters' bodies read
exactly the predicted addresses; the mir mouse pair agrees; the AlwaysRun
xref shape matches; ClickMap's own flag pair anchors it).

All called functions are in the lifted dispatch table (13,702 targets;
verified present in `targets.o`), so `d2r_call_guest` runs them lifted.

## The two coordinate frames (the campaign's real blocker)

- **Stamp frame** — the campaign's derived frame (RUN12-26): "cells" from
  the ds1 decode + chamfer fits, hero-anchored per frame at the
  (400,278) feet anchor, (16,8) px per cell. Valid ONLY per fitted frame.
- **Absolute frame** — the game's own: subtiles, what the unit accessors
  return and what the click pipeline resolves to. Measured live
  (runs 35-40): the Rogue Encampment spawn = **(5473,4708)**.

**Bridge (run39, both instruments on one hero):** hero absolute
(5489,4708) ↔ hero stamp (28.6,7.4) from the automap fit =>
`absolute = stamp * 5 + (5346,4671)` (a stamp cell = one tile = 5
subtiles). The RUN12 arch goal (26,15) => absolute **(5476,4746)**.

The projection pipeline (both directions verified exact this session):

    abs_screen = ((wx-wy)*16, (wx+wy)*8)      <- the game's own MapToAbsScreen
    client_px  = abs_screen - (ViewportX, ViewportY)   (hero -> ~(400,276))
    world      = AbsScreenToMap(client + viewport)     <- ClickMap's adjuster

The campaign's open-loop pain was never the game — it was targeting in a
derived frame through hand calibration. walk_to targets the game's own
frame through the game's own math.

## walk_to design notes (runs 28-39)

1. **The ClickMap-dispatch approach does not reproduce a real click**
   (runs 29-31): the dispatcher is a click-STATE machine — its guard is
   `clickmode_table[flag]` and its case handlers run on the global click
   state (ESI). Synthetic dispatches walked the hero to whichever NPC
   stood near the resolved point and the release was refused every time
   (eax1=0; the blocked-flag guard plus the state machine need a real
   down/up sequence).
2. **The message path is exact**: walk_to queues WM_MOUSEMOVE +
   WM_LBUTTONDOWN + WM_LBUTTONUP at the computed client point — the
   game's own WndProc pipeline resolves and walks. run39: walkto(+15,0)
   subtiles -> the hero settled at the target ±1 subtile (verified by the
   accessors).
3. **Viewport clamp**: a click outside the 800x600 client is a no-op —
   steps are clamped to |dx−dy| ≤ 21, |dx+dy| ≤ 33 subtiles (the ISO
   projection sx=16(dx−dy), sy=8(dx+dy) client px per subtile pair).
   Targets >~7 tiles away need multiple closed-loop legs — the driver
   does this automatically.

## POSTMORTEM — the automated run verifier (tools/fleet/run_postmortem.py)

Every completed run gets a machine-readable verdict instead of an ad-hoc
look-around:

    python3 tools/fleet/run_postmortem.py build/w82-run3/runNN [--seed SEED.d2s]

JSON (the machine verdict) on stdout, a human block below it. Exit codes:

    0  clean finish      rc-0 self-exit recorded AND a save present
    2  guest died early  rc nonzero (the rc-4 watchdog kill, negative
                         signal kills), the runner never recorded an
                         exit, or the guest pid is still alive
    3  no save found     clean exit but no .d2s anywhere
    1  operational error no/unreadable manifest.json

The report covers (1) guest outcome — pid liveness, rc/elapsed vs
`guest_timeout_s`; (2) save state — the waypoint section through
`tools/recomp/difftest/wp_check.py`'s parsing: all three difficulties'
act-I bits BY NAME, CHANGED/IDENTICAL vs the seed. Act-I bit0 (Rogue
Encampment) is pre-set in seed11 and rewritten by any in-world save (the
run55 control) — it witnesses nothing; **bit1 = Cold Plains is the claim
metric** (clear in both seeds, so a set bit has no control
explanation). Judge claims on bits 1+; pass `--seed …/seed11-nowp/…/FleetHero.d2s`
for nowp-boot runs; (3) hero progress — name/class/level, the died flag,
per-difficulty act, and the "gf" stats (experience/gold/life/mana/
stamina) read with widths pinned from the real fleet saves; position is
NOT in a v96 .d2s (reported null — live position goes through the
accessors above); (4) FIFO traffic — WALKTO/MEM/MEMW/CALLGUEST(F) reply
counts from gamectl.log's SENT audit AND stdout.txt's guest lines,
`[tag] ARRIVED` tags, REFUSE/GUEST-DIED lines, the tail save verdict,
and the gamectl.sent.jsonl write-failure audit; (5) shot census — count
+ last-shot mtime vs the manifest's `ended_utc`.

Save discovery covers both layouts: a live run's
`sandbox/Diablo II/Save/*.d2s` and the lane archive's `save/` copy
(lane_run.sh keeps it next to the records); archived runs keep
`shots.list` instead of the frames, and the census says so. The walkfix-era
report script (`tools/recomp/difftest/run_postmortem.py`) stays for its
historical outputs; this is the fleet postmortem. Verdict classification
is a pure function, pinned fixture-free in
`tests/glm_wave2/run_postmortem_test.py` together with the real archive
runs (run25 uncollected, run26 clean/no-save, run27 watchdog, run28's
FIFO demo, run50/52's arrivals).

## Demonstration (run40, 2026-10-14)

Probe rebuilt four times this session (lane probe shas: 01a2cf1a ->
ade138f4 -> 77d8dcc2 -> 7e3727cd -> ... -> **6d2acbc5**, the run33+
vintage with callf; built from the live `platform/host/boot_probe.c` via
the frozen build.json recipe, compile+link unchanged).

run40 (`build/w82-run3/run40`, probe 6d2acbc5): menu head only, all
driving FIFO. The closed-loop walker:

    try 1-3: hero (5473,4708) -> step (5475,4731)  [click late-processed]
    try 4:   hero (5472,4731) err (4,15)  -> step (5476,4746)
    try 5:   hero (5476,4747) err (0,-1)  -> ARRIVED (within 3 subtiles)

**walk_to(the arch cell) landed the hero on the arch goal cell (26,15)**,
verified by three instruments:

1. The game's own accessors: hero (5476,4747) vs target (5476,4746).
2. The automap chamfer fit of the at-arch TAB frame (run40
   `09-g1-map`): offset (316,115) — 2 px from the memory-predicted
   offset — hero_stamp (25.62,15.12) vs (26.0,15.2).
3. The world frame (`08-g1-map-notab`): the hero standing SW of the camp
   tent by Gheed's cart — the documented waypoint area.

`run_postmortem` verdict NEGATIVE / waypoint IDENTICAL — expected: the
walk reached the arch cell; the CLAIM is the `interact(unit_id)`
increment (the API surface is ready: callf + the object/unit access is
the same machinery).

## Waypoint activation (run50, 2026-10-14 — the panel milestone; the
## save-bit claim REJECTED by the run55 control)

**The waypoint panel opens on the API chain — and run55 (this session's
control: nowp boot, load, immediate save-and-exit, zero interaction)
writes the SAME act-I bit0 0x00 -> 0x01 in all three difficulties with
no interact at all. The bit is set by any in-world act-1 save; it is
not a waypoint-activation witness. The mechanism below stands (the
panel is real, reproduced four times); the "claimed and SAVED" verdict
does not. See § THE WAYPOINT CLAIM FINDING for the corrected floor and
the Cold Plains (bit1) milestone that would actually witness a claim.**

    walkto 5499 4689                    # the closed-loop walker parks the
                                        # hero adjacent (5 tries from spawn)
    read 0x9654b0 8                     # class table base/count (573)
    <hash walk>                         # 0x79def8 type-2 chains -> the
                                        # class-119 unit ("Waypoint"
                                        # descriptor), unit id 10
    read <rec+0xc0> 16                  # gates: +0xc4 bit1 operable,
                                        # +0xc8 bit7 selectable (both set)
    callf 0x456530/0x456560 <rec>       # the waypoint's own position
    read 0x79d290 8                     # viewport (Vy, Vx!) -> exact pixels
    move <sx> <sy>; read 0x79eb00 36    # hover: flag=1 type=2 id=10
    click <sx> <sy>                     # the real click at the verified pixel
    write <C+0x150> <8B> 0100000013000000   # {queued=1, 0x13}  (<=15B/chunk)
    write <C+0x158> <8B> 020000000a000000   # {type=2, unitId=10}
    <wait presents 30>                  # the frame loop drains it ->
                                        # 0x13 -> server -> PANEL OPENS
    key ESCAPE ...                      # the save-and-exit tail

and the saved .d2s carries the act-I waypoint bit the game set itself.

### The mechanism (all pinned in Ghidra against 1.14b, run-verified)

- **Live units**: FUN_0045f190 = GetUnitByTypeAndId walks the client unit
  hash at 0x79def8 (bucket `(id&0x7f) + type*0x80` dwords, record +0x00
  type, +0x04 classid, +0x0c unit id, +0xe4 next). Enumerate type-2
  chains to find the waypoint (class 119 = "Waypoint" descriptor token;
  12 waypoint classes exist — 119/145/.../539, one per act town —
  RUN12's Objects.txt census, confirmed by the run41 descriptor scan).
- **The hover**: DAT_0079eb1c is an ACTIVE FLAG (0/1); the identity is
  the (type, id) pair at 0x79eb14/0x79eb00 (FUN_00462620). The hover
  updates per frame from the mouse position; synthetic `move` drives it.
- **Exact pixels**: `(wx-wy)*16 - ViewportX, (wx+wy)*8 - ViewportY` —
  the pair lives at 0x79d290: +0 = ViewportY, +4 = ViewportX (the doc's
  older table lists them X-first; the READ order is Y,X).
- **The interact**: the game's own deferred client order at
  C=*(pUnit+0x14), C+0x150 = {queued=1, kind=0x13 (interact-with-unit),
  a=unit type (2=object), b=unit id} — the byte pattern the click
  pipeline writes (FUN_0045d520's far-interact path; matched by
  FUN_0045d4c0; written by FUN_0045bf40). The main frame loop drains it
  (FUN_0044a6d0 -> FUN_0047d470, ECX=pPlayerUnit): the drainer clears
  the queue and, for a=2, FUN_0047d410/FUN_0047d110 send the 0x13 to
  the integrated server; the server opens the waypoint UI. The unit's
  +0xc4 bit1 (operable) gates the send, +0xc8 bit7 (selectable) gates
  the hover — both were already set for the waypoint (no repair needed).
- **FIFO bounds**: the input tokenizer caps one token at 31 chars, so a
  `write` payload is at most 15 bytes per line (run47's 16-byte payload
  FAILed `cannot parse` and, as after run20's cap, the stream stopped).

### The claims ladder (runs 41-50)

- run41: the 0x9654b0 table is the object class DESCRIPTOR table (name
  tokens), not live units; walk_to(arch) reproduced (5 tries).
- run42/43: the hover triple decoded (flag/type/id); feet-anchor pixel
  ladders miss — exact pixels need the live viewport pair.
- run44: the client unit hash walk works (11 live objects; class 119
  present). FIFO write >15B/token FAILs (found in run47).
- run45/46: the class-119 unit's TRUE cell = (5499,4689) — the run12
  stamp-frame bridge pointed 11.5 cells S of it; every prior walk went
  to the wrong cell. Position read through the game's own accessors.
- run47: walk_to(5499,4689) + hover HIT (type=2 id=10) + click — the
  game itself queued {1,0x13,2,10}; the panel shots captured
  "Rogue Encampment Waypoint" + the open panel; the run banked UNSAVED
  (my redundant 16-byte queue write FAILed and killed the stream).
- run48: the same flow with the write split into 2x8 bytes —
  **queue CLEARED by the drainer, panel OPEN — but wp_check IDENTICAL:
  THE SEED ALREADY HAD THE BIT SET (all 3 difficulties; see below).**
- run49: seed11-nowp v1 rejected by the game ("Unable to enter game.
  Generic bad file") — my checksum was wrong.
- run50: seed11-nowp with the correct checksum — **CHANGED**.

### The seed saturation (a campaign-level finding)

The fleet's seed11 save carries act-I bit0 (Rogue Encampment) SET in
Normal, Nightmare and Hell. Every wp_check since run11 compared against
a saturated baseline — the verdicts were honest ("no change") but
incapable of showing an activation. `build/impl-actexit/seed11-nowp/`
is the clean baseline: the seed's three act-I bitfields cleared, the
d2s checksum recomputed. The checksum is the rot32-left sum (rotl
applied to EVERY byte position, the checksum bytes zeroed but still
rotated) — runtime/src/d2s.c d2r_d2s_checksum; my first two ports got
this wrong (continue skips the rotation; the C zeroes the byte only).
run_postmortem's waypoint verdict still defaults to seed11 — for claim
runs pass the nowp seed to wp_check (the postmortem's run50 verdict
reads IDENTICAL for exactly this reason). **CORRECTION (the run55
control, this session): NEITHER baseline is an activation witness —
the nowp boot re-writes act-I bit0 on any in-world save. The
waypoint-section verdict is void for the Rogue Encampment waypoint;
see § THE WAYPOINT CLAIM FINDING.**

## Named next steps

1. **A claim milestone that can actually be witnessed**: the Rogue
   Encampment waypoint is pre-activated in seed11 and its act-I bit0
   is rewritten by any in-world save (the run55 control) — the .d2s
   can never witness this waypoint's claim. The witnessable target is
   **Cold Plains (act-I bit1, 0 in both seeds)**: cross the moor gate
   (solved), hash-walk the new level's waypoint unit, run the same
   interact chain, save — bit1 0x00 -> 0x01 is a change no control
   reproduces. A state-level alternative: locate the player's live
   waypoint structure and diff it around the armer call.
2. **The automap TAB anomaly**: TAB renders in the campaign runs
   (presents 3400+) but never in runs 28-40 (16 TAB pairs at presents
   1000-9300, all map-less world frames). The chamfer fit DID lock the
   run40 arch frame (real automap lines at 1.98 px) — the map IS drawn
   in some frames; the toggle state across TAB pairs needs a look.
3. **The run40 wedge**: after the tail, the guest froze at presents 2339
   (100% CPU, watchdog not collected; hand-killed by ps-matched pids —
   the run10 class, third documented occurrence).
4. The 4096-step lifetime cap and the 256-byte fifo line remain the
   FIFO's bounds; the driver spends ~2 steps per command + ~40 for a
   walk ladder — fine for tests, worth a config knob if scripts grow.
5. `cast(skill_id)` — the same machinery as the interact (the queue's
   kind byte discriminates; FUN_0047d470's other kinds are the map).

## Evidence

- Runs 28-40: `build/w82-run3/run{28..40}/` (the walk_to demonstration
  corpus; postmortems via `tools/recomp/difftest/run_postmortem.py`).
- run39: the +15-subtile step landing (5489,4708)±1; the frame-bridge
  anchor (hero_stamp (28.6,7.4) ↔ (5489,4708)).
- Runs 41-55: `build/w82-run3/run{41..55}/` (manifest, stdout, shots,
  gamectl.sent.jsonl, gamectl.log each; postmortems via
  `tools/recomp/difftest/run_postmortem.py` — note its waypoint
  verdict compares against saturated seed11).
- run48/50/54: the open waypoint panel frames (`12-wp45-panel.ppm` /
  `21-wp48-panel-1.ppm`); run47: the hover nameplate frame.
- run53: the live armer verification (queue {1,0x13,2,10} from spawn).
- run55: THE CONTROL — the nowp seed, zero interaction, and the same
  act-I bit0 0x00 -> 0x01 that run50's milestone cited; wp_check
  CHANGED (3 bytes) with no interact (`--seed seed11-nowp`).
- The seed sweep: every run save 1-54 carries act-I bit0 set; the only
  zero is run49's pre-world corpse (the rejected-save boot).
- Lane claims: `build/w82-run3/LANE-CLAIM-gamectl-run48.md` (unexecuted
  — the concurrent session's run48 took the name),
  `-run50.md` (the concurrent session, executed),
  `-run51.md` (this session, incl. the run55 control amendment).
- run40: the arch arrival + the automap corroboration.
- run50: THE CLAIM — walk_to(5499,4689) + hover(2,10) + click + the
  game's own queue drain = the waypoint panel + the saved act-I bit.
  `build/w82-run3/run50/` (gamectl.log, gamectl.sent.jsonl, shots
  10-wp45-after-click .. 16-g5-after-save); wp_check CHANGED vs
  `build/impl-actexit/seed11-nowp/` (0x283/0x29b/0x2b3 0x00 -> 0x01);
  the panel frame 12-wp45-panel.ppm (PNG conversions in /tmp).
- lane claim file: `build/w82-run3/LANE-CLAIM-gamectl-run28.md` (the
  single-writer rule held; no multi-writer incidents this session).
