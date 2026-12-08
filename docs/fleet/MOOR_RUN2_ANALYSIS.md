# w80-moor run2 analysis — adaptive live-input session, 2026-10-12 (by w81-moorpost)

Analysis only; no source edits. run2 artifacts under `build/w80-moor/run2/` were
treated as READ-ONLY; derived images/scripts live in `build/w81-moorpost/`.
All commands `nice -n 10`; every number below was produced by a pasted command
in this file or in `docs/fleet/status/w81-moorpost.md`.

## 0. Headline

The **game side of run2 succeeded; the driver side went silent.** All 50 legs
r1..r50 were executed and completed processing by 06:05:29Z (input step 2606,
presents 82923). The run then idled ~31 minutes (1859 s; presents 82923 ->
179933 at 52.2 fps) until the 3600 s watchdog killed it at 06:36:28Z (rc=4),
with the ESC menu open on the final frame. The hero was alive, standing on the SW shore road of
Blood Moor, with the menu "OPTIONS / SAVE AND EXIT GAME / RETURN TO GAME"
unactivated — so **no final save happened** and the last persisted state is
the 05:52:50Z autosave. Progress proven: XP 0 -> 162 banked at that autosave
(180 on the r28 panel; everything after 05:53:17Z was lost), combat damage
taken, no hero death, no new area label ever displayed, no
waypoint touched. The run never reached Cold Plains.

## 1. Corrections to the task brief (evidence-first)

1. **paths.txt contains no position history.** It is a registry/file-API call
   trace (597 lines). Function census: `awk '{print $2}' paths.txt | sort |
   uniq -c | sort -rn` → RegOpenKeyExA 98, RegCloseKey 96, RegQueryValueExA 89,
   GetModuleHandleA 60, GetFileAttributesA 56, GetPrivateProfileIntA 51, ...
   No coordinate-bearing lines exist. Per-leg "coordinates" below are therefore
   (a) the driver's screen click coordinates from `sent.jsonl`, (b) presents
   (frame) deltas per leg from `stdout.txt`, and (c) automap-icon-relative
   pixel displacement measured between automap shots where the same icon is
   visible twice. Absolute world coordinates are not recoverable from run2
   artifacts.
2. The in-game area label reads **"v 1.14b"**, not 1.14d (zoomed crop
   `build/w81-moorpost/png/verlabel.png`, from `59-map-r19.ppm`). Consistent
   with the frozen PE SHA256 `0680e266…` recorded as 1.14b in
   docs/fleet/MOOR_EXPLORATION.md.

## 2. Run envelope (manifest.json, stdout.txt, runner log)

```
{"run": "run2", "rc": 4, "elapsed": 3600.036}            # run2.runner.log
started_utc 2026-10-12T05:36:28Z  ended_utc 06:36:28Z     # manifest.json
INPUT done steps=2606 presents=82923                      # stdout.txt
INPUT-STATS steps=2606 executed=2606
STATS import_calls=338452255 shim_calls=338452270 unresolved=0
FRAME written width=800 height=600 presents=179933 source=gdi-present
```

- Boot to first input: 05:36:28Z -> 05:39:58Z (210 s menu/hero-select/load).
- Active play window: 05:39:58Z -> 06:05:29Z = 1531 s, 2606 steps, ~1.7 s/step.
- Presents: 179933 total = 49.98 fps average; active window 3329 -> 82923
  (79594 presents, 52.0 fps); idle window 06:05:29Z -> 06:36:28Z = 97010
  presents (52.2 fps) with zero input after step 2606.
- Binary/probe/input hashes in manifest.sha256 match run1 lineage
  (Game.exe `0680e266…`, boot_probe `e287a865…`).
- Seed = `build/impl-actexit/seed11` FleetHero (d2s `94214825…`); save_after
  d2s `8541425d…` — changed (see §4). `.key/.ma0/.map` unchanged.

