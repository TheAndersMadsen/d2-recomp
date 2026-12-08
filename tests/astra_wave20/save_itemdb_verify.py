"""Reproducible private frozen runner for the w17 save itemdb module
(w20-save-integration-check).

Packages the exact verified verification shellblock from
docs/reversing/D2S_ITEMDB.md as a driver: it freezes the current
d2s/d2s_itemdb sources and headers into a unique per-run directory under
build/w20-save-integration-check/ BEFORE running anything, so concurrent
fleet agents can keep editing runtime/ without changing what is tested.
One compiler per invocation (nice -n 10); pass --cc clang for the second
lane as a separate run. Real expanded compiler commands, binary SHA256s,
test transcripts and input hashes are recorded in the run directory.

Lanes and the published contract (docs/reversing/D2S_ITEMDB.md, baseline
revised to the stable policy publication by w20-save-strict, 2026-10-07):

    unit         d2s_itemdb.c + its test              119 checks, 0 failures
    integration  + -DD2R_D2S_ITEMDB_INTEGRATION
                 + d2s.c (authored ItemStatCost)      139 checks, 0 failures
    sanitize     integration under ASan+UBSan         139 checks, 0 failures
    baseline     d2s_test.c + d2s.c (standalone)      199 checks, 0 failures

Baseline revision history: the w17 publication pinned 113 inherited
checks; w20-save-strict then promoted the additive d2r_d2s_parse_ex /
D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS policy and declared it stable with
199 = 113 inherited + 86 policy checks (gcc/clang plain + sanitized,
evidence build/w20-save-strict/run-j6npocl0/). The baseline lane therefore
asserts the published 199 and exercises the policy API through its stable
suite; no policy code is duplicated here. The itemdb lanes are unchanged
(w20-table-compat: 119 standalone / 139 integration preserved).

Any other count or a nonzero exit fails the run. Only stable published API
surfaces (runtime/include/d2r/d2s_itemdb.h + d2s.h as frozen at run start)
are exercised.

Drift policy: frozen inputs are re-hashed after the run and MUST be
unchanged ("Frozen source drift: 0"), or the run fails (exit 1). The live
runtime/ tree is re-hashed too; a change there is reported ("live tree
drift") but does not invalidate the frozen evidence — it means the frozen
hashes in the run's inputs.json no longer describe the shared tree.

Writes nothing outside its run directory. No runtime/, Makefile or user-save
changes; tests use authored fixtures only. No boot/gameplay claim.

Usage:
    python3 tests/astra_wave20/save_itemdb_verify.py               # gcc lane
    python3 tests/astra_wave20/save_itemdb_verify.py --cc clang    # clang lane
    python3 tests/astra_wave20/save_itemdb_verify.py --out DIR     # explicit dir

Python stdlib only.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

FROZEN_HEADERS = ("d2s.h", "d2s_itemdb.h")
FROZEN_SOURCES = ("d2s.c", "d2s_test.c", "d2s_itemdb.c", "d2s_itemdb_test.c")

# Lane -> (extra flags, compile units, expected test label, expected checks).
BASE_FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror"]
SAN_FLAGS = ["-O1", "-g", "-fno-omit-frame-pointer", "-fsanitize=address,undefined"]
LANES = (
    ("unit", [], ("d2s_itemdb.c", "d2s_itemdb_test.c"),
     "d2s_itemdb_test", 119),
    ("integration", ["-DD2R_D2S_ITEMDB_INTEGRATION"],
     ("d2s_itemdb.c", "d2s_itemdb_test.c", "d2s.c"), "d2s_itemdb_test", 139),
    ("sanitize", ["-DD2R_D2S_ITEMDB_INTEGRATION"] + SAN_FLAGS,
     ("d2s_itemdb.c", "d2s_itemdb_test.c", "d2s.c"), "d2s_itemdb_test", 139),
    ("baseline", [], ("d2s.c", "d2s_test.c"), "d2s_test", 199),
)

RUN_RE = re.compile(r"^(\S+): (\d+) checks, (\d+) failures$")
RUN_ENV = {"ASAN_OPTIONS": "detect_leaks=1", "UBSAN_OPTIONS": "halt_on_error=1"}


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def shell(cmd: list[str]) -> str:
    return " ".join(shlex.quote(c) for c in cmd)


class Runner:
    def __init__(self, cc: str, out: Path):
        self.cc = cc
        self.out = out
        self.lines: list[str] = []
        self.results: list[dict] = []

    def say(self, text: str = "") -> None:
        print(text, flush=True)
        self.lines.append(text)

    def live_inputs(self) -> dict[str, str]:
        spec: dict[str, str] = {}
        for name in FROZEN_HEADERS:
            spec[f"runtime/include/d2r/{name}"] = sha256(REPO / "runtime/include/d2r" / name)
        for name in FROZEN_SOURCES:
            spec[f"runtime/src/{name}"] = sha256(REPO / "runtime/src" / name)
        return spec

    def freeze(self) -> dict[str, str]:
        (self.out / "include/d2r").mkdir(parents=True)
        (self.out / "src").mkdir()
        for name in FROZEN_HEADERS:
            shutil.copyfile(REPO / "runtime/include/d2r" / name,
                            self.out / "include/d2r" / name)
        for name in FROZEN_SOURCES:
            shutil.copyfile(REPO / "runtime/src" / name, self.out / "src" / name)
        rels = [f"src/{n}" for n in FROZEN_SOURCES]
        rels += [f"include/d2r/{n}" for n in FROZEN_HEADERS]
        manifest = {r: sha256(self.out / r) for r in rels}
        (self.out / "inputs.sha256").write_text(
            "".join(f"{h}  {r}\n" for r, h in sorted(manifest.items())))
        (self.out / "inputs.json").write_text(json.dumps({
            "frozen": manifest,
            "live_at_freeze": self.live_inputs(),
            "cc": self.cc,
        }, indent=2) + "\n")
        return manifest

    def drift(self, frozen: dict[str, str]) -> bool:
        bad = False
        self_drift = [r for r, h in frozen.items()
                      if not (self.out / r).exists() or sha256(self.out / r) != h]
        if self_drift:
            bad = True
            self.say("FROZEN SOURCE DRIFT (run dir changed during verification):")
            for r in self_drift:
                self.say(f"  {r}")
        else:
            self.say("Frozen source drift: 0")
        live_now = self.live_inputs()
        moved = {p: (h, live_now.get(p)) for p, h in
                 json.loads((self.out / "inputs.json").read_text())["live_at_freeze"].items()
                 if live_now.get(p) != h}
        if moved:
            self.say("live tree drift (runtime/ changed after freeze; "
                     "frozen evidence stands, hashes above no longer describe the tree):")
            for p, (was, now) in sorted(moved.items()):
                self.say(f"  {p}: {was[:12]} -> {(now or 'gone')[:12]}")
        (self.out / "drift.json").write_text(json.dumps({
            "frozen_drift": self_drift,
            "live_drift": sorted(moved),
        }, indent=2) + "\n")
        return bad

    def lane(self, mode: str, extra: list[str], units: tuple[str, ...],
             label: str, expect: int) -> bool:
        binary = self.out / f"{mode}-{self.cc}"
        if binary.exists():  # single-use, never replace evidence binaries
            self.say(f"REFUSING: {binary} already exists")
            return False
        cmd = ["nice", "-n", "10", self.cc, *BASE_FLAGS, *extra,
               "-I" + str(self.out / "include")]
        cmd += [str(self.out / "src" / u) for u in units]
        cmd += ["-o", str(binary)]
        self.say(f"$ {shell(cmd)}")
        proc = subprocess.run(cmd, cwd=REPO, text=True, capture_output=True)
        if proc.stdout:
            self.say(proc.stdout.rstrip())
        if proc.stderr:
            self.say(proc.stderr.rstrip())
        if proc.returncode != 0:
            self.say(f"BUILD FAILED ({mode}, exit {proc.returncode})")
            return False
        env = dict(os.environ, **RUN_ENV)
        run = subprocess.run([str(binary)], env=env, text=True, capture_output=True)
        if run.stdout:
            self.say(run.stdout.rstrip())
        if run.stderr:
            self.say("stderr: " + run.stderr.rstrip())
        ok = run.returncode == 0
        matches = [RUN_RE.match(l) for l in run.stdout.splitlines()]
        matches = [m for m in matches if m]
        if not matches:
            self.say(f"COUNT FAIL ({mode}): no 'N checks, M failures' line")
            ok = False
        for m in matches:
            name, checks, failures = m.group(1), int(m.group(2)), int(m.group(3))
            if name != label or checks != expect or failures != 0:
                self.say(f"COUNT FAIL ({mode}): got {name} {checks} checks, "
                         f"{failures} failures; want {label} {expect} checks, 0")
                ok = False
        self.results.append({
            "lane": mode, "command": cmd, "exit": run.returncode,
            "binary_sha256": sha256(binary),
            "stdout": run.stdout, "stderr": run.stderr,
        })
        (self.out / "results.json").write_text(json.dumps(self.results, indent=2) + "\n")
        return ok


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cc", default="gcc", choices=("gcc", "clang"),
                    help="one compiler per run (default: gcc)")
    ap.add_argument("--out", type=Path, default=None,
                    help="explicit new run directory (default: unique under "
                         "build/w20-save-integration-check/)")
    args = ap.parse_args()

    if shutil.which(args.cc) is None:
        print(f"no {args.cc} on PATH", file=sys.stderr)
        return 3
    for rel in ("runtime/src/d2s_itemdb.c", "runtime/include/d2r/d2s_itemdb.h"):
        if not (REPO / rel).is_file():
            print(f"missing {rel}", file=sys.stderr)
            return 3

    out = args.out
    if out is None:
        stamp = time.strftime("%Y%m%dT%H%M%S")
        out = REPO / "build/w20-save-integration-check" / f"run-{stamp}-{os.getpid()}"
    else:
        out = out if out.is_absolute() else REPO / out
    if out.exists():
        print(f"REFUSING: {out} already exists (unique per-run dirs only)", file=sys.stderr)
        return 3

    r = Runner(args.cc, out)
    r.say(f"# save_itemdb_verify cc={args.cc} run={out}")
    frozen = r.freeze()
    r.say("frozen inputs (sha256):")
    for rel, h in sorted(frozen.items()):
        r.say(f"  {h}  {rel}")

    ok = True
    for mode, extra, units, label, expect in LANES:
        ok = r.lane(mode, extra, units, label, expect) and ok

    if r.drift(frozen):
        ok = False

    (r.out / "verify.log").write_text("\n".join(r.lines) + "\n")
    r.say(f"run dir: {out}")
    if not ok:
        r.say("VERIFY: FAILED")
        return 1
    r.say("VERIFY: PASS (unit 119 / integration 139 / sanitize 139 / baseline 199, 0 failures)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
