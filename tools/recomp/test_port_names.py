#!/usr/bin/env python3
"""Tests for port_names.py: synthetic ranking/resolution tests, plus the
authored wave-11 package validation (build/naming-wave11/validate.py),
honestly skipped when its inputs are absent.

Synthetic tests (always run, no repo data): name-quality ranking — including
the wave-11 regression where a Ghidra hex placeholder (FUN_0052d310) used to
out-vote the real name FreeUnusedItems at 0x52ad80, because D2MOO_STYLE
matches hex tails — claim resolution onto 1.14b addresses (direct / label /
interior / nofunc, 1.14c+delta, 1.14d via the version map, data paths),
pick() module agreement/conflict, the TOML/TSV writers round-tripping their
own output, and Universe/Names lookups. Fixtures are built in memory or in a
unique per-run temporary directory.

Package tests re-run the authored validation against the tracked
metadata/names/*.toml and their gitignored build inputs; each class skips
with an explicit reason when one of its inputs is missing (e.g. a fresh
checkout without build/). Facts only; reads no game binaries.
"""

import json
import os
import re
import shutil
import tempfile
import tomllib
import unittest
from collections import Counter, defaultdict

import port_names as pn

# gitignored build inputs of the tracked names package (absolute paths)
NAMES_TOML = pn.DEFAULTS["out_toml"]
MODS_TOML = pn.DEFAULTS["out_modules"]
SYMS_TSV = pn.DEFAULTS["out_syms"]
REPORT = pn.DEFAULTS["out_report"]
B_META = pn.DEFAULTS["b_meta"]
VMAP_JSON = pn.DEFAULTS["map"]
SOURCES_TOML = pn.DEFAULTS["sources"]
FLEET_TOML = pn.DEFAULTS["fleet"]


def _missing(paths):
    return [p for p in paths if not os.path.exists(p)]


def mkentry(addr, name, kind="func", module="D2Game", confidence="high",
            score=0.950, via="direct", source="libd2", sym=None,
            evidence="", aliases=None, sources=None, notes=None, file=None):
    """One full names-TOML record, as cmd_port would emit it."""
    return {
        "address": addr,
        "name": name,
        "sym": sym or pn.c_symbol(name),
        "kind": kind,
        "module": module,
        "source": source,
        "confidence": confidence,
        "score": score,
        "via": via,
        "evidence": evidence,
        "aliases": aliases or [],
        "sources": sources or [source],
        "notes": notes or [],
        "file": file,
    }


class TempRepoTest(unittest.TestCase):
    """Base: a unique per-run temp dir for fixture files."""

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="test_port_names_")
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def wjson(self, name, doc):
        path = os.path.join(self.tmp, name)
        with open(path, "w", encoding="utf-8") as fh:
            json.dump(doc, fh)
        return path

    def universe(self, funcs=(("0x401000", 0x100), ("0x402000", 0x10)),
                 exports=()):
        doc = {
            "sections": [{"start": 0x400000, "end": 0x700000,
                          "name": ".text"}],
            "functions": [{"entry": int(a, 16), "size": s,
                           "name": "FUN_%s" % a.strip("0x")}
                          for a, s in funcs],
            "exports": [{"address": a, "name": n} for a, n in exports],
        }
        return pn.Universe(self.wjson("meta.json", doc))

    def vmap(self, matches=()):
        doc = {"meta": {"version": "test"},
               "matches": [{"b_addr": b, "d_addr": d, "method": m,
                            "confidence": c, "monotone": True}
                           for b, d, m, c in matches]}
        return pn.VersionMap(self.wjson("vmap.json", doc))


# ---------------------------------------------------------------------------
# pure helpers
# ---------------------------------------------------------------------------

