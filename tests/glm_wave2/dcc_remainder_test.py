#!/usr/bin/env python3
"""dcc_remainder_test.py — the dirs {4,8,32} remainder lane (wave 44
glm2-dcc-remainder).

The published DCC pixel strata so far: dirs=1 (DCC_FULL_SWEEP.md, 679
files, exhaustive) and dirs=16 (DCC_DIRS16.md, 14,405-file stratum,
stratified sample). This lane owns the REMAINDER — census-OK DCCs whose
direction count is neither 1 nor 16 (the {4,8,32}-direction monster /
missile animations, 4,204 sha-unique files per the ASSET_SWEEP_FULL
census). Real sweeps run through the documented, resumable driver
build/glm2-dcc-remainder/run_remainder.py (results in
docs/fleet/DCC_REMAINDER.md); THIS suite is the fast tier:

  1. Set algebra on SYNTHETIC state.json fixtures: census-OK/DCC/detail
     parsing, sha256 dedupe with first-archive ownership, the
     dirs not in {1,16} exclusion, on-disk filtering, and the
     heavy-tail-first ordering.
  2. Machinery on an AUTHORED dirs=8 fixture (a remainder-shaped
     direction count): the spot-check golden direction block replicated
     behind an 8-entry offset table, hand-derived numbers exact under
     the production decoder (gcc + clang), the Python oracle, and the
     celview CLI.
  3. REAL tier (SKIP without build/glm2-asset-sweep/state.json): fast
     set-algebra assertions over the actual census population, plus the
     persisted sweep report cross-check when the driver has run.
     A real dual-decoder decode leg is documented OPT-IN: set
     DCC_REMAINDER_REAL=1 (6-file spot subsample); otherwise SKIP so
     the default suite stays fast and budget-free.

Game-derived bytes stay under build/ (gitignored); stdlib only.
Run:  python3 tests/glm_wave2/dcc_remainder_test.py [-v]
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import unittest
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))

import dcc_spotcheck_test as spot  # noqa: E402  (shared machinery)

SWEEP = ROOT / "build" / "glm2-asset-sweep"
LANE = ROOT / "build" / "glm2-dcc-remainder"
OUTBASE = LANE
if LANE.is_dir() and str(LANE) not in sys.path:
    sys.path.insert(0, str(LANE))  # the documented driver's functions

# Mirror the driver's contract (kept local so a driver change that
# breaks this suite cannot hide).
EXCLUDED_DIRS = frozenset({1, 16})


# ------------------------------------------------------------------ #
# Synthetic-fixture helpers (shape of the sweep state, no game bytes) #
# ------------------------------------------------------------------ #

def synth_record(name: str, dirs: int, fpd: int, *, fmt: str = "dcc",
                 verdict: str = "OK", sha: str = "", size: int = 100,
                 detail: str | None = None, full: str | None = None,
                 decoded: int | None = None) -> dict:
    d = detail if detail is not None else (
        f"v=6 dirs={dirs} frames_per_dir={fpd} "
        f"decoded={dirs if decoded is None else decoded}/{dirs} "
        f"streams_exact={dirs}")
    return dict(fmt=fmt, v=verdict, d=d, n=name.replace("/", "\\"),
                sz=size, sha=sha or ("sha-" + name), p=full)


def write_synth_state(tmp: Path, arches: dict[str, list[dict]]) -> None:
    (tmp / "state.json").write_text(json.dumps(
        {"archives": {a: {"records": r} for a, r in arches.items()}}))


class RemainderAlgebra:
    """The driver's set algebra, factored for direct testing.

    Kept as a tiny local re-implementation over the driver's own
    functions (imported below) so tests exercise the REAL code."""

    @staticmethod
    def population(state_path: Path) -> list[dict]:
        import run_remainder as drv  # noqa: PLC0415 (test-local import)
        saved = drv.SWEEP
        drv.SWEEP = state_path.parent
        try:
            return drv.load_population()
        finally:
            drv.SWEEP = saved

    @staticmethod
    def remainder(pop: list[dict]) -> tuple[list[dict], dict]:
        import run_remainder as drv  # noqa: PLC0415
        return drv.remainder_of(pop)


# ------------------------------------------------------------------ #
# 1. Set algebra on synthetic state fixtures                          #
# ------------------------------------------------------------------ #

class DccRemainderAlgebra(unittest.TestCase):
    """Selection + exclusion + dedupe: pure machinery, no census."""

    def setUp(self) -> None:
        self.tmp = Path(os.environ.get("TMPDIR", "/tmp")) / (
            f"dcc-remainder-test-{time.strftime('%Y%m%d-%H%M%S')}-"
            f"{uuid.uuid4().hex[:8]}")
        self.tmp.mkdir(parents=True)
        self.addCleanup(lambda: _rmtree(self.tmp))
        # Fake on-disk files (tiny non-DCC payloads; never decoded).
        for i in range(8):
            (self.tmp / f"f{i}.dcc").write_bytes(b"x" * (i + 1))

    def test_01_parse_and_exclusion(self) -> None:
        """Only census-OK DCCs with parseable detail enter the
        population; dirs in {1,16} are excluded as owned strata."""
        full = str(self.tmp / "f0.dcc")
        write_synth_state(self.tmp, {"d2data": [
            synth_record("data/a.dcc", 8, 10, sha="s8", size=10,
                         full=full),
            synth_record("data/b.dcc", 1, 8, sha="s1", size=11,
                         full=full),
            synth_record("data/c.dcc", 16, 8, sha="s16", size=12,
                         full=full),
            synth_record("data/d.dcc", 32, 1, sha="s32", size=13,
                         full=full),
            synth_record("data/e.dcc", 4, 6, sha="s4", size=14,
                         full=full),
            # rejected shapes:
            synth_record("data/x.dcc", 8, 9, sha="sx", size=15,
                         full=full, verdict="FAIL"),
            synth_record("data/y.dcc", 8, 9, sha="sy", size=16,
                         full=full, fmt="dc6"),
            synth_record("data/z.dcc", 8, 9, sha="sz", size=17,
                         full=full, detail="err=rle overrun"),
        ]})
        pop = RemainderAlgebra.population(self.tmp / "state.json")
        self.assertEqual([c["path"] for c in pop],
                         ["data/a.dcc", "data/b.dcc", "data/c.dcc",
                          "data/d.dcc", "data/e.dcc"])
        rem, alg = RemainderAlgebra.remainder(pop)
        self.assertEqual([c["path"] for c in rem],
                         ["data/e.dcc", "data/d.dcc", "data/a.dcc"])
        self.assertEqual(alg["excluded_by_dirs"], {1: 1, 16: 1})
        self.assertEqual(alg["dirs_census"],
                         {"1": 1, "4": 1, "8": 1, "16": 1, "32": 1})

    def test_02_sha_dedupe_first_archive_owns(self) -> None:
        """A sha256 appearing in several archives is owned by the first
        archive in ARCH_ORDER; duplicates never reach the remainder."""
        full = str(self.tmp / "f1.dcc")
        rows = [
            synth_record("data/dup.dcc", 8, 9, sha="DUP", size=50,
                         full=full),
            synth_record("data/keep.dcc", 32, 4, sha="K1", size=60,
                         full=full),
        ]
        write_synth_state(self.tmp, {
            "d2exp": rows,
            "d2data": [synth_record("data/dup.dcc", 8, 9, sha="DUP",
                                    size=50, full=full)],
        })
        pop = RemainderAlgebra.population(self.tmp / "state.json")
        self.assertEqual([c["path"] for c in pop],
                         ["data/dup.dcc", "data/keep.dcc"])
        self.assertEqual(pop[0]["archive"], "d2data")
        rem, _ = RemainderAlgebra.remainder(pop)
        self.assertEqual(len(rem), 2)
        self.assertEqual(len({c["sha"] for c in rem}), 2)

    def test_03_missing_on_disk_dropped_and_ordering(self) -> None:
        """Records whose extract path is absent leave the population;
        the remainder orders descending size (heavy tail first) with
        path tie-break."""
        here = str(self.tmp / "f2.dcc")
        gone = str(self.tmp / "missing.dcc")
        write_synth_state(self.tmp, {"d2char": [
            synth_record("a/big.dcc", 8, 9, sha="B", size=900,
                         full=here),
            synth_record("a/mid.dcc", 4, 9, sha="M", size=500,
                         full=here),
            synth_record("a/small.dcc", 32, 9, sha="S", size=100,
                         full=here),
            synth_record("a/tie1.dcc", 8, 9, sha="T1", size=700,
                         full=here),
            synth_record("a/tie2.dcc", 8, 9, sha="T2", size=700,
                         full=here),
            synth_record("a/gone.dcc", 8, 9, sha="G", size=9_999,
                         full=gone),
        ]})
        pop = RemainderAlgebra.population(self.tmp / "state.json")
        self.assertNotIn("a/gone.dcc", [c["path"] for c in pop])
        rem, _ = RemainderAlgebra.remainder(pop)
        self.assertEqual([c["path"] for c in rem],
                         ["a/big.dcc", "a/tie1.dcc", "a/tie2.dcc",
                          "a/mid.dcc", "a/small.dcc"])

    def test_04_disjoint_from_published_strata(self) -> None:
        """The remainder filter is disjoint with BOTH published lanes'
        populations by construction: every excluded dirs value is in
        {1, 16} and every kept one is not."""
        full = str(self.tmp / "f3.dcc")
        recs = [synth_record(f"d{i}.dcc", d, 3, sha=f"x{i}", size=i,
                             full=full)
                for i, d in enumerate((1, 4, 8, 16, 32, 64))]
        write_synth_state(self.tmp, {"d2data": recs})
        pop = RemainderAlgebra.population(self.tmp / "state.json")
        rem, alg = RemainderAlgebra.remainder(pop)
        self.assertTrue(all(c["dirs"] not in EXCLUDED_DIRS for c in rem))
        self.assertEqual(set(alg["excluded_by_dirs"]) <= EXCLUDED_DIRS,
                         True)
        self.assertEqual({c["dirs"] for c in rem}, {4, 8, 32, 64})
        self.assertEqual(sum(alg["excluded_by_dirs"].values()),
                         len(pop) - len(rem))


# ------------------------------------------------------------------ #
# 2. Authored dirs=8 fixture (remainder-shaped), hand-derived         #
# ------------------------------------------------------------------ #

NDIRS8 = 8                      # a REMAINDER dirs value (not 1, not 16)
DIR8_BLOCK_BYTES = 56           # the spot-check golden direction block
DIR8_HEADER_BYTES = 15 + 4 * NDIRS8
DIR8_FILE_BYTES = DIR8_HEADER_BYTES + NDIRS8 * DIR8_BLOCK_BYTES
DIR8_ENDPAD = 5                 # 448 - (62 + 21 + 20 + 256 + 84) bits
DIR8_PIXELS = spot.GOLDEN_PIXELS  # the hand-derived 6x6 golden frame


def build_dirs8_dcc(ndirs: int = NDIRS8) -> bytes:
    """Authored multi-direction DCC with a REMAINDER direction count:
    the spot-check golden direction block (6x6, displacement coding
    only, hand-derived pixels) replicated `ndirs` times behind a
    15 + 4*ndirs-byte header. Byte budget hand-counted."""
    w = spot.BW()
    w.put(0, 32)                       # out size coded
    w.put(0, 2)                        # flags: displacement coding only
    for idx in (0, 5, 5, 0, 3, 0, 0):  # crazy indices v0,w,h,x,y,opt,coded
        w.put(idx, 4)
    w.put(6, 8)                        # frame 0: w, h
    w.put(6, 8)
    w.signed(0, 0)                     # xoffset
    w.signed(5, 4)                     # yoffset = 5 (bottom anchor)
    w.put(0, 1)                        # not bottom-up
    w.put(0, 20)                       # pixel-mask stream size
    for i in range(256):               # palette bitmap: raw 0..27, 60
        w.put(1 if i <= 27 or i == 60 else 0, 1)
    for v in (1, 1, 0, 2, 0, 15, 12, 0, 0):  # cell chains A B C D
        w.put(v, 4)
    for c in (0, 0, 0, 0, 0, 2, 2, 0, 0, 2, 2, 0, 0, 0, 0, 0):  # A ring
        w.put(c, 2)
    for c in (0, 0, 0, 1, 0, 1, 0, 0):       # B columns
        w.put(c, 1)
    for _ in range(8):                        # C solid raw-27
        w.put(0, 1)
    w.pad()
    block = bytes(w.buf)
    assert len(block) == DIR8_BLOCK_BYTES, len(block)
    total = 15 + 4 * ndirs + ndirs * len(block)
    buf = bytearray([0x74, 2, ndirs])
    buf += struct.pack("<iii", 1, 1, total)  # fpd, tag, total size coded
    for i in range(ndirs):
        buf += struct.pack("<I", 15 + 4 * ndirs + i * len(block))
    for _ in range(ndirs):
        buf += block
    return bytes(buf)


class DccRemainderMachinery(unittest.TestCase):
    """The dual-decoder protocol on an authored dirs=8 fixture."""

    def test_01_dirs8_fixture_exact_dual_decoder(self) -> None:
        dcc = build_dirs8_dcc()
        self.assertEqual(len(dcc), DIR8_FILE_BYTES)  # hand-counted size
        run = OUTBASE / (f"machinery-{time.strftime('%Y%m%d-%H%M%S')}-"
                         f"{uuid.uuid4().hex[:8]}")
        run.mkdir(parents=True, exist_ok=True)
        self.addCleanup(lambda: _rmtree(run))
        path = run / "dirs8.dcc"
        path.write_bytes(dcc)
        harness = spot.Harness(run)
        want_blob = DIR8_PIXELS * NDIRS8
        for cc in ("gcc", "clang"):
            with self.subTest(compiler=cc):
                rec = harness.decode(path, str(run / f"fix_{cc}"), cc=cc)
                self.assertEqual(rec["header"],
                                 dict(ver=2, dirs=NDIRS8, fpd=1,
                                      total=DIR8_FILE_BYTES))
                self.assertEqual(len(rec["dirs"]), NDIRS8)
                for d in rec["dirs"]:
                    with self.subTest(direction=d["di"], compiler=cc):
                        self.assertEqual((d["w"], d["h"], d["minx"],
                                          d["miny"]), (6, 6, 0, 0))
                        self.assertEqual(d["pal"], 29)
                        self.assertEqual(d["exact"], 1)
                        for name in ("ec", "pm", "et", "rp"):
                            self.assertEqual(d[name], (0, 0))
                        self.assertEqual(d["pcd"],
                                         spot.GOLDEN_PCD_BITS)
                        self.assertEqual(d["endpad"], DIR8_ENDPAD)
                        self.assertEqual(d["nframes"], 1)
                self.assertEqual(len(rec["frames"]), NDIRS8)
                for f in rec["frames"]:
                    self.assertEqual((f["w"], f["h"]), (6, 6))
                    self.assertEqual(f["fnv"],
                                     spot.fnv1a(DIR8_PIXELS))
                self.assertEqual(rec["allbin"], want_blob)
                self.assertEqual((run / f"fix_{cc}.bin").read_bytes(),
                                 DIR8_PIXELS)
        # Independent Python oracle: every direction exact, same blob.
        pdirs, pframes, blob = spot.python_decode(path)
        self.assertEqual(len(pdirs), NDIRS8)
        for pd in pdirs:
            self.assertTrue(pd["st"]["exact"])
            self.assertEqual(pd["st"]["pcd_read"], spot.GOLDEN_PCD_BITS)
            self.assertEqual(spot.python_endpad(
                dcc, spot.celview.dcc_parse(dcc), pd["di"], pd["st"]),
                DIR8_ENDPAD)
        self.assertEqual(blob, want_blob)
        # celview CLI: first and last direction hand-exact.
        for di in (0, NDIRS8 - 1):
            cli = subprocess.run(
                [sys.executable, str(ROOT / "tools" / "celview.py"),
                 "dcc", str(path), "--dir", str(di), "--frame", "0",
                 "--hash"], cwd=ROOT, capture_output=True, text=True,
                timeout=120)
            self.assertEqual(cli.returncode, 0, cli.stderr)
            m = re.search(r"idxhash=([0-9a-f]{8})", cli.stdout)
            self.assertIsNotNone(m, cli.stdout)
            self.assertEqual(int(m.group(1), 16),
                             spot.fnv1a(DIR8_PIXELS))

    def test_02_driver_verify_file_agrees_on_fixture(self) -> None:
        """The driver's verify_file() returns zero errors on the
        authored fixture with census detail attached (the exact
        comparison the sweep runs on real files)."""
        import run_remainder as drv  # noqa: PLC0415
        run = OUTBASE / (f"machinery-{time.strftime('%Y%m%d-%H%M%S')}-"
                         f"{uuid.uuid4().hex[:8]}")
        run.mkdir(parents=True, exist_ok=True)
        self.addCleanup(lambda: _rmtree(run))
        path = run / "dirs8.dcc"
        path.write_bytes(build_dirs8_dcc())
        harness = spot.Harness(run)
        c = dict(archive="synthetic", path="synthetic/dirs8.dcc",
                 full=str(path), ver=2, dirs=NDIRS8, fpd=1,
                 size=len(path.read_bytes()),
                 sha=hashlib.sha256(path.read_bytes()).hexdigest(),
                 detail=f"v=2 dirs={NDIRS8} frames_per_dir=1 "
                        f"decoded={NDIRS8}/{NDIRS8} "
                        f"streams_exact={NDIRS8}")
        errs, row = drv.verify_file(harness, c)
        self.assertEqual(errs, [])
        self.assertEqual(row["verdict"], "AGREE")
        self.assertEqual(row["frames"], NDIRS8)
        self.assertEqual(row["dirs"], NDIRS8)


# ------------------------------------------------------------------ #
# 3. Real tier (SKIP without census evidence; decode = documented     #
#    opt-in via DCC_REMAINDER_REAL=1)                                 #
# ------------------------------------------------------------------ #

def _rmtree(p: Path) -> None:
    shutil.rmtree(p, ignore_errors=True)


class DccRemainderReal(unittest.TestCase):
    """Fast set-algebra over the REAL census population; the persisted
    driver report is cross-checked when present."""

    @classmethod
    def setUpClass(cls) -> None:
        if not (SWEEP / "state.json").is_file():
            raise unittest.SkipTest(
                f"no ASSET_SWEEP_FULL census evidence under "
                f"{SWEEP}/state.json; run tools/asset_sweep_full.py "
                "first (real tier = documented opt-in)")

    def test_01_population_algebra(self) -> None:
        """The real population is sha-unique, fully on disk, splits
        into the two published strata + the {4,8,32} remainder, and the
        remainder is disjoint from both published lanes."""
        sys.path.insert(0, str(LANE))
        import run_remainder as drv  # noqa: PLC0415
        pop = drv.load_population()
        self.assertGreater(len(pop), 0)
        self.assertEqual(len({c["sha"] for c in pop}), len(pop),
                         "population not sha-unique")
        rem, alg = drv.remainder_of(pop)
        self.assertTrue(rem, "empty remainder")
        self.assertTrue(all(c["dirs"] not in EXCLUDED_DIRS
                            for c in rem))
        self.assertEqual(set(alg["excluded_by_dirs"]) <= EXCLUDED_DIRS,
                         True)
        self.assertEqual(sum(alg["excluded_by_dirs"].values()) +
                         len(rem), len(pop))
        self.assertEqual({c["dirs"] for c in rem}, {4, 8, 32})
        # heavy-tail-first ordering contract
        sizes = [c["size"] for c in rem]
        self.assertEqual(sizes, sorted(sizes, reverse=True))
        print(f"\ndcc remainder: population {len(pop)}, excluded "
              f"{alg['excluded_by_dirs']}, remainder {len(rem)} files "
              f"({sum(sizes) / 1e6:.1f} MB)")

    def test_02_persisted_report_cross_check(self) -> None:
        """When the documented driver has run, its report must be
        internally consistent and cover the full remainder (or state
        its budget stop + pending count)."""
        report_p = LANE / "report.json"
        if not report_p.is_file():
            self.skipTest("run_remainder.py has not run yet "
                          "(documented opt-in real sweep)")
        rep = json.loads(report_p.read_text())
        sys.path.insert(0, str(LANE))
        import run_remainder as drv  # noqa: PLC0415
        rem, alg = drv.remainder_of(drv.load_population())
        self.assertEqual(rep["set_algebra"]["population"],
                         len(drv.load_population()))
        self.assertEqual(rep["set_algebra"]["remainder"], len(rem))
        self.assertEqual(rep["compared"] + rep["pending"], len(rem))
        self.assertLessEqual(rep["budget"]["total_s"],
                             rep["budget"]["cap_s"] + 30.0,
                             "run exceeded its wall cap by >30 s")
        by_dirs_frames = sum(v["frames"] for v in
                             rep["by_dirs"].values())
        self.assertEqual(by_dirs_frames, rep["frames"])
        self.assertEqual(rep["agreed"] + rep["disagreed"],
                         rep["compared"])


@unittest.skipUnless(os.environ.get("DCC_REMAINDER_REAL") == "1",
                     "real decode leg is opt-in: DCC_REMAINDER_REAL=1 "
                     "(or run build/glm2-dcc-remainder/run_remainder.py)")
class DccRemainderRealOptIn(unittest.TestCase):
    """6-file dual-decoder spot subsample of the REAL remainder (one
    per dirs value + one per size band extreme). Only under the opt-in
    env; the documented full driver remains the authoritative sweep."""

    def test_01_spot_subsample_agreement(self) -> None:
        sys.path.insert(0, str(LANE))
        import run_remainder as drv  # noqa: PLC0415
        rem, _ = drv.remainder_of(drv.load_population())
        picks: list[dict] = []
        for want in (4, 8, 32):
            picks.append(next(c for c in rem if c["dirs"] == want))
        picks.append(rem[0])                      # largest (heavy tail)
        picks.append(rem[len(rem) // 2])
        picks.append(rem[-1])                     # smallest
        run = OUTBASE / (f"optin-{time.strftime('%Y%m%d-%H%M%S')}-"
                         f"{uuid.uuid4().hex[:8]}")
        run.mkdir(parents=True, exist_ok=True)
        self.addCleanup(lambda: _rmtree(run))
        harness = spot.Harness(run)
        for i, c in enumerate(picks):
            with self.subTest(path=c["path"]):
                errs, row = drv.verify_file(harness, c, tag=f"o{i}")
                self.assertEqual(errs, [],
                                 "dual-decoder disagreement on the "
                                 "opt-in remainder subsample")
                print(f"  opt-in AGREE dirs={row['dirs']} "
                      f"frames={row['frames']} {c['path']}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
