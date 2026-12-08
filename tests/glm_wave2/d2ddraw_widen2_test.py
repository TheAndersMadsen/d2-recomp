"""d2ddraw_widen2_test.py — the D2DDraw.dll widen2 succession (root
late-flush landing; lane glm2-d2ddraw-widen2 went quiet post-run
pre-write — the evidence was complete on disk).

Shape: 109 rows = 105 VERIFIED-IDENTICAL + 4 UNTRIAGED-LIVENESS (the
§11 budget-edge prefix class), zero fail/lift-trap/RA at prefix 20001;
probe-seeds8 classifies 1 row proven-RA at 40001 (probe evidence, not
folded). Zero w1 overlap: chained --exclude over ALL 54 w1 entries —
44 + ... 54 + 109 = 163 of the module's census.

Stdlib only; SKIP-not-fail when the build/ evidence is pruned."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads((ROOT / path).read_text())


class D2DDrawWiden2Tests(unittest.TestCase):
    maxDiff = None

    @classmethod
    def setUpClass(cls):
        base = ROOT / "build/glm2-d2ddraw-widen2"
        if not (base / "ddw2-run3/report.json").is_file():
            raise unittest.SkipTest(
                "d2ddraw-widen2 evidence pruned under build/")

    def test_three_generations_verdict_identical(self):
        """ddw2-run1..3 carry identical verdicts AND per-seed outcomes."""
        key = lambda rows: {r["entry"]: (r["verdict"],          # noqa: E731
                                         json.dumps(r.get("seeds"),
                                                    sort_keys=True))
                            for r in rows}
        gens = [key(load(f"build/glm2-d2ddraw-widen2/ddw2-run{i}"
                         "/report.json")["functions"]) for i in (1, 2, 3)]
        for gen in gens[1:]:
            self.assertEqual(gen, gens[0], "generation identity")

    def test_shape_and_non_pass_rows(self):
        """109 rows = 105 V + 4 UL; the 4 UL rows are the named
        budget-edge set; zero fail/trap/RA."""
        r = load("build/glm2-d2ddraw-widen2/ddw2-run3/report.json")
        rows = {f["entry"]: f["verdict"] for f in r["functions"]}
        self.assertEqual(len(rows), 109)
        import collections
        v = collections.Counter(rows.values())
        self.assertEqual(v["pass"], 105)
        self.assertEqual(v["untriaged-liveness"], 4)
        for bad in ("fail", "lift-trap", "record-artifact"):
            self.assertEqual(v[bad], 0, bad)
        named = sorted(f"{e:#010x}" for e, vd in rows.items()
                       if vd != "pass")
        self.assertEqual(named, ["0x6f8e6e3b", "0x6f8e6e91",
                                 "0x6f8e7fda", "0x6f8e9ee0"])

    def test_disjoint_from_w1(self):
        """Zero overlap with the w1 family's 54 entries — 54 + 109 =
        163 of the module's census."""
        w1 = load("build/glm2-d2ddraw-difftest/ddw1-run3/report.json")
        w1e = {f["entry"] for f in w1["functions"]}
        new = load("build/glm2-d2ddraw-widen2/ddw2-run3/report.json")
        newe = {f["entry"] for f in new["functions"]}
        self.assertEqual(len(w1e), 54)
        self.assertEqual(len(newe), 109)
        self.assertEqual(sorted(w1e & newe), [])
        self.assertEqual(len(w1e | newe), 163)

    def test_probe_evidence_present(self):
        """The probe-seeds8 evidence exists on disk beside the corpus
        (1 proven RA at 40001 — probe classification, not folded)."""
        probe = ROOT / ("build/glm2-d2ddraw-widen2/probe-seeds8"
                        "/report.json")
        self.assertTrue(probe.is_file())
        rows = {f["entry"]: f["verdict"] for f in
                load("build/glm2-d2ddraw-widen2/probe-seeds8"
                     "/report.json")["functions"]}
        self.assertIn("record-artifact", rows.values())


if __name__ == "__main__":
    unittest.main()
