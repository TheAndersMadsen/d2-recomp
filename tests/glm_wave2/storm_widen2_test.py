#!/usr/bin/env python3
"""storm_widen2_test.py — machinery tests for the storm-widen2 lane
(docs/fleet/STORM_WIDEN2.md): the Storm.dll differential corpus extended
into the untouched ordinal blocks 521-552 and 601-647 (+67 NEW rows on
top of the 670-row combined corpus; storm 20 + stormcrypto 18 +
storm-widen1 62 are the priors).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
STORM_WIDEN2.md). Covers:

  * the block-selection recipe on synthetic census data: ALL
    census-eligible code-bearing ordinals per block, empty export slots
    skipped, chained priors never return, deterministic;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: base 101, 346 code-bearing ordinals, the two blocks'
    slot shapes) and sandbox==priv provenance (sha256) when the sandbox
    copy is present;
  * the corpus artifacts under build/glm2-storm-widen2/ (SKIP when
    absent): selection disjointness, prepared jsonl == selection,
    verdict table 62/4/1/0 under `--prefix 20001`, zero DIVERGED, the
    record-artifact row's named site (ord 640, `test` @ 0x6ffb4a03),
    op coverage 36/37 with the uncovered op named and located, rerun
    stability x2 (verdicts AND per-seed outcomes), the 8-seed probe
    (zero fail outcomes; seeds 0-3 reproduce run1), and the Storm
    module corpus delta (100 -> 167).

    python3 tests/glm_wave2/storm_widen2_test.py

Scratch: build/glm2-storm-widen2/test-run/ (removed unless
D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import struct
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/glm2-storm-widen2"
PRIOR_BUILD = ROOT / "build/glm2-storm-module-difftest"
SANDBOX = BUILD / "sandbox/Storm.dll"
PRIV_STORM = ROOT / "priv/game/1.14b/PC-100x/Storm.dll"
STORM_SHA256 = (
    "602dcd199e9fc7e109933ca2e2fa8722"
    "e5a2a97e00eeed37b600a62b6e9f316c")
PRIORS = [ROOT / "build/glm2-difftest-scale/storm_entries.txt",
          ROOT / "build/glm2-difftest-recover/stormcrypto_entries.txt",
          PRIOR_BUILD / "all_entries.txt"]
BLOCKS = {"block_521_552": range(521, 553),
          "block_601_647": range(601, 648)}
# the classified non-pass rows (STORM_WIDEN2.md): the FLAG_POLICY
# record-artifact site and the four budget-edge untriaged-liveness rows
RECORD_ARTIFACT = {0x6FFB49E0}          # ord 640
RECORD_PRODUCER = 0x6FFB4A03            # `test`
UNTRIAGED = {0x6FFD7810, 0x6FFD8680, 0x6FFD8400, 0x6FFB4CF0}
UNCOVERED_OP = "FLOAT_ADD"              # lives only in ord 540's row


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
                blocks=BLOCKS):
    """The storm-widen2 recipe: ALL census-eligible code-bearing
    ordinals in each block (non-thunk, no computed jump, <= 400 insns,
    not in any prior corpus), empty slots skipped, deterministic."""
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
    determinism."""

    @staticmethod
    def _fixture():
        # blocks 10..14 and 20..24; ord 12 has an EMPTY export slot;
        # ord 13 is a prior; ord 14 is a census thunk; ord 23 has a
        # computed jump; ord 24 is over the insn bound
        ords = {10: 0x6FFB1000, 11: 0x6FFB1040, 12: None,
                13: 0x6FFB1080, 14: 0x6FFB10C0,
                20: 0x6FFB2000, 21: 0x6FFB2040, 22: 0x6FFB2080,
                23: 0x6FFB20C0, 24: 0x6FFB2100}
        cen = {va: cfn(va, 10) for va in ords.values() if va}
        cen[0x6FFB10C0] = cfn(0x6FFB10C0, 10, thunk=True)
        cen[0x6FFB20C0] = cfn(0x6FFB20C0, 10, computed_jump=True)
        cen[0x6FFB2100] = cfn(0x6FFB2100, 401)
        return cen, ords

    def test_shapes_gates_and_empty_slots(self):
        cen, ords = self._fixture()
        blocks = {"block_a": range(10, 15), "block_b": range(20, 25)}
        sel = pick_blocks(cen, ords, {0x6FFB1080}, blocks)
        self.assertEqual(sel["block_a"],
                         [0x6FFB1000, 0x6FFB1040])   # 12 empty, 13 prior,
        self.assertEqual(sel["block_b"],             # 14 thunk
                         [0x6FFB2000, 0x6FFB2040, 0x6FFB2080])  # 23 cj, 24 big

    def test_priors_never_return(self):
        cen, ords = self._fixture()
        prior = {va for va in ords.values() if va}
        blocks = {"block_a": range(10, 15), "block_b": range(20, 25)}
        sel = pick_blocks(cen, ords, prior, blocks)
        self.assertEqual([sel["block_a"], sel["block_b"]], [[], []])

    def test_deterministic(self):
        cen, ords = self._fixture()
        self.assertEqual(pick_blocks(cen, ords, set()),
                         pick_blocks(cen, ords, set()))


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

    def test_block_slot_shapes(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox Storm.dll (run not done)")
        ords = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), 346)          # code-bearing ordinals
        self.assertEqual(min(ords), 101)          # ordinal base 101
        self.assertEqual(max(ords), 647)          # last export slot
        # block slot shapes (STORM_WIDEN2.md): 521-552 has 2 empty
        # slots (522, 526); 601-647 is fully code-bearing
        self.assertEqual(sum(1 for o in range(521, 553) if o in ords), 30)
        self.assertEqual(sum(1 for o in range(601, 648) if o in ords), 47)


