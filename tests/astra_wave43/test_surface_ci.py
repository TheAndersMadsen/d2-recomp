#!/usr/bin/env python3
"""CI placement contract for the w38 surface-owner lane.

Checks the single ci.yml wiring of `test-cine-surface-owner` (wired by
w43-surface-ci): exactly once, appended to the existing "Synthetic C lanes"
step of the synthetic job, guarded to the Linux runner (the published
recipe links with the GNU ld `--wrap`, which macOS ld64 does not implement),
never in the per-compiler runtime-matrix, never in the macOS-only media
job, with the sanitizer twin kept aggregate-only, and with every inherited
lane contract untouched. Also runs the actual focused target on this host.
Targeted assertions only — no whole-file pins, no priv/ or game-asset
dependency. Stdlib only; writes nothing outside a unique per-run dir under
gitignored build/.
"""
from pathlib import Path
import os
import re
import shlex
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
CI = ROOT / ".github/workflows/ci.yml"
TARGET = "test-cine-surface-owner"
TWIN = "test-cine-surface-owner-sanitize"
LANE_LOG = "build/ci/cine-surface-owner.log"

# The inherited aggregate-only synthetic C lanes wired before this wave
# (wave-19/20/22/23/24/25/36 registrations, unchanged by this wiring).
PRIOR_C_LANES = (
    "test-async-preflight", "test-seh-activation", "test-async-source",
    "test-seh-recovery", "test-d2s-initial", "test-dispatch-integration",
    "test-cine-frame-copy", "test-cine-frame-session")
# The inherited synthetic Python make line (ten aggregate lanes plus the
# w41-wired cooperative-exit gate), which must stay exactly as published.
PRIOR_PY_TAIL = ("test-apple-identity", "test-d2s-bundle",
                 "test-save-itemdb", "test-cooperative-exit")
MEDIA_LANES = ("test-cine-rate", "test-audio-async", "test-game-input-path")

failures = []