class PureHelperTest(unittest.TestCase):
    def test_tier_thresholds(self):
        self.assertEqual(pn.tier(0.88), "high")
        self.assertEqual(pn.tier(0.879), "medium")
        self.assertEqual(pn.tier(0.70), "medium")
        self.assertEqual(pn.tier(0.699), "low")
        self.assertEqual(pn.TIER_HIGH, 0.88)
        self.assertEqual(pn.TIER_MED, 0.70)

    def test_c_symbol_namespacing_and_sanitizing(self):
        self.assertEqual(
            pn.c_symbol("D2Game::Game::Server::QSERVER_TickAllGames"),
            "D2Game__Game__Server__QSERVER_TickAllGames")
        self.assertEqual(pn.c_symbol("9lives"), "_9lives")
        self.assertEqual(pn.c_symbol("a b!"), "a_b_")

    def test_norm_key_groups_synonyms(self):
        key = pn.norm_key("D2Game::Game::Server::QSERVER_JoinGame")
        self.assertEqual(key, pn.norm_key("QSERVER_JoinGame"))
        self.assertEqual(key, pn.norm_key("qserver_joingame"))
        self.assertNotEqual(key, pn.norm_key("QSERVER_TickAllGames"))

    def test_module_of_name(self):
        self.assertEqual(pn.module_of_name("d2client::RenderView"),
                         "D2Client")
        self.assertEqual(pn.module_of_name("D2Client_RenderView"), "D2Client")
        self.assertEqual(pn.module_of_name("Fog_Foo"), "Fog")
        self.assertIsNone(pn.module_of_name("FreeUnusedItems"))

    def test_display_name_prefers_d2moo_tail(self):
        self.assertEqual(
            pn.display_name("D2Game::Game::Server::QSERVER_TickAllGames"),
            "QSERVER_TickAllGames")
        self.assertEqual(pn.display_name("FreeUnusedItems"),
                         "FreeUnusedItems")
        # a namespaced tail that is not D2MOO-style stays whole
        self.assertEqual(pn.display_name("D2Client::render_view"),
                         "D2Client::render_view")

    def test_toml_str_escapes(self):
        self.assertEqual(pn.toml_str('a"b\\c\nd'),
                         '"a\\"b\\\\c d"')

    def test_hx_and_as_int(self):
        self.assertEqual(pn.hx(0x52AD80), "0x52ad80")
        self.assertEqual(pn.as_int("0x52ad80"), 0x52AD80)
        self.assertEqual(pn.as_int(0x401000), 0x401000)


# ---------------------------------------------------------------------------
# placeholder-vs-real ranking (the wave-11 regression)
# ---------------------------------------------------------------------------

class PlaceholderRankingTest(unittest.TestCase):
    ADDR = 0x52AD80

    def claims(self):
        """The wave-11 defect: a ghidra_fid placeholder with the *higher*
        address confidence vs the real community name (libd2)."""
        placeholder = pn.Claim(
            self.ADDR,
            pn.Cand("1.14b", self.ADDR, "FUN_0052d310", "func", "ghidra_fid"),
            "direct", 0.93)
        real = pn.Claim(
            self.ADDR,
            pn.Cand("1.14b", self.ADDR, "FreeUnusedItems", "func", "libd2"),
            "direct", 0.90)
        return placeholder, real

    def test_placeholder_trap_is_real(self):
        # documents WHY the penalty exists: both style rules match a hex tail
        self.assertTrue(pn.D2MOO_STYLE.match("FUN_0052d310"))
        self.assertTrue(pn.GENERIC_RE.search("FUN_0052d310"))
        self.assertFalse(pn.GENERIC_RE.search("FreeUnusedItems"))

    def test_placeholder_cannot_outrank_real_name(self):
        placeholder, real = self.claims()
        self.assertLess(pn.name_quality(placeholder), 0)
        self.assertGreater(pn.name_quality(real), 0)
        primary, aliases, conf, notes = pn.pick([placeholder, real], None)
        self.assertEqual(primary.cand.name, "FreeUnusedItems",
                         "a placeholder must never win the primary slot")
        self.assertIn("FUN_0052d310", aliases)
        self.assertAlmostEqual(conf, 0.93)  # address evidence is kept
        self.assertIn("2 distinct names", notes)

    def test_extra_placeholder_votes_do_not_rescue_it(self):
        placeholder, real = self.claims()
        dup = pn.Claim(self.ADDR,
                       pn.Cand("1.14b", self.ADDR, "FUN_0052d310", "func",
                               "d2bs"),
                       "direct", 0.85)
        primary, _aliases, conf, _notes = pn.pick([placeholder, dup, real],
                                                  None)
        self.assertEqual(primary.cand.name, "FreeUnusedItems")
        self.assertAlmostEqual(conf, 0.97)  # +0.04 for the agreeing source

    def test_placeholder_only_entry_keeps_placeholder_with_note(self):
        placeholder, _real = self.claims()
        primary, aliases, _conf, notes = pn.pick([placeholder], None)
        self.assertEqual(primary.cand.name, "FUN_0052d310")
        self.assertEqual(aliases, [])
        self.assertIn("placeholder name only (no community name found)",
                      notes)


