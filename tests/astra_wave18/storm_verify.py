#!/usr/bin/env python3
"""storm_verify.py — independent wave-18 re-verification of the terminal
w16-storm scratch-overlap repair, using its exact retained bounded
archive-member comparison (docs/fleet/STORM_INTEGRATION_VERIFICATION.md).

Everything is written under build/w18-storm-check/<run>/:

  1. pins the retained binary inputs by SHA-256 (original 1.14b Game.exe,
     prebuilt lifted libgame114b.a, installer-patch_d2.mpq) and copies the
     first candidate matching the pinned hash from the retained
     w16-storm freeze;
  2. freezes the live sources the harness build reads
     (platform/host/storm_harness.c, tools/recomp/run_storm.py,
     tools/recomp/run_boot.py, tests/storm_harness_test.py,
     runtime/src, runtime/include) and hashes every frozen file;
  3. runs the retained asset-free scratch/worker regression
     (tests/storm_harness_test.py) with CC=gcc, then CC=clang — strictly
     sequential, one nice-10 compiler at a time;
  4. runs the retained one-member archive comparison exactly as documented:
     `--archive patch_d2.mpq:5000:2 --file data\\local\\lng\\eng\\patchstring.tbl
     --no-tables --timeout 15` once per compiler;
  5. hashes the native member dump and checks size/CRC32/SHA-256 against
     the retained w16-storm record;
  6. re-hashes the live sources (drift introduced during the run) and
     compares the live tree against the retained w16-storm
     final-manifest.json;
  7. writes manifest.json, drift.json, live-vs-w16.json and
     verification-summary.json, and prints a human summary.

Exit 0 only if every check passed. This is one archive member, not
corpus, table-loader, gameplay, multiplayer, Apple or determinism
coverage. Python stdlib only.
"""
from __future__ import annotations

import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
W16 = ROOT / "build/w16-storm/verify-b1mbyghj"
OUT_ROOT = ROOT / "build/w18-storm-check"

# Values recorded by w16-storm in docs/reversing/STORM_HARNESS.md and
# docs/fleet/status/w16-storm.md.
PINNED_INPUTS = {
    "image": ("0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178",
              (W16 / "Game.exe", ROOT / "priv/game/1.14b/PC/Game.exe")),
    "lib": ("aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d",
            (W16 / "libgame114b.a", ROOT / "build/game/libgame114b.a")),
    "archive": ("81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc",
                (W16 / "data/patch_d2.mpq",
                 ROOT / "build/drlg-harness/installer-patch_d2.mpq")),
}
MEMBER = {
    "name": r"data\local\lng\eng\patchstring.tbl",
    "size": 53008,
    "crc32": "ae637d6b",
    "sha256": "9a7fe7625d9a63dea3786a69d0059aa67d76831d1618ff2cd842462a72412d49",
}
FREEZE_FILES = (
    "platform/host/storm_harness.c",
    "tools/recomp/run_storm.py",
    "tools/recomp/run_boot.py",
    "tests/storm_harness_test.py",
)
FREEZE_DIRS = ("runtime/src", "runtime/include")
COMPILERS = ("gcc", "clang")


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run(cmd: list[str], env: dict, timeout: int) -> dict:
    p = subprocess.run(cmd, env=env, cwd=str(ROOT), capture_output=True,
                       text=True, timeout=timeout)
    return {"argv": cmd, "rc": p.returncode,
            "stdout_tail": p.stdout[-4000:], "stderr_tail": p.stderr[-4000:]}


def freeze(out: Path) -> tuple[dict, dict]:
    """Copy live sources into <out>/src and hash them. Returns
    (manifest entries, {relpath: sha256})."""
    src = out / "src"
    entries: dict[str, str] = {}
    for rel in FREEZE_FILES:
        dst = src / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / rel, dst)
        entries[rel] = sha256(dst)
    for d in FREEZE_DIRS:
        for p in sorted((ROOT / d).rglob("*")):
            if p.is_dir():
                continue
            if "__pycache__" in p.parts or p.suffix == ".pyc":
                continue
            rel = p.relative_to(ROOT).as_posix()
            dst = src / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, dst)
            entries[rel] = sha256(dst)
    return entries, {"frozen": entries}


