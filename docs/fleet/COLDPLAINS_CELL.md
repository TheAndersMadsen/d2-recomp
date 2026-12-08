# Cold Plains waypoint cell — seed11, offline

2026-10-15, waypoint-targeting. **The Cold Plains waypoint stone for the fleet
seed sits at world subtile (5714, 5149).** No game boot was used: the world
was generated offline from the seed with the libd2 seed-driven generator, and
the result is anchored to the lane's own live census. The run56 driver's
north-east ladder was aimed away from the target — the waypoint lies due
SOUTH of its final position, 482 subtiles, just past the moor's south-east
seam. Everything here is re-runnable via `tools/fleet/coldplains_cell.py`.

## The answer

| item | value |
|---|---|
| DRLG seed | `0x27defd11` (668925201), Normal |
| Cold Plains (level 3) rectangle | tiles (1080,1016) 80x80 → subtiles x 5400..5800, y 5080..5480 |
| **Cold Plains waypoint (class 119)** | **world (5714, 5149)**, level-local (314, 69) |
| placing room | world tile (1136, 1024) — the moor-border room; `WaySmall.ds1` pad at room-local tile (6,5); stone at DS1-local subtile (4,4) |
| Rogue Encampment waypoint (class 119) | world (5499, 4689), level-local (179, 49) — the pre-existing live census unit |
| town→moor seam | world-subtile line x=5600, y 4640..4840 (run56 crossed at y≈4720) |
| moor→cold seam | world-subtile line y=5080, x 5600..5800; validated crossing cells (5654,5054) → (5627,5107) |
| witness on activation | act-I **bit1** 0→1 in the saved .d2s waypoint block (u32 @0x283), no save-time artifact |

**Delta vs run56's aim:** the run's final census position (5682, 4668) is
dx=+32, dy=+481 from the waypoint (distance 482.1 subtiles). The
"automap-NE" exploration heuristic assumed Cold Plains north-east of the
moor; for this seed the placement graph puts Cold Plains directly SOUTH of
the moor's eastern half, and the waypoint one room south of that seam.

Staged `walkto` legs from run56's final position (all cells walked by the
offline router under the walking-player mask):

```
5680,4709 → 5680,4748 → 5680,4787 → 5680,4826 → 5680,4865 → 5680,4904
→ 5680,4943 → 5680,4982 → 5680,5013 → 5660,5048 → 5654,5054   (moor side)
→ 5627,5107 → 5668,5109 → 5673,5110 → 5683,5120 → 5685,5120   (Cold Plains)
→ 5714,5149                                                   (the stone)
```

From a fresh boot the same router gives 30 moves from the camp spawn
(5473,4708): gate leg to (5562,4682), moor leg south along x≈5630 to
(5628,5052), cross, then the Cold Plains leg to the stone.

## Evidence trail

1. **Seed.** `build/impl-actexit/seed11/files/Diablo II/Save/FleetHero.d2s`
   u32 @0xAB = `0x27defd11`, mirrored at `.map` @0x08 (24-byte sidecar
   `0c000000 01000000 11fdde27 00…`). run56's `manifest.json` pins
   `seed_dir` to this bundle and its `Game.exe` sha256
   `0680e266…` equals `priv/game/1.14b/PC/Game.exe`. The runs therefore use
   DRLG seed `0x27defd11`, Normal.

2. **Generator.** libd2 (`reference/libd2`, npm `libd2@0.6.5` — same
   version, same tree): a clean-room reimplementation of the 1.14d engine
   core whose DRLG "give it a seed and it produces the same world the game
   does". Built from source (zig 0.16.0) in a scratch copy
   (`/tmp/opencode/libd2pkg`) with ONE restored engine behaviour: the LvlSub
   sub-DS1 preset-unit spawn loop of `DrlgTileSub.cpp` `sub_6FD8ACE0`
   (D2MOO 1.10-faithful source, `reference/prior-art/D2MOO`), which stock
   libd2 skips ("waypoint/stash placement … not modeled", lib.zig:3525).
   The loop consumes no seed draws, so collision output stays bit-identical
   to stock; only the object list gains the pad stones.