# ---------------------------------------------------------------------------
# claim resolution onto 1.14b addresses
# ---------------------------------------------------------------------------

class ResolveTest(TempRepoTest):
    def resolve(self, cands, matches=(), deltas=()):
        univ = self.universe(exports=((0x401000, "GameExport"),))
        return pn.resolve(cands, univ, self.vmap(matches), deltas, {})

    def test_direct_func_claim(self):
        c = pn.Cand("1.14b", 0x401000, "FreeUnusedItems", "func", "libd2")
        (cl,) = self.resolve([c])
        self.assertEqual((cl.b, cl.via, cl.interior), (0x401000, "direct",
                                                       False))
        self.assertAlmostEqual(cl.conf, 0.90)

    def test_label_claim_is_interior(self):
        c = pn.Cand("1.14b", 0x401058, "aLabel", "label", "libd2")
        (cl,) = self.resolve([c])
        self.assertEqual(cl.via, "direct-label")
        self.assertTrue(cl.interior)

    def test_interior_func_claim_names_owner(self):
        c = pn.Cand("1.14b", 0x401058, "WeirdRef", "func", "libd2")
        (cl,) = self.resolve([c])
        self.assertEqual(cl.via, "direct-interior of 0x401000")
        self.assertTrue(cl.interior)

    def test_nofunc_claim_is_discounted(self):
        c = pn.Cand("1.14b", 0x600000, "MaybeData", "func", "libd2")
        (cl,) = self.resolve([c])
        self.assertEqual(cl.via, "direct-nofunc")
        self.assertAlmostEqual(cl.conf, 0.81)  # 0.90 * 0.9

    def test_114c_delta_claim(self):
        deltas = [(0x403000, 0x404000, -0x1000)]
        c = pn.Cand("1.14c", 0x403000, "FromC", "func", "libd2")
        (cl,) = self.resolve([c], deltas=deltas)
        self.assertEqual((cl.b, cl.via), (0x402000, "1.14c+delta 0x403000"))
        self.assertAlmostEqual(cl.conf, 0.837)  # 0.90 * 0.93

    def test_114c_without_delta_is_skipped(self):
        log = {}
        univ = self.universe()
        claims = pn.resolve(
            [pn.Cand("1.14c", 0x500000, "NoDelta", "func", "libd2")],
            univ, self.vmap(), [], log)
        self.assertEqual(claims, [])
        self.assertEqual(log["resolve"], {"func:1.14c_no_delta": 1})

    def test_114d_mapped_claim(self):
        c = pn.Cand("1.14d", 0x501000, "FromD", "func", "libd2")
        (cl,) = self.resolve([c], matches=((0x401000, 0x501000,
                                            "pcode_hash", 0.98),))
        self.assertEqual(cl.b, 0x401000)
        self.assertEqual(cl.via, "1.14d 0x501000 pcode_hash 0.98")
        self.assertAlmostEqual(cl.conf, 0.882)  # 0.90 * 0.98

    def test_114d_unmapped_is_skipped(self):
        log = {}
        univ = self.universe()
        pn.resolve([pn.Cand("1.14d", 0x5FFFFF, "NoMap", "func", "libd2")],
                   univ, self.vmap(), [], log)
        self.assertEqual(log["resolve"], {"func:1.14d_unmapped": 1})

    def test_data_claims(self):
        log = {}
        univ = self.universe()
        vmap = self.vmap()
        deltas = [(0x403000, 0x404000, -0x1000)]
        claims = pn.resolve([
            pn.Cand("1.14b", 0x601000, "gData", "data", "libd2"),
            pn.Cand("1.14c", 0x403800, "cData", "data", "libd2"),
            pn.Cand("1.14d", 0x501000, "dData", "data", "libd2"),
        ], univ, vmap, deltas, log)
        self.assertEqual(sorted(cl.via.split(" ")[0] for cl in claims),
                         ["1.14c+delta", "direct"])
        self.assertEqual(log["resolve"].get("data:1.14d_unmapped"), 1)

    def test_interior_kind_is_skipped(self):
        log = {}
        univ = self.universe()
        claims = pn.resolve(
            [pn.Cand("1.14b", 0x401058, "patch site", "interior", "libd2")],
            univ, self.vmap(), [], log)
        self.assertEqual(claims, [])
        self.assertEqual(log["resolve"],
                         {"interior:skipped (patch sites / mid-function)": 1})