def check(name, ok, detail=""):
    print(f"{'PASS' if ok else 'FAIL'} {name}" + (f": {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(name)


def code_lines(text):
    """Workflow lines with inline comments stripped, for invocation counting."""
    return [line.split("#", 1)[0] for line in text.splitlines()]


def jobs(text):
    """{job name: job text} from the two-space-indented keys under jobs:."""
    lines = text.splitlines()
    start = next(i for i, l in enumerate(lines) if l.rstrip() == "jobs:")
    starts = [(i, re.match(r"^  ([\w-]+):\s*$", lines[i]))
              for i in range(start + 1, len(lines))]
    heads = [(i, m.group(1)) for i, m in starts if m]
    return {name: "\n".join(lines[i: (heads[k + 1][0] if k + 1 < len(heads) else len(lines))])
            for k, (i, name) in enumerate(heads)}


def main():
    text = CI.read_text()
    code = "\n".join(code_lines(text))
    lane = jobs(text)

    # 1. Failure propagation carrier: explicit bash (pipefail) for run steps.
    check("defaults.run.shell is bash", bool(re.search(r"shell:\s*bash\b", text)))

    # 2. Exactly one live invocation of the target across the workflow.
    hits = [l.strip() for l in code.splitlines() if TARGET in l]
    check("exactly one live ci.yml invocation", len(hits) == 1, repr(hits))
    if hits:
        check("invocation shape is the lane make line with tee",
              re.fullmatch(r"nice -n 10 make -k -j3 " + TARGET +
                           r" 2>&1 \| tee " + re.escape(LANE_LOG),
                           hits[0]) is not None, hits[0])

    # 3. Placement: inside the existing synthetic job's "Synthetic C lanes"
    #    step, guarded to the Linux runner between an if and its fi.
    synth = lane.get("synthetic", "")
    step = synth[synth.find("Synthetic C lanes"):]
    check("invocation lives in the synthetic job",
          TARGET in synth and TARGET not in (lane.get("media", "") + lane.get("runtime-matrix", "")))
    check("step is the existing Synthetic C lanes step",
          "name: Synthetic C lanes" in synth and TARGET in step)
    guard = re.search(r'if \[\[ "\$RUNNER_OS" == "Linux" \]\]; then\n(.*?)\n\s*fi',
                      step, re.DOTALL)
    check("invocation is guarded to the Linux runner (GNU ld wrap, not a "
          "macOS claim)",
          guard is not None and TARGET in guard.group(1), step[:400])
    if guard:
        check("guard scopes only the surface-owner lane",
              len(guard.group(1).strip().splitlines()) == 1
              and all(t not in guard.group(1) for t in PRIOR_C_LANES),
              guard.group(1))

    # 4. Never in a per-compiler, core-aggregate or media lane; sanitize
    #    twin stays aggregate-only with the others (existing policy).
    check("per-compiler runtime-matrix job does not run the lane",
          TARGET not in lane.get("runtime-matrix", ""))
    check("core aggregate jobs do not run the lane",
          TARGET not in (lane.get("test", "") + lane.get("runtime", "")))
    check("media job does not run the lane", TARGET not in lane.get("media", ""))
    check("sanitizer twin stays out of ci.yml entirely", TWIN not in text)

    # 5. Inherited lane contracts preserved (targeted, not whole-file pins).
    c_make = next((l for l in code.splitlines() if "test-cine-frame-session" in l), "")
    check("prior eight synthetic C lanes kept on their make line",
          all(f" {t}" in c_make for t in PRIOR_C_LANES), c_make)
    py_make = next((l for l in code.splitlines() if "test-cooperative-exit" in l), "")
    check("synthetic Python lane line kept (cooperative-exit gate intact)",
          all(f" {t}" in py_make for t in PRIOR_PY_TAIL)
          and sum("test-cooperative-exit" in l for l in code.splitlines()) == 1,
          py_make)
    media_make = next((l for l in code.splitlines() if "test-game-input-path" in l), "")
    check("media lanes kept on macOS only",
          all(f" {t}" in media_make for t in MEDIA_LANES)
          and "runs-on: macos-latest" in lane.get("media", ""), media_make)
    check("cine-metadata-callers direct lane kept",
          "python3 tests/astra_wave32/test_cine_metadata_callers.py" in code)
    check("repo guard lane kept",
          "tools/repo_guard.py tree" in code and "tools/repo_guard_test.py" in code)

    # 6. The wired target is the registered published closure, and the
    #    Linux guard tracks its real linker requirement: make -n must plan
    #    the four published sources, the single GNU ld wrap and the
    #    published timeout.
    plan = subprocess.run(
        ["make", "--no-print-directory", "-n", "-B", TARGET],
        cwd=ROOT, capture_output=True, text=True)
    SOURCES = ("tests/astra_wave38/cine_surface_owner_test.c",
               "platform/host/cine_surface_owner.c",
               "platform/host/cine_frame_copy.c",
               "runtime/src/address_space.c")
    check("make -n plans the registered published closure",
          plan.returncode == 0 and all(s in plan.stdout for s in SOURCES),
          plan.stdout + plan.stderr)
    check("planned link carries the GNU ld wrap that motivates the guard",
          "-Wl,--wrap=d2r_mem_unmap" in plan.stdout, plan.stdout)
    check("planned run is the published timeout 30 execution",
          "timeout 30" in plan.stdout, plan.stdout)

    # 7. The actual focused target runs green on this Linux host.
    run_dir = ROOT / "build/w43-surface-ci" / (
        time.strftime("%Y%m%dT%H%M%SZ", time.gmtime()) + f"-{os.getpid():d}")
    run_dir.mkdir(parents=True, exist_ok=True)
    run = subprocess.run(
        ["nice", "-n", "10", "make", "--no-print-directory", "-k", "-j3", TARGET],
        cwd=ROOT, capture_output=True, text=True, timeout=120)
    (run_dir / "lane.log").write_text(run.stdout + run.stderr)
    check("focused target passes on this host",
          run.returncode == 0 and "surface owner: PASS" in run.stdout
          and "no Glide integration or playback activation" in run.stdout,
          f"rc={run.returncode} {run.stdout[-400:]} {run.stderr[-200:]}")

    # 8. My delta lines carry no priv/ and no machine-absolute paths.
    delta_block = guard.group(1) if guard else TARGET
    forbidden = [tok for tok in ("priv/", "priv\\", "/home/", "C:\\")
                 if tok in delta_block]
    check("wired lane line has no priv/ or machine paths", not forbidden,
          repr(forbidden))

    # 9. Failure propagation: the exact step pipeline shape under the
    #    workflow's bash -eo pipefail default. Unique per-run temp dir; no
    #    repo writes.
    with tempfile.TemporaryDirectory(prefix="w43-surface-ci-") as tmp:
        log = Path(tmp) / "neg.log"
        neg = subprocess.run(
            ["bash", "-eo", "pipefail", "-c",
             " && ".join([f"mkdir -p {shlex.quote(str(Path(tmp) / 'ci'))}",
                          f'nice -n 10 python3 -c "import sys; print(\'boom\'); '
                          f'sys.exit(3)" 2>&1 | tee {shlex.quote(str(log))}'])],
            capture_output=True, text=True)
        check("failing lane member propagates (exit 3 through tee)",
              neg.returncode == 3 and "boom" in log.read_text(),
              f"rc={neg.returncode} out={neg.stdout!r}")
        pos = subprocess.run(
            ["bash", "-eo", "pipefail", "-c",
             f'nice -n 10 python3 -c "print(\'ok\')" 2>&1 | '
             f"tee {shlex.quote(str(Path(tmp) / 'pos.log'))}"],
            capture_output=True, text=True)
        check("passing lane member stays green (exit 0 through tee)",
              pos.returncode == 0, f"rc={pos.returncode}")

    print(f"RESULT {1 if failures else 0} group(s) failed" +
          (": " + ", ".join(failures) if failures else ""))
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
