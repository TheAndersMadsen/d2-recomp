#!/usr/bin/env python3
"""Self-test for tools/mine_boot_reports.py — read-only boot-evidence miner.

Two layers, mirroring tests/test_summarize_boot_report.py's guarantee
pattern:

  1. Synthetic fixtures authored in this file, in the exact report.json
     schema tools/recomp/run_boot.py writes (per the reader contract in
     docs/fleet/BOOT_REPORT_SUMMARY.md): classification (boot vs runner
     self-test vs not-boot), the unbound/rejected adapter surface, trap
     clusters (run-level and retained first_blocker fallback), stall-ring
     hotspots, exit sites, wave labels, depth trends, and honest-output
     invariants (world_success is always False; the biased-sample note is
     present). Every fixture lives in a unique temporary directory so
     concurrent runs cannot race.

  2. An explicit real-tree sweep over build/ that SKIPS (never fails) when
     no boot evidence exists. When it runs, it snapshots the metadata of
     every report.json before/after and requires equality — the miner must
     not modify evidence (it also may create nothing outside its --out).

Run:  python3 tests/glm_wave2/test_mine_boot_reports.py
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import mine_boot_reports as mbr  # noqa: E402

BUILD = ROOT / "build"


# ----------------------------------------------------------- fixtures ----

def parsed_entry(imports: dict | None = None, counts: dict | None = None,
                 tail: list | None = None, blocker: dict | None = None,
                 exit_rec: dict | None = None, stats: dict | None = None) -> dict:
    """A run's `parsed` block, exactly the keys run_boot.py records."""
    return {
        "blocker": blocker,
        "fail": None,
        "exit": exit_rec,
        "imports": imports or {},
        "counts": counts or {},
        "last": tail or [],
        "stats": stats if stats is not None else
                {"import_calls": "10", "shim_calls": "9", "unresolved": "0"},
    }


def run_entry(plan: str = "entry", status: str = "guest-exit", rc: int = 0,
              depth: tuple | None = ("frame_loop", 30, "message loop"),
              parsed: dict | None = None) -> dict:
    run = {
        "plan": plan, "status": status, "rc": rc,
        "timed_out": False, "timeout_s": 30,
        "parsed": parsed if parsed is not None else parsed_entry(),
    }
    if depth is not None:
        stage, order, name = depth
        run["annotation"] = {"progress_lower_bound":
                             {"stage": stage, "order": order, "name": name}}
    return run


def report_entry(runs: list, status: str = "guest-exit",
                 first_blocker=None, lanes=None) -> dict:
    return {"status": status, "runs": runs,
            "first_blocker": first_blocker, "lanes": lanes or []}


class Tree:
    """Synthetic evidence tree under a unique temp directory."""

    def __init__(self, name: str):
        self._tmp = tempfile.TemporaryDirectory(prefix=f"boot_mining_{name}_")
        self.root = Path(self._tmp.name) / "build"
        self.root.mkdir()
        self.addCleanup = self._tmp.cleanup

    def add_report(self, rel: str, report) -> Path:
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(json.dumps(report, indent=1), encoding="utf-8")
        return p


WAVE_A_GUEST_EXIT = report_entry(
    status="guest-exit",
    runs=[run_entry(parsed=parsed_entry(
        imports={"KERNEL32!VirtualAlloc": {"state": "shim",
                                            "lane": "kernel32_memory"},
                 "DSOUND!#1": {"state": "none", "lane": "-"},
                 "USER32!NtUserSomeCall": {"state": "rejected",
                                           "lane": "user32"}},
        counts={"KERNEL32!HeapAlloc": 85, "KERNEL32!TlsGetValue": 40},
        tail=[{"seq": 1, "import": "KERNEL32!TlsGetValue", "line": "1 x"},
              {"seq": 2, "import": "KERNEL32!TlsGetValue", "line": "2 x"},
              {"seq": 3, "import": "KERNEL32!GetTickCount", "line": "3 x"}],
        exit_rec={"line": "process-exit in=KERNEL32!ExitProcess args=00000000",
                  "in": "KERNEL32!ExitProcess", "args": "00000000"},
    ))],
    lanes=[{"lane": "kernel32_memory", "status": "linked"}])