class PickTest(unittest.TestCase):
    def claim(self, name, source="libd2", conf=0.90):
        return pn.Claim(0x6FB000, pn.Cand("1.14b", 0x6FB000, name, "func",
                                          source), "direct", conf)

    def test_synonyms_group_into_one(self):
        primary, aliases, _conf, notes = pn.pick(
            [self.claim("QSERVER_JoinGame"),
             self.claim("D2Game::Game::Server::QSERVER_JoinGame",
                        source="D2MOO")], None)
        # the D2MOO claim out-qualities the libd2 spelling; its namespaced
        # name displays as the D2MOO-style tail, and the plain spelling is
        # the display name itself (so only the namespaced form is aliased)
        self.assertEqual(pn.display_name(primary.cand.name),
                         "QSERVER_JoinGame")
        self.assertEqual(aliases,
                         ["D2Game::Game::Server::QSERVER_JoinGame"])
        self.assertEqual(notes, [])  # one group: no "N distinct names"

    def test_module_agreement_bumps_confidence(self):
        _p, _a, conf, notes = pn.pick(
            [self.claim("d2game_QSERVER_TickAllGames")], "D2Game")
        self.assertAlmostEqual(conf, 0.95)
        self.assertIn("module agrees with Mac twin", notes)

    def test_module_conflict_penalizes(self):
        _p, _a, conf, notes = pn.pick([self.claim("d2client_RenderView")],
                                      "D2Game")
        self.assertAlmostEqual(conf, 0.85)
        self.assertTrue(any(n.startswith("MODULE CONFLICT") for n in notes))


# ---------------------------------------------------------------------------
# writers round-trip their own output
# ---------------------------------------------------------------------------

