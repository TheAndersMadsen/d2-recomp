#!/usr/bin/env python3
"""dcc_tail_test.py — wave 45 audit of the completed DCC dirs{4,8,32}
remainder tail (w45-dcc_tail).

The remainder was exhaustively pixel-verified in wave 44
(docs/fleet/DCC_REMAINDER.md; resumable driver + sha-keyed state under
build/glm2-dcc-remainder/, gitignored). 4,204 unique census-OK files /
387,876 frames, dual-decoder agreement 4,204/4,204. This lane does NOT
re-decode that corpus — the wave 44 state is the record — it audits the
persisted evidence at the current HEAD and live-compares only what it
actually compares:

  1. Set algebra re-derived from the LIVE ASSET_SWEEP_FULL census
     (tracked parse code here, not the prunable build/ driver): the
     dirs-not-in-{1,16} remainder must still be exactly 4,204 files,
     disjoint from the DCC_FULL_SWEEP (dirs=1) and DCC_DIRS16 (dirs=16)
     strata by the filter, matching the frozen wave 44 numbers.
  2. Persisted sweep state audit (zero decode): the state must cover
     the remainder EXACTLY (same path set, no gaps, no extras), every
     row verdict AGREE, sha256-unique rows, zero census-sha drift, and
     the frozen frame totals; report.json must say pending=0,
     budget_stop=false, agreement 100.000%. A census/state drift fails
     loudly instead of passing stale numbers.
  3. Bounded live probe (default-on, ~2.8 KB of art): the SMALLEST
     remainder file of each dirs value through the FULL dual-decoder
     protocol at the current HEAD, with decode coverage and pixel
     equivalence checked as two SEPARATE layers:
       decode layer  — frame counts C == Python == dirs*fpd, census
                       detail cross-check, streams_exact == 1,
                       sub-stream reads == declared, endpad C == Python
                       in [0, 8);
       pixel layer   — per-frame dims + FNV-1a equality, the
                       BYTE-IDENTICAL full pixel blob (gcc vs Python,
                       and clang vs gcc), plus the live
                       row's identity fields equal to the persisted
                       wave 44 row (sha256, box0, endpad_max, fnv_all).
     Only these 3 files carry live agreement evidence at this HEAD;
     the full-corpus claim rests on the wave 44 state, not on this
     probe.

Skips (no census state / no extract on disk / no C compiler) are SKIP,
never FAIL. Game bytes stay under build/ (gitignored); stdlib only.
Run:  python3 tests/glm_wave45/dcc_tail_test.py [-v]
"""
from __future__ import annotations

import hashlib
import json
import re
import shutil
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
STATE = LANE / "state.json"
REPORT = LANE / "report.json"
OUTBASE = ROOT / "build" / "w45-dcc_tail"

# Frozen wave 44 headline (docs/fleet/DCC_REMAINDER.md, run 2026-10-08,
# snapshot build/w45-dcc_tail/report-w44-fresh.json).
FROZEN = dict(population=21487, remainder=4204, frames=387876,
              excluded={1: 2878, 16: 14405},
              by_dirs={4: (54, 3212), 8: (4102, 374872), 32: (48, 9792)})

# The driver's census contract, mirrored locally so this suite stays
# independent of the prunable build/ tree.
ARCH_ORDER = ("d2data", "d2char", "d2exp", "patch_d2_114b",
              "patch_d2_114d", "priv_files")
EXCLUDED_DIRS = {1, 16}
DETAIL_RE = re.compile(r"v=(\d+) dirs=(\d+) frames_per_dir=(\d+)"
                       r" decoded=(\d+)/(\d+) streams_exact=(\d+)")


def parse_record(arch: str, rec: dict) -> dict | None:
    """Sweep record -> census-OK DCC candidate, else None."""
    if rec.get("fmt") != "dcc" or rec.get("v") != "OK":
        return None
    m = DETAIL_RE.search(rec.get("d") or "")
    if not m:
        return None
    full = rec.get("p")
    if not full or not Path(full).is_file():
        return None
    return dict(archive=arch, path=rec["n"].replace("\\", "/"),
                full=full, ver=int(m.group(1)), dirs=int(m.group(2)),
                fpd=int(m.group(3)), size=rec.get("sz", 0),
                sha=rec.get("sha", ""), detail=rec.get("d") or "")