## 3. Leg-by-leg progress (sent.jsonl x stdout.txt)

Generator: `build/w81-moorpost/legs.py` (writes `legs.tsv`). "pres" = frame
counter in stdout INPUT lines; delta = frames consumed by the leg (a proxy for
duration at ~52 fps). Clicks are 800x600 screen coordinates.

| leg | utc (send) | pres start->end (delta) | clicks | intent (reason field) |
|-----|------------|-------------------------|--------|-----------------------|
| r01 | 05:39:58 | 3329->7553 (4224) | (355,255)x3 | XP before; attack Fallen left |
| r02 | 05:40:12 | 7553->8341 (788) | (650,90)x3 | XP after; run NE along moat |
| r03 | 05:40:38 | 8341->9539 (1198) | (432,268)x2 (400,300)x2 (432,268) | fight Fallen pack |
| r04 | 05:40:54 | 9539->10430 (891) | (650,100)x4 | head north past moat end |
| r05 | 05:41:34 | 10430->12410 (1980) | (355,295)x2 (385,292)x2 (355,295) | fight Fallen |
| r06 | 05:41:46 | 12410->13164 (754) | (620,90)x5 | head north |
| r07 | 05:42:17 | 13164->14240 (1076) | (365,255)x2 (400,312)x2 (365,255) | fight Fallen |
| r08 | 05:42:33 | 14240->15061 (821) | (690,430)x4 | follow north wall east |
| r09 | 05:44:23 | 15061->19177 (4116) | (200,470)x4 | south along east wall |
| r10 | 05:44:50 | 19177->20170 (993) | (352,235)x3 | fight Fallen |
| r11 | 05:45:05 | 20170->21106 (936) | (340,470) (720,460)x3 | round west end of wall |
| r12 | 05:45:24 | 21106->21985 (879) | (700,450)x5 | east toward river |
| r13 | 05:45:45 | 21985->22751 (766) | (640,160)x4 | follow river road NE |
| r14 | 05:46:06 | 22751->23362 (611) | (470,282) (520,215) | short steps around wall end |
| r15 | 05:46:33 | 23362->24617 (1255) | (440,295)x3 (590,330) | fight; probe rocky bank |
| r16 | 05:47:41 | 24617->28101 (3484) | (230,430)x6 | south along river road |
| r17 | 05:48:09 | 28101->29254 (1153) | (120,400)x6 | south along road |
| r18 | 05:49:32 | 29254->31869 (2615) | (640,160)x6 | return north to wall end |
| r19 | 05:49:56 | 31869->32549 (680) | (690,200)x6 | north along road |
| r20 | 05:50:23 | 32549->33029 (480) | (600,200) (655,195) (690,165) (720,130) | fine probe at wall end |
| r21 | 05:50:39 | 33029->33686 (657) | (440,250) (470,232) (500,215) (540,190) | micro probes NE of hero |
| r22 | 05:50:56 | 33686->34434 (748) | (430,205) (480,160) | step through rubble gap to north side |
| r23 | 05:51:42 | 34434->37002 (2568) | (300,480)x4 | back to river road and south |
| r24 | 05:51:53 | 37002->37421 (419) | (170,430)x6 | south along river road |
| r25 | 05:52:20 | 37421->38617 (1196) | (200,360)x8 | south along road centerline |
| r26 | 05:52:46 | 38617->39425 (808) | (450,230)x2 (380,220)x2 (430,270) | fight Fallen pack |
| r27 | 05:53:01 | 39425->40225 (800) | (375,238)x2 (340,252)x2 (368,302)x2 | fight Fallen |
| r28 | 05:53:17 | 40225->40841 (616) | — | drink potion (life low) |
| r29 | 05:53:33 | 40841->41815 (974) | (520,470)x4 | south through field |
| r30 | 05:54:00 | 41815->42908 (1093) | (445,238)x3 (200,370)x4 | kill Fallen; road SW |
| r31 | 05:54:26 | 42908->44084 (1176) | (512,215)x3 | kill Fallen; hold-walk SW 150p |
| r32 | 05:56:11 | 44084->51224 (7140) | (650,120)x6 | go north to the north wall |
| r33 | 05:56:42 | 51224->52780 (1556) | (348,245)x2 (330,268)x2 (385,292)x2 | fight Fallen pack |
| r34 | 05:57:00 | 52780->53915 (1135) | (352,285)x3 | kill; hold-walk south 200p |
| r35 | 05:57:23 | 53915->54753 (838) | (365,235)x2 (420,238)x2 (448,240)x2 | fight Fallen at wall |
| r36 | 05:58:08 | 54753->57512 (2759) | (180,460)x6 | pathfind south past wall |
| r37 | 05:58:31 | 57512->58238 (726) | (355,232)x3 (442,240)x3 | kill Fallen at wall |
| r38 | 05:59:06 | 58238->60189 (1951) | (720,380)x5 | follow wall east |
| r39 | 05:59:35 | 60189->61940 (1751) | (150,470)x8 | follow river bank SW |
| r40 | 06:00:07 | 61940->63341 (1401) | (418,245)x2 (355,235)x2 (372,190)x2 (445,238)x2 | kill Fallen pack |
| r41 | 06:00:27 | 63341->64483 (1142) | — | hold-walk SW 160p, mid shots |
| r42 | 06:01:36 | 64483->69617 (5134) | (650,450)x3 | head to river then SW |
| r43 | 06:01:55 | 69617->70993 (1376) | (185,395)x9 | SW along river road, 9 hops |
| r44 | 06:03:16 | 70993->76043 (5050) | (640,440)x3 | to river bank |
| r45 | 06:03:36 | 76043->77001 (958) | — | hold-walk SW along road 150p |
| r46 | 06:03:55 | 77001->78001 (1000) | (440,242)x3 | kill Fallen; hold-walk SW 120p |
| r47 | 06:04:19 | 78001->79465 (1464) | — | pure hold-walk SW 200p |
| r48 | 06:04:45 | 79465->80878 (1413) | — | hold-walk SSW 200p avoiding tree |
| r49 | 06:05:07 | 80878->81992 (1114) | — | hold-walk SW along road 200p |
| r50 | 06:05:29 | 81992->82923 (931) | (250,400) (190,425) (120,455) | probe past SW wall end along shore |

