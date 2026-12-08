#!/usr/bin/env python3
"""dcc16_verify_test.py — tests for the tracked dirs=16 DCC sweep driver.

Lane: wave 46 W46_DCC16 (tools/dcc16_verify.py). The driver promotes the
prunable wave 44 full-sweep machinery to a tracked, resumable tool with
hashed decoder/input identities. Three legs:

  1. Machinery on synthetics (always runs): STRICT dirs==16 population
     filter — dirs in {1,4,8,32} (incl. the 4,204-file remainder tail)
     and substring accidents never qualify; resume predicate (AGREE +
     full-sha identity); decoder-id stability + drift detection;
     plan() acceptance/seed/drift accounting; spread-probe selection;
     rollup math; budget-stop + resume semantics driven END-TO-END on
     an authored fixture through the REAL dual-decoder path.
  2. Authored dirs=16 fixture (always runs): the hand-derived
     16-direction DCC through the driver's verify_with (lane.verify_sample):
     C == Python byte-identical, full-sha row identity.
  3. Real stratum (SKIP-never-FAIL without census evidence): population
     math vs the wave 2 selector + a bounded live probe (3 census files
     through the driver, isolated runtree — the lane state is untouched).

No completion claim about the 14,405-file stratum is made by this suite;
the sweep's own report (build/w46-dcc16_sweep/report.json) carries the
exact live/seeded/pending split.
"""
from __future__ import annotations

import hashlib
import json
import os
import shutil
import sys
import tempfile
import time
import unittest
from unittest import mock
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))
sys.path.insert(0, str(ROOT / "tools"))

import dcc_dirs16_test as lane  # noqa: E402  (machinery + fixture builder)
import dcc_spotcheck_test as spot  # noqa: E402  (harness)
import dcc16_verify as drv  # noqa: E402  (driver under test)

OUTBASE = ROOT / "build" / "w47-dcc16-provenance"
OUTBASE.mkdir(parents=True, exist_ok=True)
FIXTURE_DETAIL = ("v=2 dirs=16 frames_per_dir=1 decoded=16/16 "
                  "streams_exact=16")


def _tmp_rec(arch: str, tmp: Path, name: str, detail: str,
             fmt: str = "dcc", v: str = "OK",
             sha: str | None = None) -> dict:
    """A census record whose payload is a real tiny temp file."""
    p = tmp / name
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(b"DCC16-FAKE-" + name.encode())
    return dict(arch=arch, rec=dict(
        fmt=fmt, v=v, d=detail, n=name.replace("/", "\\"), sz=p.stat().st_size,
        sha=sha if sha is not None else hashlib.sha256(
            p.read_bytes()).hexdigest(), p=str(p)))


def _cand(arch: str, rec: dict) -> dict | None:
    return lane.parse_record(arch, rec)


def good_row(**kw) -> dict:
    row = dict(verdict="AGREE", frames=16, fpd=1, dirs=16, size=100,
               sha256="ab" * 32, census_sha="ab" * 32,
               path="unit.dcc", archive="d2char", detail=FIXTURE_DETAIL,
               endpad_max=5, pal0=4, box0="6x6", fnv_all="1234abcd", origin="live")
    row.update(kw)
    return row


