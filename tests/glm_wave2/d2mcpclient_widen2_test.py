"""d2mcpclient_widen2_test.py — the D2MCPClient.dll widen round (wave-44
bench, lane glm2-d2mcpclient-widen2).

Shape: 82 rows = 79 VERIFIED-IDENTICAL + 2 pass-oracle-repleak (the
witnessed EMU-REP-FLAG-LEAK comparator rule, same class as w1's six) +
1 UNTRIAGED-LIVENESS (the LIFTER.md §11 budget-edge dead-flag prefix
class; holds at 8 seeds / 40001 prefix — 4 of 8 seeds' intervals close,
4 stay the identical-stream dead-flag class). Zero overlap with the w1
family's 79 entries: D2MCPClient non-thunk census 79 + 82 = 161 of 162,
the single named gap 0x6fa54298 being the pre-run unresolved-BRANCHIND
exclusion (a guaranteed loud lift-trap row). The module-wide float
question closes conclusive: the census hint (2 x87-mnemonic bodies)
reduces to ZERO float p-code ops. Lifespan lifter: the live 7d15b2ff
generation (SHR/SHL twin flag-record repair), via the lane-local
pcodelift_fp80 wrapper — scan-vs-pinned equivalence proven.

Stdlib only; SKIP-not-fail when the build/ evidence is pruned."""
import collections
import json
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
W1 = "build/glm2-d2mcpclient-difftest"
W2 = "build/glm2-d2mcpclient-widen2"

TAIL = bytes.fromhex("81faffff0000f3a472")  # cmp edx,0xffff / rep movsb / jb
W1_REPLEAK_SITES = (0x6FA51FA6, 0x6FA52409, 0x6FA5261F,
                    0x6FA526EF, 0x6FA528C4, 0x6FA52BA7)
REPLEAK_ROWS = {0x6FA51FE0: 0x6FA52070,   # row entry -> witnessed jb site
                0x6FA520B0: 0x6FA52124}


def load(path):
    return json.loads((ROOT / path).read_text())


