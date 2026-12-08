#!/usr/bin/env python3
"""run_postmortem.py — automated post-run verifier for the live-input
campaign runs. Ingests a run directory and emits a structured verdict:
parse health, guest rc/elapsed, shots, the waypoint block vs the seed,
and the .d2s stat deltas. Exit 0 always (a report, not a gate); the
JSON block is the machine-readable verdict.

Usage: run_postmortem.py <run-dir> [--seed <seed .d2s>]
"""
import argparse, hashlib, json, struct, sys
from pathlib import Path

WP_OFF, WP_LEN = 0x279, 0x51     # "WS" tag + 3x24B blocks + trailer @0x2C9
ACT1_BITS = ["Rogue Encampment", "Cold Plains", "Stony Field",
             "Dark Wood", "Black Marsh", "Outer Cloister", "Barracks",
             "Catacombs", "Monastery Gate"]

def wp_block(path):
    d = Path(path).read_bytes()
    tag = d[WP_OFF:WP_OFF+2]
    if tag != b"WS":
        raise ValueError(f"{path}: no WS tag at {WP_OFF:#x} (got {tag!r})")
    return d[WP_OFF:WP_OFF+WP_LEN]

def act1_names(block):
    # Normal difficulty block (24B @0x281): u16 header (0x0102), then the
    # act-I u32 at block+2 (file 0x283), LSB-first. The pre-2026-10-14
    # code sliced block[8:10] of an 8-byte window and always read [].
    b = block[2:6]
    bits = int.from_bytes(b, "little")
    return [n for i, n in enumerate(ACT1_BITS) if bits >> i & 1]

def d2s_hdr(path):
    d = Path(path).read_bytes()
    name_end = d.find(b"\x00", 0x14)
    name = d[0x14:name_end].decode("ascii", "replace")
    level = d[0x2B]
    exp = int.from_bytes(d[0xA8:0xAC], "little")
    return {"name": name, "level": level, "exp": exp}

def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--seed", type=Path,
                    default=Path("build/impl-actexit/seed11/files/"
                                 "Diablo II/Save/FleetHero.d2s"))
    a = ap.parse_args(argv)
    run = a.run_dir
    out = {"run": run.name}
    man = json.loads((run / "manifest.json").read_text())
    out["rc"] = man.get("returncode")
    out["elapsed_s"] = man.get("elapsed")
    err = (run / "stderr.txt")
    parse_fails = 0
    if err.exists():
        parse_fails = sum("cannot parse" in l or "FAIL input" in l
                          for l in err.read_text().splitlines())
    out["parse_failures"] = parse_fails
    shots = sorted((run / "shots").glob("*.ppm")) if (run / "shots").exists() else []
    out["shots"] = len(shots)
    seed_wp = wp_block(a.seed)
    save = run / "sandbox" / "Diablo II" / "Save" / "FleetHero.d2s"
    if save.exists():
        run_wp = wp_block(save)
        changed = seed_wp != run_wp
        seed_sat = bool(int.from_bytes(seed_wp[10:14], "little") & 1)
        out["waypoint"] = {"verdict": "CHANGED" if changed else "IDENTICAL",
                           "act1_set": act1_names(run_wp[8:8+24]),
                           "seed_act1_set": act1_names(seed_wp[8:8+24]),
                           # act-I bit0 is rewritten by ANY in-world act-1
                           # save (the run55 control): when set in the seed,
                           # an IDENTICAL verdict cannot witness an act-1
                           # claim; judge on bits 1+ (Cold Plains = bit1).
                           "seed_act1_saturated": seed_sat}
        hs, hr = d2s_hdr(a.seed), d2s_hdr(save)
        out["hero"] = {"seed": hs, "run": hr,
                       "exp_delta": hr["exp"] - hs["exp"]}
    out["verdict"] = ("WAYPOINT" if out.get("waypoint", {}).get("verdict")
                      == "CHANGED" else
                      f"NEGATIVE (parse_failures={parse_fails})")
    print(json.dumps(out, indent=1))
    print(f"VERDICT: {out['verdict']}")
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