class StormWiden2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("stormw2-run1", "stormw2-run2", "stormw2-run3",
                  "probe-seeds8"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_disjoint_from_priors_and_block_shaped(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        prior: set[int] = set()
        for p in PRIORS:
            if p.exists():
                prior |= hexset(p)
        sel = hexset(f)
        self.assertEqual(len(sel), 67)
        self.assertFalse(sel & prior)
        sj = json.loads((BUILD / "selection.json").read_text())
        self.assertEqual(sj["strata"], {"block_521_552": 27,
                                        "block_601_647": 40})
        by_entry = {e["entry"]: e["ord"] for e in sj["entries"]}
        b1 = {e for e in sel if 521 <= by_entry[e] <= 552}
        b2 = {e for e in sel if 601 <= by_entry[e] <= 647}
        self.assertEqual((len(b1), len(b2)), (27, 40))
        self.assertEqual(b1 | b2, sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "storm-widen2" / "storm-widen2_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_frozen_policy(self):
        r = self.reports.get("stormw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 67)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 62)
        self.assertEqual(c["untriaged-liveness"], 4)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        # the gate: NO DIVERGED row exists at all, so the corpus adds
        # zero unexplained rows; the one flag row is the policy-proven
        # record-artifact class with its named producer site
        r = self.reports.get("stormw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] in ("fail", "flags")], [])
        row = next(f for f in r["functions"]
                   if f["verdict"] == "record-artifact")
        self.assertEqual(row["entry"], 0x6FFB49E0)
        seed = next(v for v in row["seeds"].values()
                    if v["outcome"] == "record-artifact")
        self.assertIn(f"after {RECORD_PRODUCER:#x}", seed["why"])
        self.assertIn("UNSAT for its own operand images", seed["why"])
        self.assertEqual(sorted(f["entry"] for f in r["functions"]
                                if f["verdict"] == "untriaged-liveness"),
                         sorted(UNTRIAGED))

    def test_op_coverage_36_of_37_with_named_gap(self):
        r = self.reports.get("stormw2-run1")
        j = BUILD / "storm-widen2" / "storm-widen2_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [UNCOVERED_OP])
        # the gap is located: the op's only row is the named
        # budget-edge untriaged-liveness function, not a missing stratum
        self.assertTrue(ops[UNCOVERED_OP] <= UNTRIAGED)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["stormw2-run1"])
        self.assertEqual(s1, snap(self.reports["stormw2-run2"]))
        self.assertEqual(s1, snap(self.reports["stormw2-run3"]))

    def test_probe_seeds8_zero_fail_and_window_agrees(self):
        r = self.reports.get("probe-seeds8")
        if r is None:
            self.skipTest("no 8-seed probe (run not done)")
        rows = {f["entry"]: f for f in r["functions"]}
        self.assertEqual(set(rows), UNTRIAGED | RECORD_ARTIFACT)
        for e, f in rows.items():
            outs = {v["outcome"] for v in f["seeds"].values()}
            self.assertNotIn("fail", outs, hex(e))
            self.assertNotIn("flags", outs, hex(e))
            self.assertEqual(len(f["seeds"]), 8, hex(e))
            if e in RECORD_ARTIFACT:
                self.assertIn("record-artifact", outs)
        # the frozen window (seeds 0-3) reproduces run1 per-seed even
        # though the probe ran under a later comparator (lifter hash
        # moved with the concurrent difftest-lane edits)
        s1 = {f["entry"]: {k: v["outcome"] for k, v in
                           f["seeds"].items()}
              for f in self.reports["stormw2-run1"]["functions"]}
        for e, f in rows.items():
            self.assertEqual({k: v["outcome"] for k, v in
                              sorted(f["seeds"].items())[:4]},
                             {k: s1[e][k] for k in sorted(s1[e])},
                             hex(e))

    def test_storm_module_corpus_delta(self):
        # storm module corpus: 20 (storm) + 18 (stormcrypto) + 62
        # (widen1) + 67 (this lane) = 167 rows
        priors = []
        for p in (ROOT / "build/glm2-difftest-scale/storm-run1/report.json",
                  ROOT / "build/glm2-difftest-recover/stormcrypto-run1/report.json",
                  PRIOR_BUILD / "stormw1-run1/report.json"):
            if p.exists():
                priors.append(json.loads(p.read_text()))
        r = self.reports.get("stormw2-run1")
        if len(priors) < 3 or r is None:
            self.skipTest("prior storm reports missing")
        self.assertEqual(sum(len(d["functions"]) for d in priors)
                         + len(r["functions"]), 167)
        c = Counter()
        for d in priors:
            c.update(f["verdict"] for f in d["functions"])
        c.update(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 155)
        self.assertEqual(c["untriaged-liveness"], 9)
        self.assertEqual(c["record-artifact"], 2)
        self.assertEqual(c["fail"], 1)     # the classified widen1 ord-492 row


if __name__ == "__main__":
    unittest.main(verbosity=2)
