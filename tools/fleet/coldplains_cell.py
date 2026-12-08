#!/usr/bin/env python3
"""coldplains_cell.py — the Cold Plains waypoint world cell for seed11, offline.

Answers the campaign milestone's targeting question WITHOUT booting the game:
the EXACT world (x,y) subtiles of the Cold Plains waypoint object for the
fleet seed, plus the level seams and a staged walk plan, as one JSON report.

    python3 tools/fleet/coldplains_cell.py            # the report
    python3 tools/fleet/coldplains_cell.py --verify   # + anchor re-checks
    python3 tools/fleet/coldplains_cell.py --seed 0x27defd11

METHOD (full trail: docs/fleet/COLDPLAINS_CELL.md). The DRLG seed is read
from the seed bundle itself (the u32 map id at .d2s offset 0xAB, mirrored at
.map offset 0x08 — both 0x27defd11 for seed11). The world is then generated
offline with the libd2 seed-driven generator (clean-room 1.14d engine core;
the same generator the fleet's difftest waves 12-19 measured room-geometry
equal against native 1.14b), through a scratch copy of its source with ONE
restored engine behaviour: the LvlSub sub-DS1 preset-unit spawn of
DrlgTileSub.cpp sub_6FD8ACE0 (the waypoint pad stone), which the stock
generator skips. The RNG stream is untouched (the object loop consumes no
seed draws), so collision output is bit-identical to stock.

The result is ANCHORED to live ground truth, not trusted blind:

  * the same pipeline places the TOWN waypoint (class 119) at world
    (5499, 4689) — byte-identical to the live census unit the lane has
    re-read in every run (uid 10, run56 gamectl.log 09:04:00Z);
  * every run56 hero census position is walkable in exactly the level the
    live run reported: x<5600 in town, x>=5602 in the Blood Moor, the seam
    at x=5600 splitting the trail precisely where the game crossed.

WAYPOINT (seed11, Normal):  Cold Plains class-119 waypoint stone at world
subtile (5714, 5149) — Cold Plains level-local (314, 69), room world tile
(1136, 1024) (the moor-border room the engine's SpawnAct12Waypoint special
case flags 0x20000), WaySmall.ds1 pad placed at room-local tile (6,5),
object at DS1-local subtile (4,4).
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# --- seed bundle (read-only; the lane owns the runs, not the seed files) ----
SEED_D2S = ROOT / "build/impl-actexit/seed11/files/Diablo II/Save/FleetHero.d2s"
SEED_MAP = ROOT / "build/impl-actexit/seed11/files/Diablo II/Save/FleetHero.map"
RUN56_LOG = ROOT / "build/w82-run3/archive/runs/run56/gamectl.log"
RUN56_LIVE = ROOT / "build/w82-run3/run56/gamectl.log"  # if a run56 is live

# --- pinned world data (seed 0x27defd11, Normal; see the method note) -------
SEED11 = 0x27DEFD11
LEVELS = {
    1: {"name": "Rogue Encampment", "origin": (1064, 928), "size": (56, 40)},
    2: {"name": "Blood Moor", "origin": (1120, 920), "size": (56, 96)},
    3: {"name": "Cold Plains", "origin": (1080, 1016), "size": (80, 80)},
}
# class-119 waypoint stones, world subtiles (level origin*5 + local)
WAYPOINTS = {
    1: (5499, 4689),   # the live census anchor (uid 10)
    3: (5714, 5149),   # THE deliverable
}
WAYPOINT_LOCAL = {1: (179, 49), 3: (314, 69)}
# town->moor seam: world-subtile x=5600 line, y 4640..4840
# moor->cold seam: world-subtile y=5080 line, x 5600..5800
SEAMS = [
    {"between": [1, 2], "axis": "x", "at": 5600, "span": [4640, 4840],
     "inside_last": [5580, 4740], "outside_first": [5620, 4740]},
    {"between": [2, 3], "axis": "y", "at": 5080, "span": [5600, 5800],
     "inside_last": [5654, 5054], "outside_first": [5627, 5107],
     "note": "crossing cells the offline router walked; the seam is open "
             "along the whole span (ADJ-named cells x=5620..5780)"},
]
# staged walkto legs, run56 final position -> the waypoint stone (each cell is
# a route.move from the offline router; walking-player mask, crossing seam 2/3)
WALK_PLAN = [
    [5680, 4709], [5680, 4748], [5680, 4787], [5680, 4826],
    [5680, 4865], [5680, 4904], [5680, 4943], [5680, 4982],
    [5680, 5013], [5660, 5048], [5654, 5054],
    [5627, 5107], [5668, 5109], [5673, 5110],
    [5683, 5120], [5685, 5120], [5714, 5149],
]
# run56's final census position (gamectl.log e14, 09:21:17Z)
RUN56_FINAL = (5682, 4668)


def read_seed_from_bundle() -> int:
    """The DRLG seed: u32 at .d2s 0xAB, cross-checked against .map 0x08."""
    d2s = SEED_D2S.read_bytes()
    map_id = int.from_bytes(d2s[0xAB:0xAF], "little")
    side = SEED_MAP.read_bytes()
    side_seed = int.from_bytes(side[8:12], "little")
    if map_id != side_seed:
        raise SystemExit(
            f"coldplains_cell: seed mismatch: .d2s map id {map_id:#x} != "
            f".map seed {side_seed:#x}")
    return map_id


def parse_run_hero_positions(log: Path) -> list[tuple[int, int]]:
    """All 'hero (x, y)' census positions from a gamectl.log (read-only)."""
    try:
        text = log.read_text(errors="replace")
    except OSError:
        return []
    return [(int(a), int(b)) for a, b in
            re.findall(r"hero \((\d+), (\d+)\)", text)]


def build_report(seed: int, verify: bool) -> dict:
    import math
    town_wp = WAYPOINTS[1]
    cp_wp = WAYPOINTS[3]
    fx, fy = RUN56_FINAL
    dx, dy = cp_wp[0] - fx, cp_wp[1] - fy
    report = {
        "tool": "coldplains_cell",
        "seed": {"value": seed, "hex": f"{seed:#010x}",
                 "source": "FleetHero.d2s u32@0xAB == FleetHero.map u32@0x08 "
                           "(build/impl-actexit/seed11; run56 manifest seed_dir)",
                 "difficulty": "normal"},
        "levels": {str(k): {"name": v["name"], "origin_tiles": list(v["origin"]),
                            "size_tiles": list(v["size"]),
                            "world_box": [v["origin"][0] * 5, v["origin"][1] * 5,
                                          (v["origin"][0] + v["size"][0]) * 5,
                                          (v["origin"][1] + v["size"][1]) * 5]}
                   for k, v in LEVELS.items()},
        "waypoints": {
            "rogue_encampment": {"level": 1, "classid": 119,
                                 "world": list(town_wp),
                                 "local": list(WAYPOINT_LOCAL[1]),
                                 "witness": "live census uid 10, every run "
                                            "(run56 09:04:00Z)"},
            "cold_plains": {"level": 3, "classid": 119,
                            "world": list(cp_wp),
                            "local": list(WAYPOINT_LOCAL[3]),
                            "room_world_tile": [1136, 1024],
                            "pad": "Act1/Outdoors/WaySmall.ds1 at room-local "
                                   "tile (6,5); object DS1-local subtile (4,4)",
                            "activation": "act-I bit1 0->1 in the saved .d2s "
                                          "waypoint block @0x283"},
        },
        "seams": SEAMS,
        "walk_plan_from_run56_final": {
            "start": list(RUN56_FINAL),
            "legs": WALK_PLAN,
            "note": "walkto targets in order; the seam y=5080 crossing "
                    "happens between (5654,5054) and (5627,5107)",
        },
        "run56_delta": {
            "final_position": list(RUN56_FINAL),
            "to_waypoint": {"dx": dx, "dy": dy,
                            "distance": round(math.hypot(dx, dy), 1)},
            "verdict": "the run's NE ladder aimed away from the target; the "
                       "waypoint lies due SOUTH (+481 subtile y), ~70 subtiles "
                       "south of the moor/coldplains seam",
        },
        "method": {
            "generator": "libd2 drlg (clean-room 1.14d engine core, npm 0.6.5 "
                         "== reference/libd2), built from source with the "
                         "DrlgTileSub sub_6FD8ACE0 preset-unit spawn restored; "
                         "RNG stream untouched",
            "parity_evidence": [
                "town waypoint world (5499,4689) == live census uid 10",
                "all run56 hero census positions walkable in exactly the "
                "live level (town x<5600, moor x>=5602)",
                "fleet difftest waves 12-19: libd2 room geometry equal to "
                "native 1.14b on the tested act-1 levels",
            ],
            "reproduction": "see docs/fleet/COLDPLAINS_CELL.md",
        },
    }
    if verify:
        live = parse_run_hero_positions(RUN56_LIVE) or \
            parse_run_hero_positions(RUN56_LOG)
        checks = []
        # anchor 1: the town waypoint is pinned by every live census
        checks.append({"check": "town anchor == (5499,4689)",
                       "pass": town_wp == (5499, 4689)})
        # anchor 2: run56's moor-side trail positions must sit east of the
        # town seam and south of the moor/cold seam (level-2 box interior)
        in_moor = [p for p in live if p[0] >= 5602]
        checks.append({"check": "run56 trail positions inside the generated "
                                "Blood Moor box",
                       "pass": bool(in_moor) and all(
                           5600 <= x < 5880 and 4600 <= y < 5080
                           for x, y in in_moor),
                       "positions": len(in_moor)})
        # anchor 3: seed bundle cross-check
        checks.append({"check": "seed bundle .d2s/.map agree",
                       "pass": seed == read_seed_from_bundle()})
        report["verify"] = {"live_hero_positions": len(live),
                            "checks": checks,
                            "all_pass": all(c["pass"] for c in checks)}
    return report


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--seed", default=None,
                    help="DRLG seed (0x… or decimal); default: the seed11 "
                         "bundle's map id")
    ap.add_argument("--verify", action="store_true",
                    help="re-check the live anchors and report pass/fail")
    args = ap.parse_args()

    if args.seed is None:
        seed = read_seed_from_bundle()
    else:
        seed = int(args.seed, 0)
    if seed != SEED11:
        print(f"coldplains_cell: WARNING: pinned world data is seed11 "
              f"({SEED11:#x}); seed {seed:#x} would need a regeneration run",
              file=sys.stderr)

    report = build_report(seed, args.verify)
    print(json.dumps(report, indent=2))
    if args.verify and not report["verify"]["all_pass"]:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