def load_population() -> list[dict]:
    """All census-OK DCCs, sha256-deduped, first archive in ARCH_ORDER
    owning a hash; [] when the census evidence is absent."""
    state = SWEEP / "state.json"
    if not state.is_file():
        return []
    try:
        data = json.loads(state.read_text())
    except (json.JSONDecodeError, OSError):
        return []
    cands = []
    for arch in ARCH_ORDER:
        for rec in data.get("archives", {}).get(arch, {}).get("records",
                                                              []):
            c = parse_record(arch, rec)
            if c is not None:
                cands.append(c)
    rank = {a: i for i, a in enumerate(ARCH_ORDER)}
    out, seen = [], set()
    for c in sorted(cands, key=lambda c: (rank.get(c["archive"], 99),
                                          c["path"])):
        if c["sha"] in seen:
            continue
        seen.add(c["sha"])
        out.append(c)
    return out


def remainder_of(pop: list[dict]) -> list[dict]:
    """dirs not in {1,16}, smallest-last order is irrelevant here; the
    caller keys on paths."""
    return [c for c in pop if c["dirs"] not in EXCLUDED_DIRS]


def smallest_per_dirs(rem: list[dict]) -> list[dict]:
    """One bounded probe file per dirs value: the smallest (tie: path)."""
    picks = []
    for want in sorted({c["dirs"] for c in rem}):
        picks.append(min((c for c in rem if c["dirs"] == want),
                         key=lambda c: (c["size"], c["path"])))
    return picks


# ------------------------------------------------------------------------ #
# Real tier: census-derived set algebra vs the frozen wave 44 tail.        #
# ------------------------------------------------------------------------ #

