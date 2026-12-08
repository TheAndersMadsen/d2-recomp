#!/usr/bin/env python3
"""Self-test for summarize_boot_report.py — synthetic report trees only,
plus the frozen wave12 boot reports exercised strictly read-only.

Checks the contract that matters for honesty:

  * status is reported exactly as run_boot.py classified it, with a meaning
    that never turns into a success claim: a guest exit(0) and a watchdog
    timeout are distinct, and NEITHER is world success;
  * initial-save presence, input-step completion, last blocker, screenshot
    paths and drift are exposed without publishing game bytes;
  * running the summarizer never modifies the summarized tree.

Synthetic fixtures live in unique per-run temporary directories so
concurrent test runs cannot race on shared artifacts. The real wave12
reports are only read (metadata snapshot before/after proves it).

Run: python3 tests/test_summarize_boot_report.py
"""

from __future__ import annotations

import hashlib
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents]
     if (p / "tools" / "summarize_boot_report.py").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit(
        "test_summarize_boot_report: cannot locate tools/"
        "summarize_boot_report.py above %s" % HERE)
TOOL = ROOT / "tools" / "summarize_boot_report.py"
sys.path.insert(0, str(TOOL.parent))

import summarize_boot_report as sbr  # noqa: E402

W12 = ROOT / "build" / "w12-boot"
MARKER = b"\xde\xad\xbe\xef\x37\x13"  # must never appear in any summary


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


class Fixture:
    """Builder for synthetic report trees in a unique temporary dir."""

    def __init__(self, name: str):
        tmp = tempfile.TemporaryDirectory(prefix=f"boot_summary_{name}_")
        self.add = None  # set by test via addCleanup
        self.base = Path(tmp.name) / "run"
        self.base.mkdir(parents=True)
        self._tmp = tmp

    def cleanup(self):
        self._tmp.cleanup()

    # -- pieces ----------------------------------------------------------
    def write_report(self, status, runs, **top) -> Path:
        report = {"status": status, "runs": runs}
        report.update(top)
        p = self.base / "report.json"
        p.write_text(json.dumps(report, indent=1), encoding="utf-8")
        return p

    @staticmethod
    def run(status="guest-exit", rc=0, parsed=None, **extra) -> dict:
        run = {"plan": "entry", "status": status, "rc": rc,
               "timed_out": False, "timeout_s": 30,
               "parsed": parsed if parsed is not None else {}}
        run.update(extra)
        return run

    def add_shots(self, run: dict, names=("00-menu.ppm",)) -> None:
        shots = self.base / "entry.shots"
        shots.mkdir(exist_ok=True)
        for i, name in enumerate(names):
            (shots / name).write_bytes(
                b"P6\n1 1\n255\n" + MARKER + bytes([i]))
        frame = self.base / "entry.frame.ppm"
        frame.write_bytes(b"P6\n1 1\n255\n" + MARKER + b"\xff")
        run["shots"] = str(shots)
        run["frame"] = str(frame)

    def add_save(self, run: dict, rel="sandbox/entry/Diablo II/Save/"
                                      "FleetHero.d2s", size=335) -> Path:
        p = self.base / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        body = (MARKER + b"save-body" * 40)[:size]
        p.write_bytes(body)
        run["sandbox"] = str(self.base / "sandbox")
        return p

    def add_logs(self, run: dict, err_lines=(), stderr_notes=()) -> None:
        paths = self.base / "entry.paths.txt"
        paths.write_text("\n".join(err_lines) + "\n", encoding="utf-8")
        err = self.base / "entry.stderr.txt"
        err.write_text("\n".join(stderr_notes) + "\n", encoding="utf-8")
        run["paths_log"] = str(paths)
        run["stderr_path"] = str(err)

    def snapshot(self) -> dict:
        """Metadata + hashes of every file and every directory entry."""
        state = {}
        for dirpath, dirnames, filenames in os.walk(self.base):
            d = Path(dirpath)
            state[str(d)] = ("dir", sorted(dirnames), sorted(filenames))
            for name in filenames:
                p = d / name
                st = p.stat()
                state[str(p)] = ("file", st.st_size, st.st_mtime_ns,
                                 sha(p.read_bytes()))
        return state