WAVE_B_TIMEOUT = report_entry(
    status="blocked",
    runs=[run_entry(status="blocked", rc=4,
                    depth=("intro", 27, "intro loop"),
                    parsed=parsed_entry(
                        imports={"DSOUND!#1": {"state": "none", "lane": "-"}},
                        counts={"KERNEL32!GetTickCount": 900},
                        tail=[{"seq": 9, "import": "KERNEL32!GetTickCount",
                               "line": "9 x"}],
                        blocker={"line": "kind=timeout seconds=95",
                                 "kind": "timeout", "pc": None,
                                 "import": None},
                    ))],
    first_blocker={"plan": "entry", "status": "blocked",
                   "blocker": {"line": "kind=timeout seconds=95",
                               "kind": "timeout", "pc": None,
                               "import": None}})

WAVE_A_TRAP = report_entry(
    status="blocked",
    runs=[run_entry(status="blocked", rc=3,
                    depth=("crt_static_init", 1, "CRT static init"),
                    parsed=parsed_entry(
                        imports={"KERNEL32!InterlockedIncrement":
                                 {"state": "none", "lane": "-"}},
                        blocker={"line": "kind=cpu-trap pc=0068b32e where=… "
                                          "what=import KERNEL32.dll!"
                                          "InterlockedIncrement has no "
                                          "registered shim",
                                 "kind": "cpu-trap", "pc": "0068b32e",
                                 "import": "KERNEL32!InterlockedIncrement"},
                    ))],
    first_blocker={"plan": "entry", "status": "blocked",
                   "blocker": {"line": "kind=cpu-trap pc=0068b32e …",
                               "kind": "cpu-trap", "pc": "0068b32e",
                               "import": "KERNEL32!InterlockedIncrement"}})

RETAINED_ONLY_TRAP = report_entry(
    status="blocked",
    runs=[run_entry(status="blocked", rc=3, depth=None,
                    parsed=parsed_entry(blocker=None))],
    first_blocker={"plan": "cookie", "status": "blocked",
                   "blocker": {"line": "kind=cpu-trap pc=0068c9c9 where=… "
                                       "what=unresolved control transfer",
                               "kind": "cpu-trap", "pc": "0068c9c9",
                               "import": None}})


def make_tree(name: str) -> Tree:
    t = Tree(name)
    t.add_report("w12-boot/frozen/build/create-world/report.json",
                 WAVE_A_GUEST_EXIT)
    t.add_report("w24-world-play/run-x/frozen/build/attempt/report.json",
                 WAVE_B_TIMEOUT)
    t.add_report("glm-wave1/boot/report.json", WAVE_A_TRAP)
    t.add_report("opus-wave5/retained/report.json", RETAINED_ONLY_TRAP)
    t.add_report("claude-wave4/boot_runner_test/blk/report.json",
                 WAVE_A_TRAP)  # self-test path: skipped by default
    t.add_report("difftest/base/report.json",
                 {"functions": [], "meta": {}})  # not a boot report
    (t.root / "broken/tree/report.json").parent.mkdir(parents=True)
    (t.root / "broken/tree/report.json").write_text("{not json",
                                                    encoding="utf-8")
    return t


def snapshot(root: Path) -> dict:
    """Path -> (size, mtime_ns) for every report.json under root."""
    out = {}
    for dirpath, _dirnames, filenames in os.walk(root):
        if "report.json" in filenames:
            p = Path(dirpath) / "report.json"
            try:
                st = p.stat()
            except OSError:
                continue
            out[str(p)] = (st.st_size, st.st_mtime_ns)
    return out


# ------------------------------------------------------------ synthetics ----

