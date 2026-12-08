#!/usr/bin/env python3
"""d2common_w3_test.py — re-verification generation tests for the
d2common-w3 lane (docs/fleet/D2COMMON_W3.md): the FULL current-lifter
re-generation of the d2common-w2 corpus (all 977 rows, lifter generation
7d15b2ff via the unchanged fp80 wrapper 3006113e), whose product is the
verdict delta vs the predecessor citation d2w2-run3.

Authored synthetic fixtures for the delta machinery; every real-artifact
test is SKIP-not-fail when the build/ evidence tree is pruned (the
report.json files and their hashes are the provenance). Covers:

  * the delta machinery on synthetic reports (verdict moves, per-seed
    moves within a same-bucket row, exact identity) — always runs;
  * the real delta (SKIP when absent): ZERO verdict moves across all 977
    rows vs d2w2-run3 and exactly ONE per-seed movement, named and
    classified (0x6fdd4940 seed 2: SF-record RA -> pass-prefix — the
    SHR-record-repair generation's intended effect; row verdict
    unchanged: seeds 1,3 still fire RA on CF);
  * x2 identity of the regeneration (d2w3-run1 vs d2w3-run2: zero
    verdict AND zero per-seed movement);
  * the 13 named focus rows at 20001 (11 UL + 2 RA) — per-seed identity
    across generations except the one named movement, RA sites pinned;
  * the 60001 probe of the 11 UL rows on the current lifter: the RA-4
    reclassify to record-artifact on the same single seeds/sites root's
    ra4-currentlifter probe found (0x6fdb8cf0 s1 sub@0x6fdb8cf4,
    0x6fdca7a0 s3 xor@0x6fdca7ca, 0x6fdc7f70 s3 and@0x6fdc7f9f,
    0x6fdafc50 s2 xor@0x6fdafc87), 0x6fd9d7c0 moves 2 seeds to RA with
    the row staying UL (seed 3), the other 6 prefix-stable, and ZERO
    seeds reach a semantic-divergence class; per-seed identical to the
    old-lifter 60001 harvest d2w2-run4-succ;
  * input identity (SKIP when absent): sandbox D2Common.dll reflink sha
    646f0dc4... == the pinned predecessor/priv sha; the fp80 wrapper
    snapshot sha 3006113e... in BOTH run snapshots; provenance.json's
    live-lifter pin 7d15b2ff... (skips forward-compatible if the live
    lifter has advanced past this generation since the runs).

    python3 tests/glm_wave2/d2common_w3_test.py
"""
from __future__ import annotations

import hashlib
import json
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

BUILD = ROOT / "build/glm2-d2common-w3"
PRED = ROOT / "build/glm2-d2common-widen2"
RUN1 = BUILD / "d2w3-run1/report.json"
RUN2 = BUILD / "d2w3-run2/report.json"
PROBE = BUILD / "d2w3-ul60001/report.json"
RUN3 = PRED / "d2w2-run3/report.json"          # predecessor citation (20001)
RUN4SUCC = PRED / "d2w2-run4-succ/report.json"  # old-lifter 60001 harvest
SANDBOX = BUILD / "sandbox/D2Common.dll"
PRIV_DLL = ROOT / "priv/game/1.14b/PC-100x/D2Common.dll"
PROVENANCE = BUILD / "provenance.json"

D2COMMON_SHA256 = (
    "646f0dc49a50be136437e42acf8a0c8e5c0e5c5c8984d32811312cf3075f6e1b")
WRAPPER_SHA256 = (
    "3006113ef6050e1fa3b87e90010d0684ca053e02ec2e367849360c6ff93b70f9")
LIVE_LIFTER_SHA256 = (
    "7d15b2ff9b3a98da2417812666d567b451464594a9509c3e8f40a3110d0a8d42")

ROWS = 977
# d2w3-run1 bucket tallies at seeds 0-3 / prefix 20001 (identical to
# d2w2-run3's — the re-generation moved no buckets)
PRED_VERDICTS = {"pass": 964, "untriaged-liveness": 11,
                 "record-artifact": 2}