All 50 legs completed (`INPUT … LEG-rNN` present for every r01..r50; last:
`INPUT 2605 line=973 LEG-r50 presents=82923`, `INPUT done steps=2606`).

Movement evidence between automap shots (world-fixed orange automap icons used
as a ruler; screen px, iso view — icon drift opposite to hero motion). Icons
were located programmatically: orange-pixel blobs (r>170, 90<g<190, b<80,
r-b>120; y 60..520 to exclude the label) cluster into 73-px sprites —
detector inline in docs/fleet/status/w81-moorpost.md:

- map-r38 -> map-r39: BOTH icons (326,99)->(351,79) and (294,323)->(319,303):
  identical drift (+25,-20) ≈ 32 px during r39's 8 river-bank hops. Movement,
  not stall (two independent icons agreeing cross-validates the measure).
- map-r48 -> map-r49: icon (610,137)->(653,101): drift (+43,-36) ≈ 56 px
  during r49's hold-walk. Scene pixel-diff 27.7% (r48 vs r49).
- map-r49 -> map-r50: icon **unchanged at (653,101)** in both shots; scene
  pixel-diff 1.2% (vs 23-28% for every advancing pair) ≈ rain/animation
  noise. **r50's three probe clicks (250,400),(190,425),(120,455) produced no
  net movement** — the last leg never actually advanced past the wall end.

## 4. Kills, XP, damage, death (save file + frames)

`d2s_stats.py` (independent stdlib parser) on seed vs run2 final save:

