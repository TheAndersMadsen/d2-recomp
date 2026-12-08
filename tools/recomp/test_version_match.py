#!/usr/bin/env python3
"""Synthetic tests for version_match.py: normalizer, layers, propagation.

No Blizzard data: all fixtures are built in memory from minimal fake
export_meta / export_pcode_jsonl records.
"""

import unittest

from version_match import (
    CONF_CALLGRAPH,
    BuildContext,
    Matcher,
    count_inversions,
    normalize_func_ops,
    shape_score,
    resolve_anchor,
)


def mkctx(image=(0x400000, 0x700000), strings=(), imports=(), exports=()):
    meta = {
        "sections": [{"start": image[0], "end": image[1]}],
        "strings": [{"address": a, "value": v} for a, v in strings],
        "imports": [
            {"library": lib, "name": name, "iat": iat} for lib, name, iat in imports
        ],
        "exports": [{"name": n, "address": a} for n, a in exports],
        "functions": [],
    }
    return BuildContext(meta)


def op(mnem, inputs=(), out=()):
    return {"op": mnem, "inputs": list(inputs), "out": list(out)}


def vn(space, offset, size=4, reg=None):
    d = {"space": space, "offset": offset, "size": size}
    if reg:
        d["reg"] = reg
    return d


def mkfeat(entry, name=None, size=64, op_count=16, calls=(),
           full=None, strs=frozenset(), imps=frozenset(),
           hist=None):
    return {
        "entry": entry,
        "name": name if name is not None else "FUN_%x" % entry,
        "size": size,
        "op_count": op_count,
        "calls": list(calls),
        "full": full if full is not None else "h_%x" % entry,
        "ntok": op_count,
        "hist": hist or {"COPY": op_count},
        "imps": frozenset(imps),
        "strs": frozenset(strs),
        "ndata": 0,
        "njt": 0,
        "nres": 0,
    }


