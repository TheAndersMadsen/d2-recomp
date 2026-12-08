#!/usr/bin/env python3
"""Wave-47 portable TBL lane (w47-tbl-portable): asset-free focused
invocation of the AUTHORED portions of tests/glm_wave45/tbl_real_test.py.

The wave-45 suite is the accepted oracle for runtime/src/tbl.c (see
docs/fleet/W45_TBL_VERIFY.md), but running it wholesale (a) needs the
private MPQ corpus for its RealLanguageTablesTest and (b) writes every
artifact into build/w45-tbl_verify/. This lane reuses the wave-45
module READ-ONLY through importlib and re-exposes exactly its authored,
asset-free half, unchanged, under this lane's own private build dir:

  - w45.AuthoredSemanticsTest  (pure-stdlib semantics on the authored
    corpus: true hash collisions, wrap-around probe chains, probe-
    budget boundaries, duplicate keys, '#'-prefix precedence,
    node.Index split, broken Indices[])
  - w45.CHarnessCorpusTest     (the SAME authored corpora through real
    gcc AND clang builds of runtime/src/tbl.c + the wave-45 generated
    harness, byte-checked against the independent Python reference)

No line of tests/glm_wave45/tbl_real_test.py, runtime/src/tbl.c or
runtime/include/d2r/tbl.h is edited. The only redirection is the w45
module-global RUN attribute, re-pointed in-process to THIS lane's
build/w47-tbl-portable/run-<utc>-<pid>/ so no wave-45 build output is
touched and every artifact of a portable run is mine.

Honesty contract (the point of this lane):
  - Portable mode (default) never touches the private corpus: no
    tools/mpq.py call, no frozen-table read, no extraction. Its verdict
    is authored-only and says so.
  - Real coverage exists ONLY when --real is passed AND the wave-45
    suite's frozen six-table sample exists AND the wave-45 real suite
    actually ran green. A missing private corpus is reported explicitly
    and is NEVER GREEN real coverage: --real without the corpus exits 3
    with REAL COVERAGE: UNAVAILABLE.
  - Authored cases must EXECUTE under BOTH gcc and clang. A missing
    compiler is a loud failure (DEPENDENCY_MISSING), not a skip.

Real mode reuses the wave-45 suite's own frozen six-table sample
(sha256-pinned by the wave-45 suite against the wave-44 run-001
manifest, cached in w45.REAL; read in place, never copied). This lane
never extracts anything in any mode — the 6-file extract is never
repeated.

D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1 exercises the explicit-absent
verdict path without touching any MPQ (it can only make a run LESS
green, never fake one).

Run (portable, asset-free; verbose by default):
    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py
Run (real mode, opt-in; needs the frozen private corpus):
    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
Artifacts (gitignored): build/w47-tbl-portable/run-<utc>-<pid>/
  harness.c + gcc/clang binaries, authored .tbl fixtures,
  manifest.json (wave-45 input/output hashes) and portable-manifest.json
  (this lane's mode/corpus/verdict evidence). Real mode reads the frozen
  sample in place; no game bytes are ever copied or written here.
Exit codes: 0 green (authored green; real green iff requested and run),
1 failures/errors/incomplete, 3 real mode requested but corpus absent.
"""
import hashlib
import importlib.util
import json
import os
import sys
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent          # tests/glm_wave47
REPO = HERE.parents[1]
LANE_ROOT = REPO / "build" / "w47-tbl-portable"
RUN = LANE_ROOT / ("run-%s-%d" % (time.strftime("%Y%m%d-%H%M%S"),
                                  os.getpid()))
W45_PATH = REPO / "tests" / "glm_wave45" / "tbl_real_test.py"

# Load the wave-45 suite read-only (no .pyc churn in the source tree).
sys.dont_write_bytecode = True
_spec = importlib.util.spec_from_file_location("glm_wave45_tbl_real",
                                               W45_PATH)
w45 = importlib.util.module_from_spec(_spec)
sys.modules[_spec.name] = w45
_spec.loader.exec_module(w45)

# Re-point ALL wave-45 artifact writes into this lane's private run dir
# (the single in-process redirection; no wave-45 file is modified).
RUN.mkdir(parents=True, exist_ok=True)
w45.RUN = RUN

FOCUS_CORPORA = (  # (fixture name, what it proves) — brief: collision /
    # probe-budget / index cases must execute under gcc AND clang.
    ("collision", "true hash-collision pair home-slot chain"),
    ("chain0", "probe budget 0: hash path dead, '#N' addressing alive"),
    ("chain1", "probe budget 1: depth-1 hit, depths 2-4 miss"),
    ("chain2", "probe budget 2: depths 1-2 hit, 3-4 miss"),
    ("chain3", "probe budget 3: depths 1-3 hit, 4 misses"),
    ("chain4", "probe budget 4: full wrap-around chain reachable"),
    ("chain16", "budget 16 == table size: whole chain walks"),
    ("index_mismatch", "at()/#N report n, named lookup reports node.Index"),
    ("broken_indices", "inactive/0xFFFF Indices[] open OK, #N NOT_FOUND"),
)

