#!/usr/bin/env python3
"""deadflag_verify_all_test.py — the verified-deadflag all-module sweep
(wave-44 bench #36, deadflag-comparator-rule succession). Stdlib only,
deterministic; real-run evidence is read-only over build/ and SKIP-not-
fail when pruned:

  * THE OPT-IN, used as documented (DEADFLAG_COMPARATOR.md): the sweep
    never edits the comparator — every run goes through
    compare.prefix_check's own deadflag argument (default "untriaged",
    byte-for-byte historical);
  * the TARGET LIST frozen as data: every known budget-edge row at the
    time of the sweep — storm originals (5, storm-widen1), storm-widen2
    ords 537/540/529/643 (+ the ord-640 probe row), d2game-w1
    0x6fcbaaa0/0x6fce5940, d2game-widen2 0x6fc69ef0/0x6fd252f0, plus the
    11 round-5/6 rows already upgraded (re-asserted, not skipped);
  * the RANK-fold consequence, derived: run.py folds a row to its
    max-RANK seed outcome (record-artifact 2.5 > pass-deadflag 2.25 >
    pass 2; untriaged-liveness 2.8 tops the default fold) — so a row
    holding a proven-UNSAT record seed displays RECORD-ARTIFACT under
    the verified policy even when its other seeds upgrade. The sweep
    reports those rows as honestly NOT converted (no forcing);
  * sandbox provenance: reflink copies under
    build/glm2-deadflag-verify-all/ hash-equal to the priv bytes the
    rounds used (Storm.dll 1.14b PC-100x, D2Game.dll, 1.14d Game.exe,
    fp80 wrapper);
  * the real-run evidence (six corpora x {default control, verified,
    verified rerun} + the 8-seed probe, SKIP when pruned):
      - the default-policy control reproduces the FROZEN round report
        per-seed on every row (435 rows across the six corpora);
      - the verified policy upgrades EXACTLY the witnessed target rows
        to pass-deadflag (12 new conversions + 11 re-asserted) and
        leaves every other row's verdict AND per-seed outcomes
        byte-identical under BOTH policies;
      - the two record-artifact rows (storm-widen1 0x6ffcbe20, d2w1
        0x6fcbaaa0) fold to record-artifact with the UNSAT seed intact
        and their budget-edge seeds witnessed pass-deadflag;
      - every witness record is valid data (first_index > 0 — no
        seed-image difference; constant oracle/lifted images; sane
        interval indices), the per-row witness counts match the frozen
        table, canonical witness sets are stable x2, and the fresh
        r5/r6 witness records are byte-equal to the comparator lane's
        frozen ones;
      - the 8-seed probe under the verified policy: 13 witnessed
        pass-deadflag seeds, ords 537/540/529 row-level pass-deadflag,
        ord 643 and ord 640 honestly record-artifact (UNSAT seeds at
        the doubled seed window).

    python3 tests/glm_wave2/deadflag_verify_all_test.py

Scratch: none (read-only over build/glm2-deadflag-verify-all/ and the
frozen round reports).
"""
from __future__ import annotations

import hashlib
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
sys.path.insert(0, str(ROOT / "tools/recomp"))
import compare  # noqa: E402

LANE = ROOT / "build/glm2-deadflag-verify-all"

