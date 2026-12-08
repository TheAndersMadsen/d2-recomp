"""d2gfx_w3_test.py — the D2Gfx.dll w3 succession (root direct landing;
the launched lane stalled pre-write — root ran the corpus from the w2
evidence tree).

Shape: 11 rows = 8 VERIFIED-IDENTICAL + 2 UNTRIAGED-LIVENESS (verified
pass-deadflag under the wrapper) + 1 classified DIVERGED (0x6faa1970:
the SHL-record emit defect @0x6faa198b — count=5, Ghidra's SF mux
approximates; the oracle is result-based; the SHL twin of
find_shr_of_fixes is the named next lifter succession). Zero overlap
with the w1+w2 corpus (71 + 182 = 253 landed; 253 + 11 = 264... the
full non-CJ census is 277/278 with the CJ body gapped).

Stdlib only; SKIP-not-fail when the build/ evidence is pruned."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads((ROOT / path).read_text())


class D2GfxW3Tests(unittest.TestCase):
    maxDiff = None

    @classmethod
    def setUpClass(cls):
        base = ROOT / "build/glm2-d2gfx-widen2"
        if not (base / "w3-run1/report.json").is_file():
            raise unittest.SkipTest(
                "d2gfx-w3 evidence pruned under build/")

    def test_three_generations_verdict_identical(self):
        """w3-run1..3 carry identical verdicts AND per-seed outcomes;
        the verified-deadflag pair (ver/ver2) matches with 2 UL ->
        pass-deadflag."""
        key = lambda rows: {r["entry"]: (r["verdict"],          # noqa: E731
                                         json.dumps(r.get("seeds"),
                                                    sort_keys=True))
                            for r in rows}
        gens = [key(load(f"build/glm2-d2gfx-widen2/w3-run{i}"
                         "/report.json")["functions"]) for i in (1, 2, 3)]
        for gen in gens[1:]:
            self.assertEqual(gen, gens[0], "generation identity")
        # the wrapper run: both UL rows verify pass-deadflag
        ver = key(load("build/glm2-d2gfx-widen2/w3-ver-20001"
                       "/report.json")["functions"])
        self.assertEqual(ver[0x6faa1d90][0], "pass-deadflag")
        self.assertEqual(ver[0x6faaa8e0][0], "pass-deadflag")

    def test_shape_and_named_rows(self):
        """11 rows = 8 V + 2 UL + 1 DIVERGED; all three named;
        zero overlap with the w1+w2 corpus."""
        r = load("build/glm2-d2gfx-widen2/w3-run1/report.json")
        rows = {f["entry"]: f["verdict"] for f in r["functions"]}
        self.assertEqual(len(rows), 11)
        import collections
        v = collections.Counter(rows.values())
        self.assertEqual(v["pass"], 8)
        self.assertEqual(v["untriaged-liveness"], 2)
        self.assertEqual(v["fail"], 1)
        named = sorted(f"{e:#010x}" for e, vd in rows.items()
                       if vd != "pass")
        self.assertEqual(named, ["0x6faa1970", "0x6faa1d90", "0x6faaa8e0"])
        self.assertEqual(rows[0x6faa1970], "fail")
        # the fail row's triage: PF/ZF/SF diverge after the SHL record
        tri = load("build/glm2-d2gfx-widen2/w3-run1/report.json")
        f = next(x for x in tri["functions"] if x["entry"] == 0x6faa1970)
        t = f.get("triage") or {}
        self.assertEqual(t.get("pc"), 0x6faa198b)

    def test_refresh16_longprefix_refinement(self):
        """refresh-16: at prefix 60001 on the current lifter 7d15b2ff the
        0x6faa1970 prefix-budget fail re-witnesses untriaged-liveness
        (x2 stable, w3-run4-lp/w3-run5-lp); the other 10 rows keep
        their w3-run1 verdicts. The canonical cites w3-run4-lp."""
        base = "build/glm2-d2gfx-widen2"
        if not (ROOT / f"{base}/w3-run4-lp/report.json").is_file():
            raise unittest.SkipTest("w3-run4-lp evidence pruned")
        key = lambda r: {x["entry"]: (x["verdict"],             # noqa: E731
                                      json.dumps(x.get("seeds"),
                                                 sort_keys=True))
                         for x in r["functions"]}
        gens = [key(load(f"{base}/w3-run{i}-lp/report.json"))
                for i in (4, 5)]
        # refresh-68: run4-lp (the canonical citation) carries the
        # wrapper fold in-place — its 3 UL rows re-cite 3 VD via the
        # promoted wrapper (0x6faa1d90/0x6faaa8e0 at 20001 x2;
        # 0x6faa1970 at the 40001 window x2, the documented placement
        # class); run5-lp stays the frozen pre-fold generation
        moved = {e for e in gens[0] if gens[0][e] != gens[1][e]}
        self.assertEqual(moved, {0x6faa1970, 0x6faa1d90, 0x6faaa8e0})
        for e in moved:
            self.assertEqual(gens[1][e][0], "untriaged-liveness", hex(e))
            self.assertEqual(gens[0][e][0], "pass-deadflag", hex(e))
        v = {e: vd for e, (vd, _) in gens[0].items()}
        self.assertEqual(v[0x6faa1970], "pass-deadflag")
        self.assertEqual(sum(1 for x in v.values() if x == "pass"), 8)
        self.assertEqual(sum(1 for x in v.values() if x == "fail"), 0)
        import collections
        c = collections.Counter(v.values())
        self.assertEqual(dict(c), {"pass": 8, "pass-deadflag": 3})
        r4 = load(f"{base}/w3-run4-lp/report.json")
        self.assertEqual(r4["meta"]["prefix"], 60001)
        self.assertEqual(r4["meta"]["lifter_sha256"][:8], "7d15b2ff")

    def test_disjoint_from_w1_w2(self):
        """Zero overlap with the w1 (71) + w2 (182) corpora; 71 + 182 +
        11 = 264 of the module's 278-body non-CJ census."""
        w1 = load("build/glm2-d2gfx-difftest/d2f1-run3/report.json")
        w2 = load("build/glm2-d2gfx-widen2/d2fw2-run3/report.json")
        w1e = {f["entry"] for f in w1["functions"]}
        w2e = {f["entry"] for f in w2["functions"]}
        w3 = load("build/glm2-d2gfx-widen2/w3-run1/report.json")
        w3e = {f["entry"] for f in w3["functions"]}
        self.assertEqual(len(w1e), 71)
        self.assertEqual(len(w2e), 182)
        self.assertEqual(len(w3e), 11)
        self.assertEqual(sorted(w1e & w3e), [])
        self.assertEqual(sorted(w2e & w3e), [])
        self.assertEqual(len(w1e | w2e | w3e), 264)


if __name__ == "__main__":
    unittest.main()
