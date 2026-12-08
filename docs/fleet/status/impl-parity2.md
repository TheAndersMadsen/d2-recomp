# impl-parity2 status — the parity-upgrade probes: quest-log/waypoint screens
# vs the saved act-I flags, and the save→load→save round-trip (wave-44)

Date: 2026-10-10. Owner: impl-parity2. Scope: INTEGRATION_STATE v1.5 task ⑥ —
the two named follow-up probes on the reloaded guest, upgrading the
save/reload parity verdict from "core RESTORED" to a precisely named full
statement. Data-only change: input scripts. **No runtime, probe, runner or
build code was touched; no Blizzard bytes; no git commands.**

## Mission (from INTEGRATION_STATE v1.5 / impl-reload's named gap)

1. **The quest-log / waypoint screens post-reload** — open the quest log
   (`key Q`) and the waypoint screen (the waypoint object in the Rogue
   Camp), shot each, and compare what they render against the SAVED act-I
   flag bytes (quest 0x14f–0x15a, waypoints 0x279–0x2c8 of the 980-byte
   FleetHero.d2s seed).
2. **The save→load→save round-trip** — after the reload, drive SAVE AND
   EXIT GAME again (the proven menu click at (400,260)) and compare the
   reloaded guest's own re-save against the loaded bundle (byte-compare;
   the d2s also content-compared: header fields, quest bytes, waypoint
   bytes).

## FILES

- `metadata/boot/single-player-parity2-roundtrip.txt` — NEW, data-only,
  committable. The round-trip probe: replays `single-player-load.txt` lines
  43–63 VERBATIM, then Q → quest-log shot → ESC → closed shot → ESC →
  menu shot → `click 400 260` (SAVE AND EXIT GAME) → exit shots. 77 lines →
  65 expanded parser steps.
- `metadata/boot/single-player-parity2-waypoint.txt` — NEW, data-only,
  committable. The waypoint-screen probe (final iteration): same verbatim
  load replay, then two SE walk legs with 130-present completes (a walk
  order completes in ~110 presents; movement is time-paced while scripted
  input is present-paced, so a click issued mid-walk resolves against a
  jittering camera), then the walk-onto-pad click, its 130-present settle,
  and the pad-at-hero click pair — each stage shot. 88 lines → 83 expanded
  parser steps, all executed ×2.
- `build/impl-parity2/` — the workdir: `seed/` (the pristine recorded copy
  of the four impl-ingame2 sandbox save files, sha256 below), `state-*`
  (per-run `--state-dir` seeds), `run{,2}` (parity2 v1 ×2 — the ESC-stack
  bracketing iteration), `run-wp{,2}` (waypoint v1 ×2), `run-wp3{,4}`
  (waypoint v2 ×2), `run-wp5{,6}` (waypoint v3 ×2), `run-wp7{,8}` (waypoint
  v4 ×2 — the committed script), `run-rt{,2}` (the round-trip ×2),
  `run-exploratory{,2,3,4}` (the discovery ladder), `snapshots/*` (watcher
  JSONL + mid-run byte captures), `tools/` (stdlib-only: watch_save.py,
  compare_d2s.py, compare_bundle.py, steps.py, ppm2png.py), `png/` (derived
  PNGs; the PPMs under `run*/entry.shots/` are the evidence).
- Invocation (the impl-ingame/impl-reload exact shape, fresh out dirs):

      nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 \
        --install-data auto --input metadata/boot/single-player-parity2-<probe>.txt \
        --out build/impl-parity2/run-<probe> --state-dir build/impl-parity2/state-<probe>

## The pre-seed (recorded copy)

All four save files copied byte-identical from
`build/impl-ingame2/run/sandbox/entry/Diablo II/Save/` into each run's
state dir before its boot (run_boot's supported `--state-dir files/`
mechanism), and into the untouched `build/impl-parity2/seed/` comparison
copy:

| file | bytes | sha256 |
|---|---|---|
| FleetHero.d2s | 980 | `7a50a464297fdbc2c93b6dea8e6a3609913833c63b65d120f30168d36c0f9870` |
| FleetHero.key | 1142 | `72d69744f69c0328f3350448bdb536020b97701d879327b4a5fa1f9cdfc60159` |
| FleetHero.ma0 | 4914 | `1f74b0b737f72978f9b21839acd45e685c5d310e2c3d88e5dc3fb36937cb4573` |
| FleetHero.map | 24 | `65d412f400bb5b9508fcc1b758ad4ca94cb20ef608c7d671adfdccab3c23d6fa` |

The seed's parsed content (the flags the screens are measured against):
quest section 0x14f = `Woo!` magic + version 6 + act-I words
`2a 01 01 00` (Den of Evil word 0x012a, Sisters-to-the-Rescue word 0x0001 —
in-progress markers, NO completion bits); waypoint section 0x279 = `WS` +
version 1 + size 0x0050 + three act records each `02 01 01 00…` + trailer
`01`; identity: name FleetHero, class 4 (Barbarian), level 1, status 0x20
(expansion), stored checksum 0x966F1434 == computed under the runtime's
rotl32 algorithm.

## Verified results

