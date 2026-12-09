#!/usr/bin/env python3
"""Decode-only PyGhidra recovery for incomplete 1.14d switch jump tables."""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp"))
import pcodelift as pl  # noqa: E402
import recover_boot_targets as rbt  # noqa: E402


def parse_seeds(path: Path) -> dict[str, list[int]]:
    """Load {"jumptables": {"0x...": [addr, ...]}} JSONL lines."""
    jumptables: dict[str, list[int]] = {}
    for lineno, raw in enumerate(path.read_text().splitlines(), 1):
        line = raw.strip()
        if not line:
            continue
        doc = json.loads(line)
        jts = doc.get("jumptables", {})
        if not isinstance(jts, dict):
            raise ValueError(f"{path}:{lineno}: jumptables must be an object")
        for pc, targets in jts.items():
            if not isinstance(targets, list) or not targets:
                raise ValueError(f"{path}:{lineno}: invalid target list for {pc}")
            jumptables[pc] = [rbt.parse_va(t) for t in targets]
    if not jumptables:
        raise ValueError(f"{path}: no jump tables found")
    return jumptables


def run_ghidra(exe: Path, script: Path, req_path: Path, owned_path: Path,
               out_path: Path, log_path: Path) -> str:
    env = dict(os.environ)
    env.setdefault("GHIDRA_INSTALL_DIR",
                   str(rbt.GHIDRA_HOME / "ghidra_12.1.4_PUBLIC"))
    env.setdefault("JAVA_HOME", str(rbt.GHIDRA_HOME / "jdk"))
    venv = Path(env.get("GHIDRA_VENV", rbt.GHIDRA_HOME / "venv"))
    env["PATH"] = f"{venv}/bin:{env['JAVA_HOME']}/bin:/usr/bin:/bin"
    env["ANONYMIZED_TELEMETRY"] = "False"
    env["_JAVA_OPTIONS"] = env.get("_JAVA_OPTIONS", "") + " -Xmx4g"
    # Ghidra ProjectLocator rejects path elements starting with '.' (such as
    # .t3 in worktree paths), so its transient project lives in /tmp and is
    # deleted immediately after pyghidra exits.
    proj = Path(tempfile.mkdtemp(prefix="d2r-jt-", dir="/tmp"))
    try:
        cmd = [str(venv / "bin/pyghidra"), "--skip-analysis",
               "--project-path", str(proj), "--project-name", "d2r",
               "--verbose", str(exe), str(script), str(req_path),
               str(owned_path), str(out_path)]
        with open(log_path, "w") as log:
            rc = subprocess.run(cmd, env=env, stdout=log,
                                stderr=subprocess.STDOUT).returncode
    finally:
        shutil.rmtree(proj, ignore_errors=True)
    text = Path(log_path).read_text(errors="replace")
    ok = [ln for ln in text.splitlines() if "d2r-gaps: [OK]" in ln]
    if rc != 0 or not ok or not Path(out_path).exists():
        raise SystemExit(f"ghidra decode failed (rc {rc}); see {log_path}")
    return ok[-1].split("d2r-gaps: ", 1)[1]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--ghidra-dir", type=Path,
                    default=ROOT / "build/w94-100pct/lift/ghidra")
    ap.add_argument("--exe", type=Path,
                    default=ROOT / "priv/game/1.14d/Game.exe")
    ap.add_argument("--seeds", type=Path,
                    default=ROOT / "metadata/indirect/world-target-seeds-114d.jsonl")
    ap.add_argument("--out", type=Path,
                    default=ROOT / "build/bnet/lift/world_114d_gaps_v2.jsonl")
    a = ap.parse_args(argv)

    base = a.ghidra_dir.resolve()
    exe = a.exe.resolve()
    seeds_path = a.seeds.resolve()
    final = a.out.resolve()
    if not final.is_relative_to((ROOT / "build").resolve()):
        raise SystemExit(f"refusing --out outside build/: {final}")

    meta = json.loads((base / "meta.json").read_text())
    module = pl.load_module(str(base / "pcode.jsonl"),
                            [str(base / "game114d_gaps.jsonl")])
    insn = {}
    for e, f in module.functions.items():
        for o in f["ops"]:
            insn.setdefault(o["pc"], (o["next"], e))
    lo = min(s["start"] for s in meta["sections"] if s.get("execute"))
    hi = max(s["end"] for s in meta["sections"] if s.get("execute"))

    jumptables = parse_seeds(seeds_path)
    all_targets = sorted({t for ts in jumptables.values() for t in ts})
    seeds = [t for t in all_targets if t not in insn]
    alt_seeds = [t for t in all_targets if t in insn]
    entries = sorted(set(module.functions) |
                     {f["entry"] for f in meta["functions"] if f.get("is_thunk")})

    outdir = final.parent / "tmp"
    outdir.mkdir(parents=True, exist_ok=True)
    try:
        script = outdir / "decode_gaps.py"
        script.write_text(rbt.GAPS_SCRIPT)

        records, problems = [], []
        if seeds:
            req = {"seeds": seeds, "entries": entries, "owned_lo": lo,
                   "max_insns": 4096}
            rp = outdir / "request.json"
            op_ = outdir / "owned.bin"
            jp = outdir / "decoded.jsonl"
            rp.write_text(json.dumps(req))
            op_.write_bytes(rbt._owned_map(insn, lo, hi))
            print("ghidra:", run_ghidra(exe, script, rp, op_, jp,
                                        final.parent / "decode.log"))
            for line in jp.read_text().splitlines():
                doc = json.loads(line)
                if "gap_problems" in doc:
                    problems.extend(doc["gap_problems"])
                else:
                    records.append(doc)

        tmp = final.with_suffix(".tmp")
        with tmp.open("w") as fh:
            fh.write(json.dumps({"jumptables": jumptables,
                                 "alt_seeds": alt_seeds}) + "\n")
            for r in sorted(records, key=lambda x: x["entry"]):
                fh.write(json.dumps(r) + "\n")
        os.replace(tmp, final)
        print(f"world_114d_gaps_v2: {len(records)} records, "
              f"{sum(len({o['pc'] for o in r['ops']}) for r in records)} instructions, "
              f"{sum(len(r['ops']) for r in records)} ops, {len(alt_seeds)} alt_seeds, "
              f"{len(problems)} problems -> {final}")
        if problems:
            print("gap_problems:", problems, file=sys.stderr)
            return 1
    finally:
        shutil.rmtree(outdir, ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