class WriterRoundTripTest(TempRepoTest):
    def entries(self):
        return [
            mkentry(0x401000, "FreeUnusedItems"),
            mkentry(0x402000, "aLabel", kind="label", confidence="medium",
                    score=0.750, via="direct-label", module="D2Game",
                    sym="aLabel"),
            mkentry(0x601000, "gData", kind="data", confidence="low",
                    score=0.500, module="", sym="gData"),
        ]

    def test_names_toml_round_trip_and_meta_counts(self):
        univ = self.universe()
        vmap = self.vmap()
        entries = self.entries()
        path = os.path.join(self.tmp, "names.toml")
        pn.write_names_toml(entries, univ, vmap, {}, path)
        with open(path, "rb") as fh:
            doc = tomllib.load(fh)
        meta = doc["meta"]
        body = doc["name"]
        self.assertEqual(meta["schema"], 1)
        self.assertEqual(meta["entries"], len(body))
        for conf in ("high", "medium", "low"):
            self.assertEqual(meta[conf],
                             sum(1 for r in body
                                 if r["confidence"] == conf))
        self.assertEqual(meta["functions_in_universe"], len(univ.funcs))
        self.assertEqual(meta["version_map"].count("test"), 1)
        by_addr = {r["address"]: r for r in body}
        self.assertEqual(set(by_addr), {e["address"] for e in entries})
        for e in entries:
            r = by_addr[e["address"]]
            for key in ("name", "sym", "kind", "module", "source",
                        "via"):
                self.assertEqual(r[key], e[key], "%s: %s" % (hex(e["address"]),
                                                             key))
            # the writer omits empty lists; an omitted `sources` means the
            # single primary source
            self.assertEqual(r.get("aliases", []), e["aliases"])
            self.assertEqual(r.get("notes", []), e["notes"])
            self.assertEqual(r.get("sources", [e["source"]]), e["sources"])
            self.assertEqual(r["confidence"], e["confidence"])
            self.assertAlmostEqual(r["score"], e["score"], places=3)
            self.assertEqual(r.get("evidence", ""), e["evidence"])

    def test_symbols_tsv_round_trip(self):
        path = os.path.join(self.tmp, "syms.tsv")
        entries = self.entries()
        pn.write_symbols(entries, path)
        with open(path, encoding="utf-8") as fh:
            rows = [l.split("\t") for l in fh.read().splitlines()[1:] if l]
        self.assertEqual(len(rows), len(entries))
        for row, e in zip(sorted(rows, key=lambda r: int(r[0], 16)),
                          sorted(entries, key=lambda r: r["address"])):
            a, sym, kind, mod, conf, name = row
            self.assertEqual(int(a, 16), e["address"])
            self.assertEqual((sym, kind, conf, name),
                             (e["sym"], e["kind"], e["confidence"],
                              e["name"]))
            self.assertEqual(mod, e["module"] or "-")

    def test_modules_toml_round_trip(self):
        univ = self.universe(funcs=(("0x401000", 0x100), ("0x401100", 0x100),
                                    ("0x402000", 0x40)))
        attrib = {
            0x401000: {"module": "D2Game", "source_file": "d2game/game.cpp",
                       "file_how": "direct"},
            0x401100: {"module": "D2Game", "source_file": "d2game/game.cpp",
                       "file_how": "mac-direct"},
            0x402000: {"module": "D2Win", "source_file": "d2win/win.cpp",
                       "file_how": "direct"},
        }
        runs_mod, runs_file = pn.module_ranges(attrib, univ)
        self.assertEqual([(s, e, m, n) for s, e, m, n, *_ in runs_mod],
                         [(0x401000, 0x401200, "D2Game", 2),
                          (0x402000, 0x402040, "D2Win", 1)])
        path = os.path.join(self.tmp, "mods.toml")
        pn.write_modules_toml(runs_mod, runs_file, {}, path)
        with open(path, "rb") as fh:
            doc = tomllib.load(fh)
        self.assertEqual(doc["meta"]["modules"], 2)
        self.assertEqual(doc["meta"]["tus"], len(doc["tu"]))
        self.assertEqual([(m["start"], m["end"], m["module"], m["functions"])
                          for m in doc["module"]],
                         [(0x401000, 0x401200, "D2Game", 2),
                          (0x402000, 0x402040, "D2Win", 1)])
        hows = {t["file"]: t["how"] for t in doc["tu"]}
        self.assertEqual(hows["d2game/game.cpp"],
                         {"direct": 1, "mac_direct": 1})


class UniverseAndNamesTest(TempRepoTest):
    def names(self):
        univ = self.universe()
        names_path = os.path.join(self.tmp, "names.toml")
        mods_path = os.path.join(self.tmp, "mods.toml")
        entries = [mkentry(0x401000, "FreeUnusedItems"),
                   mkentry(0x601000, "gData", kind="data", module="")]
        pn.write_names_toml(entries, univ, self.vmap(), {}, names_path)
        pn.write_modules_toml(
            [(0x401000, 0x401200, "D2Game", 1),
             (0x600000, 0x700000, "D2Win", 1)], [], {}, mods_path)
        return pn.Names(names_path, os.path.join(self.tmp, "meta.json"),
                        mods_path)

    def test_universe_containing_interior(self):
        univ = self.universe()
        self.assertEqual(univ.containing(0x401000), 0x401000)
        self.assertEqual(univ.containing(0x4010F8), 0x401000)
        self.assertIsNone(univ.containing(0x401100))
        self.assertIsNone(univ.containing(0x500000))

    def test_describe_exact_interior_unknown(self):
        n = self.names()
        self.assertEqual(n.describe(0x401000), "FreeUnusedItems [D2Game]")
        self.assertEqual(n.describe(0x401010),
                         "FreeUnusedItems+0x10 [D2Game]")
        self.assertEqual(n.describe(0x6F0010), "0x6f0010 [D2Win]")
        self.assertEqual(n.describe(0x780000), "0x780000 [?]")