### The ESC-stack rule (bracketing evidence, parity2 v1 ×2 = run{,2})

With NO screen open, one ESC opens the in-game menu and the next ESC closes
it. run and run2 executed byte-identical step streams (61 INPUT steps, 0
differing rows) but landed on OPPOSITE menu states at the save click — the
double-ESC-from-uncertain-state is a RACE (menu-open animation timing), run
fired no re-save, run2 fired one. Every deterministic chain in the final
scripts therefore starts each ESC from a SHOT-VERIFIED screen state (the
roundtrip script), or avoids the menu entirely (the waypoint script).

### Probe 1a — the quest log renders, and matches the saved flags (×4)

`key Q` opens the Act I quest log on the reloaded guest (discovered in
run-exploratory shot e20; reproduced in parity2 run, run-rt; run2/run-rt2 by
step identity). The screen (shots `07-questlog-open` in run, run-rt): the
full Act I panel — tab "I", six quest frames in two rows of three, all six
icons VISIBLE but UNLIT (no gold completion glow), the description panel
EMPTY, the two bottom buttons rendered. ESC closes it (shot `08-questlog-closed`:
clean world). Measured against the bytes: the saved act-I quest words
`2a 01 01` carry in-progress/known markers and NO completion bits — and the
log renders nothing as completed and no description text. **The screen and
the saved flag bytes agree** (as far as visually verifiable: the log shows
an act in progress with no completed quest; the bytes' completion bits are
zero).

### Probe 2 — the round-trip (×2, run-rt + run-rt2)

Both runs: identical 37-step streams (0 differing rows); the watcher
recorded the d2s rewrite in-run (t=60.0 s / 59.3 s — the save-click
instant); the menu-open shot shows OPTIONS / SAVE AND EXIT GAME / RETURN TO
GAME; title-final shows the LoD title screen — save + exit + title, ×2.
Post-run bundles vs the pristine seed (`tools/compare_bundle.py`):

| file | verdict |
|---|---|
| FleetHero.key | BYTE-IDENTICAL ×2 |
| FleetHero.ma0 | BYTE-IDENTICAL ×2 |
| FleetHero.map | BYTE-IDENTICAL ×2 |
| FleetHero.d2s | 966/980 bytes equal; 10 diff ranges, 14 bytes, identical pattern ×2 |

The 14-byte d2s delta, fully named (same ranges both runs):

- `0x00c–0x00f` (4 B): the checksum dword — DERIVED (the re-save is
  self-consistent: stored == computed under the runtime's rotl32, e.g.
  0x922ACF37 run-rt / 0x922AD093 run-rt2).
- `0x030–0x031` (2 B): the low 2 bytes of the `created` dword — the
  wall-clock stamp refreshes at each save (high bytes equal).
- `0x34a, 0x358, 0x366, 0x374, 0x382, 0x390, 0x39e, 0x3b5` (8×1 B): one
  byte per item record (the records begin `JM`): the create-flow save sets
  0x20 on all eight starting items' flag byte; the reload→re-save clears
  it. Every other byte of every item record is equal.

Content equality (both runs): magic/version/size/name/class/level/status/
progression/last_played/playtime EQUAL; **quest bytes 0x14f–0x166 EQUAL**;
**waypoint bytes 0x279–0x2c8 + trailer EQUAL**; stats/skills/items body
equal except the 8 flag bits above. The template-writer alternative is
refuted by the data itself: the timestamp and the 8 item flags CHANGE with
the session, so the writer emits live guest memory, not a frozen template —
and what it emits reproduces the loaded quest/waypoint/identity state.

### Probe 1b — the waypoint screen: the object is live and identified, the
screen would not open (named limit)

The activated waypoint is unambiguous in the world render: the rune-inlaid
circular pad with its blue flame, every run. The probe ladder:

- `run-exploratory` (round 1): the click that was meant for the pad landed
  beside it; the pad was recognised in the framing only afterwards.
- `run-exploratory2` (round 2): the automap renders NPC/stash labels
  ("Warriv", "Kashya", "Akara", "Stash") but is not pixel-aligned with the
  world, so it cannot aim a world click.
- `run-exploratory3` (round 3): a hover grid over the predicted pad position
  — no label; the framing prediction was wrong.
- `run-exploratory4` + `run-wp{,2}` (v1): the pad identified at the framing's
  right edge; the click beside it resolved as a walk; the double-ESC save
  rehearsal raced (see above). v1 ×2 step streams identical (61 steps,
  0 differing rows).
- `run-wp3{,4}` (v2: 130-present walk completes — framings now reproduce at
  0.65% pixel difference): the pad rests half off-screen at the right edge
  (visible face ~(740–800, 310–360)); the 5-point spread aimed at the old
  predicted centre all missed.
- `run-wp5{,6}` (v3): the click ON the pad's visible face (770,335) rendered
  the hover label **"Rogue Encampment Waypoint"** (shot 09, ×2 — the label
  region reproduces at 0.22% = animation noise): the guest identifies the
  object under the cursor as the Rogue Camp waypoint. The click still did
  not open the screen, order a walk, or change any state.