class VarnodeTokenTest(unittest.TestCase):
    def setUp(self):
        self.ctx = mkctx()

    def test_const_in_image_is_abstracted(self):
        self.assertEqual(
            normalize_func_ops(
                {"entry": 1, "op_count": 1, "calls": [],
                 "ops": [op("LOAD", [vn("const", 0x401000)])]}, self.ctx)["full"],
            normalize_func_ops(
                {"entry": 1, "op_count": 1, "calls": [],
                 "ops": [op("LOAD", [vn("const", 0x401100)])]}, self.ctx)["full"],
            "two different in-image addresses must normalize identically")

    def test_small_algorithmic_const_is_kept(self):
        h1 = normalize_func_ops(
            {"entry": 1, "op_count": 1, "calls": [],
             "ops": [op("INT_ADD", [vn("const", 16), vn("const", 16)])]},
            self.ctx)["full"]
        h2 = normalize_func_ops(
            {"entry": 1, "op_count": 1, "calls": [],
             "ops": [op("INT_ADD", [vn("const", 16), vn("const", 32)])]},
            self.ctx)["full"]
        self.assertNotEqual(h1, h2,
                            "different algorithmic constants must differ")

    def test_large_non_address_const_abstracted(self):
        self.assertEqual(
            normalize_func_ops(
                {"entry": 1, "op_count": 1, "calls": [],
                 "ops": [op("INT_MULT", [vn("const", 0x12345678)])]},
                self.ctx)["full"],
            normalize_func_ops(
                {"entry": 1, "op_count": 1, "calls": [],
                 "ops": [op("INT_MULT", [vn("const", 0x87654321)])]},
                self.ctx)["full"])

    def test_unique_renumbering_is_first_use_order(self):
        # Same structure, different temp numbering -> same hash.
        a = [op("COPY", [vn("unique", 0x500)], [vn("unique", 0x600)]),
             op("INT_ADD", [vn("unique", 0x500), vn("unique", 0x600)])]
        b = [op("COPY", [vn("unique", 0x900)], [vn("unique", 0x100)]),
             op("INT_ADD", [vn("unique", 0x900), vn("unique", 0x100)])]
        fa = normalize_func_ops({"entry": 1, "op_count": 2, "calls": [],
                                 "ops": a}, self.ctx)
        fb = normalize_func_ops({"entry": 1, "op_count": 2, "calls": [],
                                 "ops": b}, self.ctx)
        self.assertEqual(fa["full"], fb["full"])

    def test_unique_reuse_pattern_differs(self):
        # Renaming temps is abstracted, but a different REUSE pattern must
        # survive normalization: same temp reused vs a fresh temp.
        a = [op("COPY", [vn("unique", 0x500)]),
             op("INT_ADD", [vn("unique", 0x600), vn("unique", 0x500)])]
        b = [op("COPY", [vn("unique", 0x500)]),
             op("INT_ADD", [vn("unique", 0x600), vn("unique", 0x900)])]
        fa = normalize_func_ops({"entry": 1, "op_count": 2, "calls": [],
                                 "ops": a}, self.ctx)
        fb = normalize_func_ops({"entry": 1, "op_count": 2, "calls": [],
                                 "ops": b}, self.ctx)
        self.assertNotEqual(fa["full"], fb["full"])

    def test_register_and_ram_tokens(self):
        f = normalize_func_ops(
            {"entry": 1, "op_count": 2, "calls": [],
             "ops": [op("LOAD", [vn("ram", 0x401000), vn("register", 0, 4,
                                                           reg="EAX")]),
                     op("STORE", [vn("ram", 0x402000), vn("register", 0, 4,
                                                          reg="EAX")])]},
            self.ctx)
        self.assertNotEqual(f["full"], "")
        # ram addresses abstract away: different globals -> same hash
        g = normalize_func_ops(
            {"entry": 1, "op_count": 2, "calls": [],
             "ops": [op("LOAD", [vn("ram", 0x501000), vn("register", 0, 4,
                                                         reg="EAX")]),
                     op("STORE", [vn("ram", 0x502000), vn("register", 0, 4,
                                                          reg="EAX")])]},
            self.ctx)
        self.assertEqual(f["full"], g["full"])

    def test_pcodefail_is_a_token(self):
        f = normalize_func_ops({"entry": 1, "op_count": 1, "calls": [],
                                "ops": [op("PCODEFAIL")]}, self.ctx)
        g = normalize_func_ops({"entry": 1, "op_count": 1, "calls": [],
                                "ops": [op("INT_3")]}, self.ctx)
        self.assertNotEqual(f["full"], g["full"])

    def test_jumptable_counts(self):
        f = normalize_func_ops(
            {"entry": 1, "op_count": 1, "calls": [],
             "ops": [op("BRANCHIND", [vn("register", 0, 4, reg="EAX")])],
             "jumptables": [{"pc": 1, "targets": [2, 3], "resolved": True},
                            {"pc": 4, "targets": [], "resolved": False}]},
            self.ctx)
        self.assertEqual((f["njt"], f["nres"]), (2, 1))


class ImportThunkTest(unittest.TestCase):
    def test_callind_through_iat_recorded(self):
        ctx = mkctx(imports=[("KERNEL32.dll", "ExitProcess", 0x6cd100)])
        f = normalize_func_ops(
            {"entry": 1, "op_count": 1, "calls": [],
             "ops": [op("CALLIND", [vn("ram", 0x6cd100)])]}, ctx)
        self.assertEqual(f["imps"], frozenset({("KERNEL32.dll",
                                                "ExitProcess")}))

    def test_direct_call_to_imp_thunk_recorded(self):
        meta = {
            "sections": [{"start": 0x400000, "end": 0x700000}],
            "strings": [], "imports": [], "exports": [],
            "functions": [{"name": "__imp_ExitProcess", "entry": 0x401000,
                           "size": 6, "calling_convention": "unknown",
                           "parameter_count": 0, "is_thunk": True}],
        }
        ctx = BuildContext(meta)
        f = normalize_func_ops(
            {"entry": 0x402000, "op_count": 1, "calls": [0x401000],
             "ops": [op("CALL", [vn("const", 0x401000)])]}, ctx)
        self.assertEqual(f["imps"], frozenset({("", "ExitProcess")}))