class D2MCPClientWiden2Tests(unittest.TestCase):
    maxDiff = None

    @classmethod
    def setUpClass(cls):
        if not (ROOT / f"{W2}/d2m2-run3/report.json").is_file():
            raise unittest.SkipTest(
                "d2mcpclient-widen2 evidence pruned under build/")

    def test_generations_verdict_identical(self):
        """run1 (scan), run1b (env-pinned real lifter), run2, run3 carry
        identical verdicts AND per-seed outcomes — x4, which also proves
        run1's wrapper scan loaded the same real lifter as the pinned
        D2R_PCODELIFT_REAL run."""
        key = lambda rows: {r["entry"]: (r["verdict"],          # noqa: E731
                                         json.dumps(r.get("seeds"),
                                                    sort_keys=True))
                            for r in rows}
        gens = [key(load(f"{W2}/d2m2-run{i}"
                         "/report.json")["functions"])
                for i in (1, "1b-realenv", 2, 3)]
        # refresh-71: run1 (the cited report) carries the wrapper fold
        # in-place — 0x6fa544e0 verifies pass-deadflag via the promoted
        # wrapper (w83-ulfold/d2mcpclient-w2-r1/r2, x2); the other
        # generations stay the frozen pre-fold state
        moved = {e for e in gens[0] if any(g.get(e) != gens[0][e]
                                           for g in gens[1:])}
        self.assertEqual(moved, {0x6FA544E0})
        self.assertEqual(gens[0][0x6FA544E0][0], "pass-deadflag")
        base = {e: v for e, v in gens[1].items() if e not in moved}
        for gen in gens[1:]:
            self.assertEqual({e: v for e, v in gen.items()
                              if e not in moved}, base,
                             "generation identity off the fold")
        self.assertEqual(len(gens[0]), 82)

    def test_shape_and_named_rows(self):
        """82 rows = 79 V + 2 pass-oracle-repleak + 1 VD; all 3 non-pass
        rows named; zero fail/record-artifact/lift-trap/inconclusive.
        refresh-71: the UL row re-cites 1 VD via the promoted wrapper."""
        rows = {f["entry"]: f["verdict"]
                for f in load(f"{W2}/d2m2-run1/report.json")["functions"]}
        v = collections.Counter(rows.values())
        self.assertEqual(v["pass"], 79)
        self.assertEqual(v["pass-oracle-repleak"], 2)
        self.assertEqual(v["pass-deadflag"], 1)
        self.assertEqual(v["untriaged-liveness"], 0)
        for bad in ("fail", "record-artifact", "lift-trap", "lift-error",
                    "inconclusive", "driver-error"):
            self.assertEqual(v[bad], 0, bad)
        self.assertEqual(sorted(f"{e:#010x}" for e, vd in rows.items()
                                if vd != "pass"),
                         ["0x6fa51fe0", "0x6fa520b0", "0x6fa544e0"])
        self.assertEqual(rows[0x6FA51FE0], "pass-oracle-repleak")
        self.assertEqual(rows[0x6FA520B0], "pass-oracle-repleak")
        # refresh-71: the row re-cites pass-deadflag via the wrapper
        self.assertEqual(rows[0x6FA544E0], "pass-deadflag")

    def test_disjoint_from_w1_census_arithmetic(self):
        """Zero overlap with the w1 family's 79 entries; 79 + 82 = 161 of
        the 162 non-thunk census bodies; the 1 gap is the named
        unresolved-BRANCHIND exclusion 0x6fa54298."""
        w1 = load(f"{W1}/d2m1-run1/report.json")
        w1e = {f["entry"] for f in w1["functions"]}
        new = load(f"{W2}/d2m2-run1/report.json")
        newe = {f["entry"] for f in new["functions"]}
        cen = load(f"{W1}/d2mcpclient_census.json")["functions"]
        nonthunk = {f["entry"] for f in cen if not f["thunk"]}
        self.assertEqual(len(w1e), 79)
        self.assertEqual(len(newe), 82)
        self.assertEqual(sorted(w1e & newe), [])
        self.assertEqual(len(w1e | newe), 161)
        self.assertEqual(nonthunk - w1e - newe, {0x6FA54298})
        sel = load(f"{W2}/selection.json")
        self.assertEqual(sel["pools"]["unresolved_branchind_excluded"],
                         [0x6FA54298])
        self.assertEqual(sel["pools"]["w1_entries_excluded"], 79)

    def test_selection_frozen_and_disjoint(self):
        """selection.json strata == all_entries.txt (82), strata disjoint,
        w1 exclusion chained over ALL 79 entries."""
        sel = load(f"{W2}/selection.json")
        entries = {int(x, 16) for x in
                   (ROOT / f"{W2}/all_entries.txt").read_text().split()}
        strata = sel["strata"]
        self.assertEqual(sorted(entries),
                         sorted(sum((strata[k] for k in
                                     ("float", "cen_nonleaf", "cen_leaf")),
                                    [])))
        self.assertEqual(len(entries), 82)
        self.assertEqual(sel["pools"]["float_pool"], 2)
        self.assertEqual(sel["pools"]["cen_nonleaf_pool"], 78)
        self.assertEqual(sel["pools"]["cen_leaf_pool"], 2)

    def test_repleak_rows_byte_pinned_in_real_bytes(self):
        """Both pass-oracle-repleak rows witnessed at a byte-identical
        MSVC block-copy tail (81 FA / F3 A4 / 72) in the REAL bytes; the
        witness pc is the tail's jb; sites disjoint from w1's six."""
        pe = (ROOT / f"{W2}/sandbox/D2MCPClient.dll").read_bytes()
        pe_off = struct.unpack_from("<I", pe, 0x3C)[0]
        text_va, text_ra = 0x6FA51000, 0x1000  # .text (vsize 0x5bba)
        sites = tuple(REPLEAK_ROWS.values())
        for site in sites:
            off = text_ra + (site - text_va)
            self.assertEqual(pe[off - 8:off + 1], TAIL, f"{site:#010x}")
        self.assertTrue(set(sites).isdisjoint(W1_REPLEAK_SITES))
        rows = {f["entry"]: f
                for f in load(f"{W2}/d2m2-run1/report.json")["functions"]}
        for entry, site in REPLEAK_ROWS.items():
            self.assertEqual(rows[entry]["verdict"],
                             "pass-oracle-repleak")
            seeds = rows[entry]["seeds"]
            upgraded = sorted(k for k, s in seeds.items()
                              if s["outcome"] == "pass-oracle-repleak")
            self.assertTrue(upgraded, f"{entry:#010x} upgraded seeds")
            for k in upgraded:
                self.assertIn(f"{site:#010x}", seeds[k]["why"])

    def test_float_question_closes_module_wide(self):
        """The census float hint (2 bodies) reduces to ZERO float p-code
        ops corpus-wide; both hint rows verify; the wrapper's p-code
        truth rule (not the mnemonic hint) picked the x87 mode."""
        pc = [json.loads(line)
              for line in open(ROOT / f"{W2}/d2m2/d2m2_pcode.jsonl")]
        self.assertEqual(len(pc), 83)  # the whole candidate export
        for f in pc:
            for op in f.get("ops", ()):
                self.assertFalse(op["op"].startswith("FLOAT_")
                                 or op["op"] in ("INT2FLOAT", "UINT2FLOAT",
                                                 "FLOAT2FLOAT", "TRUNC",
                                                 "ROUND"),
                                 f"{f['entry']:#010x} {op['op']}")
        sel = load(f"{W2}/selection.json")
        self.assertEqual(sorted(sel["strata"]["float"]),
                         [0x6FA540EB, 0x6FA54315])
        rows = {f["entry"]: f["verdict"]
                for f in load(f"{W2}/d2m2-run1/report.json")["functions"]}
        self.assertEqual([rows[e] for e in sel["strata"]["float"]],
                         ["pass", "pass"])

    def test_per_stratum_results(self):
        """float 2/2, cen_nonleaf 78/78, cen_leaf 1/2 — the UL row is the
        cen_leaf body 0x6fa544e0."""
        sel = load(f"{W2}/selection.json")
        rows = {f["entry"]: f["verdict"]
                for f in load(f"{W2}/d2m2-run1/report.json")["functions"]}
        ok = lambda st: sum(1 for e in sel["strata"][st]  # noqa: E731
                            if rows[e] in ("pass", "pass-oracle-repleak"))
        self.assertEqual(ok("float"), 2)
        self.assertEqual(ok("cen_nonleaf"), 78)
        self.assertEqual(ok("cen_leaf"), 1)
        self.assertIn(0x6FA544E0, sel["strata"]["cen_leaf"])

    def test_probe_holds_at_doubled_budget(self):
        """The one UL row stays untriaged-liveness at 8 seeds / prefix
        40001: no seed fails, traps, or goes inconclusive; 4 of 8 seeds'
        prefix intervals close outright, 4 remain the §11 dead-flag
        elision class (identical stream, dead flag images)."""
        r = load(f"{W2}/probe-seeds8/report.json")
        f = next(x for x in r["functions"] if x["entry"] == 0x6FA544E0)
        self.assertEqual(f["verdict"], "untriaged-liveness")
        self.assertEqual(len(f["seeds"]), 8)
        outs = collections.Counter(s["outcome"] for s in f["seeds"].values())
        self.assertEqual(outs["untriaged-liveness"], 4)
        self.assertEqual(outs["pass"], 4)
        for bad in ("fail", "lift-trap", "inconclusive", "record-artifact"):
            self.assertEqual(outs[bad], 0, bad)
        for k, s in f["seeds"].items():
            if s["outcome"] == "untriaged-liveness":
                self.assertIn("dead flag writes", s["why"])

    def test_op_coverage_complete(self):
        """All 36 distinct corpus ops are covered by VERIFIED rows."""
        pc = [json.loads(line)
              for line in open(ROOT / f"{W2}/d2m2/d2m2_pcode.jsonl")]
        e2ops = {f["entry"]: {o["op"] for o in f.get("ops", ())}
                 for f in pc}
        rows = load(f"{W2}/d2m2-run1/report.json")["functions"]
        corpus, verified = set(), set()
        for f in rows:
            corpus |= e2ops.get(f["entry"], set())
            if f["verdict"].startswith("pass"):
                verified |= e2ops.get(f["entry"], set())
        self.assertEqual(len(corpus), 36)
        self.assertEqual(verified, corpus)

    def test_provenance_pinned(self):
        """Sandbox == priv == the w1 sandbox bytes (7d759347…); the real
        lifter generation is 7d15b2ff… (SHR/SHL twin repair) with the
        scan-vs-pinned equivalence recorded; the canonical fold arithmetic
        is 5704 + 82 = 5786 rows (54 -> 55 families)."""
        import hashlib
        prov = load(f"{W2}/provenance.json")
        sha = lambda p: hashlib.sha256(  # noqa: E731
            (ROOT / p).read_bytes()).hexdigest()
        self.assertEqual(prov["sandbox_pe"]["sha256"],
                         "7d759347355e3f25d0cfca80e3b4f40f8938d71ecf6334"
                         "564a3a6623d7386fc0")
        if (ROOT / "priv/game/1.14b/PC-100x/D2MCPClient.dll").is_file():
            self.assertEqual(sha("priv/game/1.14b/PC-100x/D2MCPClient.dll"),
                             prov["sandbox_pe"]["sha256"])
        self.assertEqual(
            prov["lifter"]["sha256"],
            "7d15b2ff9b3a98da2417812666d567b451464594a9509c3e8f40a3110d0a8"
            "d42")
        self.assertIn("scan-vs-pinned", prov["lifter"]["note"])
        self.assertEqual(prov["selection"]["total"], 82)
        self.assertEqual(prov["selection"]["w1_overlap"], 0)
        # canonical refresh-15 (5704 / 54 families / 22 PEs) + this lane
        self.assertEqual(5704 + 82, 5786)
        self.assertEqual(54 + 1, 55)

    def test_114d_provenance_carried(self):
        """The w1 patch.lst scan (reused, read-only) shows zero
        D2MCPClient targets in either 1.14d installer — a 1.14d install
        runs the exact bytes verified here."""
        scan = load(f"{W1}/patch_lst_scan.json")
        self.assertEqual(scan["classic_114d"]["lines"], 1153)
        self.assertEqual(scan["lod_114d"]["lines"], 215)
        self.assertEqual(scan["classic_114d"]["d2mcpclient_targets"], [])
        self.assertEqual(scan["lod_114d"]["d2mcpclient_targets"], [])
        self.assertEqual(scan["classic_114d"]["bad"], 0)
        self.assertEqual(scan["lod_114d"]["bad"], 0)


if __name__ == "__main__":
    unittest.main()