# ---- the sweep frozen as data -----------------------------------------------
# corpus -> (frozen round report, default-control run, verified runs,
#            target rows, row-level pass-deadflag conversions, rows whose
#            fold honestly moves to record-artifact, witness count)
CORPORA = {
    "sw1": dict(frozen="build/glm2-storm-module-difftest/stormw1-run1/report.json",
                targets=[0x6FFB1330, 0x6FFB82C0, 0x6FFBCCB0, 0x6FFCBE20,
                         0x6FFDFBC0],
                upgraded=[0x6FFB1330, 0x6FFB82C0, 0x6FFBCCB0, 0x6FFDFBC0],
                refolded=[0x6FFCBE20], witnesses=7),
    "sw2": dict(frozen="build/glm2-storm-widen2/stormw2-run1/report.json",
                targets=[0x6FFD7810, 0x6FFD8680, 0x6FFD8400, 0x6FFB4CF0],
                upgraded=[0x6FFD7810, 0x6FFD8680, 0x6FFD8400, 0x6FFB4CF0],
                refolded=[], witnesses=8),
    "d2w1": dict(frozen="build/glm2-d2game-module-difftest/d2w1-run1/report.json",
                 targets=[0x6FCBAAA0, 0x6FCE5940],
                 upgraded=[0x6FCE5940],
                 refolded=[0x6FCBAAA0], witnesses=2),
    "d2w2": dict(frozen="build/glm2-d2game-widen2/d2w2-run1/report.json",
                 targets=[0x6FC69EF0, 0x6FD252F0],
                 upgraded=[0x6FC69EF0, 0x6FD252F0],
                 refolded=[], witnesses=3),
    "r5": dict(frozen="build/glm2-difftest-round5/widen5-run2-fallback/report.json",
               targets=[0x00410C40, 0x0042BE10, 0x0042C6A0, 0x005452C0,
                        0x006072F0, 0x00607680, 0x006B1E30],
               upgraded=[0x00410C40, 0x0042BE10, 0x0042C6A0, 0x005452C0,
                         0x006072F0, 0x00607680, 0x006B1E30],
               refolded=[], witnesses=9),
    "r6": dict(frozen="build/glm2-difftest-round6/widen6-run2-fallback/report.json",
               targets=[0x0042B660, 0x004BE0B0, 0x00607E20, 0x006B1DC0],
               upgraded=[0x0042B660, 0x004BE0B0, 0x00607E20, 0x006B1DC0],
               refolded=[], witnesses=6),
}
# per-row witness records in the verified runs (row -> count)
WITNESS_ROWS = {
    "sw1": {0x6FFB1330: 1, 0x6FFB82C0: 1, 0x6FFBCCB0: 1, 0x6FFCBE20: 1,
            0x6FFDFBC0: 3},
    "sw2": {0x6FFD7810: 1, 0x6FFD8680: 3, 0x6FFD8400: 2, 0x6FFB4CF0: 2},
    "d2w1": {0x6FCBAAA0: 1, 0x6FCE5940: 1},
    "d2w2": {0x6FC69EF0: 2, 0x6FD252F0: 1},
    "r5": {0x00410C40: 1, 0x0042BE10: 2, 0x0042C6A0: 1, 0x005452C0: 1,
           0x006072F0: 2, 0x00607680: 1, 0x006B1E30: 1},
    "r6": {0x0042B660: 2, 0x004BE0B0: 1, 0x00607E20: 1, 0x006B1DC0: 2},
}
# storm-widen2 8-seed probe under the verified policy (5 non-pass rows)
PROBE = dict(report=LANE / "sw2-probe-ver-1/witness_data.jsonl",
             row_verdicts={0x6FFD7810: "pass-deadflag", 0x6FFD8680: "pass-deadflag",
                           0x6FFD8400: "pass-deadflag", 0x6FFB4CF0: "record-artifact",
                           0x6FFB49E0: "record-artifact"},
             witness_rows={0x6FFD7810: 1, 0x6FFD8680: 5, 0x6FFD8400: 2,
                           0x6FFB4CF0: 2, 0x6FFB49E0: 3})
# comparator lane's frozen r5/r6 witness records (independent re-assert pin)
COMPARATOR_WITNESSES = {
    "r5": "build/glm2-deadflag-comparator-rule/run-r5-verified-1/witness_data.jsonl",
    "r6": "build/glm2-deadflag-comparator-rule/run-r6-verified-1/witness_data.jsonl",
}
# sandbox provenance: reflink copies hash-equal to the priv bytes
SANDBOX_SHA = {
    LANE / "sandbox/Storm.dll":
        (ROOT / "priv/game/1.14b/PC-100x/Storm.dll",
         "602dcd199e9fc7e109933ca2e2fa8722e5a2a97e00eeed37b600a62b6e9f316c"),
    LANE / "sandbox/D2Game.dll":
        (ROOT / "priv/game/1.14b/PC-100x/D2Game.dll",
         "a9f8f9c014a760b568212c99f17f2c1b4e0e4d60"
         "82f9971d04bd3250fa931927"),
    LANE / "sandbox-r56/Game.exe":
        (ROOT / "priv/game/1.14d/Game.exe",
         "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"),
}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def rows(path: str | Path) -> dict[int, dict]:
    return {f["entry"]: f
            for f in json.loads(Path(path).read_text(encoding="utf-8"))
            ["functions"]}


def perseed(row: dict) -> dict[str, str]:
    return {s: v["outcome"]
            for s, v in sorted((row.get("seeds") or {}).items())}


def canon_witnesses(path: str | Path) -> list[str]:
    return sorted(json.dumps(r, sort_keys=True)
                  for r in map(json.loads,
                               Path(path).read_text(encoding="utf-8")
                               .splitlines()))


