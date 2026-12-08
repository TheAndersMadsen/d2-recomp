#!/usr/bin/env python3
"""wp_check.py — .d2s waypoint-section verifier for the fleet runs.

Productizes the ad-hoc outcome check from RUN3_SESSION.md run11/12: the
waypoint claim is POSITIVE only when the run's saved .d2s waypoint
section differs from the seed save. Layout per
runtime/include/d2r/d2s.h (D2R_D2S_OFF_WAYPOINTS):

  0x279  "WS" + u32 version (1) + u16 length (80)
  0x281  3 x 24 bytes, one block per difficulty (Normal/Nightmare/Hell):
         u16 header (0x0102 in every observed save), 5 x u32 act
         bitfields at block+2/+6/+10/+14/+18 (act I..V, LSB-first:
         act-I bit0 Rogue Encampment .. bit8 Monastery Gate), u16
         unknown at block+22. The act-I fields sit at file offsets
         0x283 (Normal) / 0x29B (Nightmare) / 0x2B3 (Hell).
  0x2C9  1 trailer byte (0x01 in stock saves)
  0x2CA  "w4" NPC record

  Verdict caveat (pinned by the run55 control, RUN3_SESSION): the game
  rewrites act-I bit0 on ANY in-world act-1 save, and the fleet's stock
  seeds carry it pre-set -- an IDENTICAL verdict against such a baseline
  cannot witness an act-1 waypoint activation. For claim runs compare
  against build/impl-actexit/seed11-nowp (the bitfields cleared), and
  even there only bits 1+ are clean witnesses (Cold Plains = act-I
  bit1); bit0 is a save-time artifact either way.

Usage:
  python3 tools/recomp/difftest/wp_check.py <save.d2s> [--seed SEED.d2s]

Prints the waypoint section hex, the per-difficulty / per-act bitfield
summary (act-I waypoints named), and CHANGED/IDENTICAL vs the seed
(default: the seed11 fleet save). Exit codes: 0 identical, 1 changed,
2 operational error (unreadable path, wrong tag/version/length).
Stdlib only.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DEFAULT_SEED = ROOT / "build/impl-actexit/seed11/files/Diablo II/Save/FleetHero.d2s"

OFF_WAYPOINTS = 0x279  # d2s.h D2R_D2S_OFF_WAYPOINTS (section start, "WS")
OFF_WP_TRAILER = 0x2C9  # d2s.h D2R_D2S_OFF_WP_TRAILER
OFF_NPC = 0x2CA        # d2s.h D2R_D2S_OFF_NPC (section end, exclusive)
TAG = b"WS"
WP_VERSION = 1
WP_LENGTH = 80         # the u16 after tag+version
WP_DIFFS = 3           # d2s.h D2R_D2S_WAYPOINT_DIFFS
WP_BLOCK = 24          # d2s.h D2R_D2S_WAYPOINT_BLOCK (bytes per difficulty)
DIFF_NAMES = ("Normal", "Nightmare", "Hell")
ACT_NAMES = ("act I", "act II", "act III", "act IV", "act V")
# Act-I waypoint names, bit0..bit8 (the camp claim lane only ever touches
# these; acts II..V are reported as raw bitfields).
ACT1_WAYPOINTS = (
    "Rogue Encampment", "Cold Plains", "Stony Field", "Dark Wood",
    "Black Marsh", "Outer Cloister", "Barracks", "Catacombs",
    "Monastery Gate",
)


class WpError(Exception):
    """Operational error: exit 2."""


def read_section(path: Path, role: str) -> bytes:
    try:
        data = path.read_bytes()
    except OSError as exc:
        raise WpError(f"{role} {path}: {exc}") from exc
    if len(data) < OFF_NPC:
        raise WpError(f"{role} {path}: {len(data)} bytes, "
                      f"waypoint section needs {OFF_NPC}")
    section = data[OFF_WAYPOINTS:OFF_NPC]
    if section[0:2] != TAG:
        raise WpError(f"{role} {path}: no \"WS\" tag @0x{OFF_WAYPOINTS:x} "
                      f"(got {section[0:2].hex()})")
    version = int.from_bytes(section[2:6], "little")
    length = int.from_bytes(section[6:8], "little")
    if version != WP_VERSION or length != WP_LENGTH:
        raise WpError(f"{role} {path}: u32 version {version}, u16 length "
                      f"{length} (expected {WP_VERSION}/{WP_LENGTH})")
    return section


def hexdump(section: bytes) -> str:
    lines = []
    for i in range(0, len(section), 16):
        chunk = section[i:i + 16]
        lines.append(f"  0x{OFF_WAYPOINTS + i:03x}: {chunk.hex(' ')}")
    return "\n".join(lines)


def set_bits(word: int) -> list[int]:
    return [bit for bit in range(word.bit_length()) if word >> bit & 1]


def decode(section: bytes) -> str:
    out = [f'  tag "WS", u32 version {WP_VERSION}, u16 length {WP_LENGTH}']
    body = section[8:8 + WP_DIFFS * WP_BLOCK]
    for diff in range(WP_DIFFS):
        block = body[diff * WP_BLOCK:(diff + 1) * WP_BLOCK]
        header = int.from_bytes(block[0:2], "little")
        out.append(f"  {DIFF_NAMES[diff]}: header 0x{header:04x}")
        for act in range(5):
            word = int.from_bytes(block[2 + act * 4:6 + act * 4], "little")
            bits = set_bits(word)
            if act == 0:
                detail = ", ".join(f"bit{b} {ACT1_WAYPOINTS[b]}"
                                   for b in bits if b < len(ACT1_WAYPOINTS))
            else:
                detail = ", ".join(f"bit{b}" for b in bits)
            field_off = OFF_WAYPOINTS + 8 + diff * WP_BLOCK + 2 + act * 4
            out.append(f"    {ACT_NAMES[act]:7s} @0x{field_off:03x} "
                       f"0x{word:08x}  set: {detail or '-'}")
        trailer = int.from_bytes(block[22:24], "little")
        out.append(f"    unknown 0x{trailer:04x}")
    out.append(f"  trailer byte @0x{OFF_WP_TRAILER:x}: 0x{section[-1]:02x}")
    return "\n".join(out)


def act1_bit0_set(section: bytes, diff: int) -> bool:
    """Act-I bit0 (Rogue Encampment) of difficulty `diff` (the run55
    control's save-time artifact -- the saturation probe for the note)."""
    block = section[8 + diff * WP_BLOCK:8 + (diff + 1) * WP_BLOCK]
    return bool(int.from_bytes(block[2:6], "little") & 1)


def report(save: Path, seed: Path) -> int:
    section = read_section(save, "save")
    seed_section = read_section(seed, "seed")
    print(f"save      {save}")
    print(f"seed      {seed}")
    print(f"\nwaypoint section ({len(section)} bytes "
          f"@0x{OFF_WAYPOINTS:x}..0x{OFF_WP_TRAILER:x}):")
    print(hexdump(section))
    print("\nper-difficulty bitfields:")
    print(decode(section))
    if section == seed_section:
        print(f"\nverdict: IDENTICAL ({len(section)} bytes "
              f"@0x{OFF_WAYPOINTS:x} match the seed)")
        rc = 0
    else:
        diffs = [i for i in range(len(section)) if section[i] != seed_section[i]]
        print(f"\nverdict: CHANGED ({len(diffs)} byte(s) differ vs the seed)")
        for i in diffs[:32]:
            print(f"  0x{OFF_WAYPOINTS + i:03x}: seed 0x{seed_section[i]:02x}"
                  f" -> save 0x{section[i]:02x}")
        if len(diffs) > 32:
            print(f"  ... and {len(diffs) - 32} more")
        rc = 1
    if all(act1_bit0_set(seed_section, d) for d in range(WP_DIFFS)):
        print("\nnote: the seed baseline already carries act-I bit0 (Rogue\n"
              "  Encampment) set in all three difficulties -- an act-1\n"
              "  activation CANNOT flip this verdict: the game rewrites\n"
              "  bit0 on any in-world act-1 save (RUN3_SESSION run55\n"
              "  control). Compare against a bit0-clear baseline\n"
              "  (build/impl-actexit/seed11-nowp) and judge on bits 1+;\n"
              "  Cold Plains (act-I bit1) is the witnessable milestone.")
    return rc


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("save", type=Path,
                    help=".d2s to check (a run's post-save sandbox copy)")
    ap.add_argument("--seed", type=Path, default=DEFAULT_SEED,
                    help="reference .d2s (default: the seed11 fleet save; "
                         "for act-1 claims use the bit0-clear seed11-nowp "
                         "baseline)")
    args = ap.parse_args(argv)
    try:
        return report(args.save, args.seed)
    except WpError as exc:
        print(f"wp_check: error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