MODE = "portable"                     # finalized in main()
CORPUS = {}                           # real_corpus_status(), at import
PROOF = {}                            # per-compiler execution evidence
REPORT = {"lane": "w47-tbl-portable", "real_coverage": "NONE"}
REAL_MODE = False                     # set in main()


def real_corpus_status():
    """Explicit availability of the wave-45 real suite's ACTUAL input:
    its frozen six-table sample (the suite itself asserts sha256
    identity per file; presence is all this gate decides). Reads
    nothing, extracts nothing."""
    want = [(src, name) for src, name, _sha in w45.WANT]
    paths = [w45.FROZEN / (src + "__" + name.replace("\\", "__").lower())
             for src, name in want]
    if os.environ.get("D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT") == "1":
        return {"present": False, "forced": True,
                "missing": sorted(str(p) for p in paths)}
    missing = sorted(str(p) for p in paths if not p.exists())
    return {"present": not missing, "forced": False, "missing": missing}


CORPUS = real_corpus_status()


def _sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _rel(p: str) -> str:
    return p.replace(str(REPO) + "/", "")


def _bins():
    """Wave-45 authored harness compiled gcc AND clang into THIS run dir
    (serial, nice -n 10, -Wall -Wextra -Werror -pedantic; cached)."""
    return w45.compile_harness()


# ------------------------------------------------------------------- #
# Focused proof: authored collision/budget/index cases EXECUTE under   #
# gcc AND clang and agree with the independent Python reference.       #
# ------------------------------------------------------------------- #

class AuthoredCompilerProofTest(unittest.TestCase):
    """Per-compiler execution of the brief's focused authored corpora."""

    def test_gcc_and_clang_harness_binaries_built(self):
        try:
            bins = _bins()
        except Exception as exc:  # compile failure must be loud, not skip
            self.fail("DEPENDENCY_MISSING/BROKEN: wave-45 harness did not "
                      "compile: %r" % (exc,))
        self.assertEqual(sorted(bins), ["clang", "gcc"],
                         "DEPENDENCY_MISSING: the brief requires authored "
                         "collision/budget/index cases to execute under "
                         "BOTH gcc and clang; binaries present: %r (PATH "
                         "gcc=%r clang=%r)" % (sorted(bins), w45.GCC,
                                               w45.CLANG))
        for label, binp in sorted(bins.items()):
            self.assertTrue(binp.is_file() and os.access(binp, os.X_OK),
                            (label, binp))
            PROOF.setdefault(label, {"corpora": {}, "commands": 0})
            PROOF[label]["binary_sha256"] = _sha(binp)

    def _drive_focused(self, name):
        """Run one authored corpus through BOTH compilers; every lookup
        must equal the independent Python reference (w45.ref_lookup)."""
        fx = w45.fixtures()[name]
        p = w45.parse_tbl(fx["data"])
        tbl = RUN / ("focus-%s.tbl" % name)
        tbl.write_bytes(fx["data"])
        cmds = ["at %d" % n for n in range(p["node_count"])]
        cmds += ["at %d" % p["node_count"]]  # out of range
        keys = list(dict.fromkeys(k for k, _ in fx["records"]))
        cmds += ["lookup " + k.hex() for k in keys]
        cmds += ["lookup " + ("#%d" % n).encode().hex()
                 for n in range(p["node_count"] + 1)]
        bins = _bins()
        self.assertEqual(sorted(bins), ["clang", "gcc"],
                         "DEPENDENCY_MISSING: need gcc AND clang")
        for label in sorted(bins):
            open_fields, rows = w45.drive(bins[label], tbl, cmds)
            self.assertEqual(int(open_fields[1]), w45.OK, (name, label))
            self.assertEqual(int(open_fields[2]), p["node_count"],
                             (name, label))
            self.assertEqual(int(open_fields[3]),
                             sum(1 for nd in p["nodes"] if nd[0]),
                             (name, label))
            ats = sum(1 for r in rows if r[0] == "at")
            self.assertEqual(ats, p["node_count"] + 1, (name, label))
            lks = {}
            for r in rows:
                if r[0] == "lookup":
                    lks.setdefault(bytes.fromhex(r[1]), r)
            for key in keys:
                erc, erec, ev = w45.ref_lookup(p, key)
                row = lks[key]
                self.assertEqual(row[2], str(erc), (name, label, key))
                if erc == w45.OK:
                    self.assertEqual(row[3], str(erec), (name, label, key))
                    self.assertEqual(bytes.fromhex(row[5]), ev,
                                     (name, label, key))
            for n in range(p["node_count"] + 1):
                key = ("#%d" % n).encode()
                erc, _erec, ev = w45.ref_lookup(p, key)
                row = lks[key]
                self.assertEqual(row[2], str(erc), (name, label, key))
                if erc == w45.OK:
                    self.assertEqual(bytes.fromhex(row[5]), ev,
                                     (name, label, key))
            ev = PROOF.setdefault(label, {"corpora": {}, "commands": 0})
            ev["corpora"][name] = len(cmds)
            ev["commands"] += len(cmds)
        return len(cmds)

    def test_collision_cases_execute_per_compiler(self):
        self.assertEqual(self._drive_focused("collision"), 14)

    def test_probe_budget_cases_execute_per_compiler(self):
        for name in ("chain0", "chain1", "chain2", "chain3", "chain4",
                     "chain16"):
            with self.subTest(corpus=name):
                self.assertEqual(self._drive_focused(name), 20)

    def test_index_cases_execute_per_compiler(self):
        self.assertEqual(self._drive_focused("index_mismatch"), 8)
        self.assertEqual(self._drive_focused("broken_indices"), 11)