def pin_inputs(out: Path) -> dict:
    """Copy each pinned input from the first candidate matching the
    recorded hash. Raises if none matches (retained inputs drifted)."""
    inputs = out / "inputs"
    (inputs / "data").mkdir(parents=True, exist_ok=True)
    chosen = {}
    for name, (want, candidates) in PINNED_INPUTS.items():
        picked = None
        for cand in candidates:
            if cand.is_file() and sha256(cand) == want:
                picked = cand
                break
        if picked is None:
            raise SystemExit(
                f"storm_verify: no {name} candidate matches the retained "
                f"sha256 {want}; retained comparison cannot be reproduced")
        dst = inputs / (name if name != "archive" else "data/patch_d2.mpq")
        shutil.copy2(picked, dst)
        chosen[name] = {"sha256": want, "size": dst.stat().st_size,
                        "source": str(picked)}
    return chosen


def worker_regression(frozen: Path, cc: str) -> dict:
    env = os.environ.copy()
    env["CC"] = cc
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    rec = run([sys.executable, str(frozen / "tests/storm_harness_test.py")],
              env, timeout=300)
    # unittest writes "Ran 1 test ... OK" to stderr.
    rec["ok"] = rec["rc"] == 0 and "OK" in rec["stderr_tail"]
    return rec


def harness_run(frozen: Path, inputs: Path, cc: str, run_id: str) -> dict:
    outdir = frozen / "build" / f"harness-{cc}-{run_id}"
    env = os.environ.copy()
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    cmd = ["nice", "-n", "10", sys.executable,
           str(frozen / "tools/recomp/run_storm.py"),
           "--cc", cc, "--jobs", "1",
           "--image", str(inputs / "image"),
           "--lib", str(inputs / "lib"),
           "--data", str(inputs / "data"),
           "--archive", "patch_d2.mpq:5000:2",
           "--file", MEMBER["name"],
           "--no-tables", "--timeout", "15",
           "--out", str(outdir)]
    rec = run(cmd, env, timeout=900)
    report_path = outdir / "report.json"
    rec["out"] = str(outdir)
    rec["report"] = None
    if report_path.is_file():
        rep = json.loads(report_path.read_text())
        rec["report"] = {"status": rep.get("status"), "rc": rep.get("rc"),
                         "seconds": rep.get("seconds"),
                         "warnings": rep.get("build", {}).get("warnings"),
                         "files": rep.get("parsed", {}).get("files"),
                         "filex": rep.get("parsed", {}).get("filex")}
        dump = outdir / "dump" / "file000.bin"
        if dump.is_file():
            raw = dump.read_bytes()
            rec["member"] = {"path": str(dump), "size": len(raw),
                             "crc32": f"{zlib.crc32(raw) & 0xffffffff:08x}",
                             "sha256": hashlib.sha256(raw).hexdigest()}
    f0 = ((rec["report"] or {}).get("files") or [{}])[0]
    rec["ok"] = bool(
        rec["rc"] == 0 and rec["report"] and rec["report"]["status"] == "pass"
        and rec["report"]["warnings"] == []
        and f0.get("match") == "1" and f0.get("storm") == "ok"
        and f0.get("size") == str(MEMBER["size"])
        and f0.get("crc") == MEMBER["crc32"]
        and rec.get("member", {}).get("sha256") == MEMBER["sha256"]
        and rec.get("member", {}).get("size") == MEMBER["size"])
    return rec


def drift_check(out: Path, frozen_manifest: dict) -> dict:
    """Re-hash the live files frozen at step 2; also compare live hashes
    against the retained w16-storm final-manifest.json."""
    live_now = {rel: sha256(ROOT / rel) for rel in frozen_manifest}
    drift = {r: {"frozen": h, "live": live_now[r]}
             for r, h in frozen_manifest.items() if live_now[r] != h}
    (out / "drift.json").write_text(json.dumps(drift, indent=1, sort_keys=True))

    w16_changed, w16_missing = {}, []
    w16_path = W16 / "final-manifest.json"
    if w16_path.is_file():
        w16 = json.loads(w16_path.read_text())
        prefix = "t3code-0a611284/"
        for e in w16:
            src = e.get("source", "")
            rel = src.split(prefix, 1)[1] if prefix in src else None
            if rel is None:
                continue
            if not (ROOT / rel).is_file():
                w16_missing.append(rel)
            elif sha256(ROOT / rel) != e["sha256"]:
                w16_changed[rel] = {"w16": e["sha256"],
                                    "live": live_now.get(rel, sha256(ROOT / rel))}
    (out / "live-vs-w16.json").write_text(json.dumps(
        {"changed": w16_changed, "missing": w16_missing}, indent=1,
        sort_keys=True))
    return {"during_run": drift, "vs_w16_changed": w16_changed,
            "vs_w16_missing": w16_missing}


