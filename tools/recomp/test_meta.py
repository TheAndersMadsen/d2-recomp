#!/usr/bin/env python3
"""Self-test for meta.py: manifest init/validate/stats/merge round-trip
against the real DSETUP.dll Ghidra export (build/dsetup_meta.json).

Run:  python3 tools/recomp/test_meta.py
"""
from __future__ import annotations

import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from meta import (  # noqa: E402
    Function, KnownGlobal, Manifest, MetaError, Module, Export,
    KNOWN_SHIM_TARGETS, dump, is_default_name, manifest_from_json,
    manifest_from_toml, merge, validate,
)

REPO = Path(__file__).parents[2]
DSETUP_JSON = REPO / "build" / "dsetup_meta.json"


def init_dsetup() -> Manifest:
    return manifest_from_json(json.loads(DSETUP_JSON.read_text()),
                              source="dsetup_meta.json")


class TestInitDsetup(unittest.TestCase):
    """init against the real validated Ghidra export."""

    @classmethod
    def setUpClass(cls):
        cls.man = init_dsetup()

    def test_module_header(self):
        m = self.man.module
        self.assertEqual(m.name, "DSETUP.dll")
        self.assertEqual(m.kind, "dll")
        self.assertEqual(m.image_base, 0x400000)
        self.assertEqual(m.image_size, 0x131FF)

    def test_function_rows(self):
        # 199 Ghidra functions, no entry collisions -> 199 rows.
        self.assertEqual(len(self.man.functions), 199)
        entries = [f.entry for f in self.man.functions]
        self.assertEqual(len(entries), len(set(entries)))
        self.assertEqual(entries, sorted(entries))

    def test_export_rows(self):
        # 37 names collapse to 19 exported addresses; ordinals recovered
        # from the Ordinal_N aliases.
        self.assertEqual(len(self.man.exports), 19)
        by_name = {e.name: e for e in self.man.exports}
        ver = by_name["DirectXSetupGetVersion"]
        self.assertEqual(ver.rva, 0x4900)
        self.assertEqual(ver.ordinal, 11)
        self.assertIn("Ordinal_11", ver.aliases)
        self.assertEqual(ver.convention, "__stdcall")
        # The one export without an Ordinal_N sibling gets a synthetic ordinal.
        ords = [e.ordinal for e in self.man.exports]
        self.assertEqual(len(ords), len(set(ords)))
        self.assertTrue(all(o >= 1000 for o in ords if o not in
                            range(1, 19)))

    def test_validate_and_dump_roundtrip(self):
        self.assertEqual(validate(self.man), [])
        text = dump(self.man)
        again = dump(manifest_from_toml_data(text))
        self.assertEqual(text, again)  # parse(render(x)) renders identically


def manifest_from_toml_data(text: str) -> Manifest:
    with tempfile.NamedTemporaryFile("w", suffix=".toml", delete=False) as fh:
        fh.write(text)
        path = fh.name
    try:
        return manifest_from_toml(path)
    finally:
        Path(path).unlink()


class TestDeterminism(unittest.TestCase):
    def test_reinit_byte_identical(self):
        a = dump(init_dsetup())
        b = dump(manifest_from_json(json.loads(DSETUP_JSON.read_text()),
                                    source="dsetup_meta.json"))
        self.assertEqual(a, b)
        self.assertIn("# stats: functions=199 exports=19", a)