# ------------------------------------------------------------------- #
# Portable-contract tests: private outputs, no extraction, explicit    #
# corpus status, identical authored harness source.                    #
# ------------------------------------------------------------------- #

class PortableContractTest(unittest.TestCase):

    def test_extraction_matches_mode_contract(self):
        # Authored suite runs BEFORE the real suite, so in real mode this
        # particular execution point legitimately sees no extraction yet;
        # main() enforces the real-mode side from facts after the run.
        if not REAL_MODE:
            self.assertEqual(w45.REAL, {},
                             "portable mode must never extract")
            self.assertFalse((RUN / "real").exists())

    def test_harness_source_is_wave45_authored_harness(self):
        _bins()
        self.assertEqual((RUN / "harness.c").read_text(), w45.HARNESS_C,
                         "this lane must drive the EXACT wave-45 authored "
                         "harness, not a fork")

    def test_outputs_confined_to_private_lane(self):
        self.assertEqual(RUN.parent, LANE_ROOT)
        self.assertTrue(RUN.name.startswith("run-"))
        self.assertNotIn("w45-tbl_verify", str(RUN))
        self.assertEqual(w45.RUN, RUN,
                         "wave-45 writes must be redirected to this lane")

    def test_real_corpus_status_is_explicit(self):
        self.assertIn("present", CORPUS)
        self.assertIn("missing", CORPUS)
        self.assertEqual(CORPUS["present"], not CORPUS["missing"])
        if not CORPUS["present"]:
            self.assertTrue(CORPUS["missing"])
        if not (REAL_MODE and CORPUS["present"]):
            self.assertEqual(REPORT["real_coverage"], "NONE")


# ------------------------------------------------------------------- #
# Driver: authored suite always; real suite only on explicit --real    #
# with the corpus present. Verdicts come from facts, not vibes.        #
# ------------------------------------------------------------------- #

def _run_suite(runner, suite):
    res = runner.run(suite)
    return {"ran": res.testsRun,
            "failures": len(res.failures),
            "errors": len(res.errors),
            "skipped": len(res.skipped)}


def _green(stats):
    return (stats["failures"] == 0 and stats["errors"] == 0
            and stats["skipped"] == 0 and stats["ran"] > 0)


def _proof_complete():
    """FACT gate: both compilers executed all 9 focused corpora."""
    want = {name for name, _ in FOCUS_CORPORA}
    for label in ("gcc", "clang"):
        ev = PROOF.get(label, {})
        if not want <= set(ev.get("corpora", {})):
            return False, label
        if ev.get("commands", 0) <= 0:
            return False, label
    return True, ""


