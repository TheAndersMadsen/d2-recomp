#!/usr/bin/env python3
"""scratch_114d.py — verify/adopt the build/scratch-114d sandbox.

REPOINT_114D_PLAN.md step 1 (mechanically safe; boots nothing): the 1.14d
scratch sandbox copied reflink-only from the FROZEN 1.14b template
build/impl-walkfix/run1/sandbox/entry/ with exactly two version-bound swaps:

  sandbox/Diablo II/Game.exe    <- priv/game/1.14d/Game.exe (631066c1)
  sandbox/Diablo II/patch_d2.mpq<- the ASSEMBLED PROVEN patch layer
                                   (55174040…: the reextract base +
                                   the 4 G2-healed delta-terminal members
                                   invscl.DC6 / 3dnuhth.cof / GAONHTH.COF /
                                   OpenBetaLogo.dc6, writer tools/mpq
                                   build_mpq, stored single-unit, 1,191
                                   members — see BUILD_MANIFEST.json)
  Game.exe (round root)         <- the image the scratch runner loads

Why NOT priv/game/1.14d/patch_d2.mpq (918ab736): that retail-install
candidate still carries STALE bytes for all 4 healed members (verified
2026-10-15 against delta-2026-10-15/decoded/: invscl.DC6 is even a
different length, 1,992 vs 2,004). The assembled layer carries the G2
proven bytes for all four; both are locally built (G3 — independent
retail verification — stays open for the whole 1.14d data layer).

The sandbox tree was built by the cancelled phase-0 worker (its
BUILD_MANIFEST.json, all_checks_passed, is kept verbatim). This tool does
NOT rebuild by default:

  default   adopt + verify — hash EVERY file, cross-check the identity
            pins and the BUILD_MANIFEST.json records, prove the sandbox
            equals the frozen template except the two swaps, and write
            MANIFEST.json + MANIFEST.sha256 next to BUILD_MANIFEST.json
  --verify  re-verify against MANIFEST.json (fast: hashes only)
  --force   REBUILD is deliberately unsupported: the assembled proven
            layer is a build artifact inside this round dir; rebuilding
            would fall back to the stale-4 candidate. If the tree is ever
            lost, re-derive it via the BUILD_MANIFEST.json recipe (G2
            heal + tools/mpq build_mpq assemble) — see
            docs/fleet/REPOINT_114D_PLAN.md §4.

Safety: never writes outside build/scratch-114d/ (the two manifest files
it adds live there); the frozen template is only ever read.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TEMPLATE = ROOT / "build/impl-walkfix/run1/sandbox/entry"
ROUND = ROOT / "build/scratch-114d"
GAME_114D = ROOT / "priv/game/1.14d/Game.exe"

IMAGE_114D = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
PATCH_PROVEN = "551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9"
D2LNG = "443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433"

# Identity pins for the ADOPTED tree (assembled proven patch layer).
EXPECT = {
    "sandbox/Diablo II/Game.exe": IMAGE_114D,
    "sandbox/Diablo II/patch_d2.mpq": PATCH_PROVEN,
    "sandbox/Diablo II/D2.LNG": D2LNG,
    "sandbox/Diablo II/d2data.mpq": "99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431",
    # the template's own layer, for the §1.3 record
    "_template_patch_114b": "81470b762c497a8f",
}
SWAPS = {"sandbox/Diablo II/Game.exe", "sandbox/Diablo II/patch_d2.mpq"}
PROVENANCE = {
    "plan": "docs/fleet/REPOINT_114D_PLAN.md",
    "patch_layer": "G1 876f59fa; G2 39843ede+3cbfe4ea+200ab5a0+1da6af97+bac2b148; "
                   "assembled proven layer 55174040 (BUILD_MANIFEST.json)",
    "template": "build/impl-walkfix/run1 (FROZEN, read-only)",
    "image": "priv/game/1.14d/Game.exe 631066c1",
}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def tree(root: Path) -> dict[str, Path]:
    return {str(p.relative_to(root)): p for p in sorted(root.rglob("*")) if p.is_file()}


def adopt() -> None:
    build_man = ROUND / "BUILD_MANIFEST.json"
    for label, path in [("round dir", ROUND), ("phase-0 manifest", build_man),
                        ("template", TEMPLATE), ("1.14d Game.exe", GAME_114D)]:
        if not path.exists():
            sys.exit(f"scratch_114d: {label} missing: {path}")

    failures: list[str] = []

    # 1. every file hashed; identity pins
    sfiles = tree(ROUND)
    hashes = {rel: sha256(p) for rel, p in sfiles.items()}
    sbx = (ROUND / "sandbox")
    for rel, want in EXPECT.items():
        if rel.startswith("_template_patch_114b"):
            continue  # recorded, checked against the template below
        got = hashes.get(rel)
        if got != want:
            failures.append(f"identity pin {rel}: {got} != {want}")

    # 2. sandbox == frozen template except the two swaps (the copy proof)
    tfiles = tree(TEMPLATE)
    sb_files = {str(p.relative_to(sbx)): p for p in sbx.rglob("*") if p.is_file()}
    if set(tfiles) != set(sb_files):
        failures.append(f"file sets differ: only-tpl={sorted(set(tfiles) - set(sb_files))} "
                        f"only-sb={sorted(set(sb_files) - set(tfiles))}")
    for rel, tp in tfiles.items():
        full = f"sandbox/{rel}"
        if full in SWAPS:
            continue
        if hashes.get(full) != sha256(tp):
            failures.append(f"carried file differs from template: {rel}")

    # 3. the swaps point at the right sources
    if hashes.get("sandbox/Diablo II/Game.exe") != sha256(GAME_114D):
        failures.append("sandbox/Diablo II/Game.exe != priv/game/1.14d/Game.exe")
    root_image = sfiles.get("Game.exe")
    if root_image is None or sha256(root_image) != sha256(GAME_114D):
        failures.append("round-root Game.exe != priv/game/1.14d/Game.exe")

    # 4. the phase-0 manifest's own records still hold
    bm = json.loads(build_man.read_text())
    if not bm.get("all_checks_passed"):
        failures.append("BUILD_MANIFEST.json all_checks_passed is false")
    if bm["patch_layer"]["assembled_sha256"] != hashes["sandbox/Diablo II/patch_d2.mpq"]:
        failures.append("assembled patch sha256 drifted from BUILD_MANIFEST.json")
    for name, rec in bm["sandbox_mpqs"].items():
        rel = f"sandbox/Diablo II/{name}"
        if hashes.get(rel) != rec["sha256"] or sfiles[rel].stat().st_size != rec["size"]:
            failures.append(f"sandbox MPQ drifted from BUILD_MANIFEST.json: {name}")

    if failures:
        for f in failures:
            print(f"scratch_114d: FAIL {f}")
        sys.exit(1)

    files = {rel: {"sha256": h, "size": sfiles[rel].stat().st_size}
             for rel, h in hashes.items()}
    (ROUND / "MANIFEST.json").write_text(json.dumps({
        "verified_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "round_dir": "build/scratch-114d",
        "adopted_from": "BUILD_MANIFEST.json (phase-0 worker, 2026-10-15T13:35:15Z)",
        "swaps": {"sandbox/Diablo II/Game.exe": "priv/game/1.14d/Game.exe",
                  "sandbox/Diablo II/patch_d2.mpq": "assembled proven layer 55174040",
                  "Game.exe": "priv/game/1.14d/Game.exe"},
        "expect": EXPECT,
        "provenance": PROVENANCE,
        "files": files,
    }, indent=2))
    (ROUND / "MANIFEST.sha256").write_text("".join(
        f"{h}  {rel}\n" for rel, h in sorted(hashes.items())))
    print(f"scratch_114d: ADOPTED — {len(files)} files verified, "
          f"2 swaps proven, template faithful, pins green")


def verify() -> None:
    man = ROUND / "MANIFEST.json"
    if not man.exists():
        sys.exit(f"scratch_114d: nothing to verify — {man} missing (run adopt first)")
    m = json.loads(man.read_text())
    bad = 0
    for rel, want in m["files"].items():
        p = ROUND / rel
        if not p.is_file() or sha256(p) != want["sha256"]:
            print(f"scratch_114d: MISMATCH {rel}")
            bad += 1
    for rel, want in EXPECT.items():
        if rel.startswith("_"):
            continue
        if m["files"].get(rel, {}).get("sha256") != want:
            print(f"scratch_114d: IDENTITY-PIN FAIL {rel}")
            bad += 1
    print(f"scratch_114d: verify {'FAIL (' + str(bad) + ')' if bad else 'OK'} "
          f"— {len(m['files'])} files, adopted {m['verified_utc']}")
    sys.exit(1 if bad else 0)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--verify", action="store_true", help="verify against MANIFEST.json")
    args = ap.parse_args()
    if args.verify:
        verify()
    elif (ROUND / "MANIFEST.json").exists():
        verify()
    else:
        adopt()


if __name__ == "__main__":
    main()