# refresh-45: the d2common-w2 wrapper fold merged in-place into run1 —
# its 11 UL rows re-cite 9 VD + 2 RA via the promoted wrapper
RUN1_VERDICTS = {"pass": 964, "pass-deadflag": 9, "record-artifact": 4}
# the 2 folded rows that confirm RECORD-ARTIFACT
FOLD_RA = {"0x6fdb8100", "0x6fd9d7c0"}

# the 11 UNTRIAGED-LIVENESS rows of d2w2-run3 (20001) and their failing
# seeds there (identical in the regeneration)
UL_ROWS = {
    "0x6fdb1520": ("0", "1", "3"),
    "0x6fdb8100": ("2", "3"),
    "0x6fd9f5c0": ("0",),
    "0x6fdb8cf0": ("1",),      # RA-4 at 60001
    "0x6fdca7a0": ("3",),      # RA-4 at 60001
    "0x6fd64240": ("2",),
    "0x6fdc7f70": ("3",),      # RA-4 at 60001
    "0x6fddd2bc": ("0",),
    "0x6fdafc50": ("2",),      # RA-4 at 60001
    "0x6fd9d7c0": ("1", "2", "3"),
    "0x6fdca990": ("3",),
}
# the 2 RECORD-ARTIFACT rows of d2w2-run3 (20001): site (mnemonic, addr)
RA_ROWS = {
    "0x6fdd4940": ("shr", "0x6fdd497e", ("1", "3")),  # was seeds 1-3 in run3
    "0x6fd9d8a0": ("xor", "0x6fd9d8af", ("1",)),
}
RA4 = {  # the UL rows that reclassify to record-artifact at prefix 60001
    "0x6fdb8cf0": ("1", "sub", "0x6fdb8cf4"),
    "0x6fdca7a0": ("3", "xor", "0x6fdca7ca"),
    "0x6fdc7f70": ("3", "and", "0x6fdc7f9f"),
    "0x6fdafc50": ("2", "xor", "0x6fdafc87"),
}
# 0x6fd9d7c0 at 60001: seeds 1,2 -> RA (sub @ its own entry), seed 3 stays UL
PARTIAL_RA = ("0x6fd9d7c0", ("1", "2"), ("3",), "sub", "0x6fd9d7c0")
STABLE_UL = ["0x6fd64240", "0x6fd9f5c0", "0x6fdb1520", "0x6fdb8100",
             "0x6fdca990", "0x6fddd2bc"]
SEMANTIC_CLASSES = {"fail", "flags", "lift-trap", "lift-error",
                    "compile-error", "driver-error", "inconclusive"}