def input_lines(total: int, executed: int, cmd="click 400 300") -> list[str]:
    lines = [f"INPUT script=/tmp/fake/input.txt steps={total}"]
    for n in range(1, executed + 1):
        lines.append(f"INPUT {n} line=2 {cmd} presents={300 + n}")
    lines.append(f"INPUT-STATS steps={total} executed={executed}")
    return lines


# ------------------------------------------------------- status logic ----

class StatusDistinctionTest(unittest.TestCase):
    """The core honesty contract: timeout vs guest-exit vs success."""

    def summarize(self, status, runs, **top) -> dict:
        fx = Fixture("status")
        self.addCleanup(fx.cleanup)
        fx.write_report(status, runs, **top)
        report = json.loads((fx.base / "report.json").read_text())
        return sbr.summarize(report, fx.base / "report.json",
                             fx.base, None, True, 3, drift=False)

    def test_guest_exit_zero_is_never_success(self):
        s = self.summarize("guest-exit", [Fixture.run(status="guest-exit",
                                                      rc=0)])
        r = s["runs"][0]
        self.assertEqual(r["status"], "guest-exit")
        self.assertEqual(r["rc"], 0)
        self.assertIs(r["world_success"], False)
        self.assertIn("NOT world success", r["status_meaning"])
        self.assertIn("exit code 0", r["status_meaning"])
        self.assertIs(s["world_success"], False)

    def test_runner_timeout_distinct_from_guest_exit(self):
        a = self.summarize("runner-timeout",
                           [Fixture.run(status="runner-timeout", rc=None,
                                        timed_out=True)])
        b = self.summarize("guest-exit", [Fixture.run(status="guest-exit",
                                                      rc=0)])
        ra, rb = a["runs"][0], b["runs"][0]
        self.assertNotEqual(ra["status"], rb["status"])
        self.assertNotEqual(ra["status_meaning"], rb["status_meaning"])
        self.assertIn("backstop", ra["status_meaning"])
        self.assertIs(ra["world_success"], False)
        self.assertIs(rb["world_success"], False)

    def test_watchdog_timeout_is_not_a_crash_nor_success(self):
        parsed = {"blocker": {"line": "kind=timeout seconds=45",
                              "kind": "timeout", "pc": None, "import": None}}
        s = self.summarize("blocked", [Fixture.run(status="blocked", rc=4,
                                                   parsed=parsed)])
        r = s["runs"][0]
        self.assertIn("watchdog", r["status_meaning"])
        self.assertIn("progress", r["status_meaning"])
        self.assertEqual(r["blocker"]["kind"], "timeout")
        self.assertIs(r["world_success"], False)

    def test_cpu_trap_blocker_exposed(self):
        parsed = {"blocker": {
            "line": "kind=cpu-trap pc=00401000 import KERNEL32!Foo (thunk)",
            "kind": "cpu-trap", "pc": "00401000",
            "import": "KERNEL32!FOO"}}
        s = self.summarize("blocked", [Fixture.run(status="blocked", rc=3,
                                                   parsed=parsed)])
        bl = s["runs"][0]["blocker"]
        self.assertEqual(bl["source"], "probe BLOCKER")
        self.assertEqual(bl["kind"], "cpu-trap")
        self.assertEqual(bl["pc"], "00401000")
        self.assertEqual(bl["import"], "KERNEL32!FOO")

    def test_returned_plan_is_still_not_world_success(self):
        parsed = {"result": "check ok", "end": True}
        s = self.summarize("returned", [Fixture.run(status="returned", rc=0,
                                                    parsed=parsed)])
        r = s["runs"][0]
        self.assertIs(r["world_success"], False)
        self.assertIn("not a world-entry claim", r["status_meaning"])

    def test_interrupted_report_without_runs_survives(self):
        s = self.summarize("incomplete (rc=None)", [])
        self.assertEqual(s["status"], "incomplete (rc=None)")
        self.assertEqual(s["runs"], [])
        self.assertIs(s["world_success"], False)