class OptInDataTest(unittest.TestCase):
    """The lever is used as documented: runtime argument, default kept."""

    def test_policies_and_default_unchanged(self):
        self.assertEqual(compare.DEADFLAG_POLICIES, ("untriaged", "verified"))
        self.assertEqual(compare.RANK["pass-deadflag"], 2.25)

    def test_target_list_is_complete_and_disjoint(self):
        new = [e for c in ("sw1", "sw2", "d2w1", "d2w2")
               for e in CORPORA[c]["targets"]]
        reassert = CORPORA["r5"]["targets"] + CORPORA["r6"]["targets"]
        self.assertEqual(len(new), 13)          # 5 + 4 + 2 + 2
        self.assertEqual(len(reassert), 11)     # 7 + 4 round-5/6 rows
        all_rows = new + reassert
        self.assertEqual(len(set(all_rows)), len(all_rows))
        for name, c in CORPORA.items():
            self.assertEqual(set(c["upgraded"]) | set(c["refolded"]),
                             set(c["targets"]), name)
            self.assertEqual(WITNESS_ROWS[name].keys() <= set(c["targets"]),
                             True, name)

    def test_rank_fold_derives_the_honest_refold(self):
        # run.py's row fold (max-RANK over seeds, record-artifact 2.5):
        # a proven-UNSAT record seed dominates pass-deadflag, so such a
        # row can NEVER display verified — while under the default
        # policy the same row folded to untriaged-liveness (2.8).
        rank = dict(compare.RANK, **{"record-artifact": 2.5})
        self.assertLess(rank["pass-deadflag"], rank["record-artifact"])
        self.assertLess(rank["record-artifact"],
                        rank["untriaged-liveness"])
        fold = lambda ocs: max(ocs, key=lambda o: rank[o])  # noqa: E731
        self.assertEqual(fold(["record-artifact", "untriaged-liveness"]),
                         "untriaged-liveness")      # default-policy row
        self.assertEqual(fold(["record-artifact", "pass-deadflag"]),
                         "record-artifact")         # verified-policy row
        self.assertEqual(fold(["pass", "pass-deadflag"]), "pass-deadflag")
        self.assertEqual(fold(["pass"]), "pass")


class SandboxProvenanceTest(unittest.TestCase):
    """Reflink copies under the lane dir == the priv bytes (SKIP when
    pruned)."""

    def test_sandbox_copies_match_priv(self):
        if not all(p.exists() for p in SANDBOX_SHA):
            self.skipTest("lane sandbox pruned from build/")
        for copy, (priv, sha) in SANDBOX_SHA.items():
            self.assertEqual(sha256(copy), sha, str(copy))
            self.assertTrue(priv.exists(), str(priv))
            self.assertEqual(sha256(priv), sha, str(priv))


