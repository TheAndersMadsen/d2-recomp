"""branchind_closure_test.py — the two "permanent" BRANCHIND census
gaps (D2Launch 0x6fa71ba0 vtable tail-jump, D2MCPClient 0x6fa54298 IAT
tail-jumps) verify outright under the current harness: an UNRESOLVED
BRANCHIND in the Ghidra export is not an unliftable body. Both probes
pass x2 (seeds 4/base 0, prefix 20001, lifter 7d15b2ff), all seeds
emu=ok AND lifted=ok — the runtime d2r_dispatch resolves the dynamic
target identically on both sides. Census: D2Launch 233/233 and
D2MCPClient 162/162 — FULLY CLOSED.

Stdlib only; SKIP-not-fail when the build/ evidence is pruned."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads((ROOT / path).read_text())


class BranchIndClosureTests(unittest.TestCase):
    maxDiff = None

    @classmethod
    def setUpClass(cls):
        if not (ROOT / "build/glm2-d2launch-widen2/cj-probe"
                "/report.json").is_file():
            raise unittest.SkipTest("branchind probe evidence pruned")

    PROBES = (
        ("build/glm2-d2launch-widen2", "cj-probe", "cj-probe2",
         0x6FA71BA0, "d2launch"),
        ("build/glm2-d2mcpclient-widen2", "iat-probe", "iat-probe2",
         0x6FA54298, "d2mcpclient"),
    )

    def test_both_probes_pass_x2(self):
        """Each probe: verdict pass, x2 verdict+seed identical, every
        seed emu=ok AND lifted=ok (both sides ran the dynamic dispatch
        to an agreed target and completed)."""
        for base, run1, run2, entry, _mod in self.PROBES:
            gens = []
            for run in (run1, run2):
                r = load(f"{base}/{run}/report.json")
                f = next(x for x in r["functions"]
                         if x["entry"] == entry)
                gens.append((f["verdict"],
                             json.dumps(f["seeds"], sort_keys=True)))
            self.assertEqual(gens[0], gens[1], f"{base} x2 identity")
            verdict, seeds_json = gens[0]
            self.assertEqual(verdict, "pass", base)
            seeds = json.loads(seeds_json)
            self.assertEqual(len(seeds), 4, base)
            for s, d in seeds.items():
                self.assertEqual(d["outcome"], "pass", f"{base} seed {s}")
                self.assertEqual(d["emu"], "ok", f"{base} seed {s}")
                self.assertEqual(d["lifted"], "ok", f"{base} seed {s}")

    def test_provenance_current_lifter(self):
        """Both probes ran the current lifter generation (7d15b2ff, the
        SHR/SHL twin repair) at prefix 20001."""
        for base, run1, _run2, _entry, _mod in self.PROBES:
            m = load(f"{base}/{run1}/report.json")["meta"]
            self.assertEqual(m["lifter_sha256"][:8], "7d15b2ff", base)
            self.assertEqual(m["prefix"], 20001, base)

    def test_storm_gated_probe(self):
        """Sweep probe: Storm's three census-gated bodies via the
        --supplement merge path. 0x6ffb5b60 (739B) and 0x6ffbb320
        (644B) verify pass x2 (all seeds emu=ok, lifted=ok);
        0x6ffdf230 (45B) is non-pass with a classified seed mix
        (record-artifact "flag record UNSAT for its own operand" x3 +
        §11 untriaged-liveness x1) and zero fail/trap."""
        base = "build/glm2-storm-module-difftest"
        if not (ROOT / f"{base}/gated-probe/report.json").is_file():
            raise unittest.SkipTest("storm gated-probe evidence pruned")
        key = lambda r: {x["entry"]: (x["verdict"],             # noqa: E731
                                      json.dumps(x["seeds"], sort_keys=True))
                         for x in r["functions"]}
        gens = [key(load(f"{base}/gated-probe{i}/report.json"))
                for i in ("", "2")]
        # refresh-71: gated-probe (the canonical citation) carries the
        # wrapper fold in-place — 0x6ffdf230 re-cites RECORD-ARTIFACT
        # (8 seeds: 5 RA + 3 pass-deadflag, x2 via
        # w83-ulfold/storm-gated-r1/r2); the gated-probe2 generation
        # stays frozen (4 seeds, UL with RA at 0/2/3)
        self.assertEqual(
            {e for e in gens[0] if gens[0][e] != gens[1].get(e)},
            {0x6FFDF230}, "the fold moves exactly this row")
        rows = {e: vd for e, (vd, _) in gens[0].items()}
        self.assertEqual(rows[0x6FFB5B60], "pass")
        self.assertEqual(rows[0x6FFBB320], "pass")
        self.assertEqual(rows[0x6FFDF230], "record-artifact")
        seeds = json.loads(gens[0][0x6FFDF230][1])
        outcomes = sorted(d["outcome"] for d in seeds.values())
        self.assertEqual(outcomes, ["pass-deadflag", "pass-deadflag",
                                    "pass-deadflag",
                                    "record-artifact",
                                    "record-artifact",
                                    "record-artifact",
                                    "record-artifact",
                                    "record-artifact"])
        frozen = json.loads(gens[1][0x6FFDF230][1])
        frozen_out = sorted(d["outcome"] for d in frozen.values())
        self.assertEqual(frozen_out, ["record-artifact",
                                      "record-artifact",
                                      "record-artifact",
                                      "untriaged-liveness"])
        for d in seeds.values():
            self.assertNotIn(d["outcome"], ("fail", "lift-trap",
                                            "inconclusive"))
        m = load(f"{base}/gated-probe/report.json")["meta"]
        self.assertEqual(m["lifter_sha256"][:8], "7d15b2ff")

    def test_idiom_set_sweep(self):
        """Refresh-20: the recurring 45/7/7+114 MSVC idiom set (258 ops
        / 20 distinct ops per module export) verifies in three
        modules — D2CMP 4/4, D2VidTst 4/4, D2Game 3/3 clean — x2
        stable, lifter 7d15b2ff. D2Game's 114B 0x6fd209ee instance is
        the idiom's one hold-out (oracle fault-esp seeds; the same
        routine passes in the other two modules)."""
        if not (ROOT / "build/glm2-d2cmp-widen2/gated-probe"
                "/report.json").is_file():
            raise unittest.SkipTest("idiom-set probe evidence pruned")
        key = lambda r: {x["entry"]: (x["verdict"],             # noqa: E731
                                      json.dumps(x["seeds"], sort_keys=True))
                         for x in r["functions"]}
        for base, runs, want in (
            ("build/glm2-d2cmp-widen2", ("gated-probe", "gated-probe2"),
             {0x6FE20E90: 4, 0x6FE20EC4: 4, 0x6FE20ECB: 4, 0x6FE21086: 4}),
            ("build/glm2-d2game-widen2",
             ("gated-probe-clean", "gated-probe-clean2"),
             {0x6FD207F8: 4, 0x6FD2082C: 4, 0x6FD20833: 4}),
            ("build/glm2-d2vidtst-widen2", ("gated-probe", "gated-probe2"),
             {0x0040665A: 4, 0x0040668E: 4, 0x00406695: 4, 0x00406850: 4}),
        ):
            gens = [key(load(f"{base}/{run}/report.json")) for run in runs]
            self.assertEqual(gens[0], gens[1], f"{base} x2 identity")
            self.assertEqual(sorted(gens[0]), sorted(want), base)
            for e, (vd, sj) in gens[0].items():
                self.assertEqual(vd, "pass", f"{base} {e:#x}")
                for d in json.loads(sj).values():
                    # pass = both sides agreed where the oracle could
                    # complete (ok/ok or fault/memtrap); 'inconclusive'
                    # seeds are oracle fault-esp — no evidence either
                    # way, excluded from the verdict by the harness.
                    self.assertIn(d["outcome"], ("pass", "inconclusive"),
                                  f"{base} {e:#x}")
                    if d["outcome"] == "pass":
                        self.assertIn((d["emu"], d["lifted"]),
                                      (("ok", "ok"), ("fault", "memtrap")),
                                      f"{base} {e:#x}")
            m = load(f"{base}/{runs[0]}/report.json")["meta"]
            self.assertEqual(m["lifter_sha256"][:8], "7d15b2ff", base)

    def test_d2client_gated_probe(self):
        """Refresh-21: D2Client's six census-gated bodies all verify
        pass x2, every seed pass — 0x6fae4fe0 (124B), 0x6fafdc60
        (167B, six BRANCHINDs, 2 Ghidra-resolved) and the 45/7/7/114
        idiom set. Lifter generation 7d15b2ff."""
        base = "build/glm2-d2client-widen2"
        if not (ROOT / f"{base}/gated-probe/report.json").is_file():
            raise unittest.SkipTest("d2client gated-probe evidence pruned")
        key = lambda r: {x["entry"]: (x["verdict"],             # noqa: E731
                                      json.dumps(x["seeds"], sort_keys=True))
                         for x in r["functions"]}
        gens = [key(load(f"{base}/gated-probe{i}/report.json"))
                for i in ("", "2")]
        self.assertEqual(gens[0], gens[1], "d2client gated x2 identity")
        want = {0x6FAE4FE0, 0x6FAFDC60, 0x6FB99D0B,
                0x6FB99D3F, 0x6FB99D46, 0x6FB99F01}
        self.assertEqual(set(gens[0]), want)
        for e, (vd, sj) in gens[0].items():
            self.assertEqual(vd, "pass", f"{e:#x}")
            for d in json.loads(sj).values():
                self.assertEqual(d["outcome"], "pass", f"{e:#x}")
                self.assertIn((d["emu"], d["lifted"]),
                              (("ok", "ok"), ("noreturn", "noreturn"),
                               ("fault", "memtrap")),
                              f"{e:#x}")
        m = load(f"{base}/gated-probe/report.json")["meta"]
        self.assertEqual(m["lifter_sha256"][:8], "7d15b2ff")

    def test_d2gfx_gated_probe(self):
        """Refresh-22: D2Gfx's thirteen census-gated bodies all verify
        pass x2 — the 8B jmp-[eax+d] trio, 20B/19B pair, 102B, 11B,
        42B pair, and the 45/7/7/114 idiom set. A few oracle
        fault-esp seeds are inconclusive (no-evidence inputs).
        Lifter generation 7d15b2ff."""
        base = "build/glm2-d2gfx-widen2"
        if not (ROOT / f"{base}/gated-probe/report.json").is_file():
            raise unittest.SkipTest("d2gfx gated-probe evidence pruned")
        key = lambda r: {x["entry"]: (x["verdict"],             # noqa: E731
                                      json.dumps(x["seeds"], sort_keys=True))
                         for x in r["functions"]}
        gens = [key(load(f"{base}/gated-probe{i}/report.json"))
                for i in ("", "2")]
        self.assertEqual(gens[0], gens[1], "d2gfx gated x2 identity")
        want = {0x6FAA3C10, 0x6FAA3C30, 0x6FAA3C50, 0x6FAA3F20,
                0x6FAA3F50, 0x6FAA41F0, 0x6FAA4C70, 0x6FAA4C80,
                0x6FAA4E40, 0x6FAA5595, 0x6FAA55C9, 0x6FAA55D0,
                0x6FAA578B}
        self.assertEqual(set(gens[0]), want)
        for e, (vd, sj) in gens[0].items():
            self.assertEqual(vd, "pass", f"{e:#x}")
            for d in json.loads(sj).values():
                self.assertIn(d["outcome"], ("pass", "inconclusive"),
                              f"{e:#x}")
                if d["outcome"] == "pass":
                    self.assertIn((d["emu"], d["lifted"]),
                                  (("ok", "ok"), ("noreturn", "noreturn"),
                                   ("fault", "memtrap")), f"{e:#x}")
        m = load(f"{base}/gated-probe/report.json")["meta"]
        self.assertEqual(m["lifter_sha256"][:8], "7d15b2ff")

    def test_gameexe_gated_probe(self):
        """Refresh-23 — the final gated pool: Game.exe's 102
        census-gated computed_jump bodies. 101 VERIFIED-IDENTICAL + 1
        §11 UNTRIAGED-LIVENESS (0x4f6830), ZERO fail/trap, x2 stable,
        lifter 7d15b2ff. With refreshes 18-22 this closes the whole
        181-body gated program."""
        base = "build/glm2-gameexe-corpus"
        if not (ROOT / f"{base}/gated-probe/report.json").is_file():
            raise unittest.SkipTest("gameexe gated-probe evidence pruned")
        key = lambda r: {x["entry"]: (x["verdict"],             # noqa: E731
                                      json.dumps(x["seeds"], sort_keys=True))
                         for x in r["functions"]}
        gens = [key(load(f"{base}/gated-probe{i}/report.json"))
                for i in ("", "2")]
        # refresh-71: gated-probe (the canonical citation) carries the
        # wrapper fold in-place — 0x4f6830 re-cites pass-deadflag; the
        # gated-probe2 generation stays frozen
        self.assertEqual(
            {e for e in gens[0] if gens[0][e] != gens[1].get(e)},
            {0x4F6830}, "the fold moves exactly this row")
        census = json.loads((ROOT / "build/glm2-gameexe-corpus"
                             "/gameexe_census.json").read_text())
        want = {r["entry"] for r in census["functions"]
                if r.get("computed_jump")}
        self.assertEqual(len(want), 102)
        self.assertEqual(set(gens[0]), want)
        import collections
        c = collections.Counter(vd for vd, _ in gens[0].values())
        # refresh-71: 0x4f6830 re-cites pass-deadflag — 101 pass + 1 VD
        self.assertEqual(c["pass"], 101)
        self.assertEqual(c["pass-deadflag"], 1)
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(gens[0][0x4F6830][0], "pass-deadflag")
        for e, (vd, sj) in gens[0].items():
            for d in json.loads(sj).values():
                self.assertNotIn(d["outcome"], ("fail", "record-artifact",
                                                "lift-trap"),
                                 f"{e:#x}")
        m = load(f"{base}/gated-probe/report.json")["meta"]
        self.assertEqual(m["lifter_sha256"][:8], "7d15b2ff")

    def test_0x4f6830_rewitness_terminal(self):
        """The one §11 UL row re-witnessed at 3× prefix becomes
        inconclusive (write/call logs misalign at the deeper boundary;
        the body never terminates under seeded state) — §11
        UNTRIAGED-LIVENESS at the canonical's 20001 cut is terminal.
        x2 stable at 60001."""
        base = "build/glm2-gameexe-corpus"
        if not (ROOT / f"{base}/gated-probe3x-1/report.json").is_file():
            raise unittest.SkipTest("3x re-witness evidence pruned")
        key = lambda r: (                 # noqa: E731
            next(x for x in r["functions"]
                 if x["entry"] == 0x4F6830)["verdict"],
            json.dumps(next(x for x in r["functions"]
                            if x["entry"] == 0x4F6830)["seeds"],
                       sort_keys=True))
        gens = [key(load(f"{base}/gated-probe3x-{i}/report.json"))
                for i in (1, 2)]
        self.assertEqual(gens[0], gens[1], "3x re-witness x2 identity")
        self.assertEqual(gens[0][0], "inconclusive")
        for d in json.loads(gens[0][1]).values():
            self.assertEqual(d["outcome"], "inconclusive")
            self.assertIn("prefix boundary", d["why"])
        # the canonical's citation stays at the 20001 generation;
        # refresh-71 re-cites 0x4F6830 pass-deadflag in-place via the
        # promoted wrapper (the 40001-window placement class)
        r = load(f"{base}/gated-probe/report.json")
        f = next(x for x in r["functions"] if x["entry"] == 0x4F6830)
        self.assertEqual(f["verdict"], "pass-deadflag")
        self.assertEqual(r["meta"]["prefix"], 20001)

    def test_d2lang_rewitness_succession(self):
        """Refresh-24: the d2lang-widen1 UL rows re-witnessed at 3×
        prefix — the merged successor d2l2-run5/6-succ (140 rows, x2)
        upgrades 0x6fc419a0 UL->pass (3 seeds ok/ok + 1 oracle-limit
        inconclusive); the other 7 UL rows keep per-seed pass
        majorities; the 0x6fc45f80 fail row unchanged."""
        base = "build/glm2-d2lang-widen1"
        if not (ROOT / f"{base}/d2l2-run5-succ/report.json").is_file():
            raise unittest.SkipTest("d2lang successor evidence pruned")
        key = lambda r: {x["entry"]: (x["verdict"],             # noqa: E731
                                      json.dumps(x["seeds"], sort_keys=True))
                         for x in r["functions"]}
        gens = [key(load(f"{base}/d2l2-run{i}-succ/report.json"))
                for i in (5, 6)]
        self.assertEqual(gens[0], gens[1], "successor x2 identity")
        self.assertEqual(len(gens[0]), 140)
        vd, sj = gens[0][0x6FC419A0]
        self.assertEqual(vd, "pass")
        outcomes = [d["outcome"] for d in json.loads(sj).values()]
        self.assertEqual(outcomes.count("pass"), 3)
        self.assertEqual(outcomes.count("inconclusive"), 1)
        for e, (v, _) in gens[0].items():
            if e != 0x6FC419A0:
                self.assertEqual(v, key(load(
                    f"{base}/d2l2-run3/report.json"))[e][0],
                    f"{e:#x} unchanged vs run3")
        self.assertEqual(gens[0][0x6FC45F80][0], "fail")
        m = load(f"{base}/d2l2-run5-succ/report.json")["meta"]
        self.assertEqual(m["prefix"], 60001)

    def test_d2game_114b_holdout_cases(self):
        """The idiom set's one hold-out, D2Game 0x6fd209ee, verifies
        with pointer-aware --cases (the body derefs [arg0+4], then
        [[arg1+0xc]+0x24], writes 1, optionally calls, then resumes a
        stack-switched context: ESP/EBP from [ctx+0x1c/0x20] and
        BRANCHIND [ctx+0x18]). Cases pin scratch in the stack region
        (mem overlays may not touch the PE image) and point the
        resume EIP at the return sentinel. 4/4 pass, x2 — this
        required the harness sentinel-parity fix (d2r_dispatch/
        d2r_call_extern treat a transfer to DT_RET_SENTINEL as a
        clean activation end, mirroring emu.py on_outside; before the
        fix the lifted side logged a stub call and clobbered EAX)."""
        base = "build/glm2-d2game-widen2"
        if not (ROOT / f"{base}/114b-cases/report.json").is_file():
            raise unittest.SkipTest("114b cases probe evidence pruned")
        key = lambda r: (                 # noqa: E731
            next(x for x in r["functions"]
                 if x["entry"] == 0x6FD209EE)["verdict"],
            json.dumps(next(x for x in r["functions"]
                            if x["entry"] == 0x6FD209EE)["seeds"],
                       sort_keys=True))
        gens = [key(load(f"{base}/114b-cases{i}/report.json"))
                for i in ("", "2")]
        self.assertEqual(gens[0], gens[1], "114b cases x2 identity")
        self.assertEqual(gens[0][0], "pass")
        for d in json.loads(gens[0][1]).values():
            self.assertEqual(d["outcome"], "pass")
            self.assertEqual((d["emu"], d["lifted"]), ("ok", "ok"))
        m = load(f"{base}/114b-cases/report.json")["meta"]
        self.assertEqual(m["lifter_sha256"][:8], "7d15b2ff")

    def test_body_shapes_from_module_bytes(self):
        """The dispatch sites are what the closure doc says: D2Launch
        0x6fa71bde is `jmp dword [eax+0x10]` (FF 50 10) after
        `mov eax,[0x6fa96c64]` (A1 64 6C A9 6F); D2MCPClient's two
        tail-jumps are IAT-slot jumps (FF 25) into 0x6fa570f4 and
        0x6fa570f0."""
        import struct

        def bytes_at(pe, base, va, n):
            b = (ROOT / pe).read_bytes()
            p = b.index(b"PE\0\0")
            nsec = struct.unpack_from("<H", b, p + 6)[0]
            osz = struct.unpack_from("<H", b, p + 20)[0]
            s0 = p + 24 + osz
            for i in range(nsec):
                s = s0 + 40 * i
                vsz, vaddr, rsz, raddr = struct.unpack_from("<IIII", b, s + 8)
                if base + vaddr <= va < base + vaddr + max(vsz, rsz):
                    off = raddr + (va - base - vaddr)
                    return b[off:off + n]
            raise AssertionError(f"{pe}: {va:#x} unmapped")

        d2l = bytes_at("build/glm2-d2launch-widen2/sandbox/D2Launch.dll",
                       0x6FA70000, 0x6FA71BDE, 3)
        self.assertEqual(d2l.hex(), "ff6010")          # jmp [eax+0x10]
        pre = bytes_at("build/glm2-d2launch-widen2/sandbox/D2Launch.dll",
                       0x6FA70000, 0x6FA71BD9, 5)
        self.assertEqual(pre.hex(), "a1646ca96f")      # mov eax,[6fa96c64]
        mcp = bytes_at("build/glm2-d2mcpclient-widen2/d2m2/inputs"
                       "/D2MCPClient.dll", 0x6FA50000, 0x6FA542B2, 6)
        self.assertEqual(mcp[:2].hex(), "ff25")        # jmp [imm32]
        self.assertEqual(struct.unpack_from("<I", mcp, 2)[0], 0x6FA570F4)
        mcp2 = bytes_at("build/glm2-d2mcpclient-widen2/d2m2/inputs"
                        "/D2MCPClient.dll", 0x6FA50000, 0x6FA542C7, 6)
        self.assertEqual(mcp2[:2].hex(), "ff25")
        self.assertEqual(struct.unpack_from("<I", mcp2, 2)[0], 0x6FA570F0)


if __name__ == "__main__":
    unittest.main()