# ------------------------------------------------------- input steps ----

class InputStepsTest(unittest.TestCase):
    def test_complete(self):
        got = sbr.parse_input_steps(input_lines(29, 29))
        self.assertEqual(got["steps_total"], 29)
        self.assertEqual(got["steps_executed"], 29)
        self.assertIs(got["complete"], True)
        self.assertIn("click 400 300", got["last_step"])

    def test_partial(self):
        got = sbr.parse_input_steps(input_lines(39, 34))
        self.assertEqual((got["steps_total"], got["steps_executed"]), (39, 34))
        self.assertIs(got["complete"], False)

    def test_interrupted_without_stats(self):
        lines = input_lines(39, 34)[:-1]  # kill before INPUT-STATS
        got = sbr.parse_input_steps(lines)
        self.assertEqual(got["steps_total"], 39)
        self.assertIsNone(got["steps_executed"])
        self.assertIsNone(got["complete"])

    def test_absent(self):
        got = sbr.parse_input_steps([])
        self.assertIsNone(got["steps_total"])
        self.assertIsNone(got["steps_executed"])


# -------------------------------------------------- saves / shots etc ----

class SavesAndShotsTest(unittest.TestCase):
    def test_save_presence_and_size_only(self):
        fx = Fixture("saves")
        self.addCleanup(fx.cleanup)
        run = Fixture.run()
        fx.add_save(run)
        fx.write_report("guest-exit", [run])
        report = json.loads((fx.base / "report.json").read_text())
        s = sbr.summarize(report, fx.base / "report.json", fx.base,
                          None, True, 3, drift=False)
        saves = s["runs"][0]["initial_saves"]
        self.assertEqual(len(saves), 1)
        self.assertEqual(saves[0]["size"], 335)
        self.assertTrue(saves[0]["path"].endswith("FleetHero.d2s"))

    def test_bytes_are_never_published(self):
        fx = Fixture("bytes")
        self.addCleanup(fx.cleanup)
        run = Fixture.run(status="guest-exit", rc=0, parsed={
            "exit": {"line": "process-exit in=KERNEL32!ExitProcess "
                             "args=00000000", "in": "KERNEL32!ExitProcess",
                     "args": "00000000"}})
        fx.add_save(run)
        fx.add_shots(run)
        fx.add_logs(run, err_lines=[
            '134154655 LoadLibraryExA args=0,0,2 s0="D2.LNG" '
            '-> eax=00000000 err=126'],
            stderr_notes=["[d2r-user32] MessageBox: Unable to start "
                          "LNG manager."])
        fx.write_report("guest-exit", [run])
        text = sbr.render_text(
            sbr.summarize(
                json.loads((fx.base / "report.json").read_text()),
                fx.base / "report.json", fx.base, None, True, 3,
                drift=False), 20)
        self.assertNotIn(MARKER.hex(), text)
        # raw binary bytes cannot appear in text output, but be explicit:
        self.assertNotIn("\xde\xad", text)
        # the useful facts ARE published
        self.assertIn("LoadLibraryExA", text)
        self.assertIn("D2.LNG", text)
        self.assertIn("Unable to start", text)
        self.assertIn("FleetHero.d2s", text)

    def test_missing_sandbox_and_shots_tolerated(self):
        fx = Fixture("empty")
        self.addCleanup(fx.cleanup)
        run = Fixture.run()
        fx.write_report("incomplete (rc=1)", [run])
        report = json.loads((fx.base / "report.json").read_text())
        s = sbr.summarize(report, fx.base / "report.json", fx.base,
                          None, True, 3, drift=False)
        self.assertEqual(s["runs"][0]["initial_saves"], [])
        self.assertEqual(s["runs"][0]["screenshots"], [])

    def test_existing_sandbox_without_save_is_empty(self):
        fx = Fixture("empty_sandbox")
        self.addCleanup(fx.cleanup)
        sandbox = fx.base / "sandbox"
        sandbox.mkdir()
        run = Fixture.run()
        run["sandbox"] = str(sandbox)
        self.assertEqual(sbr.find_initial_saves(run, fx.base), [])