class SmallMachineryTest(TempRepoTest):
    def test_ordinal_bridge_uses_d2moo_def_name(self):
        ords = [
            {"version": "ord:1.10:D2Common.dll", "addr": "100",
             "name": "SgnSet", "source": "d2moo_def"},
            {"version": "ord:1.10:D2Common.dll", "addr": "100",
             "name": "SgnSet", "source": "d2bs"},
        ]
        cands = [pn.Cand("1.14d", 0x506000, "SgnSet", "func", "d2bs")]
        (out,) = pn.bridge_ordinals(cands, ords)
        self.assertEqual((out.addr, out.name, out.source),
                         (0x506000, "SgnSet", "d2moo_def"))
        self.assertIn("D2MOO .def 1.10f d2common.dll ordinal 100",
                      out.evidence)
        # without a d2moo row for the (version, dll, ordinal) there is
        # no bridge
        self.assertEqual(pn.bridge_ordinals(cands, ords[:1]), [])

    def test_load_deltas_and_c114c_to_b(self):
        path = os.path.join(self.tmp, "sources.toml")
        with open(path, "w", encoding="utf-8") as fh:
            fh.write("[[delta_114c_to_114b]]\n"
                     "from_va = 0x403000\n"
                     "to_va = 0x404000\n"
                     "delta = -4096\n")
        deltas = pn.load_deltas(path)
        self.assertEqual(deltas, [(0x403000, 0x404000, -4096)])
        self.assertEqual(pn.c114c_to_b(0x403080, deltas), 0x402080)
        self.assertIsNone(pn.c114c_to_b(0x404000, deltas))


# ---------------------------------------------------------------------------
# authored wave-11 package validation (skips without its inputs)
# ---------------------------------------------------------------------------

@unittest.skipUnless(os.path.exists(NAMES_TOML),
                     "tracked output %s not present" % NAMES_TOML)
class TrackedNamesTomlTest(unittest.TestCase):
    """validate.py checks 1a/1b/2a/2b/3 against the tracked names TOML."""

    @classmethod
    def setUpClass(cls):
        with open(NAMES_TOML, "rb") as fh:
            cls.doc = tomllib.load(fh)
        cls.names = cls.doc["name"]

    def test_schema_fields_types_vocabularies(self):
        req = {"address": int, "name": str, "sym": str, "kind": str,
               "module": str, "source": str, "confidence": str,
               "score": float, "via": str}
        opt = {"evidence": str, "sources": list, "aliases": list,
               "file": str, "notes": list}
        bad = []
        for r in self.names:
            if not isinstance(r.get("address"), int):
                bad.append(("?", "address missing/wrong type"))
                continue
            for k, t in req.items():
                if k not in r or not isinstance(r[k], t):
                    bad.append((hex(r["address"]), k))
            for k, t in opt.items():
                if k in r and not isinstance(r[k], t):
                    bad.append((hex(r["address"]), k))
            if r["kind"] not in ("func", "data", "label"):
                bad.append((hex(r["address"]), "kind %r" % r["kind"]))
            if r["confidence"] not in ("high", "medium", "low"):
                bad.append((hex(r["address"]), "confidence"))
            if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", r["sym"]):
                bad.append((hex(r["address"]), "sym %r" % r["sym"]))
            if not 0.0 <= r["score"] <= 1.0:
                bad.append((hex(r["address"]), "score"))
        self.assertEqual(bad, [], "schema violations: %s" % bad[:10])

    def test_meta_counts_match_body(self):
        meta, names = self.doc["meta"], self.names
        self.assertEqual(meta["schema"], 1)
        self.assertEqual(meta["version"], "1.14b")
        self.assertEqual(meta["image_base"], 0x400000)
        self.assertEqual(meta["entries"], len(names))
        for conf in ("high", "medium", "low"):
            self.assertEqual(meta[conf],
                             sum(1 for r in names
                                 if r["confidence"] == conf))

    def test_addresses_and_syms_unique(self):
        addrs = Counter(r["address"] for r in self.names)
        syms = Counter(r["sym"] for r in self.names)
        self.assertEqual([a for a, n in addrs.items() if n > 1], [])
        self.assertEqual([s for s, n in syms.items() if n > 1], [])

    def test_tier_rule_matches_score(self):
        bad = [(hex(r["address"]), r["score"], r["confidence"])
               for r in self.names
               if r["confidence"] != ("high" if r["score"] >= pn.TIER_HIGH
                                      else "medium"
                                      if r["score"] >= pn.TIER_MED
                                      else "low")]
        self.assertEqual(bad, [], "tier-rule violations: %s" % bad[:10])