class SweepEvidenceTest(unittest.TestCase):
    """The sweep evidence (SKIP when pruned): default == frozen on every
    row; verified upgrades exactly the witnessed targets; x2 stable; the
    witnesses are valid, per-row pinned, and r5/r6 byte-equal to the
    comparator lane's frozen records."""

    def setUp(self):
        need = [LANE / f"{c}-{run}" / "report.json"
                for c in CORPORA for run in ("def-1", "ver-1", "ver-2")]
        need += [Path(c["frozen"]) for c in CORPORA.values()]
        if not all(p.exists() for p in need):
            self.skipTest("sweep evidence pruned from build/ (rerun the "
                          "documented recipe in DEADFLAG_VERIFY_ALL.md)")

    def test_default_control_reproduces_every_frozen_row(self):
        for name, c in CORPORA.items():
            frozen, dfl = rows(c["frozen"]), rows(
                LANE / f"{name}-def-1/report.json")
            self.assertEqual(set(frozen), set(dfl), name)
            for e, f in frozen.items():
                self.assertEqual(f["verdict"], dfl[e]["verdict"],
                                 f"{name} {e:#010x}")
                self.assertEqual(perseed(f), perseed(dfl[e]),
                                 f"{name} {e:#010x} per-seed")

    def test_verified_upgrades_exactly_the_witnessed_targets(self):
        for name, c in CORPORA.items():
            frozen = rows(c["frozen"])
            ver = rows(LANE / f"{name}-ver-1/report.json")
            for e, f in frozen.items():
                v = ver[e]
                if e in c["upgraded"]:
                    self.assertEqual(f["verdict"], "untriaged-liveness",
                                     f"{name} {e:#010x} frozen")
                    self.assertEqual(v["verdict"], "pass-deadflag",
                                     f"{name} {e:#010x}")
                    self.assertIn("pass-deadflag", set(perseed(v).values()))
                elif e in c["refolded"]:
                    self.assertEqual(v["verdict"], "record-artifact",
                                     f"{name} {e:#010x} refold")
                    self.assertIn("record-artifact", set(perseed(v).values()))
                    self.assertIn("pass-deadflag", set(perseed(v).values()))
                    upgraded = {s: o for s, o in perseed(f).items()
                                if o != perseed(v).get(s)}
                    self.assertTrue(upgraded and
                                    set(upgraded.values()) ==
                                    {"untriaged-liveness"}, f"{name} {e:#010x}")
                else:
                    self.assertEqual(f["verdict"], v["verdict"],
                                     f"{name} {e:#010x} must not move")
                    self.assertEqual(perseed(f), perseed(v),
                                     f"{name} {e:#010x} per-seed must not move")

    def test_witness_records_valid_and_per_row_pinned(self):
        for name, c in CORPORA.items():
            path = LANE / f"{name}-ver-1/witness_data.jsonl"
            self.assertTrue(path.exists(), str(path))
            recs = [json.loads(l) for l in
                    path.read_text(encoding="utf-8").splitlines()]
            self.assertEqual(len(recs), c["witnesses"], name)
            got: dict[int, int] = {}
            for r in recs:
                d = r["deadflag"]
                self.assertEqual(r["outcome"], "pass-deadflag")
                self.assertGreater(d["first_index"], 0,   # no seed-image diff
                                   r["trace_pc0"])
                self.assertGreater(d["prefix_insns"], 0)
                self.assertGreaterEqual(d["writes"], 0)
                self.assertGreaterEqual(d["calls"], 0)
                self.assertTrue(d["flags"], r["trace_pc0"])
                for f in d["flags"]:
                    self.assertIn(f["flag"], ("CF", "PF", "ZF", "SF", "OF"))
                    self.assertNotEqual(f["oracle_image"], f["lifted_image"])
                    self.assertLessEqual(f["first_index"], f["last_index"])
                got[r["trace_pc0"]] = got.get(r["trace_pc0"], 0) + 1
            self.assertEqual(got, WITNESS_ROWS[name], name)

    def test_verified_rerun_stable_x2(self):
        for name in CORPORA:
            a = rows(LANE / f"{name}-ver-1/report.json")
            b = rows(LANE / f"{name}-ver-2/report.json")
            self.assertEqual(set(a), set(b), name)
            for e, ra in a.items():
                self.assertEqual(ra["verdict"], b[e]["verdict"],
                                 f"{name} {e:#010x}")
                self.assertEqual(perseed(ra), perseed(b[e]),
                                 f"{name} {e:#010x}")
            wa = canon_witnesses(
                LANE / f"{name}-ver-1/witness_data.jsonl")
            wb = canon_witnesses(
                LANE / f"{name}-ver-2/witness_data.jsonl")
            self.assertEqual(wa, wb, f"{name} witness sets")

    def test_r5_r6_witnesses_equal_comparator_lane_frozen(self):
        for rnd, theirs in COMPARATOR_WITNESSES.items():
            tp = ROOT / theirs
            if not tp.exists():
                self.skipTest("comparator-lane witness jsonl pruned")
            self.assertEqual(canon_witnesses(LANE / f"{rnd}-ver-1"
                                             "/witness_data.jsonl"),
                             canon_witnesses(tp),
                             f"{rnd} fresh vs frozen witness records")


class ProbeEvidenceTest(unittest.TestCase):
    """The storm-widen2 8-seed probe under the verified policy (SKIP when
    pruned): witnesses on 13 seeds; the RA class boundary holds."""

    def setUp(self):
        self.report = LANE / "sw2-probe-ver-1/report.json"
        if not self.report.exists():
            self.skipTest("probe evidence pruned from build/")

    def test_row_verdicts_at_eight_seeds(self):
        got = rows(self.report)
        self.assertEqual(set(got), set(PROBE["row_verdicts"]))
        for e, want in PROBE["row_verdicts"].items():
            self.assertEqual(got[e]["verdict"], want, f"{e:#010x}")
            self.assertEqual(len(got[e]["seeds"]), 8, f"{e:#010x}")

    def test_probe_witnesses(self):
        recs = [json.loads(l) for l in
                PROBE["report"].read_text(encoding="utf-8").splitlines()]
        got: dict[int, int] = {}
        for r in recs:
            self.assertEqual(r["outcome"], "pass-deadflag")
            self.assertGreater(r["deadflag"]["first_index"], 0, r["trace_pc0"])
            got[r["trace_pc0"]] = got.get(r["trace_pc0"], 0) + 1
        self.assertEqual(got, PROBE["witness_rows"])
        self.assertEqual(sum(got.values()), 13)


if __name__ == "__main__":
    unittest.main()
