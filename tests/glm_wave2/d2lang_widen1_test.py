"""d2lang_widen1_test.py — the D2Lang.dll widen1 succession (root
late-flush landing; the lane went quiet post-run pre-write).

Shape: 140 rows = 131 VERIFIED-IDENTICAL + 8 UNTRIAGED-LIVENESS (the
§11 budget-edge prefix class) + 1 classified DIVERGED (0x6fc45f80:
ZF/OF diverge after 0x6fc45f87 — the flag-record emit defect from the
generation lifter 0c082b8a, pre-repair). Zero overlap with the w1
family (79 entries). D2Lang census: 79 + 140 = 219 bodies covered.

Stdlib only; SKIP-not-fail when the build/ evidence is pruned."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads((ROOT / path).read_text())


class D2LangWiden1Tests(unittest.TestCase):
    maxDiff = None

    @classmethod
    def setUpClass(cls):
        base = ROOT / "build/glm2-d2lang-widen1"
        if not (base / "d2l2-run3/report.json").is_file():
            raise unittest.SkipTest(
                "d2lang-widen1 evidence pruned under build/")

    def test_three_generations_verdict_identical(self):
        """d2l2-run1..3 carry identical verdicts AND per-seed outcomes."""
        key = lambda rows: {r["entry"]: (r["verdict"],          # noqa: E731
                                         json.dumps(r.get("seeds"),
                                                    sort_keys=True))
                            for r in rows}
        gens = [key(load(f"build/glm2-d2lang-widen1/d2l2-run{i}"
                         "/report.json")["functions"]) for i in (1, 2, 3)]
        for gen in gens[1:]:
            self.assertEqual(gen, gens[0], "generation identity")

    def test_shape_and_named_rows(self):
        """140 rows = 131 V + 8 UL + 1 DIVERGED; all 9 non-pass rows
        named; zero lift-trap/RA/INC."""
        r = load("build/glm2-d2lang-widen1/d2l2-run3/report.json")
        rows = {f["entry"]: f["verdict"] for f in r["functions"]}
        self.assertEqual(len(rows), 140)
        import collections
        v = collections.Counter(rows.values())
        self.assertEqual(v["pass"], 131)
        self.assertEqual(v["untriaged-liveness"], 8)
        self.assertEqual(v["fail"], 1)
        for bad in ("lift-trap", "record-artifact", "inconclusive"):
            self.assertEqual(v[bad], 0, bad)
        named = sorted(f"{e:#010x}" for e, vd in rows.items()
                       if vd != "pass")
        self.assertEqual(len(named), 9)  # 8 UL + 1 fail
        self.assertIn("0x6fc45f80", named)  # the DIVERGED row
        self.assertEqual(rows[0x6fc45f80], "fail")
        # the fail row's triage: ZF/OF diverge after 0x6fc45f87
        tri = load("build/glm2-d2lang-widen1/d2l2-run3/report.json")
        f = next(x for x in tri["functions"] if x["entry"] == 0x6fc45f80)
        t = f.get("triage") or {}
        self.assertEqual(t.get("pc"), 0x6fc45f87)

    def test_disjoint_from_w1(self):
        """Zero overlap with the w1 family's 79 entries — 79 + 140 =
        219 of the module's census."""
        w1 = load("build/glm2-d2lang-difftest/d2l1-ver4/report.json")
        w1e = {f["entry"] for f in w1["functions"]}
        new = load("build/glm2-d2lang-widen1/d2l2-run3/report.json")
        newe = {f["entry"] for f in new["functions"]}
        self.assertEqual(len(w1e), 79)
        self.assertEqual(len(newe), 140)
        self.assertEqual(sorted(w1e & newe), [])
        self.assertEqual(len(w1e | newe), 219)


if __name__ == "__main__":
    unittest.main()