# ------------------------------------------------------- blocker etc ----

class BlockerExtractionTest(unittest.TestCase):
    def test_guest_exit_pulls_err_lines_and_stderr_with_cap(self):
        fx = Fixture("blocker")
        self.addCleanup(fx.cleanup)
        run = Fixture.run(status="guest-exit", rc=0, parsed={
            "exit": {"line": "process-exit in=KERNEL32!ExitProcess "
                             "args=00000000", "in": "KERNEL32!ExitProcess",
                     "args": "00000000"}})
        fx.add_logs(run,
                    err_lines=[
                        "10 CreateFileA s0=\"a.mpq\" -> eax=ffffffff err=2",
                        "20 RegCloseKey -> eax=00000000 err=2",
                        '30 LoadLibraryExA s0="D2.LNG" '
                        "-> eax=00000000 err=126",
                        '40 GetModuleHandleA s0="mscoree.dll" '
                        "-> eax=00000000 err=126"],
                    stderr_notes=["note1: error one", "note2: error two",
                                  "note3: error three", "note4: error four"])
        fx.write_report("guest-exit", [run])
        report = json.loads((fx.base / "report.json").read_text())
        bl = sbr.summarize(report, fx.base / "report.json", fx.base,
                           None, True, 2, drift=False)["runs"][0]["blocker"]
        self.assertEqual(bl["source"], "guest exit")
        self.assertIn("ExitProcess", bl["exit"])
        self.assertEqual(len(bl["last_err_lines"]), 3)  # MAX_FAILING_IMPORTS
        self.assertIn("D2.LNG", bl["last_err_lines"][1])
        self.assertEqual(len(bl["stderr_notes"]), 2)    # note cap
        # LAST notes are kept (closest to the outcome)
        self.assertIn("note3", bl["stderr_notes"][0])
        self.assertIn("note4", bl["stderr_notes"][1])

    def test_probe_blocker_wins_over_exit(self):
        fx = Fixture("probeblock")
        self.addCleanup(fx.cleanup)
        run = Fixture.run(status="blocked", rc=3, parsed={
            "blocker": {"line": "kind=memory-trap pc=00401000", "kind":
                        "memory-trap", "pc": "00401000", "import": None},
            "exit": {"line": "process-exit", "in": None, "args": None}})
        fx.write_report("blocked", [run])
        report = json.loads((fx.base / "report.json").read_text())
        bl = sbr.summarize(report, fx.base / "report.json", fx.base,
                           None, True, 3, drift=False)["runs"][0]["blocker"]
        self.assertEqual(bl["source"], "probe BLOCKER")

    def test_fail_line_is_a_blocker_source(self):
        fx = Fixture("fail")
        self.addCleanup(fx.cleanup)
        run = Fixture.run(status="setup-failed", rc=None,
                          parsed={"fail": "missing install data"})
        fx.write_report("setup-failed", [run])
        report = json.loads((fx.base / "report.json").read_text())
        bl = sbr.summarize(report, fx.base / "report.json", fx.base,
                           None, True, 3, drift=False)["runs"][0]["blocker"]
        self.assertEqual(bl["source"], "probe FAIL")
        self.assertIn("missing install data", bl["line"])


# -------------------------------------------------------------- drift ----

