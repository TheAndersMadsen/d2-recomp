#!/usr/bin/env python3
"""CI placement contract for the w38 cooperative-exit gate.

Checks the single ci.yml wiring of `test-cooperative-exit` (wired by
w41-exit-ci): exactly once, in the synthetic Python lane, never in a
per-compiler lane, with working failure propagation, and that the existing
media/frame/cine-caller lane contracts are untouched. Targeted assertions
only — no whole-file pins, no priv/ or game-asset dependency. Stdlib only;
writes nothing outside a unique per-run temp dir.
"""
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CI = ROOT / ".github/workflows/ci.yml"
GATE = ROOT / "tests/astra_wave38/test_cooperative_exit.py"

# The ten aggregate-only synthetic Python lanes wired before this wave.
PRIOR_PY_LANES = (
    "test-net", "test-portability", "test-menu-native", "test-save-header",
    "test-drlg-harness", "test-doc-links", "test-mapview",
    "test-apple-identity", "test-d2s-bundle", "test-save-itemdb")
# The synthetic C and media lane contracts that must stay as published.
C_LANES = (
    "test-async-preflight", "test-seh-activation", "test-async-source",
    "test-seh-recovery", "test-d2s-initial", "test-dispatch-integration",
    "test-cine-frame-copy", "test-cine-frame-session")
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

    # 2. Exactly one live invocation, in the synthetic Python make lane.
    hits = [l.strip() for l in code.splitlines() if "test-cooperative-exit" in l]
    check("exactly one live ci.yml invocation", len(hits) == 1, repr(hits))
    if hits:
        check("invocation is the synthetic make lane with tee",
              re.fullmatch(r"nice -n 10 make -k -j3 .* test-cooperative-exit .* \| tee build/ci/synthetic\.log",
                           hits[0]) is not None, hits[0])
    synth = lane.get("synthetic", "")
    runtime = lane.get("runtime-matrix", "")
    check("invocation lives in the synthetic job",
          "test-cooperative-exit" in synth)
    check("per-compiler runtime-matrix job does not run the gate",
          "test-cooperative-exit" not in runtime)
    check("core aggregate job does not run the gate",
          "test-cooperative-exit" not in (lane.get("test", "") + lane.get("runtime", "")))

    # 3. The registered target is what CI invokes: make -n must plan the
    #    authored gate, not a substitute recipe.
    plan = subprocess.run(
        ["make", "--no-print-directory", "-n", "test-cooperative-exit"],
        cwd=ROOT, capture_output=True, text=True)
    check("make -n test-cooperative-exit plans the authored gate",
          plan.returncode == 0
          and GATE.name in plan.stdout and str(GATE.relative_to(ROOT)) in plan.stdout,
          plan.stdout + plan.stderr)

    # 4. Existing lane contracts preserved (targeted, not whole-file pins).
    synth_make = next((l for l in code.splitlines()
                       if "test-cooperative-exit" in l), "")
    check("prior ten synthetic Python lanes kept",
          all(f" {t}" in synth_make for t in PRIOR_PY_LANES), synth_make)
    c_make = next((l for l in code.splitlines() if "test-cine-frame-session" in l), "")
    check("synthetic C lanes (incl. cine frame) kept",
          all(f" {t}" in c_make for t in C_LANES), c_make)
    media = lane.get("media", "")
    media_make = next((l for l in code.splitlines() if "test-game-input-path" in l), "")
    check("media lanes kept on macOS only",
          all(f" {t}" in media_make for t in MEDIA_LANES)
          and "runs-on: macos-latest" in media, media_make)
    check("cine-metadata-callers direct lane kept",
          "python3 tests/astra_wave32/test_cine_metadata_callers.py" in code)
    check("repo guard lane kept",
          "tools/repo_guard.py tree" in code and "tools/repo_guard_test.py" in code)

    # 5. The wired suite has no priv dependency and no machine-absolute paths.
    gate_src = GATE.read_text()
    forbidden = [tok for tok in ("priv/", "priv\\", "/home/", "C:\\")
                 if tok in gate_src]
    check("gate is source-authored (no priv/ or machine paths)",
          not forbidden, repr(forbidden))
    check("gate writes only under gitignored build/",
          '"build/' in gate_src or "build/w38-exit-propagation" in gate_src)

    # 6. Failure propagation: the exact lane pipeline shape must fail the
    #    step under bash -eo pipefail. Unique per-run temp dir; no repo writes.
    with tempfile.TemporaryDirectory(prefix="w41-exit-ci-") as tmp:
        log = Path(tmp) / "neg.log"
        neg = subprocess.run(
            ["bash", "-eo", "pipefail", "-c",
             " && ".join([f"mkdir -p {shlex.quote(str(Path(tmp) / 'ci'))}",
                          f"nice -n 10 python3 -c "
                          f"\"import sys; print('boom'); sys.exit(3)\" "
                          f"2>&1 | tee {shlex.quote(str(log))}"])],
            capture_output=True, text=True)
        check("failing lane member propagates (exit 3 through tee)",
              neg.returncode == 3 and "boom" in log.read_text(),
              f"rc={neg.returncode} out={neg.stdout!r}")
        pos = subprocess.run(
            ["bash", "-eo", "pipefail", "-c",
             f"nice -n 10 python3 -c \"print('ok')\" 2>&1 | tee {shlex.quote(str(Path(tmp) / 'pos.log'))}"],
            capture_output=True, text=True)
        check("passing lane member stays green (exit 0 through tee)",
              pos.returncode == 0, f"rc={pos.returncode}")

    print(f"RESULT {1 if failures else 0} group(s) failed" +
          (": " + ", ".join(failures) if failures else ""))
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
