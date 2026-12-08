"""d2vidtst_widen2_test.py — the d2vidtst widen2 succession (root landing;
lane glm2-d2vidtst-widen2 r2 died pre-write after completing its evidence —
the late-flush procedure landed the evidence directly).

The family: D2VidTst.exe (the corpus's 22nd PE — a base-install 1.14b EXE
with ZERO exports; census strata only) widen round: the ENTIRE named
remainder (149 non-leaf census bodies <=200 insns + 21 leaves + 20
float-hinted + the PE entrypoint 0x406c4e), chained --exclude over ALL 44
w1 entries — zero overlap, asserted here.

Evidence (build/glm2-d2vidtst-widen2/, gitignored): reflink sandbox
(sha256 4143fef1... == priv), d2vidtst_census.json, lane-local
pcodelift_fp80.py, FIVE stable generations — d2w2-run1..3 (the frozen
corpus at prefix 20001) + d2w2-run4/5-sdead (the lane's own
static-deadflag succession pair) — ALL verdict-identical.

Shape: 190 rows = 183 VERIFIED-IDENTICAL + 5 UNTRIAGED-LIVENESS
+ 1 DIVERGED + 1 INCONCLUSIVE. Non-pass rows classified first-hand:
- 0x4068c5 (DIVERGED, seed 3): stale CF/PF image over the `cmp x,0`
  record @0x4068cb — p-code INT_LESS x,0 is architecturally always 0
  (the oracle's CF=0/PF=1 is right); budget-INDEPENDENT (still fails at
  the 40001 window, probe d2w2-probe-40001) — the elider family.
- 0x401b90 (INCONCLUSIVE, all 4 seeds): the documented HL-003
  oracle-stopped class, budget-independent.

Stdlib only; SKIP-not-fail when the build/ evidence is pruned."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads((ROOT / path).read_text())


class D2VidTstWiden2Tests(unittest.TestCase):
    maxDiff = None

    @classmethod
    def setUpClass(cls):
        base = ROOT / "build/glm2-d2vidtst-widen2"
        if not (base / "d2w2-run3/report.json").is_file():
            raise unittest.SkipTest(
                "d2vidtst-widen2 evidence pruned under build/")

    def test_five_generations_verdict_identical(self):
        """All five generations (runs 1-3 + the static-deadflag pair)
        carry identical verdicts AND per-seed outcomes — rerun x4."""
        key = lambda rows: {r["entry"]: (r["verdict"],          # noqa: E731
                                         json.dumps(r.get("seeds"),
                                                    sort_keys=True))
                            for r in rows}
        gens = [key(load(f"build/glm2-d2vidtst-widen2/d2w2-run{i}"
                         "/report.json")["functions"])
                for i in (1, 2, 3)]
        gens += [key(load(f"build/glm2-d2vidtst-widen2/d2w2-run{i}"
                          "-sdead/report.json")["functions"])
                 for i in (4, 5)]
        for gen in gens[1:]:
            self.assertEqual(gen, gens[0], "generation identity")

    def test_shape_and_non_pass_rows(self):
        """190 rows = 183 V + 5 UL + 1 DIVERGED + 1 INCONCLUSIVE; both
        non-pass rows named and budget-independent (the 40001 probe)."""
        r = load("build/glm2-d2vidtst-widen2/d2w2-run3/report.json")
        rows = {f["entry"]: f["verdict"] for f in r["functions"]}
        self.assertEqual(len(rows), 190)
        import collections
        v = collections.Counter(rows.values())
        self.assertEqual(v["pass"], 183)
        self.assertEqual(v["untriaged-liveness"], 5)
        self.assertEqual(v["fail"], 1)
        self.assertEqual(v["inconclusive"], 1)
        self.assertEqual(f"{0x4068c5:#010x}", "0x004068c5")
        self.assertEqual(rows[0x4068c5], "fail")
        self.assertEqual(rows[0x401b90], "inconclusive")
        # budget-independence: the 40001 probe classifies both the same
        probe = load("build/glm2-d2vidtst-widen2/d2w2-probe-40001"
                     "/report.json")
        prow = {f["entry"]: f["verdict"] for f in probe["functions"]}
        self.assertEqual(prow[0x4068c5], "fail")
        self.assertEqual(prow[0x401b90], "inconclusive")

    def test_disjoint_from_w1(self):
        """Zero overlap with the w1 family's 44 entries (chained
        --exclude) — 44 + 190 = 234 of the module's census."""
        w1 = load("build/glm2-d2vidtst-difftest/d2v1-run3/report.json")
        w1e = {f["entry"] for f in w1["functions"]}
        new = load("build/glm2-d2vidtst-widen2/d2w2-run3/report.json")
        newe = {f["entry"] for f in new["functions"]}
        self.assertEqual(len(w1e), 44)
        self.assertEqual(len(newe), 190)
        self.assertEqual(sorted(w1e & newe), [])
        self.assertEqual(len(w1e | newe), 234)

    def test_probe_directory_documents_the_classification(self):
        """The 40001 probe evidence exists on disk beside the corpus."""
        probe = ROOT / ("build/glm2-d2vidtst-widen2/d2w2-probe-40001"
                        "/report.json")
        self.assertTrue(probe.is_file(),
                        "the 40001 classification probe is part of the "
                        "evidence tree")


if __name__ == "__main__":
    unittest.main()