class DriftTest(unittest.TestCase):
    def test_frozen_integrity_detects_tampering(self):
        fx = Fixture("drift")
        self.addCleanup(fx.cleanup)
        src = fx.base / "inputs" / "d0" / "misc.c"
        src.parent.mkdir(parents=True)
        src.write_text("int main(void){return 0;}\n")
        tampered = fx.base / "inputs" / "d0" / "other.c"
        tampered.write_text("changed\n")
        report = {"provenance": {"files": [
            {"live": "runtime/src/misc.c", "frozen": "inputs/d0/misc.c",
             "sha256": sha(src.read_bytes())},
            {"live": "runtime/src/other.c", "frozen": "inputs/d0/other.c",
             "sha256": sha(b"original\n")},
            {"live": "runtime/src/gone.c", "frozen": "inputs/d0/gone.c",
             "sha256": sha(b"x")},
        ]}}
        got = sbr.check_frozen_inputs(report, fx.base)
        self.assertEqual(got["checked"], 3)
        self.assertEqual(got["drifted"], ["inputs/d0/other.c"])
        self.assertEqual(got["missing"], ["inputs/d0/gone.c"])

    def test_live_manifest_change_and_missing(self):
        fx = Fixture("manifest")
        self.addCleanup(fx.cleanup)
        root = fx.base / "wt"
        (root / "runtime" / "src").mkdir(parents=True)
        a, b, c = [root / "runtime" / "src" / n
                   for n in ("a.c", "b.c", "c.c")]
        for p in (a, b, c):
            p.write_text(f"// {p.name}\n")
        manifest = fx.base / "manifest.json"
        entries = [{"path": f"runtime/src/{n}",
                    "sha256": sha((root / "runtime" / "src" / n).read_bytes())}
                   for n in ("a.c", "b.c", "c.c")]
        manifest.write_text(json.dumps(entries), encoding="utf-8")
        b.write_text("// edited by a peer\n")   # live drift
        c.unlink()                              # live missing
        got = sbr.check_live_tree(
            {"path": str(manifest),
             "entries": json.loads(manifest.read_text())}, root)
        self.assertEqual(got["checked"], 3)
        self.assertEqual(got["changed"], ["runtime/src/b.c"])
        self.assertEqual(got["missing"], ["runtime/src/c.c"])

    def test_manifest_discovered_by_walking_up(self):
        fx = Fixture("walkup")
        self.addCleanup(fx.cleanup)
        deep = fx.base / "frozen" / "build" / "run"
        deep.mkdir(parents=True)
        manifest = fx.base / "manifest.json"
        manifest.write_text(json.dumps(
            [{"path": "x.c", "sha256": "0" * 64}]), encoding="utf-8")
        got = sbr.load_manifest(deep, None, False)
        self.assertIsNotNone(got)
        self.assertEqual(got["path"], str(manifest))

    def test_manifest_disabled(self):
        fx = Fixture("nomanifest")
        self.addCleanup(fx.cleanup)
        (fx.base / "manifest.json").write_text("[]", encoding="utf-8")
        self.assertIsNone(sbr.load_manifest(fx.base, None, True))

    def test_non_manifest_json_is_ignored(self):
        fx = Fixture("badmanifest")
        self.addCleanup(fx.cleanup)
        (fx.base / "manifest.json").write_text('{"not": "a list"}',
                                               encoding="utf-8")
        self.assertIsNone(sbr.load_manifest(fx.base, None, False))


# ---------------------------------------------------------- read-only ----