class DccTailAlgebra(unittest.TestCase):
    """Live census vs the frozen remainder — no game bytes read here
    beyond what the census state itself records (paths/sizes/shas)."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.pop = load_population()
        if not cls.pop:
            raise unittest.SkipTest(
                f"no ASSET_SWEEP_FULL census under {SWEEP}/state.json; "
                "run tools/asset_sweep_full.py first")
        cls.rem = remainder_of(cls.pop)

    def test_01_set_algebra_matches_frozen_tail(self) -> None:
        """The live census still yields the frozen wave 44 remainder:
        population, excluded-strata counts and the {4,8,32} split."""
        excluded = {d: sum(1 for c in self.pop if c["dirs"] == d)
                    for d in sorted(EXCLUDED_DIRS)}
        self.assertEqual(len(self.pop), FROZEN["population"],
                         "census population drift — re-derive the tail "
                         "(run_remainder.py) before trusting the state")
        self.assertEqual(excluded, FROZEN["excluded"])
        self.assertEqual(len(self.rem), FROZEN["remainder"])
        self.assertEqual({c["dirs"] for c in self.rem}, {4, 8, 32})
        self.assertEqual(len({c["sha"] for c in self.pop}),
                         len(self.pop), "population not sha-unique")
        by_dirs = {d: sum(1 for c in self.rem if c["dirs"] == d)
                   for d in (4, 8, 32)}
        self.assertEqual(by_dirs,
                         {d: f for d, (f, _) in FROZEN["by_dirs"].items()})
        print(f"\ndcc tail: population {len(self.pop)}, excluded "
              f"{excluded}, remainder {len(self.rem)} files "
              f"({sum(c['size'] for c in self.rem) / 1e6:.1f} MB)")

    def test_02_state_covers_remainder_exactly(self) -> None:
        """The persisted wave 44 state covers the live remainder EXACTLY
        (same path set), every row AGREE, sha-unique, zero census-sha
        drift, frozen frame totals. No decode — rows are audited as
        persisted evidence."""
        if not STATE.is_file():
            self.skipTest("no sweep state (run_remainder.py has not "
                          "run); algebra tier still applies")
        try:
            rows = json.loads(STATE.read_text()).get("files", {})
        except (json.JSONDecodeError, OSError) as exc:
            self.fail(f"sweep state unreadable: {exc}")
        paths = {c["path"] for c in self.rem}
        self.assertEqual(set(rows), paths,
                         "state/census path-set drift — re-run "
                         "run_remainder.py; do not trust stale rows")
        bad_verdict = sorted(k for k, v in rows.items()
                             if v.get("verdict") != "AGREE")
        self.assertEqual(bad_verdict, [],
                         f"non-AGREE persisted rows: {bad_verdict[:5]}")
        shas = [v.get("sha256", "") for v in rows.values()]
        self.assertTrue(all(re.fullmatch(r"[0-9a-f]{8}", s) for s in shas),
                        "row sha256 prefixes malformed")
        self.assertEqual(len(set(shas)), len(shas),
                         "state rows not sha-unique")
        drift = sorted(k for k, v in rows.items()
                       if v.get("census_sha")
                       and v["census_sha"] != v["sha256"])
        self.assertEqual(drift, [], f"census-sha drift: {drift[:5]}")
        self.assertEqual(sum(v["frames"] for v in rows.values()),
                         FROZEN["frames"])
        for d, (files, frames) in FROZEN["by_dirs"].items():
            sel = [v for v in rows.values() if v["dirs"] == d]
            self.assertEqual(len(sel), files, f"dirs={d} file count")
            self.assertEqual(sum(v["frames"] for v in sel), frames,
                             f"dirs={d} frame count")
        print(f"dcc tail state: {len(rows)} rows, all AGREE, "
              f"{FROZEN['frames']} frames, 0 drift")

    def test_03_report_headline_frozen(self) -> None:
        """The driver report at this HEAD must still say the tail is
        complete: pending 0, no budget stop, 100.000% agreement, the
        frozen per-dirs table."""
        if not REPORT.is_file():
            self.skipTest("no driver report (run_remainder.py has not "
                          "run); algebra tier still applies")
        try:
            rep = json.loads(REPORT.read_text())
        except (json.JSONDecodeError, OSError) as exc:
            self.fail(f"driver report unreadable: {exc}")
        self.assertEqual(rep["pending"], 0, "pending tail non-empty — "
                         "resume run_remainder.py to drain it")
        self.assertFalse(rep["budget_stop"])
        self.assertEqual(rep["compared"], FROZEN["remainder"])
        self.assertEqual(rep["agreed"], FROZEN["remainder"])
        self.assertEqual(rep["agreement_pct"], 100.0)
        self.assertEqual(rep["sha_drift"], [])
        self.assertEqual(rep["disagreements"], [])
        got = {int(k): (v["files"], v["frames"])
               for k, v in rep["by_dirs"].items()}
        self.assertEqual(got, FROZEN["by_dirs"])
        print(f"dcc tail report: pending 0, budget_stop false, "
              f"{rep['agreed']}/{rep['compared']} = "
              f"{rep['agreement_pct']:.3f}%")


# ------------------------------------------------------------------------ #
# Bounded live probe: 3 smallest-per-dirs files, dual-decoder, current     #
# HEAD, decode coverage and pixel equivalence as separate layers.          #
# ------------------------------------------------------------------------ #

class DccTailLiveProbe(unittest.TestCase):
    """Default-ON because it is bounded (~2.8 KB total); every file it
    AGREEs on is reported per layer. Skips, never fails on missing
    extract."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.pop = load_population()
        if not cls.pop:
            raise unittest.SkipTest(
                f"no ASSET_SWEEP_FULL census under {SWEEP}/state.json")
        cls.rem = remainder_of(cls.pop)
        if not STATE.is_file():
            raise unittest.SkipTest(
                "no sweep state to cross-check the probe against")
        cls.rows = json.loads(STATE.read_text()).get("files", {})
        cls.picks = smallest_per_dirs(cls.rem)
        missing = [c["path"] for c in cls.picks
                   if not Path(c["full"]).is_file()]
        if missing:
            raise unittest.SkipTest(
                f"census extract missing on disk: {missing}")

    def test_01_smallest_per_dirs_dual_decoder_layers(self) -> None:
        run = OUTBASE / (f"probe-{time.strftime('%Y%m%d-%H%M%S')}-"
                         f"{uuid.uuid4().hex[:8]}")
        run.mkdir(parents=True, exist_ok=True)
        self.addCleanup(shutil.rmtree, run, ignore_errors=True)
        harness = spot.Harness(run)  # gcc + clang, -Werror clean
        for i, c in enumerate(self.picks):
            with self.subTest(path=c["path"]):
                data = Path(c["full"]).read_bytes()
                sha = hashlib.sha256(data).hexdigest()
                # Frozen input identity across census / state / disk.
                self.assertTrue(c["sha"].startswith(sha[:8]),
                                f"census sha drift on disk: {c['path']}")
                row = self.rows.get(c["path"])
                self.assertIsNotNone(row, "probe file absent from state")
                self.assertEqual(row.get("sha256"), sha[:8])

                rec = harness.decode(Path(c["full"]),
                                     str(run / f"cur-{i}"), cc="gcc")
                rec_clang = harness.decode(Path(c["full"]),
                                           str(run / f"cur-clang-{i}"),
                                           cc="clang")
                pdirs, pframes, blob = spot.python_decode(
                    Path(c["full"]))

                # ---- decode-coverage layer ---------------------------
                dec_errs: list[str] = []
                if len(rec["frames"]) != len(rec["dirs"]) \
                        * rec["header"]["fpd"]:
                    dec_errs.append("C frames != dirs*fpd")
                if len(rec["frames"]) != len(pframes):
                    dec_errs.append(f"frame count C={len(rec['frames'])} "
                                    f"py={len(pframes)}")
                m = DETAIL_RE.search(c["detail"])
                if not m:
                    dec_errs.append("unparseable census detail")
                else:
                    hdr = (rec["header"]["ver"], rec["header"]["dirs"],
                           rec["header"]["fpd"])
                    if hdr != (int(m.group(1)), int(m.group(2)),
                               int(m.group(3))):
                        dec_errs.append(f"census detail mismatch {hdr}")
                    if int(m.group(6)) != hdr[1]:
                        dec_errs.append("census streams_exact != dirs")
                for d in rec["dirs"]:
                    if d["exact"] != 1:
                        dec_errs.append(f"dir {d['di']}: streams_exact")
                    for name in ("ec", "pm", "et", "rp"):
                        if d[name][0] != d[name][1]:
                            dec_errs.append(
                                f"dir {d['di']}: {name} read != declared")
                    py_ep = spot.python_endpad(
                        data, spot.celview.dcc_parse(data), d["di"],
                        pdirs[d["di"]]["st"])
                    if py_ep != d["endpad"] or not 0 <= d["endpad"] < 8:
                        dec_errs.append(
                            f"dir {d['di']}: endpad C={d['endpad']} "
                            f"py={py_ep}")
                self.assertEqual(
                    dec_errs, [],
                    f"DECODE-LAYER disagreement: {c['path']}")

                # ---- pixel-equivalence layer -------------------------
                pix_errs: list[str] = []
                if [(x["di"], x["fi"], x["w"], x["h"])
                        for x in rec["frames"]] != \
                   [(x["di"], x["fi"], x["w"], x["h"])
                        for x in pframes]:
                    pix_errs.append("frame dimension table differs")
                if any(a["fnv"] != b["fnv"] for a, b in
                       zip(rec["frames"], pframes)):
                    pix_errs.append("per-frame FNV differs")
                if rec["allbin"] != blob:
                    a, b = rec["allbin"], blob
                    off = next((k for k in range(min(len(a), len(b)))
                                if a[k] != b[k]), min(len(a), len(b)))
                    pix_errs.append(f"pixel blob differs at byte {off}")
                if rec_clang["allbin"] != rec["allbin"]:
                    pix_errs.append("clang blob != gcc blob")
                self.assertEqual(
                    pix_errs, [],
                    f"PIXEL-LAYER disagreement: {c['path']}")

                # ---- live row == persisted wave 44 row ---------------
                d0 = rec["dirs"][0]
                self.assertEqual(row["frames"], len(rec["frames"]))
                self.assertEqual(row["box0"], f'{d0["w"]}x{d0["h"]}')
                self.assertEqual(row["endpad_max"],
                                 max(d["endpad"] for d in rec["dirs"]))
                self.assertEqual(row["fnv_all"],
                                 f'{rec["fnv_all"]:08x}')
                print(f"  probe AGREE dirs={c['dirs']} "
                      f"{c['size']} B {c['path']}: decode layer OK, "
                      f"pixel layer OK ({len(blob)} bytes byte-identical)")
        print(f"dcc tail probe: {len(self.picks)} files live-compared "
              f"at this HEAD (full-corpus verdict = wave 44 state)")


if __name__ == "__main__":
    unittest.main(verbosity=2)