3. **Engine math restored.** `DRLGOUTDOORS_SpawnAct12Waypoint`
   (Outdoors.cpp:959, ported in libd2) flags the Cold Plains waypoint room
   0x20000 in the link grid — the special case that pins the waypoint to the
   first cell facing the Blood Moor vis-direction (no RNG). `InitGridCells`
   passes it to `SubTypeWpShrine` with `LvlDefs.SubWaypoint` = 4 → LvlSub
   rows "Act 1 Waypoint L"/"Act 1 Waypoint S"; bit1 selects **WaySmall.ds1**
   (2x2, one object: DS1 id 52 → engine classId 119 via
   `gpsPresetObjectTable`/`PresetObjectTable.bin @0x748ad8`). The pad's
   Fisher-Yates fit scan placed it at room-local tile (6,5); the object
   loop spawns the stone at `base*5 + (4,4)` room-local subtiles;
   `findWaypointRoomAndCoords` (DrlgRoom.cpp:290, 1.14d 0x66ad80) adds the
   room world position → (5714, 5149).

4. **Live anchors (the part that makes this more than a reimplementation's
   word):**
   * The same pipeline places the TOWN waypoint at (5499, 4689) — the exact
     unit every lane census re-reads (uid 10; run56 `gamectl.log`
     09:04:00Z `waypoints [(2115788288, 119, 10, 5499, 4689)]`). Seed →
     act placement → room origin → preset-unit spawn frame all check out
     against 1.14b live ground truth.
   * All 90 of run56's hero census positions are walkable in exactly the
     level the live run reported: positions x<5600 walkable in the generated
     town only, x≥5602 walkable in the generated Blood Moor only — the seam
     at x=5600 splits the trail precisely where the game crossed between
     (5595,4721) and (5602,4718).
   * Fleet difftest waves 12-19 (docs/reversing/DRLG_HARNESS.md) measured
     libd2 room geometry equal to native 1.14b on the act-1 levels tested.
   * Determinism: two runs of the probe are byte-identical; seeds 1/1337/
     0x27defd10 produce different waypoint cells (seed-sensitive, not
     baked).

5. **Version note (honest edges).** libd2 targets 1.14d; the lane runs
   1.14b with 1.14d-line archives. The act-1 data this path consumes
   (Levels.txt SubWaypoint/Waypoint columns, LvlSub rows, WaySmall.ds1,
   PresetObjectTable) is patch-stable across 1.10–1.14; the town-anchor
   equality is direct 1.14b evidence covering the seed→placement→spawn
   chain this result rides on. The Cold Plains cell itself is claimed on
   that chain plus the room-geometry parity, not on a same-seed 1.14b
   native re-run (that would need a boot, which this task forbids).

## Reproduce

```sh
# the report + live anchor checks (stdlib only)
python3 tools/fleet/coldplains_cell.py --verify

# full offline regeneration (scratch, outside the repo tree)
mise install zig@0.16.0
cp -r reference/libd2/packages /tmp/opencode/libd2pkg   # + the sub_6FD8ACE0
cd /tmp/opencode/libd2pkg/drlg && zig build             # object-spawn patch
./zig-out/bin/d2-drlg waypoints $((0x27defd11)) 0
#   WP {"level":1,...,"presets":[{"classid":119,"x":179,"y":49}]}   -> (5499,4689)
#   WP {"level":3,...,"presets":[{"classid":119,"x":314,"y":69}]}   -> (5714,5149)
```

## For the next lane run

The census contract is unchanged (`wp_coldplains.py`): a class-119 unit in
the client unit hash at (5714, 5149) is the discovery; `interact(uid)` +
the proven save tail then flips act-I bit1 — the first clean 0→1 witness.
Walk the staged legs above instead of the NE ladder. Read-only here:
`build/w82-run3/` belongs to the run lane.

Scope: two committed files (`tools/fleet/coldplains_cell.py`, this doc);
the generator build and all probes lived in `/tmp/opencode/` and the
ignored tree. No boots, no writes into any `run*` directory, no lane-file
edits.