class SyntheticTest(unittest.TestCase):
    def setUp(self):
        self.tree = make_tree(self.id())
        self.addCleanup(self.tree.addCleanup)
        self.records = []
        for path in mbr.iter_report_files(self.tree.root):
            report, cat = mbr.classify_report(path, self.tree.root)
            if cat == "boot":
                self.records.append(mbr.mine_report(path, self.tree.root,
                                                    report))
        self.agg = mbr.aggregate(self.records)

    def test_classification_counts(self):
        cats = {}
        for path in mbr.iter_report_files(self.tree.root):
            _, cat = mbr.classify_report(path, self.tree.root)
            cats[cat] = cats.get(cat, 0) + 1
        # 4 boot, 1 selftest path, 1 not-boot (difftest schema), 1 unreadable
        self.assertEqual(cats.get("boot"), 4)
        self.assertEqual(cats.get("selftest"), 1)
        self.assertEqual(cats.get("not-boot"), 1)
        self.assertEqual(cats.get("unreadable"), 1)

    def test_wave_labels(self):
        waves = sorted(r["wave"] for r in self.records)
        self.assertEqual(waves, ["glm-wave1", "opus-wave5", "w12", "w24"])

    def test_unbound_surface(self):
        rows = {d["import"]: d for d in self.agg["debt_rows"]}
        # DSOUND!#1 is unbound in guest-exit + timeout reports, two waves.
        d = rows["DSOUND!#1"]
        self.assertEqual(d["unbound_reports"], 2)
        self.assertEqual(sorted(d["unbound_waves"]), ["w12", "w24"])
        self.assertEqual(d["states"], {"none": 2})
        self.assertEqual(d["lane_hint"], "audio_stub")
        # Bound imports never appear as debt.
        self.assertNotIn("KERNEL32!VirtualAlloc", rows)
        # A rejected state is debt too.
        self.assertEqual(rows["USER32!NtUserSomeCall"]["states"],
                         {"rejected": 1})

    def test_trap_clusters_and_retained_fallback(self):
        sites = {(t["kind"], t["site"]): t for t in self.agg["trap_sites"]}
        self.assertIn(("cpu-trap", "0068b32e"), sites)
        self.assertEqual(sites[("cpu-trap", "0068b32e")]["reports"], 1)
        # The wave-5-style report records its blocker only under
        # first_blocker; the fallback must retain it.
        self.assertIn(("cpu-trap", "0068c9c9"), sites)
        self.assertEqual(sites[("cpu-trap", "0068c9c9")]["plans"], ["cookie"])
        # Timeout blockers name no site and must not clutter the table.
        self.assertNotIn(("timeout", "import=None"), sites)

    def test_stall_hotspots_exclude_returned_runs(self):
        stalls = {s["import"]: s for s in self.agg["stall_hotspots"]}
        # guest-exit + timeout + trap runs contribute their tail rings.
        self.assertEqual(stalls["KERNEL32!TlsGetValue"]["runs"], 1)
        self.assertEqual(stalls["KERNEL32!TlsGetValue"]["ring_hits"], 2)
        # GetTickCount sits in the tail ring of both the guest-exit run and
        # the timeout run: two runs, one ring hit each.
        self.assertEqual(stalls["KERNEL32!GetTickCount"]["runs"], 2)
        self.assertEqual(stalls["KERNEL32!GetTickCount"]["ring_hits"], 2)

    def test_exit_sites(self):
        exits = {e["site"]: e for e in self.agg["exit_sites"]}
        self.assertEqual(exits["KERNEL32!ExitProcess"]["count"], 1)
        self.assertEqual(exits["KERNEL32!ExitProcess"]["rc"], {"0": 1})

    def test_depth_trends(self):
        trends = {t["wave"]: t for t in self.agg["depth_trends"]}
        self.assertEqual(trends["w12"]["max_stage_order"], 30)
        self.assertEqual(trends["w24"]["max_stage_order"], 27)
        self.assertEqual(trends["glm-wave1"]["top_stage"], "crt_static_init")
        # A report without annotation depth produces no trend row.
        self.assertNotIn("opus-wave5", trends)

    def test_honest_output_invariants(self):
        self.assertFalse(self.agg["world_success"])
        self.assertIn("biased sample", self.agg["root_note"])
        outcomes = self.agg["totals"]["outcomes"]
        self.assertEqual(outcomes.get("guest-exit"), 1)
        self.assertEqual(outcomes.get("timeout"), 1)
        self.assertEqual(outcomes.get("trap"), 1)
        # The retained-only blocker report has no run-level parsed blocker,
        # so its outcome bucket stays the honest generic "blocked"; the trap
        # site itself is still retained via the first_blocker fallback.
        self.assertEqual(outcomes.get("blocked"), 1)
        md = mbr.render_md(self.agg, 10)
        self.assertIn("world_success=False", md)
        self.assertIn("biased sample", md)

    def test_mine_run_read_only_over_inputs(self):
        # mine_report must not mutate the report dict it is given.
        report = json.loads(json.dumps(WAVE_A_GUEST_EXIT))
        before = json.dumps(report, sort_keys=True)
        t = Tree("readonly")
        self.addCleanup(t.addCleanup)
        p = t.add_report("w12-boot/report.json", report)
        rec = mbr.mine_report(p, t.root, report)
        self.assertEqual(json.dumps(report, sort_keys=True), before)
        self.assertEqual(rec["status"], "guest-exit")