def main(argv=None):
    global REAL_MODE, MODE
    argv = list(sys.argv[1:] if argv is None else argv)
    REAL_MODE = "--real" in argv
    argv = [a for a in argv if a != "--real"]
    sys.argv[1:] = argv
    MODE = "real" if REAL_MODE else "portable"
    REPORT["mode"] = MODE
    REPORT["corpus"] = CORPUS

    loader = unittest.defaultTestLoader
    runner = unittest.TextTestRunner(verbosity=2)

    authored = unittest.TestSuite()
    authored.addTests(loader.loadTestsFromTestCase(AuthoredCompilerProofTest))
    authored.addTests(loader.loadTestsFromTestCase(w45.AuthoredSemanticsTest))
    authored.addTests(loader.loadTestsFromTestCase(w45.CHarnessCorpusTest))
    authored.addTests(loader.loadTestsFromTestCase(PortableContractTest))
    a = _run_suite(runner, authored)

    r = None
    real_coverage = "NONE"
    real_note = ("portable mode: real suite not loaded; private corpus "
                 "untouched" if not REAL_MODE else "real mode requested")
    if REAL_MODE:
        if CORPUS["present"]:
            r = _run_suite(
                runner, loader.loadTestsFromTestCase(w45.RealLanguageTablesTest))
            if not w45.REAL:
                real_coverage = "NOT EXECUTED"
                real_note = "real suite ran but extraction missing"
            elif _green(r):
                real_coverage = "PASS"
                real_note = ("%d files, %d records, sha256 identity vs "
                             "run-001" % (
                                 len(w45.ARTIFACTS.get("real_files", [])),
                                 sum(s["records"] for s in
                                     w45.ARTIFACTS.get("real_summary", []))))
            else:
                real_coverage = "FAIL"
                real_note = "real suite failures/errors/skips present"
        else:
            real_coverage = "UNAVAILABLE"
            real_note = "private corpus missing: %s" % ", ".join(
                _rel(m) for m in CORPUS["missing"])

    # FACT gates over the authored verdict (independent of unittest order).
    proof_ok, missing_label = _proof_complete()
    authored_ok = _green(a) and proof_ok
    if not proof_ok:
        a["failures"] += 1
    if not REAL_MODE and w45.REAL:
        authored_ok = False  # extraction in portable mode is a violation
        a["failures"] += 1

    code = 0
    if not authored_ok:
        code = 1
    if REAL_MODE and not CORPUS["present"]:
        code = code or 3  # requested real coverage undelivered: never green
    elif r is not None and not _green(r):
        code = 1

    inputs = {
        "runtime/src/tbl.c": _sha(REPO / "runtime/src/tbl.c"),
        "runtime/include/d2r/tbl.h": _sha(REPO / "runtime/include/d2r/tbl.h"),
        "tools/mpq.py": _sha(REPO / "tools/mpq.py"),
        "tests/glm_wave45/tbl_real_test.py": _sha(W45_PATH),
        "tests/glm_wave47/tbl_portable_test.py": _sha(Path(__file__)),
    }
    REPORT.update({
        "authored": a, "proof": PROOF, "real": r,
        "real_coverage": real_coverage, "real_note": real_note,
        "inputs": inputs, "run_dir": str(RUN),
        "exit_code": code,
    })
    (RUN / "portable-manifest.json").write_text(
        json.dumps(REPORT, indent=2, sort_keys=True) + "\n")

    print("=" * 69)
    print("w47-tbl-portable verdict")
    print("  mode           : %s" % MODE)
    print("  authored suite : %s — ran %d, failures %d, errors %d, "
          "skipped %d" % ("PASS" if authored_ok else "FAIL", a["ran"],
                          a["failures"], a["errors"], a["skipped"]))
    for label in ("gcc", "clang"):
        ev = PROOF.get(label, {})
        print("    %-14s %d/%d focused corpora, %d harness commands%s"
              % (label + ":", len(ev.get("corpora", {})),
                 len(FOCUS_CORPORA), ev.get("commands", 0),
                 "" if ev else "  (NEVER EXECUTED)"))
    if not proof_ok:
        print("    DEPENDENCY_MISSING: %s harness absent — authored GCC/"
              "Clang execution NOT proven" % missing_label)
    print("  real corpus    : %s" % (
        "PRESENT (6/6 frozen wave-45 tables)" if CORPUS["present"] else
        "ABSENT (%s%s)" % ("forced; " if CORPUS["forced"] else "",
                           ", ".join(_rel(m) for m in CORPUS["missing"]))))
    if r is not None:
        print("  real suite     : %s — ran %d, failures %d, errors %d, "
              "skipped %d" % ("PASS" if _green(r) else "FAIL", r["ran"],
                              r["failures"], r["errors"], r["skipped"]))
        for s in w45.ARTIFACTS.get("real_summary", []):
            print("    %-34s rec %6d active %6d identity-ok" %
                  (s["name"].split("\\")[-1], s["records"], s["active"]))
    print("  REAL COVERAGE  : %s (%s)" % (real_coverage, real_note))
    print("  inputs         : tbl.c %s… tbl.h %s… w45 %s…"
          % (inputs["runtime/src/tbl.c"][:8],
             inputs["runtime/include/d2r/tbl.h"][:8],
             inputs["tests/glm_wave45/tbl_real_test.py"][:8]))
    print("  artifacts      : %s" % RUN)
    print("  EXIT %d%s" % (code, {
        0: " (green: authored%s)" % (" + real" if real_coverage == "PASS"
                                     else "-only"),
        1: " (FAIL/INCOMPLETE)",
        3: " (real coverage requested but unavailable — never green)",
    }[code]))
    print("=" * 69)
    sys.exit(code)


if __name__ == "__main__":
    main()