```
seed: size 980  checksum_ok True  {hp 55/55, stam 92/92, level 1, no exp field}
run2: size 985  checksum_ok True  {hp 35/55, stam 90/92, level 1, exp 162}
```

Header byte-diff 0x00..0x2FD changed ONLY at 0x08 (stream size), 0x0C-0x0F
(checksum), 0x30-0x32 (last-played). Last-played decode:

```
seed lastplayed = 1791674683 -> 2026-10-10T23:24:43Z
run2 lastplayed = 1791784370 -> 2026-10-12T05:52:50Z
```

Conclusions:

- **Monsters died.** exp 0 -> 162 (saved at 05:52:50Z, mid-run, before
  r28's "life low" and 6 later fight legs, so 162 is a floor). Char-panel
  frames prove kills within r01 alone: `28-r2-xp-before.png` Experience **0**,
  `30-r2-xp-after.png` Experience **86** with two Fallen corpses + blood pool
  at the hero. Fresh corpses also visible in `98-r38.png` (two red corpses
  top-center/top-right); `83-r29.png` shows the hero mid-fight with blood at
  the melee (no clear corpse). Exact kill count not recoverable
  (162 XP at ~10-20 XP/Fallen implies roughly 8-16 kills by 05:52:50Z, plus
  unquantified kills after).
- **Hero took damage but never died.** hp 55/55 -> 35/55 persisted (parser
  units). Char-panel Life boxes (zooms under `build/w81-moorpost/png/`) read
  max 66 / current 48 (`life-r01before-zoom.png`), 46 after r01
  (`life-r01after-zoom.png`), and 42 at the r28 panel (`life-r28-zoom.png`)
  — i.e. damage and partial recovery, not death. Belt potion crops count
  **4 red potions at r01** (`belt1-r01.png`), **3 at r28** after that leg's
  `key 1` drink (`belt1-r28.png`), **2 from r35's `key 2` drink onward**
  (`belt1-r39.png`, `belt-r48.png`, final frame). No town-respawn reset
  appears in any frame after r28 (`83-r29.png` shows the hero back fighting
  on the river bank, no palisade), no death overlay in any shot, and the
  final frame shows the hero standing alive.
- **No quest/waypoint progress.** Quest block (0x81..0x1a9), waypoint block
  (0x1a9..0x1fa, all zeros), NPC intro (0x1fa..0x21a) byte-identical between
  seed and run2 save. The seed itself has no waypoints activated.

Mid-run kill proof beyond the autosave: the r28 char panel
(`80-r2-status.png`, digit zooms `exp-r28-zoom.png`) reads Experience **180**
(vs 86 at r02, vs 162 banked at the 05:52:50Z autosave) — r26/r27 killed
~2 more Fallen before the panel. The "160" a casual read suggests is a
glyph trap: the middle digit has two stacked bowls (8), verified against the
known "86" at `exp-r01after-zoom.png`.

## 5. Frame observations (key shots; PNG under build/w81-moorpost/png/ where converted)

| shot (run2/shots/) | verifies |
|---|---|
| 28-r2-xp-before.png / 30-r2-xp-after.png | XP 0 -> 86 during r01; corpses; hero among Fallen near camp/cave spur; rain |
| 31-map-r02.png | automap on; label "Blood Moor v 1.14b EXPANSION"; palisade top-left, hero NE of camp |
| 59-map-r19.png | label still Blood Moor; hero at stone wall by river; dead Fallen on path |
| 70-map-r22.png | **stall point**: hero pressed against continuous stone wall after "rubble gap" clicks (430,205),(480,160); automap band (shore line) runs along the wall base; no gap, no north side reached |
| 80-r2-status.png | r28 char panel: Experience **180**, Life 42/66 — kills continued past the autosave; Life boxes 48->46->42 across r01->r28 |
| 81-r28.png | world shot after r28's potion drink; belt 3 potions (`belt1-r28.png` crop) |
| 83-r29.png | hero engaged with Fallen on the river bank (blood at the fight, no palisade in view); belt 3 |
| 88-map-r32.png | after 7140-present walk N: hero fighting 3 Fallen ON the road; two orange automap icons at (293,118) and (261,342) |
| 97-map-r38.png / 98-r38.png | automap + world pair: icons at (326,99)/(294,323) automap-only (absent from world view); two fresh red corpses top-center/top-right; belt 2 potions (`belt-r38.png` crop) |
| 99-map-r39.png | hero mid-fight with Fallen on shore road; icons at (351,79)/(319,303); belt 2 (`belt1-r39.png`) |
| 124-map-r48.png (converted) | hero on shore road; icon NE at (610,137); 2 potions (`belt-r48.png` crop); XP bar partial |
| 127-map-r49.png (converted) | icon at (653,101) — moved (+43,-36) during r49's hold-walk |
| 131-map-r50.png (converted) | icon at (653,101) **unchanged** vs map-r49 — r50's clicks produced no net movement; road + water continue SW; hero alive; belt 2 (`belt1-r50.png`) |
| final frame (frame.ppm -> png/final-frame.png) | **ESC menu open** (OPTIONS / SAVE AND EXIT GAME / RETURN TO GAME) over the r50 scene; hero standing; belt 2 potions; not dead; menu never activated -> no exit save |

**Area labels: 34/34 automap shots read "Blood Moor".** Montage of the
top-right label region (x 640-800, y 5-60) of every `*map-r*.ppm`:
`build/w81-moorpost/png/label-montage.png` (order r02..r50). Zero shots show
"Cold Plains" or any other area name. The hero **never triggered an area
transition** in run2.

The orange circle-plus automap icons are world-fixed furniture (they drift
opposite to hero motion; absent from world-view shots; count 1 -> 2 as range
grows). Identity not proven from frames — candidates: waypoint pad, cave
entrance, area-exit marker. Locations: one near the camp/cave spur (visible
beside hero in map-r02, W of hero in map-r19), a pair flanking the road at the
r32 junction (map-r32/r38/r39), the northern one re-visible NE of the hero at
map-r48/r50.

## 6. Where exploration stalled — conclusion

Two distinct things are conflated in "went silent", and the evidence separates
them:

1. **The driver stalled, not the game.** Last audited input processed
   06:05:29Z; watchdog kill 06:36:28Z; ~31.0 idle minutes (1859 s) at 52 fps
   with the ESC menu open. The run's rc=4 says nothing about game health
   (`unresolved=0`, 338M import calls, clean FRAME/END lines).
2. **Geographically, the hero never found the Cold Plains transition.** The
   NE "wall end" probes (r20-r22, clicks up to (720,130)/(480,160)) ended with
   the hero against a continuous stone wall (70-map-r22.png) — no gap on that
   line. The route then looped S and SW along the river/shore (r23-r50) and
   was verifiably advancing SW through r49 (icon drift ≈32 px in r39, ≈56 px
   in r49), but the final r50 "probe past SW wall end" produced **zero net
   movement** (icon unchanged, 1.2% scene diff) — the loop stopped exactly
   there, short of whatever lies SW (§3). The SW shore road continues past
   the r50 endpoint in 131-map-r50.png — the SW direction is open terrain,
   but every label check (34/34) says the hero remained in Blood Moor, so the
   SW loop moved away from, not toward, the known area boundary at the NE
   wall.

Implication for reaching Cold Plains: the transition is on/near the NE wall
line, most plausibly where the automap **road wire** continues past the r22
wall end (the road is visible heading NE in map-r19/r38). Free-screen
probing at the wall failed; following the road wire was never attempted
beyond r20's single pass. Also: **progress was throwaway** — with the ESC
menu open at kill time, everything after 05:52:50Z (≈ 12 fight/walk legs, all
post-autosave XP) was lost.

## 7. Run3 recommendation

Baseline (all hashes proven over 3600 s, unresolved=0):

- Seed: reuse `build/impl-actexit/seed11` FleetHero (d2s `94214825…`).
- Sandbox/probe/Game.exe: same as run2 (`impl-walkfix/run1` entry,
  boot_probe `e287a865…`, Game.exe `0680e266…`), new run dir
  `build/w80-moor/run3/`, same `--reflink=always` clone recipe.
- Watchdog: guest 1800 s (run2's active window was 1531 s; 1800 s covers a
  same-length session plus the tail). Hard rule for the driver: last leg sent
  by budget-300 s, then a **clean save-and-exit tail**: `key ESCAPE`, wait,
  `click 400 259` ("SAVE AND EXIT GAME" per final-frame geometry), wait for
  menu close, shot exit-confirm. This converts run2's lost tail into
  persisted .d2s evidence.
- Liveness: if no leg processed for 120 s (check `presents=` tail of
  stdout.txt), send a no-op `log TICK` + shot instead of going silent.

First five legs (screen 800x600; pacing `wait presents 50` between hops, the
run2-proven cadence; every leg ends with `key TAB`, shot, `key TAB`. Movement
primitive: prefer hold-walks (`ldown` … `wait presents 100-200` … `lup`) over
short click-probes — r50's three 35-present click hops produced zero net
movement (§3), while every 100+present hold-walk (r31, r34, r41, r45-r49)
verifiably moved):

1. **L1 — clear the cave-spur pack** (mirrors proven r01): `key C`, shot
   xp-before, `key C`, `click 355 255` x3, shot L1. Reason: r01 gained 86 XP
   and cleared the start; keeps the seed->session baseline identical.
2. **L2 — road NE past the moat** (mirrors proven r02): `click 650 90` x3.
   Reason: r02 verifiably advanced NE of camp with label shown.
3. **L3 — follow the automap road wire NE** (the never-tried behavior):
   `click 640 160` x6 (the r13/r18-r19 "river road NE" bearing), but steer so
   the road wire stays under the hero; shot after each hop. Reason: r13/r19
   along this bearing advanced; the r20-r22 failure came from leaving the
   road to free-probe the wall.
4. **L4 — approach the r22 wall end along the road, not from the south**:
   `click 690 165` x4, `click 720 130` x4 (r20's probe coordinates, reached
   this time with road underfoot). Reason: map-r22 shows the wall is
   continuous where r22 pressed it; the pass, if any, is where the road wire
   meets the wall, further NE.
5. **L5 — crossing probe with label check**: `click 700 100` x6, shot L5-map.
   Automate the check: crop (640,5)-(800,60) from the shot PPM and compare
   against the all-Blood-Moor montage (`build/w81-moorpost/png/`); any
   non-Blood-Moor crop = transition found. If still Blood Moor, hold-walk NE
   along the wire and repeat L5 rather than reverting to the SW loop.

Acceptance target (single claim): **the Cold Plains waypoint is activated.**
Verification triad: (i) a shot whose top-right label crop reads Cold Plains;
(ii) after the clean save-and-exit, the .d2s waypoint block (offset 0x1a9,
81 bytes — currently all zeros) becomes non-zero; (iii) a shot of the
waypoint pad/panel at the moment of activation. Anything less (label change
only) is a partial increment and should be reported as such.

## 8. Reproduce

```sh
nice -n 10 python3 build/w81-moorpost/legs.py                 # §3 table
nice -n 10 python3 build/w81-moorpost/d2s_stats.py \
  'build/impl-actexit/seed11/files/Diablo II/Save/FleetHero.d2s' \
  'build/w80-moor/run2/sandbox/Diablo II/Save/FleetHero.d2s'
# header diff / timestamps / waypoint block / belt counts / icon blobs:
# inline snippets pasted in docs/fleet/status/w81-moorpost.md
nice -n 10 python3 tools/repo_guard.py tree
```