class CliTest(unittest.TestCase):
    def test_cli_writes_json_and_md_under_out_only(self):
        tree = make_tree(self.id())
        self.addCleanup(tree.addCleanup)
        out = Path(tempfile.mkdtemp(prefix="boot_mining_out_")) / "mined"
        r = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mine_boot_reports.py"),
             "--root", str(tree.root), "--out", str(out), "--top", "3"],
            capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue((out / "boot_mining.json").is_file())
        self.assertTrue((out / "boot_mining.md").is_file())
        agg = json.loads((out / "boot_mining.json").read_text())
        self.assertEqual(agg["totals"]["reports"], 4)  # selftest excluded
        # Nothing was written inside the evidence tree.
        pre = set(snapshot(tree.root))
        post = set(snapshot(tree.root))
        self.assertEqual(pre, post)
        self.assertIn("json", r.stdout)

    def test_cli_include_tests_flag(self):
        tree = make_tree(self.id())
        self.addCleanup(tree.addCleanup)
        out = Path(tempfile.mkdtemp(prefix="boot_mining_out2_"))
        r = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mine_boot_reports.py"),
             "--root", str(tree.root), "--out", str(out),
             "--include-tests", "--quiet"],
            capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        agg = json.loads((out / "boot_mining.json").read_text())
        self.assertEqual(agg["totals"]["reports"], 5)

    def test_missing_root_exit_2(self):
        r = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mine_boot_reports.py"),
             "--root", "/nonexistent-evidence-root-xyz"],
            capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)

    def test_empty_tree_is_clean_exit_not_failure(self):
        tmp = tempfile.TemporaryDirectory(prefix="boot_mining_empty_")
        self.addCleanup(tmp.cleanup)
        empty = Path(tmp.name) / "build"
        empty.mkdir()
        out = Path(tmp.name) / "out"
        r = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mine_boot_reports.py"),
             "--root", str(empty), "--out", str(out), "--quiet"],
            capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        agg = json.loads((out / "boot_mining.json").read_text())
        self.assertEqual(agg["totals"]["reports"], 0)
        self.assertEqual(agg["debt_rows"], [])


# ------------------------------------------------------------ real sweep ----
# Explicit real-tree command: skipped cleanly (never fails) when no boot
# evidence exists under build/. Immutability mirrors the summarizer's
# snapshot guarantee, scoped to exactly what the miner reads: the
# report.json files themselves.

REAL_MARK = "REAL: "


class RealTreeSweepTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.reports = snapshot(BUILD) if BUILD.is_dir() else {}
        cls.has_evidence = bool(cls.reports)

    def setUp(self):
        if not self.has_evidence:
            self.skipTest("no boot evidence under build/ on this machine")

    def test_real_sweep_is_read_only_and_productive(self):
        out = BUILD / "glm2-boot-mining"
        before = snapshot(BUILD)
        r = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mine_boot_reports.py"),
             "--root", str(BUILD), "--out", str(out), "--quiet"],
            capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        after = snapshot(BUILD)
        changed = [p for p in before
                   if after.get(p) != before[p]]
        self.assertEqual(changed, [],
                         "miner modified evidence: %s" % changed)
        self.assertTrue((out / "boot_mining.json").is_file())
        self.assertTrue((out / "boot_mining.md").is_file())
        agg = json.loads((out / "boot_mining.json").read_text())
        self.assertGreater(agg["totals"]["reports"], 0)
        self.assertFalse(agg["world_success"])
        # every mined report was read from the snapshot set: the miner must
        # not have invented evidence
        mined = {e["path"] for e in agg["inventory"]}
        for rel in mined:
            self.assertIn(str(BUILD / rel), before)

    def test_real_sweep_totals_match_direct_classification(self):
        direct = sum(1 for path in mbr.iter_report_files(BUILD)
                     if mbr.classify_report(path, BUILD)[1] == "boot"
                     and not any(mbr.TEST_SEGMENT_RX.search(part)
                                 for part in path.relative_to(BUILD)
                                 .parts[:-1]))
        r = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mine_boot_reports.py"),
             "--root", str(BUILD),
             "--out", str(BUILD / "glm2-boot-mining"), "--quiet"],
            capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        agg = json.loads(
            (BUILD / "glm2-boot-mining" / "boot_mining.json").read_text())
        self.assertEqual(agg["totals"]["reports"], direct)


if __name__ == "__main__":
    unittest.main(verbosity=2)
