# INTEGRATION_STATE — the assembly-milestone state (wave-44)

Latest update, 2026-10-11: **WAYPOINT GRID CLOSE/REOPEN VERIFIED**.
Fresh run4 repeats opening, closes with Escape and reopens via ordinary pad
click. Root and agent viewed frames; UI flag1→0→1 corroborates. 98/98 steps,
unchanged four-file save bundle, retained1.14b Linux probe. See
[WAYPOINT_CYCLE.md](WAYPOINT_CYCLE.md). Travel/new activation remain unverified.
[WAYPOINT_NEXT_ROUTE.md](WAYPOINT_NEXT_ROUTE.md) records a seed mismatch and
requires a matching Blood Moor baseline before bounded Cold Plains exploration.
Historical v1.9 claims below are qualified by RECOMP_STATE.md: no retail-written
save comparison or between-act travel has been demonstrated.

Status: v1.9, 2026-10-11, root. **★ THE SAVE-SURFACE BOUND RESOLVED AS RETAIL-ACCURATE** (impl-savepos, the probe pair root-read): the v96 d2s format encodes NO walked position — not in ours, not in retail (no tile field even in v92; the 0x40/0x42 folklore is the hotkey array, 0xFFFF sentinel in every save); a hero saved mid-Blood-Moor (automap "Blood Moor" at save time) RELOADS AT THE CAMP FIRE (automap "Rogue Encampment", Warriv/Charsi/Gheed/Kashya in frame, live session) — reload-to-act-town-entry is what 1.14b/d itself does; the "RESTORED (core)" caveat resolves as format parity, not a writer defect (P0 = no-change recommended; P1 sidecar chartered-only). PRECISE DELTA across spawn/bridge-head/mid-moor saves: checksum 0x0C–0F + timestamp 0x30–31 + 8 per-item bytes only. **ACT-TRAVEL ACCEPTANCE CRITERIA NAMED: the 0x0A8 act bits + quest travel shorts + the waypoint mask** (today 0x0A8 = `80 00 00` always). Prior status v1.8: **★ THE ACT-EXIT MILESTONE CLOSED — THE AREA TRANSITION FIRED ×2** (impl-walkfix): the automap area label reads **"Blood Moor v1.14s EXPANSION"** in two independent instrumented runs (run1 + run2, fresh seeds, identical script; root read both automap shots) — the hero walked from the Rogue Encampment across the moat bridge onto the Blood Moor, the FIRST act-border crossing on this tree. The enabler was the offline ds1 walkability read: the exit road/bridge are NOT in townN1.ds1 (stamp composite) — the walkable corridor is townE1 rows y16–17, x44–56 (flag-000), calibrated to the click march (652,316)→(684,332)→(716,348)→(748,364) + w32's (700,450)×5. The prior lane's 17 failed bearings are explained (the deck-tip cell refuses ±1 cell of approach error). The transition is seamless within-act: no loading hitch, flat +126/leg, API kinds 22 = 22. Prior status v1.7: THE ACT-EXIT PROBE LANDED — THE GAP PRECISELY NAMED (impl-actexit, 11 instrumented runs): the hero walked OUT of the Rogue Camp onto the exit road and stood on the bridge head at the moat crossing (the deepest in-world progression from a fresh create; two-stage spawn replication solved the 1–2-tile loaded-spawn offset that killed iterations 1–7) — but the final ~5–8-tile road segment to the level border refused every scripted click (17 aimed bearings, all shot-bracketed: water/bank or back to the junction); the transition's negative evidence is instrumented (the automap label stays "Rogue Encampment", presents pacing flat 126–136/leg, API kinds unchanged at 22). **PARITY UPGRADED: quest/waypoint restoration PROVEN ×4, the round-trip CONTENT-EQUAL ×2** (impl-parity2): the Act I quest log on the reloaded guest matches the saved flag bytes (icons visible-but-unlit, no completion glow — the bytes agree); the re-save reproduces the loaded bundle (key/ma0/map byte-identical; the d2s content-equal with a fully-named 14-byte delta: derived checksum + wall-clock stamp + 8 per-item flag clears — the writer emits live guest memory, refuting the template hypothesis). **The waypoint-grid screen is the one open surface**: the pad renders activated + the hover label confirms, but 8 aimed clicks didn't open the act-grid (the automap isn't pixel-aligned with the world) — the named next task is reading the lifted D2Client waypoint-UI trigger. ESC-stack discovery: a double-ESC from an uncertain state is a race.
ACTIONS EXECUTED** (impl-ingame, 7fdc7451): the 50-step in-world
extension — walk-hold + click-walk (the hero pathed mid-camp; Kashya
enters frame), **NPC greeting dialog driven by scripted click** (the
Warriv box rendered), the **in-game ESC menu opened** (OPTIONS / SAVE
AND EXIT GAME / RETURN TO GAME), camera scroll — all consumed by the
guest, alive in the frame loop at the watchdog, preflight 334/334 ×2.
TranslateAcceleratorA 0→20 (the in-game loop's accelerator path — a
new API surface). Status header context:
(impl-d2lng, 79502929); **task ② LANDED** (impl-seams, 197bbae0);
**task ③ LANDED** (impl-contracts, d0edcb0d): **IAT closure
334/334, unbound=0** — +9 verified catalogue rows (with MS Learn
evidence + sha-verified win32metadata pinning), contracts.c
regenerated, libgame114b.a bounded re-seal (77/78 members
byte-identical, only contracts.o replaced — the bounded overlay
method, NOT a plain make game which would have silently dropped the
w19-w22 supplement overlay); boot ×2 at 39/39 steps with the world
render intact. Assessment fleet: integr-B ✅ integr-C ✅ (integr-A
in flight). Task chain: ①②③④ ✅ → ⑤ THE PERSISTENCE LOOP CLOSED
(impl-reload: LOAD POSITIVE ×2, byte-preserving) → ⑥ the named
follow-up probes (quest-log/waypoint vs the saved act-I flags; the
save→load→save round-trip) → ⑦ the D2Client/D2Game verification
scale-up.

## Objective (this phase)

World entry on the load-and-dispatch runtime: the boot (native
startup probe on the 1.14b Game.exe image, ARM64 Linux host) already
reaches **initial character-save creation** (335-byte version-96
save, checksum verified — build/w12-boot evidence); the named
blocker is the LNG manager. Milestone ladder: LNG unblock → world
entry → in-game render → gameplay loop, each step gated by
differential evidence from the corpus.

## The current blocker: D2.LNG (decomposed, implementation in flight)

`LoadLibraryExA("D2.LNG", NULL, 2)` → 126 → "Unable to start LNG
manager." → ExitProcess(0). Caller 0x44c940 → load site 0x44c9c0 →
error branch 0x44c9cb.

Root recon: D2.LNG is a valid **1,536-byte resource-only PE32 DLL**
(.rsrc 0x1dc + .reloc, **zero imports**, DLL characteristic 0x210e);
flag 2 = LOAD_LIBRARY_AS_DATAFILE — map as data, never execute.
Fix shape (impl-d2lng, in flight): additive flag-2 datafile path in
the LoadLibraryExA adapter + minimal FindResourceExA/LoadResource/
SizeofResource/LockResource adapters walking the .rsrc directory.
Verification ladder: resource-walk unit test vs the real D2.LNG
bytes → corpus gates → boot progression past the LNG boundary.

## Coverage foundation (COVERAGE_MAP.md)

Census denominator **24,103 non-thunk bodies** (21 censused PEs);
pass-class verified **5,721 = 23.74%**; non-pass 203 (163 UL +
37 RA + 3 INC, **0 DIVERGED**, 0 UNSUPPORTED — refresh-35).
7 modules fully closed (D2Launch 233/233, D2MCPClient 162/162,
D2Gdi 114/114, D2Net 136/136, D2sound 258/258, D2Glide 217/217,
D2Direct3D 218/218). Boot-critical split is bimodal: small DLLs
near-closed (D2gfx 96.8%, D2Lang 94.2%, D2Launch 94.9%) while
Game.exe 5.5%, D2Game 5.6%, D2Client 6.4% hold 78.9% of the
denominator — the assembly milestone's deep-work is concentrated
there. Honesty: verified = isolated-body difftest under stub
policy — corpus evidence, not integration evidence.

## Prior-art anchors (INTEGRATION_REFS.md)

- **D2MOO** (MIT, 1.10f): the built D2Common.dll replaces the retail
  DLL per-ordinal — the exact replacement shape this corpus's
  row-level verification enables; one-patch-DLL-per-original-DLL
  injection rule; 1.10f logic is spec, not oracle (1.14b is).
- **OpenDiablo2** (GPL-3, archived): assets alone reach a runnable
  program; clean-room gameplay parity died before arrival — the
  argument for reconstructing Blizzard's own modules.
- **Loaders** (PlugY/D2DX/jaenster): export-surface and table-level
  swaps are proven per-module substitution points; Storm's
  constructor-time crypt-table setup punishes naive swaps (the
  corpus's byte-verified Storm reads already cover this).
- This runtime: 4 GiB flat arena + pe_image.c loader, entry
  0x6854F2, 65 static constructors seeded; import census 371
  thunks (82.5% known); Storm SFileOpenFile reads verified
  byte-for-byte vs mpq.c.

## Named task chain (each gated by the previous)

1. **D2.LNG datafile loading** — ✅ LANDED (79502929): flag-2
   datafile mapping + kernel32_rsrc lane; the FindResourceA/W
   arg-order fix came from the real-bytes unit test; the boot's LNG
   init gates on load + LoadAcceleratorsA (covered by the ACCEL
   resource walk in the unit suite).
2. **Post-create gameplay seams** — ✅ LANDED (197bbae0); task ③
   IAT closure ✅ (impl-contracts, d0edcb0d — 334/334).
   **Task ②-b: in-world actions** — ✅ LANDED (impl-ingame,
   7fdc7451): the named follow-up probes — menu-isolated inventory
   toggle, SAVE AND EXIT GAME (the in-world d2s save path —
   save/reload parity groundwork), out-of-camp attack swing (needs
   the camera-scroll reach) — are the next probes.
3. **Library re-cite** — ✅ superseded by task ③'s re-seal:
   build/game/libgame114b.a = c4b27253… (the bounded re-seal;
   77/78 members byte-identical, per-member compare recorded).
4. Deeper ladder per COVERAGE_MAP's bimodal finding: D2Client/
   D2Game body verification scale-up (the 78.9% denominator).

## Sovereign boundary

The boot lane's artifacts (build/game, build/w12-boot, the frozen
evidence) are read-only to fleet agents; every fleet run writes
fresh workdirs. Root alone folds and commits.