class MatcherLayerTest(unittest.TestCase):
    def test_export_names_match(self):
        ctx_b = mkctx(exports=[("D2WinMain", 0x401000)])
        ctx_d = mkctx(exports=[("D2WinMain", 0x401040)])
        bf = {0x401000: mkfeat(0x401000)}
        df = {0x401040: mkfeat(0x401040)}
        m = Matcher(bf, df, ctx_b, ctx_d)
        m.match_exports()
        self.assertEqual(m.matches[0x401000],
                         (0x401040, "export_name", 0.99))

    def test_pcode_hash_unique_only(self):
        ctx = mkctx()
        # two 1.14b functions with the same hash, one 1.14d twin:
        # ambiguous on the b side -> must not match.
        bf = {0x401000: mkfeat(0x401000, full="SAME"),
              0x401100: mkfeat(0x401100, full="SAME")}
        df = {0x402000: mkfeat(0x402000, full="SAME")}
        m = Matcher(bf, df, ctx, ctx)
        m.match_pcode_hash()
        self.assertEqual(m.matches, {})

    def test_pcode_hash_unique_pair(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000, full="A")}
        df = {0x402000: mkfeat(0x402000, full="A")}
        m = Matcher(bf, df, ctx, ctx)
        m.match_pcode_hash()
        self.assertEqual(m.matches[0x401000],
                         (0x402000, "pcode_hash", 0.98))

    def test_ghidra_name_rejects_generic(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000, name="FUN_00401000")}
        df = {0x402000: mkfeat(0x402000, name="FUN_00402000")}
        m = Matcher(bf, df, ctx, ctx)
        m.match_ghidra_names()
        self.assertEqual(m.matches, {})
        bf[0x401000]["name"] = "_memset"
        df[0x402000]["name"] = "_memset"
        m.match_ghidra_names()
        self.assertEqual(m.matches[0x401000][1], "ghidra_name")

    def test_one_to_one_enforced(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000, full="A")}
        df = {0x402000: mkfeat(0x402000, full="A")}
        m = Matcher(bf, df, ctx, ctx)
        m.match_pcode_hash()
        # a later, weaker layer must not steal or duplicate the pair
        self.assertFalse(m.add(0x401000, 0x402000, "shape", 0.5))
        self.assertEqual(len(m.matches), 1)

    def test_string_anchor_matches_unique_pair(self):
        ctx = mkctx(strings=[(0x500000, "unique message")])
        bf = {0x401000: mkfeat(0x401000, strs=frozenset({"u1"}),
                               op_count=100, size=400)}
        df = {0x403000: mkfeat(0x403000, strs=frozenset({"u1"}),
                               op_count=100, size=400)}
        # the layer is driven on feature key sets; normalize_func_ops maps
        # referenced string VAs to stable keys (tested above).
        m = Matcher(bf, df, ctx, ctx)
        m.match_strings()
        self.assertEqual(m.matches[0x401000],
                         (0x403000, "strings", 0.85))

    def test_string_shared_by_many_is_no_anchor(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000, strs=frozenset({"s"}),
                               op_count=100, size=400)}
        df = {0x403000: mkfeat(0x403000, strs=frozenset({"s"}),
                               op_count=100, size=400),
              0x404000: mkfeat(0x404000, strs=frozenset({"s"}),
                               op_count=100, size=400)}
        m = Matcher(bf, df, ctx, ctx)
        m.match_strings()
        self.assertEqual(m.matches, {})

    def test_string_set_mismatch_rejected(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000, strs=frozenset({"a", "b"}),
                               op_count=100, size=400)}
        df = {0x403000: mkfeat(0x403000, strs=frozenset({"a", "x"}),
                               op_count=100, size=400)}
        m = Matcher(bf, df, ctx, ctx)
        m.match_strings()
        self.assertEqual(m.matches, {})  # jaccard 1/3 < 0.5


