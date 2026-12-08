# impl-walkfix — the act-exit continuation (wave-44)

Status: LANDED 2026-10-11. **★ THE ACT-EXIT TRANSITION FIRED — the
automap area label reads "Blood Moor v1.14s EXPANSION" in two
independent instrumented runs** (root read both automap shots).
Acceptance 1 of the lane charter.

## What was proven (per run)

- run1: 228/228 steps executed, 30 shots to presents=3414 (the proven
  blocked/rc=4 watchdog end state). Shot 19 (APERTURE-4): the hero on
  the torch-lined town road; shot 20 (CROSS-1): Blood Moor terrain;
  shot 25 automap: **"Blood Moor"**. Transition fired between presents
  2672→2798. Presents pacing is flat +126/leg through the crossing —
  correct for D2's seamless within-act boundary (no loading hitch
  exists there; the prior lane's hitch criterion was inapplicable).
  API kinds 22 = 22 baseline (only GetFileAttributesA 64 vs 59, the
  save-exit checks).
- run2 (fresh seed, identical script): automap **"Blood Moor"** again,
  the hero deeper in the moor — reproduced.

## The derived targets (ds1-grounded)

Calibration from w32's four measured (700,450) legs of (+20,+1) world
cells: hero-feet anchor = screen (400,278), 16×8 px per +x cell; w32's
deck click (620,300) = deck aperture A=(4958,4242). The proven click
march: **(652,316)=A+(2,0), (684,332)=A+(4,0), (716,348)=A+(6,0),
(748,364)=A+(8,0)** (inside the corridor, robust ±2 cells), then
**(700,450)×5** (w32's proven hops).

ds1 verdict: the exit road/bridge do not exist in townN1.ds1 — the
level is a stamp composite; the corridor is **townE1 rows y16–17,
x44–56, all flag-000 walkable** (deck over moat x53–54; parapet rows
y15/18 blocked); `townEtrans.ds1` east is open ground.

## Why the prior lane's 17 bearings failed

The DECK-ENTRY click aimed at the deck **tip** cell, which refuses on
±1 cell of approach error (the measured loaded-spawn sub-tile delta);
the corridor only tolerates error in its interior.

## Files

- `metadata/boot/single-player-walkfix-route.txt` — the data-only
  input script (proven actexit stage-2 prefix verbatim through
  SOUTH-STEP + ds1-derived APERTURE-1..4 + CROSS-1..5 + the proven
  measurement tail).
- `build/impl-walkfix/run{1,2}/` — report.json, entry.paths/stdout/
  shots, sandbox; fresh seeds `build/impl-walkfix/seed{1,2}/`; PNGs
  `build/impl-walkfix/png{1,2}/` (shot 25 = the automap proof).
- Offline tooling + evidence: `build/impl-walkfix/{walkscan,townmap,
  matcher}.py`, `townmap.txt`, `grid.{txt,json}`, `mask-*`, `render-*`,
  `cmp-world.png`, `REPORT.md`.
- Extracted (untracked build/, via tools/mpq.py from the run11 sandbox
  d2data.mpq): `river/stonewall/outobjects/bridge/warp.dt1`,
  `townE1/townEw/townNw/townNE/townSE/townS1/townEtrans/townStrans.ds1`.

## Verification

`make poc test runtime` exit 0 (59 PASS, 0 FAIL); tools/repo_guard.py
clean; tree delta = 1 data-only script + build/impl-walkfix/**; no git
commands; 2 of ≤4 runs used; machine load checked before each boot.

## NEXT

- Optional byte-level room proof: rerun the w32 room-chain observer
  over this now-reproducible route.
- The d2s position-encoding question remains open (impl-actexit's
  save-surface bound).
- The act-travel milestone is now unblocked: the waypoint-grid
  (integr-W in flight) + this crossing = the act I → act II travel
  chain.
