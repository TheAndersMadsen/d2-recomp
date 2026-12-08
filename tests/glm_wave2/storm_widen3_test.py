#!/usr/bin/env python3
"""storm_widen3_test.py — machinery tests for the storm-widen3 lane
(docs/fleet/STORM_WIDEN3.md): the Storm.dll differential corpus closed
into the last contiguous untouched ordinal block 561-581 (+12 NEW rows
on top of the 737-row combined corpus; storm 20 + stormcrypto 18 +
storm-widen1 62 + storm-widen2 67 are the priors).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
STORM_WIDEN3.md). Covers:

  * the block-selection recipe on synthetic census data: ALL
    census-eligible code-bearing ordinals per block, empty export slots
    skipped, chained priors never return, non-census export aliases
    (VAs without a census function entry) skipped, deterministic;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: base 101, 346 code-bearing ordinals, the block's slot
    shape 21 slots / 15 code-bearing / 6 empty) and sandbox==priv
    provenance (sha256) when the sandbox copy is present;
  * the corpus artifacts under build/glm2-storm-widen3/ (SKIP when
    absent): selection disjointness + denominators, prepared jsonl ==
    selection, verdict table 12/0/0/0 under `--prefix 20001`, zero
    DIVERGED (none of any kind), op coverage 39/39, rerun stability x2
    (verdicts AND per-seed outcomes), the 8-seed/--prefix 40001 probe
    (zero fail outcomes; seeds 0-3 reproduce run1), and the Storm
    module corpus delta (167 -> 179).

    python3 tests/glm_wave2/storm_widen3_test.py

Scratch: none (read-only over the lane's own build tree).
"""
from __future__ import annotations

import json
import struct
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/glm2-storm-widen3"
W2_BUILD = ROOT / "build/glm2-storm-widen2"
W1_BUILD = ROOT / "build/glm2-storm-module-difftest"
SANDBOX = BUILD / "sandbox/Storm.dll"
PRIV_STORM = ROOT / "priv/game/1.14b/PC-100x/Storm.dll"
STORM_SHA256 = (
    "602dcd199e9fc7e109933ca2e2fa8722"
    "e5a2a97e00eeed37b600a62b6e9f316c")
PRIORS = [ROOT / "build/glm2-difftest-scale/storm_entries.txt",
          ROOT / "build/glm2-difftest-recover/stormcrypto_entries.txt",
          W1_BUILD / "all_entries.txt",
          W2_BUILD / "all_entries.txt"]
BLOCK = {"block_561_581": range(561, 582)}
# the block's slot shape (selection.json denominators): 21 slots,
# 15 code-bearing, 6 empty (565-570), 2 priors (ords 563/573), and one
# code-bearing slot with NO census function entry (ord 561, 0x6ffc27e0
# — an export alias into the gap between defined bodies, not an
# independently testable entry) -> 12 picked
BLOCK_SLOTS = 21
BLOCK_CODE = 15
BLOCK_EMPTY = 6
BLOCK_PRIOR_ORDS = [563, 573]
BLOCK_NONCENSUS_ORD = 561
NONCENSUS_VA = 0x6FFC27E0
FLOAT_HINTED = {0x6FFDB190, 0x6FFDB3E0}   # ords 574 / 577


def cfn(entry, insns, leaf=False, thunk=False, computed_jump=False):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": computed_jump, "out_jump": False,
            "float_insn": 0, "leaf": leaf}


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in path.read_text().split()}