class ReadOnlyTest(unittest.TestCase):
    def run_tool(self, target, *extra) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, "-B", str(TOOL), str(target), *extra],
            capture_output=True, text=True, timeout=300)

    def test_fixture_tree_unmodified(self):
        fx = Fixture("ro")
        self.addCleanup(fx.cleanup)
        run = Fixture.run(status="guest-exit", rc=0, parsed={
            "exit": {"line": "process-exit", "in": "KERNEL32!ExitProcess",
                     "args": "00000000"},
            "input": input_lines(2, 1), "stats": {"import_calls": "10"}})
        fx.add_save(run)
        fx.add_shots(run, names=("00-a.ppm", "01-b.ppm"))
        fx.add_logs(run, err_lines=['1 f -> eax=00000000 err=126'],
                    stderr_notes=["[d2r] MessageBox: halt"])
        fx.write_report("guest-exit", [run])
        before = fx.snapshot()
        proc = self.run_tool(fx.base)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(before, fx.snapshot())

    @unittest.skipUnless(W12.is_dir(), "frozen w12 boot tree not present")
    def test_frozen_w12_tree_unmodified(self):
        # metadata snapshot of the whole frozen tree: a write would change
        # size/mtime, and the artifact hashes are covered by drift checks.
        def snap():
            state = {}
            for dirpath, dirnames, filenames in os.walk(W12):
                for name in filenames:
                    p = Path(dirpath) / name
                    st = p.stat()
                    state[str(p)] = (st.st_size, st.st_mtime_ns)
            return state
        before = snap()
        proc = self.run_tool(W12 / "frozen" / "build" / "create-world")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(before, snap())


# ------------------------------------------------- real w12 reports ----

@unittest.skipUnless(W12.is_dir(), "frozen w12 boot tree not present")
class RealW12ReportsTest(unittest.TestCase):
    """The existing frozen wave12 reports, read-only."""

    @classmethod
    def setUpClass(cls):
        cls.report = W12 / "frozen" / "build" / "create-world"
        proc = subprocess.run(
            [sys.executable, "-B", str(TOOL), str(cls.report), "--json"],
            capture_output=True, text=True, timeout=600)
        assert proc.returncode == 0, proc.stderr
        cls.summary = json.loads(proc.stdout)

    def test_status_is_guest_exit_and_not_success(self):
        s = self.summary
        self.assertEqual(s["status"], "guest-exit")
        run = s["runs"][0]
        self.assertEqual(run["rc"], 0)
        self.assertIs(run["world_success"], False)
        self.assertIn("NOT world success", run["status_meaning"])

    def test_input_completion(self):
        inp = self.summary["runs"][0]["input"]
        self.assertEqual(
            (inp["steps_total"], inp["steps_executed"]), (39, 34))
        self.assertIs(inp["complete"], False)

    def test_initial_save_present(self):
        report = json.loads((self.report / "report.json").read_text())
        sandbox = Path(report["runs"][0]["sandbox"])
        # Match the summarizer's path resolution. Retained reports can outlive
        # their optional sandbox evidence; an existing sandbox must still
        # contain the expected save or the assertions below should fail.
        if not sandbox.is_dir():
            sandbox = self.report / sandbox
        if not sandbox.is_dir():
            self.skipTest(f"optional W12 sandbox evidence unavailable: {sandbox}")
        saves = self.summary["runs"][0]["initial_saves"]
        self.assertEqual(len(saves), 1)
        self.assertTrue(saves[0]["path"].endswith("FleetHero.d2s"))
        self.assertEqual(saves[0]["size"], 335)

    def test_blocker_is_the_lng_exit(self):
        bl = self.summary["runs"][0]["blocker"]
        self.assertEqual(bl["source"], "guest exit")
        self.assertIn("ExitProcess args=00000000", bl["exit"])
        self.assertTrue(any("Unable to start" in n and "LNG" in n
                            for n in bl["stderr_notes"]))

    def test_screenshots_listed_by_path_only(self):
        shots = self.summary["runs"][0]["screenshots"]
        self.assertGreaterEqual(len(shots), 5)
        for sh in shots:
            self.assertEqual(sorted(sh.keys()), ["path", "size"])
            self.assertNotIn(str(W12), sh["path"])  # shown relative

    def test_frozen_inputs_intact(self):
        d = self.summary["drift"]["frozen_inputs"]
        self.assertEqual(d["checked"], 55)
        self.assertEqual(d["drifted"], [])

    def test_measured_input_drift_still_present_live(self):
        live = self.summary["drift"]["live_manifest"]
        self.assertIsNotNone(live)
        evidence = json.loads(
            (W12 / "evidence.json").read_text(encoding="utf-8"))
        measured = evidence["measured_input_live_drift"]
        self.assertTrue(set(measured).issubset(set(live["changed"])),
                        f"measured inputs no longer drifted: {measured}")

    def test_class_form_watchdog_run(self):
        proc = subprocess.run(
            [sys.executable, "-B", str(TOOL),
             str(W12 / "frozen" / "build" / "class-form"), "--json"],
            capture_output=True, text=True, timeout=600)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        s = json.loads(proc.stdout)
        run = s["runs"][0]
        self.assertEqual((run["status"], run["rc"]), ("blocked", 4))
        self.assertEqual(run["blocker"]["kind"], "timeout")
        self.assertEqual(
            (run["input"]["steps_total"], run["input"]["steps_executed"]),
            (29, 29))
        self.assertIs(run["input"]["complete"], True)
        self.assertEqual(run["initial_saves"], [])

    def test_candidate_run_exposes_lng_loader_line(self):
        proc = subprocess.run(
            [sys.executable, "-B", str(TOOL),
             str(W12 / "candidate" / "build" / "create-world"), "--json"],
            capture_output=True, text=True, timeout=600)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        s = json.loads(proc.stdout)
        err_lines = s["runs"][0]["blocker"]["last_err_lines"]
        self.assertTrue(any("LoadLibraryExA" in ln and "D2.LNG" in ln
                            and "err=126" in ln for ln in err_lines),
                        err_lines)