class TestRoundTripCurateMerge(unittest.TestCase):
    """Curate -> merge a mutated fresh JSON -> curation must survive."""

    def setUp(self):
        self.man = init_dsetup()
        # Curate: rename, annotate, shim one export.
        self.fn_curated = next(f for f in self.man.functions
                               if f.name == "FUN_004044d5")
        self.fn_curated.name = "DSETUP_InitOnce"
        self.fn_plain = next(f for f in self.man.functions
                             if f.name == "FUN_004045e9")
        self.fn_plain.annotate = "skip"
        # A neighbor entry the fresh export will have "lost".
        self.fn_gone = next(f for f in self.man.functions
                            if f.entry > self.fn_plain.entry)
        self.exp = next(e for e in self.man.exports
                        if e.name == "DirectXSetupGetVersion")
        self.exp.shim, self.exp.target = True, "winshim"
        self.pre_text = dump(self.man)

    def fresh_json(self) -> dict:
        meta = json.loads(DSETUP_JSON.read_text())
        base = meta["image_base"]
        fns = {f["entry"] - base: f for f in meta["functions"]}
        # Fleet renamed our curated function and changed its CC.
        fns[self.fn_curated.entry]["name"] = "BetterName_FromGhidra"
        fns[self.fn_curated.entry]["calling_convention"] = "__fastcall"
        # Fleet also renamed a function nobody curated.
        fns[self.fn_plain.entry]["name"] = "GhidraRenamed_Plain"
        # Fresh analysis adds one function + export (in-bounds RVA), loses one.
        new_rva = 0x12f00
        meta["functions"].append({"name": "FUN_00412f00", "entry": new_rva + base,
                                  "size": 8, "calling_convention": "__cdecl",
                                  "parameter_count": 0, "is_thunk": False})
        meta["exports"].append({"name": "DirectXNewThing",
                                "address": new_rva + base})
        gone = fns[self.fn_gone.entry]
        meta["functions"].remove(gone)
        return meta

    def test_merge_preserves_curation(self):
        man, notes = merge(self.man, self.fresh_json(), source="fresh.json")
        fn = next(f for f in man.functions
                  if f.entry == self.fn_curated.entry)
        self.assertEqual(fn.name, "DSETUP_InitOnce")       # curated name kept
        self.assertEqual(fn.ghidra_name, "BetterName_FromGhidra")
        self.assertEqual(fn.convention, "__stdcall")       # not clobbered
        self.assertTrue(any("kept convention __stdcall" in n for n in notes))
        plain = next(f for f in man.functions
                     if f.entry == self.fn_plain.entry)
        self.assertEqual(plain.name, "GhidraRenamed_Plain")  # un-curated: wins
        self.assertEqual(plain.annotate, "skip")             # curation kept
        exp = next(e for e in man.exports
                   if e.rva == self.exp.rva)
        self.assertTrue(exp.shim and exp.target == "winshim")

    def test_merge_union(self):
        man, notes = merge(self.man, self.fresh_json())
        self.assertTrue(any(f.entry == 0x12F00 for f in man.functions))
        self.assertTrue(any(e.name == "DirectXNewThing" for e in man.exports))
        # Function deleted from the fresh export is kept and reported.
        gone_entry = self.fn_gone.entry
        self.assertTrue(any(f.entry == gone_entry for f in man.functions))
        self.assertTrue(any("not in fresh export" in n for n in notes))
        self.assertEqual(validate(man), [])
        # known_globals / jumptables untouched by merge.
        self.assertEqual(man.known_globals, [])
        self.assertEqual(man.jumptables, [])

    def test_merge_deterministic(self):
        man1, _ = merge(init_dsetup(), self.fresh_json())
        man2, _ = merge(init_dsetup(), self.fresh_json())
        self.assertEqual(dump(man1), dump(man2))

    def test_reinit_differs_from_curated(self):
        man, _ = merge(self.man, self.fresh_json())
        self.assertNotEqual(dump(man), self.pre_text)


class TestValidateRejects(unittest.TestCase):
    def _man(self) -> Manifest:
        man = Manifest(module=Module(name="X.dll", kind="dll",
                                     image_base=0x400000, image_size=0x10000))
        man.functions = [Function(entry=0x1000, name="FUN_00401000",
                                  convention="__stdcall")]
        man.exports = []
        return man

    def test_good_minimal(self):
        self.assertEqual(validate(self._man()), [])

    def test_bad_cases(self):
        man = self._man()
        man.exports = [
            Export(name="f", ordinal=1, rva=0x1000, shim=True, target=""),
            Export(name="g", ordinal=2, rva=0x99999999,
                   target="does_not_exist"),
        ]
        errs = validate(man)
        text = "\n".join(errs)
        for frag in ("outside image", "shim=true needs a target",
                     "no [[function]]", "unknown"):
            self.assertIn(frag, text)
        man2 = self._man()
        man2.functions.append(Function(entry=0x1000, name="dup",
                                       convention="__weird"))
        errs2 = validate(man2)
        self.assertTrue(any("duplicate entry" in e for e in errs2))
        self.assertTrue(any("convention '__weird'" in e for e in errs2))
        man3 = self._man()
        man3.module.kind = "so"
        self.assertTrue(any("kind" in e for e in validate(man3)))

    def test_bad_json_rejected(self):
        with self.assertRaises(MetaError):
            manifest_from_json({"binary": "x.dll"})


class TestEmitterSafety(unittest.TestCase):
    def test_escaping_roundtrip(self):
        man = init_dsetup()
        man.known_globals.append(KnownGlobal(
            name='we"ird\\name', rva=0x404520, size=0x28,
            comment="line1\nline2\ttab"))
        text = dump(man)
        rt = manifest_from_toml_data(text)
        self.assertEqual(rt.known_globals[-1].name, 'we"ird\\name')
        self.assertEqual(rt.known_globals[-1].comment, "line1\nline2\ttab")
        self.assertEqual(dump(rt), text)


class TestHelpers(unittest.TestCase):
    def test_default_names(self):
        for n in ("FUN_004044d5", "thunk_FUN_00401010", "Ordinal_11", "entry"):
            self.assertTrue(is_default_name(n), n)
        for n in ("DirectXSetupGetVersion", "sgptDataTables", "D2Common_1002"):
            self.assertFalse(is_default_name(n), n)

    def test_shim_target_registry(self):
        self.assertIn("metal_video", KNOWN_SHIM_TARGETS)
        self.assertIn("ffmpeg_bink", KNOWN_SHIM_TARGETS)


if __name__ == "__main__":
    unittest.main(verbosity=2)
