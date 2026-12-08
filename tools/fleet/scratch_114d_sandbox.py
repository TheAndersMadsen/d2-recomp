#!/usr/bin/env python3
"""scratch_114d_sandbox.py — REPOINT_114D_PLAN phase-0 step 2.

Build build/scratch-114d/: a 1.14d sandbox COPY assembled from the 1.14b
template sandbox (reflink — the template is never mutated) plus the
PROVEN 1.14d patch layer, and stage the 1.14d Game.exe candidate as the
boot image. See docs/fleet/REPOINT_114D_PLAN.md.

The proven patch layer = the G1 fresh re-extraction archive
(priv/game/1.14d/reextract-2026-10-15/patch_d2.mpq) with the G2 healed
members (priv/game/1.14d/delta-2026-10-15/decoded/) overlaid, rebuilt
through tools/mpq.build_mpq — the same writer tools/intake.py used for
the fresh archive itself. The BYTES are proven (G1 full payloads + G2
delta decode, 112/112 pair validation); the CONTAINER is ours (stored
single-unit members) and is NOT a retail artifact (G3 stays open).

Verification is per-member against the G2 report's per-target sha256
pins: every name-reachable member must match its pin, EXCEPT exactly the
healed set, which must match the decoded/ files. Exit 0 only if every
check passes; the sandbox is still built (with verdicts in the manifest)
when --keep-going is passed, but the exit code tells the truth.

READ-ONLY inputs: the template sandbox tree, priv/game/1.14d/,
reextract-2026-10-15/, delta-2026-10-15/. WRITES: only under --out.

Usage:
  python3 tools/fleet/scratch_114d_sandbox.py [--out build/scratch-114d]
      [--template build/impl-walkfix/run1/sandbox/entry]
      [--force] [--keep-going]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import mpq  # noqa: E402

IMAGE_114D = ROOT / "priv/game/1.14d/Game.exe"
IMAGE_114D_SHA256 = ("631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150"
                     "f1a79982589adaaf")
FRESH_MPQ = ROOT / "priv/game/1.14d/reextract-2026-10-15/patch_d2.mpq"
G2_REPORT = ROOT / "priv/game/1.14d/delta-2026-10-15/G2_DELTA_REPORT.json"
DECODED_DIR = ROOT / "priv/game/1.14d/delta-2026-10-15/decoded"
TEMPLATE = ROOT / "build/impl-walkfix/run1/sandbox/entry"
TEMPLATE_PATCH_SHA256 = ("81470b762c497a8fcaf9a09990c0e869a4175395ef1fae"
                         "13bd85cfec7b688ddc")  # the 1.14b layer we replace


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def mpq_name(p: str) -> str:
    """Archive-side canonical name (backslashes)."""
    return p.replace("/", "\\")


def fs_name(name: str) -> str:
    """Filesystem-side path under decoded/ (forward slashes, lowercase
    compare key)."""
    return name.replace("\\", "/")


def fail(msg: str) -> None:
    print(f"scratch_114d: FAIL {msg}", file=sys.stderr)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", default=str(ROOT / "build/scratch-114d"))
    ap.add_argument("--template", default=str(TEMPLATE))
    ap.add_argument("--force", action="store_true",
                    help="replace an existing --out directory")
    ap.add_argument("--keep-going", action="store_true",
                    help="build the sandbox even if a check failed")
    args = ap.parse_args(argv)

    out = Path(args.out)
    template = Path(args.template)
    checks: list[dict] = []

    def check(name: str, ok: bool, detail: str = "") -> bool:
        checks.append({"check": name, "ok": bool(ok), "detail": detail})
        if not ok:
            fail(f"{name}: {detail}")
        return bool(ok)

    # ---- input pins ------------------------------------------------------
    ok = True
    ok &= check("image_114d_sha256",
                IMAGE_114D.is_file() and
                sha256_file(IMAGE_114D) == IMAGE_114D_SHA256,
                f"{IMAGE_114D}")
    tmpl_patch = template / "Diablo II/patch_d2.mpq"
    ok &= check("template_exists", template.is_dir() and
                tmpl_patch.is_file(), str(template))
    if tmpl_patch.is_file():
        ok &= check("template_patch_is_114b",
                    sha256_file(tmpl_patch) == TEMPLATE_PATCH_SHA256,
                    "template patch must be the known 1.14b layer "
                    f"{TEMPLATE_PATCH_SHA256[:12]}…")
    ok &= check("g2_report_present", G2_REPORT.is_file(), str(G2_REPORT))
    ok &= check("fresh_mpq_present", FRESH_MPQ.is_file(), str(FRESH_MPQ))
    report = None
    if G2_REPORT.is_file():
        report = json.loads(G2_REPORT.read_text())
        ok &= check("g2_report_clean",
                    report.get("summary", {}).get("targets") == 1232 and
                    report.get("stats", {}).get("unresolved") == 0 and
                    report.get("stats", {}).get("delta_failed") == 0,
                    json.dumps(report.get("summary", {})) + " " +
                    json.dumps(report.get("stats", {})))
    if not ok and not args.keep_going:
        return 2

    # ---- assemble the proven layer ---------------------------------------
    fresh_bytes = FRESH_MPQ.read_bytes()
    arch = mpq.MpqArchive(fresh_bytes)
    named = {}
    for disp, block in arch.files():
        if disp.startswith("block "):
            continue  # unnamed/shadow blocks are not hash-reachable
        named[disp] = arch.read(disp)

    # healed set: report pins that differ from the fresh archive, and the
    # decoded/ file that carries the expected bytes
    decoded = {}
    for p in sorted(DECODED_DIR.rglob("*")):
        if p.is_file():
            key = p.relative_to(DECODED_DIR).as_posix().lower()
            decoded[key] = p.read_bytes()
    healed = {}
    for name, rec in report["targets"].items():
        if name in named and \
                hashlib.sha256(named[name]).hexdigest() != rec["sha256"]:
            key = fs_name(name).lower()
            if key not in decoded:
                fail(f"member {name} differs from its G2 pin but no "
                     "decoded/ overlay exists")
                ok = False
            else:
                healed[name] = decoded[key]
    ok &= check("healed_set_matches_decoded",
                len(healed) == len(decoded),
                f"{len(healed)} healed members vs {len(decoded)} decoded "
                f"files ({', '.join(sorted(healed))})")

    members = dict(named)
    members.update(healed)
    blob = mpq.build_mpq(sorted(members.items()))
    layer_sha = hashlib.sha256(blob).hexdigest()

    # ---- verify the assembled layer --------------------------------------
    v_arch = mpq.MpqArchive(blob)
    v_named = {disp: v_arch.read(disp) for disp, b in v_arch.files()
               if not disp.startswith("block ")}
    ok &= check("assembled_member_count",
                len(v_named) == len(members),
                f"{len(v_named)} vs {len(members)}")
    bad = []
    for name, rec in report["targets"].items():
        if name not in v_named:
            continue  # loose target (not an MPQ member)
        want = healed.get(name)
        if want is None:
            want_bytes_ok = (hashlib.sha256(v_named[name]).hexdigest()
                             == rec["sha256"])
        else:
            want_bytes_ok = v_named[name] == want
        if not want_bytes_ok:
            bad.append(name)
    ok &= check("assembled_members_match_g2_pins", not bad,
                f"{len(bad)} mismatches: {bad[:5]}")

    if not ok and not args.keep_going:
        return 2

    # ---- the sandbox COPY -------------------------------------------------
    if out.exists():
        if not args.force:
            fail(f"--out exists: {out} (pass --force)")
            return 2
        shutil.rmtree(out)
    out.mkdir(parents=True)
    subprocess.run(["cp", "--reflink=always", "-a", str(template),
                    str(out / "sandbox")], check=True)
    # the template files carry read-only priv modes; only OUR copy is
    # relaxed (the template itself is never touched)
    subprocess.run(["chmod", "-R", "u+w", str(out / "sandbox")], check=True)
    sbx = out / "sandbox/Diablo II"
    (out / "patch_d2_114d_proven.mpq").write_bytes(blob)
    (sbx / "patch_d2.mpq").write_bytes(blob)
    for dest in (out / "Game.exe", sbx / "Game.exe"):
        subprocess.run(["cp", "--reflink=always", str(IMAGE_114D),
                        str(dest)], check=True)

    # ---- manifest ---------------------------------------------------------
    mpqs = {p.name: {"size": p.stat().st_size,
                     "sha256": sha256_file(p)}
            for p in sorted(sbx.glob("*.mpq"))}
    manifest = {
        "what": "1.14d preparation sandbox (REPOINT_114D_PLAN phase 0)",
        "created_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ",
                                     time.gmtime()),
        "template": str(template),
        "image": {"path": str(IMAGE_114D),
                  "sha256": sha256_file(out / "Game.exe")},
        "patch_layer": {
            "assembled_sha256": layer_sha,
            "assembled_size": len(blob),
            "base_archive": str(FRESH_MPQ),
            "writer": "tools/mpq.build_mpq (stored single-unit; NOT a "
                      "retail artifact — G3 open)",
            "healed_members": sorted(healed),
            "member_count": len(members),
        },
        "sandbox_mpqs": mpqs,
        "checks": checks,
        "all_checks_passed": bool(ok),
    }
    (out / "BUILD_MANIFEST.json").write_text(
        json.dumps(manifest, indent=2) + "\n")

    print(f"scratch_114d: image   {manifest['image']['sha256'][:16]}… "
          f"({IMAGE_114D.stat().st_size} B)")
    print(f"scratch_114d: layer   {layer_sha[:16]}… ({len(blob)} B, "
          f"{len(members)} members, {len(healed)} healed)")
    print(f"scratch_114d: sandbox {out}/sandbox (+ staged Game.exe); "
          f"checks {'PASS' if ok else 'FAIL'}")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