# ----------------------------------------------------------------- cli ----

class CliTest(unittest.TestCase):
    def run_tool(self, *args) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, "-B", str(TOOL), *args],
            capture_output=True, text=True, timeout=300)

    def test_missing_report_exit_2(self):
        fx = Fixture("cli_missing")
        self.addCleanup(fx.cleanup)
        proc = self.run_tool(str(fx.base / "nope"))
        self.assertEqual(proc.returncode, 2)
        self.assertIn("not found", proc.stderr)

    def test_invalid_json_exit_2(self):
        fx = Fixture("cli_bad")
        self.addCleanup(fx.cleanup)
        (fx.base / "report.json").write_text("{not json")
        proc = self.run_tool(str(fx.base))
        self.assertEqual(proc.returncode, 2)

    def test_json_flag_and_no_drift(self):
        fx = Fixture("cli_json")
        self.addCleanup(fx.cleanup)
        run = Fixture.run(status="guest-exit", rc=0, parsed={
            "exit": {"line": "process-exit", "in": "KERNEL32!ExitProcess",
                     "args": "00000000"}})
        fx.write_report("guest-exit", [run])
        proc = self.run_tool(str(fx.base), "--json", "--no-drift")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        s = json.loads(proc.stdout)
        self.assertNotIn("drift", s)
        self.assertEqual(s["runs"][0]["status"], "guest-exit")

    def test_text_is_default_and_concise(self):
        fx = Fixture("cli_text")
        self.addCleanup(fx.cleanup)
        run = Fixture.run(status="guest-exit", rc=0, parsed={
            "exit": {"line": "process-exit", "in": "KERNEL32!ExitProcess",
                     "args": "00000000"}})
        fx.write_report("guest-exit", [run])
        proc = self.run_tool(str(fx.base), "--no-drift")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("world_success=False", proc.stdout)
        self.assertIn("guest exit", proc.stdout)
        self.assertLess(len(proc.stdout.splitlines()), 30)


if __name__ == "__main__":
    unittest.main(verbosity=2)