@unittest.skipUnless(os.path.exists(MODS_TOML),
                     "tracked output %s not present" % MODS_TOML)
class TrackedModulesTomlTest(unittest.TestCase):
    """validate.py check 1c against the tracked modules TOML."""

    def test_ranges_sorted_non_overlapping_counts_match(self):
        with open(MODS_TOML, "rb") as fh:
            doc = tomllib.load(fh)

        def overlap(tbl):
            rows = sorted(tbl, key=lambda r: r["start"])
            return any(a["end"] > b["start"]
                       for a, b in zip(rows, rows[1:]))

        for key, count in (("module", "modules"), ("tu", "tus")):
            rows = doc.get(key, [])
            for r in rows:
                self.assertIsInstance(r["start"], int)
                self.assertIsInstance(r["end"], int)
                self.assertLess(r["start"], r["end"])
            self.assertFalse(overlap(rows), "%s ranges overlap" % key)
            self.assertEqual(doc["meta"][count], len(rows))


@unittest.skipIf(_missing((NAMES_TOML, B_META, VMAP_JSON, SOURCES_TOML,
                           FLEET_TOML)),
                 "gitignored build inputs absent (fresh checkout): %s"
                 % ", ".join(os.path.basename(p) for p in
                             _missing((NAMES_TOML, B_META, VMAP_JSON,
                                       SOURCES_TOML, FLEET_TOML))) or "ok")
class TrackedProvenanceTest(unittest.TestCase):
    """validate.py checks 4/5/8: every `via` re-verified against the version
    map / delta table / function universe, fleet entries present, and no
    guess-only `high` without independent corroboration."""

    VIA_D = re.compile(r"^1\.14d (0x[0-9a-f]+) (\S+) (0\.\d+)( nonmonotone)?$")
    VIA_C = re.compile(r"^1\.14c\+delta (0x[0-9a-f]+)$")
    GUESS = {"research-candidate", "d2bs", "d2bsng", "plugy", "charon",
             "mf_run_counter", "d2info"}
    CORROB = {"fleet", "research-verified", "pe_export", "d2moo_def",
              "D2MOO", "d2moo_114d", "d2-dedicated-server", "libd2",
              "d2gfx-slots", "dedicated_server_map", "dedicated_server_code",
              "boot_path", "d2gl"}
    STRONG_METHOD = {"pcode_hash", "file_line", "prior_art", "export_name",
                     "ghidra_name"}

    @classmethod
    def setUpClass(cls):
        with open(NAMES_TOML, "rb") as fh:
            cls.names = tomllib.load(fh)["name"]
        cls.univ = pn.Universe(B_META)
        cls.vmap = pn.VersionMap(VMAP_JSON)
        cls.deltas = pn.load_deltas(SOURCES_TOML)
        with open(FLEET_TOML, "rb") as fh:
            cls.fleet = tomllib.load(fh)["entry"]

    def test_provenance_round_trip(self):
        bad = []
        for r in self.names:
            via, addr = r["via"], r["address"]
            if via.startswith("direct"):
                # only func-kind entries must be universe function entries;
                # labels / interiors / nofunc are kept with reduced weight
                if r["kind"] == "func" and "nofunc" not in via \
                        and addr not in self.univ.funcs:
                    bad.append((hex(addr), via, "func not in universe"))
                elif "nofunc" in via and addr in self.univ.funcs:
                    bad.append((hex(addr), via, "nofunc but is an entry"))
                continue
            m = self.VIA_C.match(via)
            if m:
                b = pn.c114c_to_b(int(m.group(1), 16), self.deltas)
                if b != addr:
                    bad.append((hex(addr), via, "lands at %s" % pn.hx(b or 0)))
                continue
            m = self.VIA_D.match(via)
            if not m:
                bad.append((hex(addr), via, "unparseable"))
                continue
            d, method, conf = (int(m.group(1), 16), m.group(2),
                               float(m.group(3)))
            hit = self.vmap.d2b.get(d)
            if hit is None:
                bad.append((hex(addr), via, "not in map"))
            elif hit[0] != addr or hit[1] != method \
                    or abs(hit[2] - conf) > 1e-9:
                bad.append((hex(addr), via, "map says %s" % (hit,)))
        self.assertEqual(bad, [], "provenance problems (%d): %s"
                         % (len(bad), bad[:10]))

    def test_fleet_entries_present_primary_or_alias(self):
        by_addr = {r["address"]: r for r in self.names}
        missing, kind_changed = [], []
        for e in self.fleet:
            r = by_addr.get(e["address"])
            if r is None:
                missing.append((hex(e["address"]), e["name"]))
                continue
            if r["kind"] != e["kind"]:
                kind_changed.append((hex(e["address"]), e["kind"], r["kind"]))
            here = [r["name"]] + list(r.get("aliases") or [])
            if not any(pn.norm_key(n) == pn.norm_key(e["name"])
                       for n in here):
                missing.append((hex(e["address"]), e["name"],
                                "primary %r" % r["name"]))
        self.assertEqual(missing, [], "fleet entries absent: %s" % missing)
        # kind drift (label -> func) is allowed evolution, not a failure;
        # wave-11 saw exactly the two 0x5281xx thread entries evolve
        for addr, _fleet, toml in kind_changed:
            self.assertEqual(toml, "func")

    def test_no_guess_only_entry_is_high_without_corroboration(self):
        suspect = []
        for r in self.names:
            if r["confidence"] != "high" or r["source"] not in self.GUESS:
                continue
            srcs = set(r.get("sources", [r["source"]]))
            if srcs & self.CORROB:
                continue
            m = self.VIA_D.match(r["via"])
            if m and m.group(2) in self.STRONG_METHOD \
                    and float(m.group(3)) >= 0.95:
                continue
            suspect.append((hex(r["address"]), r["name"], r["source"]))
        self.assertEqual(suspect, [], "guess-only high entries: %s"
                         % suspect[:10])