class Dcc16Machinery(unittest.TestCase):
    """Leg 1: synthetic machinery tests; no census needed."""

    def test_01_population_strict_dirs16(self) -> None:
        """population_from: ONLY exact dirs=16 census-OK dcc; the
        dirs in {1,4,8,32} tail strata and substring accidents are
        excluded; dedupe is first-archive-owns."""
        tmp = Path(tempfile.mkdtemp(dir=OUTBASE, prefix="synth-"))
        self.addCleanup(shutil.rmtree, tmp, True)
        keep = _tmp_rec("d2char", tmp, "a/unit.dcc",
                        "v=6 dirs=16 frames_per_dir=8 decoded=16/16 "
                        "streams_exact=16")
        tail = [  # the remainder strata + substring accidents
            _tmp_rec("d2data", tmp, "b/one.dcc",
                     "v=6 dirs=1 frames_per_dir=8 decoded=1/1 "
                     "streams_exact=1"),
            _tmp_rec("d2data", tmp, "c/four.dcc",
                     "v=6 dirs=4 frames_per_dir=8 decoded=4/4 "
                     "streams_exact=4"),
            _tmp_rec("d2data", tmp, "d/eight.dcc",
                     "v=6 dirs=8 frames_per_dir=8 decoded=8/8 "
                     "streams_exact=8"),
            _tmp_rec("d2data", tmp, "e/thirtytwo.dcc",
                     "v=6 dirs=32 frames_per_dir=8 decoded=32/32 "
                     "streams_exact=32"),
            _tmp_rec("d2data", tmp, "f/sub160.dcc",
                     "v=6 dirs=160 frames_per_dir=8 decoded=160/160 "
                     "streams_exact=160"),
            _tmp_rec("d2data", tmp, "g/notok.dcc",
                     "v=6 dirs=16 frames_per_dir=8 decoded=16/16 "
                     "streams_exact=16", v="TRUNCATED"),
            _tmp_rec("d2data", tmp, "h/dc6.dcc",
                     "v=6 dirs=16 frames_per_dir=8 decoded=16/16 "
                     "streams_exact=16", fmt="dc6"),
        ]
        dup = _tmp_rec("d2exp", tmp, "z/unit.dcc", keep["rec"]["d"],
                       sha=keep["rec"]["sha"])  # same bytes, later archive
        archives = {"d2char": dict(records=[keep["rec"]]),
                    "d2data": dict(records=[t["rec"] for t in tail]),
                    "d2exp": dict(records=[dup["rec"]])}
        pop = drv.population_from(archives)
        self.assertEqual([c["path"] for c in pop], ["a/unit.dcc"],
                         "strict dirs==16 filter failed")
        # first archive in ARCH_ORDER owns a sha (d2char beats d2exp)
        both = drv.population_from(
            {"d2exp": dict(records=[dup["rec"]]),
             "d2char": dict(records=[keep["rec"]])})
        self.assertEqual([c["archive"] for c in both], ["d2char"])
        self.assertEqual(len(pop), len({c["sha"] for c in pop}))

    def test_02_resume_predicate_and_decoder_id(self) -> None:
        """row_valid: ONLY AGREE + byte-identical full sha256. decoder_id:
        stable across calls, changes when any linked source changes."""
        row = good_row(sha256="ab" * 32)
        self.assertTrue(drv.row_valid(row, "ab" * 32))
        for bad in (None, [], "AGREE", 7, True, {},
                    dict(row, verdict="DISAGREE"),
                    dict(row, sha256="ab" * 4, census_sha="ab" * 4),
                    dict(row, frames="16"), dict(row, frames=True),
                    dict(row, frames=-16), dict(row, fpd=2),
                    dict(row, endpad_max=8), dict(row, fnv_all=[]),
                    dict(row, box0=None), dict(row, errors=["failed"])):
            with self.subTest(row=bad):
                self.assertFalse(drv.row_valid(bad, "ab" * 32, "ab" * 32))
        self.assertFalse(drv.row_valid(row, "cd" * 32))
        self.assertFalse(drv.row_valid(good_row(sha256="z" * 64), "z" * 64))
        d1, d2 = drv.decoder_id(), drv.decoder_id()
        self.assertEqual(d1, d2, "decoder id not deterministic")
        self.assertGreater(len(d1["sources"]), len(drv.DECODER_SOURCES))
        for name in ("runtime/include/d2r/dcc.h", "runtime/include/d2r/d2pal.h",
                     "runtime/include/d2r/video_driver.h",
                     "runtime/include/d2r/address_space.h", "tools/mpq.py",
                     "tools/asset_sweep_full.py", "tools/asset_census.py"):
            self.assertIn(name, d1["sources"])
        self.assertIn("runtime/src/dcc.c", d1["sources"])
        saved = drv.DECODER_SOURCES
        try:
            fd, tpath = tempfile.mkstemp(suffix=".c", dir=OUTBASE)
            probe = Path(tpath)
            self.addCleanup(os.unlink, tpath)
            probe.write_bytes(b"int x;\n")
            drv.DECODER_SOURCES = (probe,) + saved[1:]
            d3 = drv.decoder_id()
            self.assertNotEqual(d1["combined"], d3["combined"],
                                "decoder drift undetected")
        finally:
            drv.DECODER_SOURCES = saved

    def test_03_plan_identity_and_drift(self) -> None:
        """plan(): fresh-hash acceptance for mine + seed rows, stale-sha
        seeds dropped, census-sha drift flagged."""
        tmp = Path(tempfile.mkdtemp(dir=OUTBASE, prefix="synth-"))
        self.addCleanup(shutil.rmtree, tmp, True)
        recs = [_tmp_rec("d2char", tmp, f"{i}/f.dcc", FIXTURE_DETAIL)
                for i in ("a", "b", "c")]
        archives = {"d2char": dict(records=[r["rec"] for r in recs])}
        pop = drv.population_from(archives)
        self.assertEqual(len(pop), 3)
        fresh = {c["path"]: hashlib.sha256(
            Path(c["full"]).read_bytes()).hexdigest() for c in pop}
        mine = {pop[0]["path"]: good_row(**pop[0], sha256=fresh[pop[0]["path"]],
                                               census_sha=pop[0]["sha"])}
        seed = {c["path"]: good_row(**c, sha256=fresh[c["path"]],
                                    census_sha=c["sha"]) for c in pop[1:]}
        seed["c/f.dcc"]["sha256"] = "de" * 32
        accepted, pending, drift, dropped = drv.plan(pop, mine, seed)
        self.assertEqual(sorted(accepted),
                         ["a/f.dcc", "b/f.dcc"])
        self.assertEqual(accepted["a/f.dcc"]["origin"], "live")
        self.assertEqual(accepted["b/f.dcc"]["origin"], "seed")
        self.assertEqual([c["path"] for c in pending], ["c/f.dcc"])
        self.assertEqual(dropped, 1)
        self.assertEqual(drift, [], "no drift expected")
        # census sha drift: record claims different bytes
        pop[0]["sha"] = "ff" * 32
        _, _, drift, _ = drv.plan(pop, mine, seed)
        self.assertEqual(drift, ["a/f.dcc"])

    def test_provenance_gate_drift_seed_and_legacy(self) -> None:
        tmp = Path(tempfile.mkdtemp(dir=OUTBASE, prefix="provenance-"))
        self.addCleanup(shutil.rmtree, tmp, True)
        rec = _tmp_rec("d2char", tmp, "unit.dcc", FIXTURE_DETAIL)
        c = _cand(**rec)
        dec = drv.decoder_id()
        row = good_row(**c, sha256=c["sha"], census_sha=c["sha"])
        envelope = dict(schema=drv.EVIDENCE_SCHEMA, decoder_id=dec,
                        files={c["path"]: row})
        seed = tmp / "seed.json"
        seed.write_text(json.dumps(envelope))
        out = tmp / "out"
        rep = drv.run(out, seed_path=seed, budget_s=0, workers=1,
                      probe_n=0, pop=[dict(c)])
        self.assertEqual(rep["status"], "COMPLETE")
        self.assertEqual(rep["seeded"], 1)
        rep = drv.run(out, budget_s=0, workers=1, probe_n=0, pop=[dict(c)])
        self.assertEqual(rep["status"], "COMPLETE")
        self.assertEqual(rep["live_verified"]["files"], 0)
        forced = drv.run(tmp / "forced", seed_path=seed, budget_s=0,
                         workers=1, probe_n=1, pop=[dict(c)])
        self.assertEqual(forced["agreed"], 0)
        self.assertEqual(forced["pending_count"], 1)
        # Both old state AND unchanged seed must fail after decoder drift.
        changed = dict(dec, combined="0" * 64)
        with mock.patch.object(drv, "decoder_id", return_value=changed):
            rep = drv.run(out, seed_path=seed, budget_s=0, workers=1,
                          probe_n=0, pop=[dict(c)])
        self.assertEqual(rep["pending_count"], 1)
        self.assertEqual(rep["agreed"], 0)
        self.assertEqual(seed.read_text(), json.dumps(envelope))
        self.assertTrue(list((out / "history").glob("state-*.json")))
        for bad in ([], dict(envelope, schema=1),
                    dict(envelope, files=[]),
                    dict(envelope, decoder_id=dict(dec, sources={})),
                    dict(decoder_id=dec, files={c["path"]: row})):
            self.assertEqual(drv.evidence_files(bad, dec)[0], {})
        # Even a matching envelope cannot launder legacy prefix evidence.
        envelope["files"][c["path"]] = dict(row, sha256=c["sha"][:8],
                                              census_sha=c["sha"][:8])
        seed.write_text(json.dumps(envelope))
        rep = drv.run(tmp / "legacy", seed_path=seed, budget_s=0,
                      workers=1, probe_n=0, pop=[dict(c)])
        self.assertEqual(rep["pending_count"], 1)
        self.assertEqual(rep["seed_rows_dropped_on_identity"], 1)

    def test_hung_worker_budget(self) -> None:
        tmp = Path(tempfile.mkdtemp(dir=OUTBASE, prefix="hung-"))
        self.addCleanup(shutil.rmtree, tmp, True)
        def hang(_):
            import subprocess
            child = subprocess.Popen(["sleep", "30"])
            (tmp / "child.pid").write_text(str(child.pid))
            time.sleep(30)
        start = time.monotonic()
        with mock.patch.object(drv, "_worker_init", side_effect=hang):
            self.assertEqual(list(drv.bounded_rows([{}], tmp, 1,
                                                  start + 0.15)), [])
        self.assertLess(time.monotonic() - start, 3)
        self.assertTrue((tmp / "child.pid").exists())
        pid = (tmp / "child.pid").read_text()
        procstat = Path(f"/proc/{pid}/stat")
        if procstat.exists():
            self.assertEqual(procstat.read_text().split()[2], "Z",
                             "descendant still executing after budget")

    def test_source_drift_and_malformed_seed_probe(self) -> None:
        tmp = Path(tempfile.mkdtemp(dir=OUTBASE, prefix="drift-"))
        self.addCleanup(shutil.rmtree, tmp, True)
        rec = _tmp_rec("d2char", tmp, "unit.dcc", FIXTURE_DETAIL)
        c = _cand(**rec)
        row = good_row(**c, sha256=c["sha"], census_sha=c["sha"])
        dec = drv.decoder_id()
        seed = tmp / "seed.json"
        seed.write_text(json.dumps(dict(schema=drv.EVIDENCE_SCHEMA,
                        decoder_id=dec, files={c["path"]: "malformed"})))
        with mock.patch.object(drv, "bounded_rows", return_value=iter([(c, row)])):
            rep = drv.run(tmp / "probe", seed_path=seed, budget_s=1,
                          workers=1, probe_n=1, pop=[c])
        self.assertEqual(rep["status"], "COMPLETE")
        with mock.patch.object(drv, "decoder_id", side_effect=[dec, dict(dec, combined="x")]):
            rep = drv.run(tmp / "probe", budget_s=0, workers=1,
                          probe_n=0, pop=[dict(c)])
        self.assertEqual(rep["status"], "SOURCE_DRIFT")
        self.assertEqual(rep["pending_count"], 1)
        self.assertEqual(rep["agreed"], 0)
        self.assertTrue(list((tmp / "probe").glob("invalidated-*.json")))

    def test_04_probe_pick_spread(self) -> None:
        """probe_pick: deterministic, smallest file per fpd stratum,
        stride top-up to N, safe on empty."""
        def c(path: str, fpd: int, size: int) -> dict:
            return dict(path=path, fpd=fpd, size=size)
        pop = [c("big8.dcc", 8, 900_000), c("small8.dcc", 8, 2_000),
               c("a16.dcc", 16, 50_000), c("b16.dcc", 16, 60_000),
               c("x1.dcc", 1, 700_000), c("y1.dcc", 1, 800_000)]
        again = drv.probe_pick(pop, 4)
        self.assertEqual([x["path"] for x in again],
                         [x["path"] for x in drv.probe_pick(pop, 4)],
                         "probe not deterministic")
        self.assertEqual({x["path"] for x in again[:3]},
                         {"small8.dcc", "a16.dcc", "x1.dcc"},
                         "must pick the size-bounded probe per fpd")
        self.assertEqual(len(again), 4)
        self.assertEqual({x["fpd"] for x in again}, {1, 8, 16},
                         "probe must spread across fpd strata")
        self.assertEqual(len(drv.probe_pick(pop, 99)), 6,
                         "n above population caps at the population")
        self.assertEqual(len(drv.probe_pick(pop, 5)), 5, "n cap")
        self.assertEqual(drv.probe_pick([], 5), [])
        self.assertEqual(drv.probe_pick(pop, 0), [])

    def test_05_rollup(self) -> None:
        rows = [dict(fpd=8, band="8-32K", archive="d2char", frames=16,
                     verdict="AGREE"),
                dict(fpd=8, band="8-32K", archive="d2char", frames=16,
                     verdict="DISAGREE"),
                dict(fpd=16, band="<8K", archive="d2data", frames=32,
                     verdict="AGREE")]
        by_fpd = drv.rollup(rows, "fpd")
        self.assertEqual(by_fpd["8"], dict(files=2, frames=32, agree=1))
        self.assertEqual(by_fpd["16"], dict(files=1, frames=32, agree=1))
        by_arch = drv.rollup(rows, "archive", by_files_desc=True)
        self.assertEqual(list(by_arch), ["d2char", "d2data"])