def export_ords(data: bytes) -> dict[int, int]:
    """ordinal -> absolute VA for every code-bearing export slot."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
    secs = []
    for i in range(nsec):
        s = sec0 + 40 * i
        vs, va, rs, ra = struct.unpack_from("<IIII", data, s + 8)
        secs.append((va, vs, ra, rs))

    def r2o(rva):
        for va, vs, ra, rs in secs:
            if va <= rva < va + max(vs, rs):
                return ra + (rva - va)
        return None

    base = struct.unpack_from("<I", data, opt + 28)[0]
    exp_rva = struct.unpack_from("<I", data, opt + 96)[0]
    o = r2o(exp_rva)
    (_c, _ts, _mj, _mn, _nm, ordbase, nrva, _nn, afuncs, _an, _ao) = \
        struct.unpack_from("<IIHHIIIIIII", data, o)
    funcs = struct.unpack_from(f"<{nrva}I", data, r2o(afuncs))
    return {i + ordbase: base + r for i, r in enumerate(funcs) if r}


def pick_blocks(cen: dict, ords: dict[int, int], prior: set[int],
                blocks=BLOCK):
    """The storm-widen3 recipe (= widen2's blocks-as-strata verbatim):
    ALL census-eligible code-bearing ordinals in each block (non-thunk,
    no computed jump, <= 400 insns, not in any prior corpus), empty
    slots and non-census export aliases skipped, deterministic."""
    strata = {}
    for name, rng in blocks.items():
        picked = []
        for o in rng:
            va = ords.get(o)
            if va is None or va in prior or va not in cen:
                continue
            c = cen[va]
            if c["thunk"] or c["computed_jump"] or c["insns"] > 400:
                continue
            picked.append(va)
        strata[name] = sorted(picked)
    return strata


class BlockSelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, gates, priors,
    non-census aliases, determinism."""

    @staticmethod
    def _fixture():
        # block 10..14: ord 11 EMPTY slot; ord 12 a prior; ord 13 a
        # census thunk; ord 14's export VA has NO census entry (alias
        # into a gap between bodies — the real ord-561 shape)
        ords = {10: 0x6FFB1000, 11: None, 12: 0x6FFB1040,
                13: 0x6FFB1080, 14: 0x6FFB10C0}
        cen = {0x6FFB1000: cfn(0x6FFB1000, 10),
               0x6FFB1040: cfn(0x6FFB1040, 10),
               0x6FFB1080: cfn(0x6FFB1080, 10, thunk=True)}
        return cen, ords

    def test_shapes_gates_empty_slots_and_noncensus_alias(self):
        cen, ords = self._fixture()
        sel = pick_blocks(cen, ords, {0x6FFB1040},
                          {"fixture": range(10, 15)})
        self.assertEqual(sel["fixture"], [0x6FFB1000])
        # 11 empty, 12 prior, 13 thunk, 14 non-census -> only 10 picked

    def test_priors_never_return(self):
        cen, ords = self._fixture()
        prior = {va for va in ords.values() if va}
        sel = pick_blocks(cen, ords, prior, {"fixture": range(10, 15)})
        self.assertEqual(sel["fixture"], [])

    def test_gate_bounds(self):
        cen, ords = self._fixture()
        cen[0x6FFB1000] = cfn(0x6FFB1000, 401)      # over the insn bound
        cen[0x6FFB1040] = cfn(0x6FFB1040, 10, computed_jump=True)
        self.assertEqual(pick_blocks(cen, ords, set(),
                                     {"fixture": range(10, 15)})["fixture"],
                         [])

    def test_deterministic(self):
        cen, ords = self._fixture()
        self.assertEqual(pick_blocks(cen, ords, set(),
                                     {"fixture": range(10, 15)}),
                         pick_blocks(cen, ords, set(),
                                     {"fixture": range(10, 15)}))


class ExportFactsTest(unittest.TestCase):
    """The real Storm.dll export directory + byte provenance."""

    def test_sandbox_sha256_matches_priv(self):
        for p in (SANDBOX, PRIV_STORM):
            if not p.exists():
                self.skipTest(f"{p.name} not present")
        import hashlib
        for p in (SANDBOX, PRIV_STORM):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), STORM_SHA256,
                f"{p} bytes changed")

    def test_block_slot_shape(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox Storm.dll (run not done)")
        ords = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), 346)          # code-bearing ordinals
        self.assertEqual(min(ords), 101)          # ordinal base 101
        self.assertEqual(max(ords), 647)          # last export slot
        # block 561-581: 21 slots, 15 code-bearing, 6 empty (565-570)
        in_block = [o for o in range(561, 582) if o in ords]
        self.assertEqual(len(in_block), BLOCK_CODE)
        self.assertEqual(BLOCK_SLOTS - len(in_block), BLOCK_EMPTY)
        self.assertEqual([o for o in range(561, 582) if o not in ords],
                         list(range(565, 571)))
        self.assertIn(NONCENSUS_VA, set(ords.values()))   # ord 561