class PropagationTest(unittest.TestCase):
    def _build(self):
        ctx = mkctx()
        # b: caller 0x1000 -> children [0x2000, 0x2100]
        # d: caller 0x5000 -> children [0x6000, 0x6100]
        bf = {
            0x1000: mkfeat(0x1000, calls=[0x2000, 0x2100], op_count=100,
                           size=400),
            0x2000: mkfeat(0x2000, op_count=50, size=200),
            0x2100: mkfeat(0x2100, op_count=60, size=220),
        }
        df = {
            0x5000: mkfeat(0x5000, calls=[0x6000, 0x6100], op_count=100,
                           size=400),
            0x6000: mkfeat(0x6000, op_count=52, size=205),
            0x6100: mkfeat(0x6100, op_count=58, size=218),
        }
        m = Matcher(bf, df, ctx, ctx)
        m.add(0x1000, 0x5000, "pcode_hash", 0.98)
        return m, bf, df

    def test_children_matched_in_order(self):
        m, _bf, _df = self._build()
        m.propagate_callgraph()
        self.assertEqual(m.matches[0x2000],
                         (0x6000, "callgraph", CONF_CALLGRAPH))
        self.assertEqual(m.matches[0x2100],
                         (0x6100, "callgraph", CONF_CALLGRAPH))

    def test_children_length_mismatch_skipped(self):
        m, bf, df = self._build()
        df[0x5000]["calls"] = [0x6000]
        m.propagate_callgraph()
        self.assertNotIn(0x2000, m.matches)

    def test_already_matched_child_skipped_without_override(self):
        m, bf, df = self._build()
        # 0x6000 is already consumed by another 1.14b function
        bf[0x9000] = mkfeat(0x9000, op_count=52, size=205)
        m.add(0x9000, 0x6000, "pcode_hash", 0.98)
        m.propagate_callgraph()
        self.assertEqual(m.matches[0x9000][0], 0x6000)
        self.assertNotIn(0x2000, m.matches)
        # the free sibling still propagates
        self.assertEqual(m.matches[0x2100], (0x6100, "callgraph", CONF_CALLGRAPH))

    def test_wild_size_child_rejected(self):
        m, _bf, _df = self._build()
        m.df[0x6000]["op_count"] = 5000
        m.df[0x6000]["size"] = 20000
        m.propagate_callgraph()
        self.assertNotIn(0x2000, m.matches)
        self.assertIn(0x2100, m.matches)

    def test_fixed_point_multi_round(self):
        m, bf, df = self._build()
        # grandchild level: 0x2000 -> 0x3000 ; 0x6000 -> 0x7000
        bf[0x2000]["calls"] = [0x3000]
        df[0x6000]["calls"] = [0x7000]
        bf[0x3000] = mkfeat(0x3000, op_count=10, size=40)
        df[0x7000] = mkfeat(0x7000, op_count=11, size=41)
        m.propagate_callgraph()
        self.assertEqual(m.matches[0x3000], (0x7000, "callgraph", CONF_CALLGRAPH))