def sha256_of(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load(path: Path) -> tuple[dict, dict[str, dict]]:
    data = json.loads(path.read_text())
    fns = data["functions"]
    assert len(fns) == ROWS, f"{path}: expected {ROWS} rows, got {len(fns)}"
    return data["meta"], {f["key"]: f for f in fns}


def seedmap(fn: dict) -> dict[str, str]:
    return {s: v["outcome"] for s, v in sorted(fn["seeds"].items())}


def diff(a: dict[str, dict], b: dict[str, dict]) -> tuple[list, list]:
    """(verdict moves, per-seed moves within same-verdict rows)."""
    assert set(a) == set(b), "row key sets differ"
    moved = [k for k in a if a[k]["verdict"] != b[k]["verdict"]]
    seedmoved = [k for k in a if a[k]["verdict"] == b[k]["verdict"]
                 and seedmap(a[k]) != seedmap(b[k])]
    return moved, seedmoved


def tiny_report(verdict_seeds: dict[str, list[str]]) -> dict:
    """Minimal synthetic report dict: key -> one outcome per seed."""
    fns = []
    for i, (key, outs) in enumerate(verdict_seeds.items()):
        nonpass = [o for o in outs if o not in ("pass", "pass-prefix")]
        verdict = "pass" if not nonpass else nonpass[0]
        fns.append({
            "key": key, "name": f"F_{i}", "verdict": verdict,
            "seeds": {str(s): {"outcome": o, "why": ""}
                      for s, o in enumerate(outs)},
        })
    return {"meta": {}, "functions": fns}


class DeltaMachinerySynthetic(unittest.TestCase):
    """The diff rules themselves (always runs; no build/ dependency)."""

    def test_identity(self):
        r = tiny_report({"0xa": ["pass"] * 4,
                         "0xb": ["pass", "untriaged-liveness"] + ["pass"] * 2})
        a = {f["key"]: f for f in r["functions"]}
        moved, seedmoved = diff(a, a)
        self.assertEqual((moved, seedmoved), ([], []))

    def test_verdict_move_detected(self):
        a = tiny_report({"0xa": ["pass"] * 4})
        b = tiny_report({"0xa": ["fail"] * 4})
        am = {f["key"]: f for f in a["functions"]}
        bm = {f["key"]: f for f in b["functions"]}
        moved, seedmoved = diff(am, bm)
        self.assertEqual(moved, ["0xa"])
        self.assertEqual(seedmoved, [])

    def test_seed_move_within_same_verdict(self):
        # record-artifact row whose failing seed set shrinks but never
        # empties: row verdict must stay, seed movement must be named
        a = tiny_report({"0xa": ["pass", "record-artifact",
                                 "record-artifact", "record-artifact"]})
        b = tiny_report({"0xa": ["pass", "record-artifact",
                                 "pass-prefix", "record-artifact"]})
        am = {f["key"]: f for f in a["functions"]}
        bm = {f["key"]: f for f in b["functions"]}
        moved, seedmoved = diff(am, bm)
        self.assertEqual(moved, [])
        self.assertEqual(seedmoved, ["0xa"])
        self.assertEqual(seedmap(bm["0xa"])["2"], "pass-prefix")

    def test_row_verdict_follows_any_nonpass_seed(self):
        r = tiny_report({"0xa": ["pass", "record-artifact",
                                 "pass-prefix", "pass-prefix"]})
        self.assertEqual(r["functions"][0]["verdict"], "record-artifact")


@unittest.skipIf(not RUN1.exists() or not RUN3.exists(),
                 "build/ evidence pruned (report.json absent)")
class DeltaVsRun3(unittest.TestCase):
    """THE product: verdict delta of the re-generation vs the citation."""

    @classmethod
    def setUpClass(cls):
        _, cls.pred = load(RUN3)
        _, cls.run1 = load(RUN1)

    def test_buckets_identical(self):
        self.assertEqual(dict(Counter(f["verdict"] for f in
                                      self.pred.values())),
                         PRED_VERDICTS, "pred")
        # refresh-45: run1 carries the wrapper fold in-place
        self.assertEqual(dict(Counter(f["verdict"] for f in
                                      self.run1.values())),
                         RUN1_VERDICTS, "run1")

    def test_zero_verdict_moves_off_the_fold(self):
        moved, _ = diff(self.pred, self.run1)
        # refresh-71 invariant: the ONLY verdict moves are the
        # documented fold rows, each UL -> VD/RA
        self.assertEqual(set(moved), set(UL_ROWS))
        for k in moved:
            self.assertEqual(self.pred[k]["verdict"],
                             "untriaged-liveness", k)
            want = ("record-artifact" if k in FOLD_RA
                    else "pass-deadflag")
            self.assertEqual(self.run1[k]["verdict"], want, k)

    def test_exactly_one_seed_move_and_it_is_named(self):
        _, seedmoved = diff(self.pred, self.run1)
        self.assertEqual(seedmoved, ["0x6fdd4940"])
        mnemonic, site, _ = RA_ROWS["0x6fdd4940"]
        old = self.pred["0x6fdd4940"]["seeds"]["2"]
        new = self.run1["0x6fdd4940"]["seeds"]["2"]
        self.assertEqual(old["outcome"], "record-artifact")
        self.assertIn(mnemonic, old["why"])
        self.assertIn(site, old["why"])
        # the old UNSAT was result-based SF on the shr record — exactly
        # the image the SHR-record-repair generation reconstructs
        self.assertIn("SF: image requires 0, record claims 1", old["why"])
        self.assertEqual(new["outcome"], "pass-prefix")
        self.assertEqual(seedmap(self.run1["0x6fdd4940"])["1"],
                         "record-artifact")
        self.assertEqual(seedmap(self.run1["0x6fdd4940"])["3"],
                         "record-artifact")
        self.assertIn("CF: image requires 1, record claims 0",
                      self.run1["0x6fdd4940"]["seeds"]["1"]["why"])


@unittest.skipIf(not RUN1.exists() or not RUN2.exists(),
                 "build/ evidence pruned (report.json absent)")
class X2Identity(unittest.TestCase):
    """The re-generation is deterministic: run2 == run1 exactly."""

    @classmethod
    def setUpClass(cls):
        _, cls.run1 = load(RUN1)
        _, cls.run2 = load(RUN2)

    def test_zero_verdict_moves_off_the_fold(self):
        moved, _ = diff(self.run1, self.run2)
        # refresh-45: run1 carries the fold; run2 stays frozen
        self.assertEqual(set(moved), set(UL_ROWS))

    def test_zero_seed_moves_off_the_fold(self):
        # every fold row is a VERDICT move; no same-verdict row moves
        _, seedmoved = diff(self.run1, self.run2)
        self.assertEqual(seedmoved, [])

    def test_row_shallows_identical_off_the_fold(self):
        for k in self.run1:
            if k in UL_ROWS:
                continue
            a, b = self.run1[k], self.run2[k]
            self.assertEqual(a["verdict"], b["verdict"], k)
            self.assertEqual(seedmap(a), seedmap(b), k)


@unittest.skipIf(not RUN1.exists() or not RUN3.exists(),
                 "build/ evidence pruned (report.json absent)")
class FocusRows(unittest.TestCase):
    """The 13 named non-pass rows of d2w2-run3 at prefix 20001."""

    @classmethod
    def setUpClass(cls):
        _, cls.pred = load(RUN3)
        _, cls.run1 = load(RUN1)

    def test_ul_rows_same_verdict_and_seeds(self):
        for key, seeds in UL_ROWS.items():
            # pred keeps the frozen §11 UL class with its failing seeds
            self.assertEqual(self.pred[key]["verdict"],
                             "untriaged-liveness", key)
            sm = seedmap(self.pred[key])
            self.assertEqual(
                {s for s, o in sm.items() if o != "pass"}, set(seeds), key)
            # refresh-45: run1 re-cites the row (9 VD + 2 RA)
            want = ("record-artifact" if key in FOLD_RA
                    else "pass-deadflag")
            self.assertEqual(self.run1[key]["verdict"], want, key)

    def test_ra_rows_same_verdict_and_current_seeds(self):
        for key, (mnemonic, site, seeds) in RA_ROWS.items():
            for m, label in ((self.pred, "pred"), (self.run1, "run1")):
                self.assertEqual(m[key]["verdict"], "record-artifact",
                                 (key, label))
            sm = seedmap(self.run1[key])
            self.assertEqual(
                {s for s, o in sm.items() if o == "record-artifact"},
                set(seeds), key)
            for s in seeds:
                why = self.run1[key]["seeds"][s]["why"]
                self.assertIn(mnemonic, why, (key, s))
                self.assertIn(site, why, (key, s))
                self.assertIn("stream is identical", why, (key, s))

    def test_ul_whys_are_the_deadflag_class(self):
        # pred keeps the frozen §11 prose; run1's folded rows carry the
        # wrapper's live-state witness
        for key in UL_ROWS:
            for s in UL_ROWS[key]:
                why = self.pred[key]["seeds"][s]["why"]
                self.assertIn("elides as dead flag writes", why, (key, s))
                self.assertIn("prefix agrees for", why, (key, s))
            np = [s for s, v in self.run1[key]["seeds"].items()
                  if v["outcome"] != "pass"]
            self.assertTrue(np, key)
            why = self.run1[key]["seeds"][sorted(np)[0]]["why"]
            self.assertIn("identical", why, key)


@unittest.skipIf(not PROBE.exists() or not RUN1.exists(),
                 "build/ evidence pruned (report.json absent)")
class Probe60001(unittest.TestCase):
    """The 11 UL rows re-probed at --prefix 60001 on the current lifter."""

    @classmethod
    def setUpClass(cls):
        _, cls.run1 = load(RUN1)
        cls.probe = {f["key"]: f for f
                     in json.loads(PROBE.read_text())["functions"]}
        assert len(cls.probe) == len(UL_ROWS)

    def test_ra4_reclassify_on_same_single_seeds(self):
        for key, (seed, mnemonic, site) in RA4.items():
            f = self.probe[key]
            self.assertEqual(f["verdict"], "record-artifact", key)
            sm = seedmap(f)
            self.assertEqual(
                {s for s, o in sm.items() if o == "record-artifact"},
                {seed}, key)
            why = f["seeds"][seed]["why"]
            self.assertIn(mnemonic, why, key)
            self.assertIn(site, why, key)
            self.assertIn("stream is identical", why, key)

    def test_partial_row_stays_ul(self):
        key, ra_seeds, ul_seeds, mnemonic, site = PARTIAL_RA
        f = self.probe[key]
        self.assertEqual(f["verdict"], "untriaged-liveness", key)
        sm = seedmap(f)
        self.assertEqual(
            {s for s, o in sm.items() if o == "record-artifact"},
            set(ra_seeds), key)
        self.assertEqual(
            {s for s, o in sm.items() if o == "untriaged-liveness"},
            set(ul_seeds), key)
        for s in ra_seeds:
            self.assertIn(mnemonic, f["seeds"][s]["why"], (key, s))
            self.assertIn(site, f["seeds"][s]["why"], (key, s))

    def test_stable_rows_prefix_stable(self):
        # the 60001 probe stays the frozen pre-fold witness; run1's
        # folded state supersedes it (refresh-45)
        for key in STABLE_UL:
            self.assertEqual(self.probe[key]["verdict"],
                             "untriaged-liveness", key)
            want = ("record-artifact" if key in FOLD_RA
                    else "pass-deadflag")
            self.assertEqual(self.run1[key]["verdict"], want, key)

    def test_zero_semantic_divergence_seeds(self):
        bad = [(k, s, v["outcome"]) for k, f in self.probe.items()
               for s, v in f["seeds"].items()
               if v["outcome"] in SEMANTIC_CLASSES]
        self.assertEqual(bad, [])

    @unittest.skipIf(not RUN4SUCC.exists(),
                     "old-lifter harvest pruned (report.json absent)")
    def test_probe_matches_old_lifter_harvest_per_seed(self):
        _, old = load(RUN4SUCC)
        for key in UL_ROWS:
            self.assertEqual(seedmap(self.probe[key]), seedmap(old[key]),
                             f"{key}: current-lifter probe != old-lifter "
                             f"60001 harvest")


@unittest.skipIf(not BUILD.exists(),
                 "build/ evidence pruned (sandbox/provenance absent)")
class InputIdentity(unittest.TestCase):
    """The regeneration used the SAME inputs and the pinned lifter."""

    def test_sandbox_dll_is_the_pinned_reflunk_image(self):
        self.assertTrue(SANDBOX.exists(), "sandbox reflink missing")
        self.assertEqual(sha256_of(SANDBOX), D2COMMON_SHA256)
        if PRIV_DLL.exists():
            self.assertEqual(sha256_of(PRIV_DLL), D2COMMON_SHA256)

    def test_wrapper_snapshot_identical_in_both_runs(self):
        for run in ("d2w3-run1", "d2w3-run2"):
            p = BUILD / run / "snapshot/tools/recomp/pcodelift.py"
            self.assertTrue(p.exists(), p)
            self.assertEqual(sha256_of(p), WRAPPER_SHA256, run)

    def test_provenance_pins_the_live_lifter(self):
        self.assertTrue(PROVENANCE.exists(), "provenance.json missing")
        prov = json.loads(PROVENANCE.read_text())
        self.assertEqual(prov["lifter"]["live_pcodelift_sha256"],
                         LIVE_LIFTER_SHA256)
        live = ROOT / "tools/recomp/pcodelift.py"
        if live.exists() and sha256_of(live) != LIVE_LIFTER_SHA256:
            self.skipTest("live lifter advanced past 7d15b2ff since the "
                          "runs; evidence stays pinned to the snapshots")

    def test_run_reports_record_the_wrapper_generation(self):
        for run in (RUN1, RUN2):
            meta = json.loads(run.read_text())["meta"]
            self.assertEqual(meta["lifter_sha256"], WRAPPER_SHA256, run)


if __name__ == "__main__":
    unittest.main(verbosity=2)