class Dcc16DriverEndToEnd(unittest.TestCase):
    """Leg 1b + 2: authored fixture through the REAL driver path —
    budget-stop/resume semantics and verify_with, gcc+clang compiled."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.tree = OUTBASE / f"e2e-{time.strftime('%Y%m%d-%H%M%S')}" \
                            f"-{uuid.uuid4().hex[:8]}"
        cls.tree.mkdir(parents=True, exist_ok=True)
        dcc = lane.build_dirs16_dcc()
        cls.sha = hashlib.sha256(dcc).hexdigest()
        cls.fixtures = []
        for i in range(3):
            p = cls.tree / f"unit{i}.dcc"
            p.write_bytes(dcc)
            cls.fixtures.append(dict(
                archive="d2char", path=f"unit{i}.dcc", full=str(p),
                fpd=1, size=len(dcc), sha=cls.sha, detail=FIXTURE_DETAIL))
        cls.harness = spot.Harness(cls.tree)

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.tree, ignore_errors=True)

    def _run(self, budget_s: float, probe_n: int = 0) -> dict:
        return drv.run(runtree=self.tree / "state-tree",
                       budget_s=budget_s, workers=1, probe_n=probe_n,
                       limit=None,
                       pop=[dict(c) for c in self.fixtures])

    def test_01_verify_with_authored_fixture(self) -> None:
        """verify_with: the hand-derived fixture is AGREE with full-sha
        row identity; errors empty means C == Python byte-identical."""
        c = dict(self.fixtures[0], sha_now=self.sha)
        row = drv.verify_with(self.harness, c)
        self.assertEqual(row["verdict"], "AGREE", row.get("errors"))
        self.assertEqual(row["frames"], 16)
        self.assertEqual(row["sha256"], self.sha)
        self.assertEqual(len(row["sha256"]), 64, "full-sha identity")
        self.assertEqual(row["box0"], "6x6")
        self.assertEqual(row["endpad_max"], 5)
        self.assertEqual(row["dirs"], 16)

    def test_02_budget_stop_then_resume_complete(self) -> None:
        """End-to-end on synthetics: a tiny budget stops early with the
        exact remainder pending (state persisted); a rerun resumes the
        saved row and completes the rest — pending 0."""
        # Fresh tree: neutralize the class tree's possible leftovers.
        for old in (self.tree / "state-tree").glob("*"):
            old.unlink()
        rep1 = self._run(budget_s=0.05)
        self.assertEqual(rep1["status"], "BUDGET_STOP",
                         "0.05s must not cover the harness compile+3 files")
        self.assertEqual(rep1["population"], 3)
        self.assertLess(rep1["compared"], 3)
        self.assertEqual(rep1["pending_count"],
                         3 - rep1["compared"])
        self.assertGreater(rep1["budget"]["wall_s"], 0)
        state = json.loads((self.tree / "state-tree" / "state.json")
                           .read_text())
        self.assertIn("runtime/src/dcc.c", state["decoder_id"]["sources"])
        rep2 = self._run(budget_s=120.0)
        self.assertEqual(rep2["status"], "COMPLETE")
        self.assertEqual(rep2["compared"], 3)
        self.assertEqual(rep2["agreed"], 3)
        self.assertEqual(rep2["pending_count"], 0)
        self.assertEqual(rep2["disagreed"], 0)
        rep3 = self._run(budget_s=0)
        self.assertEqual(rep3["status"], "COMPLETE")
        self.assertEqual(rep3["live_verified"]["files"], 0)
        self.assertGreaterEqual(rep2["budget"]["wall_s"], 0)


class Dcc16RealStratum(unittest.TestCase):
    """Leg 3: real census math + bounded live probe (SKIP-never-FAIL)."""

    pop: list[dict]

    @classmethod
    def setUpClass(cls) -> None:
        cls.pop = drv.load_population()
        if not cls.pop:
            raise unittest.SkipTest(
                f"no dirs=16 census evidence under {lane.SWEEP}/state.json"
                "; run tools/asset_sweep_full.py first (SKIP is correct "
                "when the private corpus is absent)")

    def test_01_population_matches_wave2_selector(self) -> None:
        """The tracked strict filter selects EXACTLY the wave 2 dirs=16
        candidate set; every member is dirs-exactly-16 in its detail."""
        want = lane.load_candidates()
        self.assertEqual({c["path"] for c in self.pop},
                         {c["path"] for c in want},
                         "tracked population drifted from the selector")
        for c in self.pop:
            m = drv.DIRS16_RE.search(c["detail"])
            self.assertIsNotNone(m)
            self.assertEqual(int(m.group(1)), 16)

    def test_02_bounded_live_probe(self) -> None:
        """3 census files through the driver's full dual-decoder path in
        an isolated runtree (lane state untouched): live AGREE, exact
        pending accounting for the rest. Bounded, NOT a coverage claim."""
        tree = OUTBASE / f"probe-{time.strftime('%Y%m%d-%H%M%S')}" \
                         f"-{uuid.uuid4().hex[:8]}"
        try:
            rep = drv.run(runtree=tree, budget_s=60.0, workers=2,
                          probe_n=0, limit=3)
            self.assertEqual(rep["population"], len(self.pop))
            self.assertEqual(rep["compared"], 3)
            self.assertEqual(rep["agreed"], 3, rep)
            self.assertEqual(rep["live_verified"]["files"], 3)
            self.assertEqual(rep["pending_count"], len(self.pop) - 3)
            self.assertFalse(rep["probe_mismatch"])
            self.assertFalse(rep["census_sha_drift"])
            self.assertEqual(len(rep["pending"]),
                             rep["pending_count"])
        finally:
            print(f"real probe evidence: {tree}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