class PriorArtAndLinkOrderTest(unittest.TestCase):
    def test_file_line_layer_seeds_and_counts_universe_drops(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000)}
        df = {0x402000: mkfeat(0x402000)}
        m = Matcher(bf, df, ctx, ctx)
        m.match_file_line([(0x401000, 0x402000), (0x999000, 0x998000)])
        self.assertEqual(m.matches[0x401000][1], "file_line")
        self.assertEqual(m.file_line_stats["seeded"], 1)
        self.assertEqual(m.file_line_stats["not_in_ghidra_universe"], 1)

    def test_prior_art_seeds_win_and_count(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000, full="A")}
        df = {0x402000: mkfeat(0x402000, full="A")}
        m = Matcher(bf, df, ctx, ctx)
        m.match_prior_art([(0x401000, 0x402000)])
        self.assertEqual(m.matches[0x401000][1], "prior_art")
        self.assertEqual(m.prior_art_stats["seeded"], 1)
        # a later layer cannot displace the seed
        m.match_pcode_hash()
        self.assertEqual(m.matches[0x401000][1], "prior_art")

    def test_prior_art_intra_seed_conflict_counted(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000)}
        df = {0x402000: mkfeat(0x402000), 0x403000: mkfeat(0x403000)}
        m = Matcher(bf, df, ctx, ctx)
        m.match_prior_art([(0x401000, 0x402000), (0x401000, 0x403000)])
        self.assertEqual(m.prior_art_stats["seeded"], 1)
        self.assertEqual(m.prior_art_stats["intra_seed_conflicts"], 1)

    def _window(self):
        ctx = mkctx()
        bf = {
            0x1000: mkfeat(0x1000, full="S1", calls=[0x2000]),
            0x2000: mkfeat(0x2000, op_count=50, size=200),
            0x8000: mkfeat(0x8000, full="S2", calls=[0x8100]),
            0x8100: mkfeat(0x8100, op_count=30, size=120),
        }
        df = {
            0x5000: mkfeat(0x5000, full="S1", calls=[0x6000]),
            0x6000: mkfeat(0x6000, op_count=52, size=205),
            0xC000: mkfeat(0xC000, full="S2", calls=[0xC100]),
            0xC100: mkfeat(0xC100, op_count=31, size=122),
        }
        return Matcher(bf, df, ctx, ctx)

    def test_linkorder_fills_window_positionally(self):
        m = self._window()
        m.add(0x1000, 0x5000, "pcode_hash", 0.98)
        m.add(0x8000, 0xC000, "pcode_hash", 0.98)
        m.match_linkorder()
        self.assertEqual(m.matches[0x2000], (0x6000, "linkorder", 0.70))
        self.assertNotIn(0x8100, m.matches)  # outside a bounded window

    def test_linkorder_count_mismatch_skips(self):
        m = self._window()
        m.df[0x6000] = mkfeat(0x6000, op_count=52, size=205)
        m.df[0x6001] = mkfeat(0x6001, op_count=52, size=205)
        m.add(0x1000, 0x5000, "pcode_hash", 0.98)
        m.add(0x8000, 0xC000, "pcode_hash", 0.98)
        m.match_linkorder()
        self.assertNotIn(0x2000, m.matches)

    def test_linkorder_shape_floor_rejects(self):
        m = self._window()
        m.bf[0x2000]["hist"] = {"STORE": 50}
        m.df[0x6000]["hist"] = {"LOAD": 52}
        m.add(0x1000, 0x5000, "pcode_hash", 0.98)
        m.add(0x8000, 0xC000, "pcode_hash", 0.98)
        m.match_linkorder()
        self.assertNotIn(0x2000, m.matches)


class InversionTest(unittest.TestCase):
    def test_monotonic_has_zero_inversions(self):
        pairs = [(0x1000 * i, 0x2000 * i) for i in range(1, 50)]
        self.assertEqual(count_inversions(pairs), 0)

    def test_swap_counts_one(self):
        self.assertEqual(count_inversions([(0x1000, 0x5000),
                                           (0x2000, 0x4000)]), 1)



    def test_identical_scores_one(self):
        f = mkfeat(1, hist={"COPY": 10, "LOAD": 5},
                   strs=frozenset({"s"}), imps=frozenset({("K32", "f")}))
        self.assertAlmostEqual(shape_score(f, f), 1.0)

    def test_disjoint_low(self):
        a = mkfeat(1, hist={"COPY": 10})
        b = mkfeat(2, hist={"STORE": 10})
        self.assertLess(shape_score(a, b), 0.5)

    def test_anchor_resolution(self):
        ctx = mkctx()
        bf = {0x401000: mkfeat(0x401000, full="A")}
        df = {0x402000: mkfeat(0x402000, full="A")}
        m = Matcher(bf, df, ctx, ctx)
        m.run()
        hit = resolve_anchor(m, bf, 0x401000)
        self.assertEqual(hit["d_addr"], "0x402000")
        miss = resolve_anchor(m, bf, 0x402000)
        self.assertIsNone(miss)


if __name__ == "__main__":
    unittest.main(verbosity=2)