- `run-wp7{,8}` (v4): the walk-onto-pad trick (the v1 run2 menu shot had
  shown the hero standing on the pad, pad then centred at ~(420–560,
  250–330)) did not reproduce on demand; the pad-at-hero candidates (490,290)
  / (520,310) were no-ops. v4 ×2 step streams identical (83/83 executed;
  shot-10 pixel diff 0.56%).

**Named limit: the waypoint-screen UI did not open under scripted clicks in
8 aimed runs across 4 aim strategies** (graphic pixel with hover label
confirmed, graphic edge, base-tile, walk-then-use). Whether the click→screen
trigger is unwired in the lifted path (D2Client body coverage 12.08%) or a
timing window defeats scripted clicks is not decidable from these runs. What
the probe DID establish: the waypoint object is present, rendered ACTIVATED
(blue flame), hover-identified as "Rogue Encampment Waypoint" ×2 — and its
saved state bytes restore through the round-trip (below). The screen render
itself remains the one unproven surface of probe 1.

## The round-trip verdict (precisely named)

**CONTENT-REPRODUCTION: YES (×2).** The reloaded guest's own re-save
reproduces the loaded bundle's entire parsed content — hero identity,
quest-flag bytes, waypoint-flag bytes, stats/skills, and all eight item
records — byte-for-byte, and the other three bundle files reproduce
byte-for-byte outright.

**BYTE-REPRODUCTION: NO — a named 14-byte delta** (2.8% of ranges, 1.4% of
bytes): the 4-byte derived checksum, the 2-byte wall-clock stamp refresh,
and 8 one-byte per-item flag clears (0x20→0x00) from the create-flow save.
This is a bounded, fully accounted divergence, not noise: both runs show
the identical pattern.

**Parity verdict upgrade:** impl-reload's "core RESTORED + named gap
(position/quest restoration not provable)" now reads: **the quest-flag and
waypoint-flag restoration is PROVABLE and PROVEN (the bytes survive
load→save ×2; the quest log renders consistently with them ×4); the
position question remains out of scope of the d2s (the file encodes no
position — unchanged finding); the one new named delta is the per-item
0x20 flag clear, a create-flow-save artifact that a reload→re-save
normalizes.**

## Honest limits

1. The waypoint screen's act grid could not be driven to open — see probe
   1b's named limit above. The screen render is the one surface of probe 1
   not proven; the waypoint's state restoration is proven at the byte level
   (round-trip) and the object is hover-identified by the guest UI.
2. The quest-log comparison is visual/mechanical: the log renders no
   completion and the bytes encode no completion bit; finer per-quest
   bit semantics (which of 0x2a's bits is "started" vs "visible") are not
   decodable from the render — the round-trip byte equality is the strong
   half of the claim.
3. The `.ma0` automap mask reproduces byte-identically, but both sessions
   explored nearly the same tiles (the scripted walks), so this file is a
   weak-discrimination witness.
4. Shot PPM bytes differ across runs in the animated scene (rain, torches)
   — the established fleet standard; step streams and file bundles are the
   reproducible layers, and both hold ×2.

## Input-script provenance (frozen == executed)

- `metadata/boot/single-player-parity2-roundtrip.txt` sha256
  `0eded656193b61b2…` — byte-equal to the frozen copies executed by
  `run-rt` and `run-rt2` (`run-rt{,2}/inputs/input/`).
- `metadata/boot/single-player-parity2-waypoint.txt` sha256
  `5b43d433765dd8b9…` — byte-equal to the frozen copies executed by
  `run-wp7` and `run-wp8` (the final iteration). Earlier iterations' frozen
  copies live in their own run dirs (`run{,2}`, `run-wp{,2}`, `run-wp3{,4}`,
  `run-wp5{,6}`) — the aim ladder is reconstructable from them.
- All 12 boot runs: `tree_stable=true`; every run's step stream replays the
  cited load baseline's (command, presents) stream identically for the
  shared prefix (verified against `build/impl-reload/run`).

## Gates (final bytes)

- `nice -n 10 make poc test runtime` → **exit 0** (59 PASS / 0 FAIL).
- `nice -n 10 python3 tools/repo_guard.py tree` → **clean** (0 violations).
- Boot runs as above; `tree_stable=true` on all 12 runs; the input sha256
  frozen copies recorded per run (see provenance above). Watchdog note: the
  v2 waypoint pair (run-wp3/4) hit the 65 s boundary before its final steps
  (96/98 and 93/98 executed; identical streams to that point) — superseded
  by the v3/v4 pairs, which land every step (82/82, 83/83 ×2).

## NEXT

- The waypoint screen: the highest-value remaining aim is not another blind
  pixel — it is reading the lifted waypoint-UI trigger (which message/state
  opens D2Client's waypoint screen) and driving that exact input, or wiring
  the gap if the trigger is genuinely unwired. The hover-confirmed pixel
  (770,335 in the completed-walk framing) is the ready-made aim point.
- The OPTIONS row of the in-game menu (the unclicked first row) — the
  registry-persistence surface the save-exit path already exercises.
- Attack swing still needs a hostile target (out-of-camp walk then click —
  unchanged from impl-ingame's analysis).