class StormWiden3ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("stormw3-run1", "stormw3-run2", "stormw3-run3",
                  "probe-seeds8"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_disjoint_from_priors_with_denominators(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        prior: set[int] = set()
        for p in PRIORS:
            if p.exists():
                prior |= hexset(p)
        sel = hexset(f)
        self.assertEqual(len(sel), 12)
        self.assertFalse(sel & prior)
        sj = json.loads((BUILD / "selection.json").read_text())
        self.assertEqual(sj["strata"], {"block_561_581": 12})
        d = sj["denominators"]["block_561_581"]
        self.assertEqual(d["slots"], BLOCK_SLOTS)
        self.assertEqual(d["code_bearing"], BLOCK_CODE)
        self.assertEqual(d["empty_slots"], BLOCK_EMPTY)
        self.assertEqual(d["prior_ords_in_block"], BLOCK_PRIOR_ORDS)
        self.assertEqual(d["census_miss"], 1)
        self.assertEqual(d["gate_skipped"],
                         {"thunk": 0, "computed_jump": 0,
                          "insns_gt400": 0})
        self.assertEqual(d["picked"], 12)
        by_entry = {e["entry"]: e["ord"] for e in sj["entries"]}
        self.assertEqual(sorted(by_entry.values()),
                         [562, 564, 571, 572, 574, 575, 576,
                          577, 578, 579, 580, 581])
        self.assertNotIn(NONCENSUS_VA, set(by_entry))
        # all census non-leaf; exactly two float-hinted bodies
        self.assertTrue(all(e["insns"] <= 400
                            for e in sj["entries"]))
        self.assertEqual({e["entry"] for e in sj["entries"]
                          if e["float_insn"]}, FLOAT_HINTED)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "storm-widen3" / "storm-widen3_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines()
               if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_all_verified(self):
        r = self.reports.get("stormw3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 12)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 12)
        for bucket in ("untriaged-liveness", "record-artifact",
                       "fail", "flags", "lift-trap", "pass-prefix",
                       "inconclusive"):
            self.assertEqual(c[bucket], 0, bucket)

    def test_zero_unexplained_diverged(self):
        # the gate, trivially: NO DIVERGED row of any kind exists, so
        # the corpus adds zero unexplained rows and zero policy-class
        # rows — nothing to classify, nothing flagged for lifter owners
        r = self.reports.get("stormw3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"], [])

    def test_op_coverage_39_of_39(self):
        r = self.reports.get("stormw3-run1")
        j = BUILD / "storm-widen3" / "storm-widen3_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        self.assertTrue(verified)
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])
        self.assertEqual(len(ops), 39)   # distinct ops in the corpus

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["stormw3-run1"])
        self.assertEqual(s1, snap(self.reports["stormw3-run2"]))
        self.assertEqual(s1, snap(self.reports["stormw3-run3"]))

    def test_probe_seeds8_prefix40001_zero_fail(self):
        r = self.reports.get("probe-seeds8")
        if r is None:
            self.skipTest("no 8-seed probe (run not done)")
        self.assertEqual(r["meta"]["prefix"], 40001)
        rows = {f["entry"]: f for f in r["functions"]}
        self.assertEqual(set(rows),
                         set(hexset(BUILD / "all_entries.txt")))
        for e, f in rows.items():
            outs = {v["outcome"] for v in f["seeds"].values()}
            self.assertNotIn("fail", outs, hex(e))
            self.assertNotIn("flags", outs, hex(e))
            self.assertEqual(len(f["seeds"]), 8, hex(e))
        # the frozen window (seeds 0-3) reproduces run1 per-seed at the
        # doubled budget
        s1 = {f["entry"]: {k: v["outcome"] for k, v in
                           f["seeds"].items()}
              for f in self.reports["stormw3-run1"]["functions"]}
        for e, f in rows.items():
            self.assertEqual({k: v["outcome"] for k, v in
                              sorted(f["seeds"].items())[:4]},
                             {k: s1[e][k] for k in sorted(s1[e])},
                             hex(e))

    def test_storm_module_corpus_delta(self):
        # storm module corpus: 20 (storm) + 18 (stormcrypto) + 62
        # (widen1) + 67 (widen2) + 12 (this lane) = 179 rows
        priors = []
        for p in (ROOT / "build/glm2-difftest-scale/storm-run1/report.json",
                  ROOT / "build/glm2-difftest-recover/stormcrypto-run1/report.json",
                  W1_BUILD / "stormw1-run1/report.json",
                  W2_BUILD / "stormw2-run1/report.json"):
            if p.exists():
                priors.append(json.loads(p.read_text()))
        r = self.reports.get("stormw3-run1")
        if len(priors) < 4 or r is None:
            self.skipTest("prior storm reports missing")
        self.assertEqual(sum(len(d["functions"]) for d in priors)
                         + len(r["functions"]), 179)
        c = Counter()
        for d in priors:
            c.update(f["verdict"] for f in d["functions"])
        c.update(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 167)
        self.assertEqual(c["untriaged-liveness"], 9)
        self.assertEqual(c["record-artifact"], 2)
        self.assertEqual(c["fail"], 1)     # the classified widen1 ord-492 row


if __name__ == "__main__":
    unittest.main(verbosity=2)