@unittest.skipIf(_missing((NAMES_TOML, SYMS_TSV, REPORT)),
                 "gitignored build outputs absent (fresh checkout): %s"
                 % ", ".join(os.path.basename(p) for p in
                             _missing((NAMES_TOML, SYMS_TSV, REPORT))) or "ok")
class TrackedBuildOutputsTest(unittest.TestCase):
    """validate.py checks 2c/6/7: the build TSV and report.json agree with
    the tracked TOML."""

    @classmethod
    def setUpClass(cls):
        with open(NAMES_TOML, "rb") as fh:
            cls.names = tomllib.load(fh)["name"]
        with open(REPORT, encoding="utf-8") as fh:
            cls.report = json.load(fh)
        with open(SYMS_TSV, encoding="utf-8") as fh:
            cls.rows = [l.split("\t")
                        for l in fh.read().splitlines()[1:] if l]

    def test_symbols_tsv_round_trips_toml(self):
        self.assertEqual(len(self.rows), len(self.names))
        for row, r in zip(
                sorted(self.rows, key=lambda x: int(x[0], 16)),
                sorted(self.names, key=lambda r: r["address"])):
            a, sym, kind, mod, conf, name = row
            self.assertEqual(int(a, 16), r["address"])
            self.assertEqual((sym, kind, conf, name),
                             (r["sym"], r["kind"], r["confidence"],
                              r["name"]))
            self.assertEqual(mod, r["module"] or "-")

    def test_name_collisions_match_report(self):
        by_name = defaultdict(list)
        for r in self.names:
            by_name[r["name"]].append(r["address"])
        coll = {k for k, v in by_name.items() if len(v) > 1}
        self.assertEqual(coll,
                         {c["name"] for c in self.report["collisions"]})

    def test_collision_notes_match_report_extras(self):
        noted = sum(1 for r in self.names
                    if any("name also claimed at" in n
                           for n in r.get("notes", [])))
        extra = sum(len(c["addresses"]) - 1
                    for c in self.report["collisions"])
        self.assertEqual(noted, extra)


if __name__ == "__main__":
    unittest.main(verbosity=2)