def main() -> int:
    run_id = time.strftime("%Y%m%dT%H%M%S") + "-" + os.urandom(3).hex()
    out = OUT_ROOT / f"verify-{run_id}"
    out.mkdir(parents=True)
    checks: list[dict] = []

    def check(name: str, ok: bool, detail: str = ""):
        checks.append({"check": name, "ok": bool(ok), "detail": detail})
        print(f"[{'PASS' if ok else 'FAIL'}] {name}"
              + (f" — {detail}" if detail else ""))

    summary: dict = {"run_id": run_id, "out": str(out),
                     "started": time.strftime("%Y-%m-%dT%H:%M:%S"),
                     "python": sys.version.split()[0],
                     "machine": platform.machine(),
                     "pinned_inputs": None, "manifest": None,
                     "runs": {}, "checks": checks, "result": None}

    try:
        pinned = pin_inputs(out)
        summary["pinned_inputs"] = pinned
        check("pinned-inputs-match-retained-hashes", True,
              "; ".join(f"{k}={v['sha256'][:16]}… ({v['size']} B)"
                        for k, v in pinned.items()))
    except SystemExit as exc:
        check("pinned-inputs-match-retained-hashes", False, str(exc))
        summary["result"] = "FAIL"
        (out / "verification-summary.json").write_text(json.dumps(summary, indent=1))
        return 1

    manifest, _ = freeze(out)
    (out / "manifest.json").write_text(
        json.dumps(manifest, indent=1, sort_keys=True))
    summary["manifest"] = {"files": len(manifest),
                           "sha256s": sorted(manifest.values())}
    check("sources-frozen-and-hashed", True, f"{len(manifest)} files")

    frozen = out / "src"
    inputs = out / "inputs"
    for cc in COMPILERS:  # strictly sequential: one nice-10 compiler at a time
        rec = worker_regression(frozen, cc)
        summary["runs"][f"worker-{cc}"] = rec
        check(f"worker-regression-{cc}", rec["ok"],
              f"rc={rec['rc']} stderr_tail={rec['stderr_tail'].strip().splitlines()[-3:]!r}")

    for cc in COMPILERS:
        rec = harness_run(frozen, inputs, cc, run_id)
        brief = {k: rec.get(k) for k in ("rc", "ok", "member")}
        brief["report"] = rec.get("report")
        brief["stdout_tail"] = rec["stdout_tail"]
        summary["runs"][f"harness-{cc}"] = brief
        m = rec.get("member", {})
        check(f"archive-member-comparison-{cc}", rec["ok"],
              "status={} member size={} crc={} sha256={}".format(
                (rec.get("report") or {}).get("status"), m.get("size"),
                m.get("crc32"), (m.get("sha256") or "")[:16] + "…"))

    drift = drift_check(out, manifest)
    summary["drift"] = {k: v for k, v in drift.items()}
    check("no-live-drift-during-run", not drift["during_run"],
          f"{len(drift['during_run'])} files changed")
    check("w16-storm-drift-recorded", True,
          f"{len(drift['vs_w16_changed'])} live files differ from the "
          f"w16-storm final manifest, {len(drift['vs_w16_missing'])} missing")

    ok = all(c["ok"] for c in checks)
    summary["result"] = "PASS" if ok else "FAIL"
    summary["finished"] = time.strftime("%Y-%m-%dT%H:%M:%S")
    (out / "verification-summary.json").write_text(
        json.dumps(summary, indent=1))
    print(f"storm_verify: {summary['result']} — evidence in {out}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
