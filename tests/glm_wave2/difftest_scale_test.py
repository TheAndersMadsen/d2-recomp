#!/usr/bin/env python3
"""difftest_scale_test.py — fast machinery tests for the multi-module
differential corpus pipeline (tools/recomp/difftest/scale.py).

Covers, on authored synthetic fixtures only (no game bytes, no Unicorn,
no compilation — the full corpus run is an explicit opt-in command
documented in docs/reversing/DIFFTEST_SCALE.md):

  * prepare: whole-document P-code JSON -> JSONL conversion (one function
    per line, entry ints, ops preserved), PE freezing, meta import slots
    recomputed from a synthetic PE32 import directory (FirstThunk VAs,
    image-base relative), ordinal imports, and the leaf/ops census
    (index.py's leaf rule: no CALL/CALLIND, no out-of-body branch);
  * report: report.json aggregation into corpus categories —
    pass -> VERIFIED-IDENTICAL, pass-prefix -> VERIFIED-PREFIX,
    fail -> DIVERGED, flags -> DIVERGED-FLAGS, lift-trap ->
    UNSUPPORTED-OPS (with the trapped op names), triage notes carried
    through, per-module and total counts;
  * import_slots: slot addresses against an independently computed
    layout of the synthetic PE.

    python3 tests/glm_wave2/difftest_scale_test.py

Scratch output: build/glm2-difftest-scale/test/run-*/ (ignored; unique per
run, removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import struct
import shutil
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
sys.path.insert(0, str(ROOT / "tools/recomp"))
import scale  # noqa: E402
from pe import PEImage                                        # noqa: E402

SCRATCH_BASE = ROOT / "build/glm2-difftest-scale/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)


# ---------------------------------------------------------------------------
# synthetic PE32 (independently authored): one .text, one .rdata carrying an
# import directory for [(dll, name|ordinal), ...]; returns (bytes, iat VAs)
# ---------------------------------------------------------------------------

def build_pe(imports: list[tuple[str, str | int]],
             base: int = 0x00400000) -> tuple[bytes, list[int]]:
    groups: dict[str, list[str | int]] = {}
    for dll, ident in imports:
        groups.setdefault(dll, [])
        if ident not in groups[dll]:
            groups[dll].append(ident)
    rd = bytearray((len(groups) + 1) * 20)
    desc = {}
    iats: list[int] = []
    for dll, idents in groups.items():
        int_off, iat_off, name_off = len(rd), len(rd) + 4 * (len(idents) + 1), 0
        rd += b"\0" * (4 * (len(idents) + 1))        # OriginalFirstThunk
        iat_off = len(rd)
        rd += b"\0" * (4 * (len(idents) + 1))        # FirstThunk (the IAT)
        name_off = len(rd)
        rd += dll.encode() + b"\0"
        if len(rd) % 2:
            rd += b"\0"
        desc[dll] = (int_off, iat_off, name_off)
        base_rva = 0x2000
        for i, ident in enumerate(idents):
            if isinstance(ident, int):
                val = 0x80000000 | ident
            else:
                val = base_rva + len(rd)
                rd += b"\0\0" + ident.encode() + b"\0"
                if len(rd) % 2:
                    rd += b"\0"
            struct.pack_into("<I", rd, int_off + 4 * i, val)
            struct.pack_into("<I", rd, iat_off + 4 * i, val)
        for i in range(len(idents)):
            iats.append(base + 0x2000 + iat_off + 4 * i)
    for n, (dll, (int_off, iat_off, name_off)) in enumerate(desc.items()):
        struct.pack_into("<IIIII", rd, 20 * n,
                         0x2000 + int_off, 0, 0, 0x2000 + name_off,
                         0x2000 + iat_off)
    raw_rd = (len(rd) + 0x1FF) & ~0x1FF
    size_of_image = 0x2000 + ((len(rd) + 0xFFF) & ~0xFFF)
    f = bytearray(0x600 + raw_rd)
    f[0:2] = b"MZ"
    struct.pack_into("<I", f, 0x3C, 0x40)
    f[0x40:0x44] = b"PE\0\0"
    coff, opt = 0x44, 0x58
    struct.pack_into("<HHIIIHH", f, coff, 0x014C, 2, 0, 0, 0, 224, 0x0102)
    struct.pack_into("<H", f, opt, 0x010B)
    struct.pack_into("<I", f, opt + 16, 0x1000)
    struct.pack_into("<I", f, opt + 28, base)
    struct.pack_into("<II", f, opt + 32, 0x1000, 0x200)
    struct.pack_into("<H", f, opt + 40, 4)
    struct.pack_into("<H", f, opt + 48, 4)
    struct.pack_into("<II", f, opt + 56, size_of_image, 0x400)
    struct.pack_into("<H", f, opt + 68, 3)
    struct.pack_into("<I", f, opt + 92, 16)
    struct.pack_into("<II", f, opt + 96 + 8, 0x2000, (len(groups) + 1) * 20)
    sect = opt + 224
    for i, (name, va, vsize, raw, ptr, ch) in enumerate([
            (b".text", 0x1000, 0x1000, 0x200, 0x400, 0x60000020),
            (b".rdata", 0x2000, len(rd), raw_rd, 0x600, 0x40000040)]):
        o = sect + 40 * i
        f[o:o + len(name)] = name
        struct.pack_into("<IIIIII", f, o + 8, vsize, va, raw, ptr, 0, 0)
        struct.pack_into("<I", f, o + 36, ch)
    f[0x400] = 0xC3
    f[0x600:0x600 + len(rd)] = rd
    return bytes(f), iats


def synth_pcode() -> dict:
    """Two tiny functions: a leaf (arith + flags only) and a non-leaf
    (direct CALL out of the body)."""
    def vn(space, off, size):
        return {"space": space, "offset": off, "size": size}
    leaf_ops = [
        {"pc": 0x401000, "next": 0x401003, "seq": 0, "op": "INT_ADD",
         "inputs": [vn("register", 0, 4), vn("const", 1, 4)],
         "out": [vn("register", 0, 4)]},
        {"pc": 0x401003, "next": 0x401004, "seq": 1, "op": "RETURN",
         "inputs": [], "out": []},
    ]
    nonleaf_ops = [
        {"pc": 0x401010, "next": 0x401015, "seq": 0, "op": "CALL",
         "inputs": [vn("ram", 0x401000, 4)], "out": [vn("register", 28, 4)]},
        {"pc": 0x401015, "next": 0x401016, "seq": 1, "op": "RETURN",
         "inputs": [], "out": []},
    ]
    return {
        "binary": "SYNTH.dll", "language_id": "x86:LE:32:default",
        "compiler_spec": "windows", "image_base": 0x400000,
        "function_count": 2, "op_count": 3,
        "functions": [
            {"name": "FUN_00401000", "entry": 0x401000, "size": 4,
             "op_count": 2, "ops": leaf_ops},
            {"name": "FUN_00401010", "entry": 0x401010, "size": 6,
             "op_count": 2, "ops": nonleaf_ops},
        ],
    }


class PrepareTest(unittest.TestCase):
    def setUp(self):
        self.dir = SCRATCH_BASE / f"run-{id(self)}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def tearDown(self):
        if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
            shutil.rmtree(self.dir, ignore_errors=True)

    def test_prepare_jsonl_meta_census(self):
        pe_bytes, iats = build_pe(
            [("KERNEL32.DLL", "HeapAlloc"), ("USER32.DLL", 7)],
            base=0x400000)
        pe_path = self.dir / "SYNTH.dll"
        pe_path.write_bytes(pe_bytes)
        pj = self.dir / "synth_pcode.json"
        pj.write_text(json.dumps(synth_pcode()))
        out = self.dir / "out"
        rc = scale.main(["prepare", "--name", "synth", "--pe", str(pe_path),
                         "--pcode-json", str(pj), "--out", str(out)])
        self.assertEqual(rc, 0)
        # JSONL: one line per function, entries as ints, ops preserved
        lines = [json.loads(x) for x in
                 (out / "synth_pcode.jsonl").read_text().splitlines()]
        self.assertEqual([x["entry"] for x in lines], [0x401000, 0x401010])
        self.assertEqual(len(lines[0]["ops"]), 2)
        self.assertEqual(lines[0]["ops"][0]["op"], "INT_ADD")
        self.assertEqual(lines[1]["ops"][0]["inputs"][0]["offset"], 0x401000)
        # meta: import slots recomputed from the PE with image-base VAs
        meta = json.loads((out / "synth_meta.json").read_text())
        got = [(i["library"], i["name"], i["iat"]) for i in meta["imports"]]
        want = [("KERNEL32.DLL", "HeapAlloc", iats[0]),
                ("USER32.DLL", "Ordinal_7", iats[1])]
        self.assertEqual(got, want)
        self.assertEqual(meta["image_base"], 0x400000)
        # PE frozen byte-identical under the output dir
        self.assertEqual((out / "inputs" / "SYNTH.dll").read_bytes(), pe_bytes)
        # census: leaf rule matches index.py's (CALL disqualifies)
        prov = json.loads((out / "prepare.json").read_text())
        self.assertEqual(prov["functions"], 2)
        self.assertEqual(prov["leaves"], 1)
        self.assertEqual(prov["ops"], 4)
        self.assertEqual(prov["imports"], 2)
        # the produced JSONL is loadable by the lifter's module loader
        import pcodelift
        mod = pcodelift._load_module(str(out / "synth_pcode.jsonl"))
        self.assertEqual(sorted(mod.functions), [0x401000, 0x401010])

    def test_prepare_rejects_slot_outside_sections(self):
        pe_bytes, _ = build_pe([("A.DLL", "f")], base=0x400000)
        # corrupt the FirstThunk RVA of the single descriptor (offset 16)
        b = bytearray(pe_bytes)
        rd = 0x600
        struct.pack_into("<I", b, rd + 16, 0xEEEE000)  # FirstThunk RVA
        pe_path = self.dir / "BAD.dll"
        pe_path.write_bytes(bytes(b))
        pj = self.dir / "synth_pcode.json"
        pj.write_text(json.dumps(synth_pcode()))
        with self.assertRaises(SystemExit):
            scale.main(["prepare", "--name", "bad", "--pe", str(pe_path),
                        "--pcode-json", str(pj),
                        "--out", str(self.dir / "out2")])


class ReportTest(unittest.TestCase):
    def setUp(self):
        self.dir = SCRATCH_BASE / f"run-{id(self)}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def tearDown(self):
        if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
            shutil.rmtree(self.dir, ignore_errors=True)

    @staticmethod
    def fn(entry, verdict, **kw):
        d = {"entry": entry, "name": f"FUN_{entry:08x}", "group": "leaf",
             "size": 16, "ops": 8, "coverage": 0.5,
             "verdict": verdict, "seeds": {}}
        d.update(kw)
        return d

    def test_categories_totals_and_notes(self):
        doc = {"meta": {"inputs": {"pcode": {"sha256": "pc"}, "pe":
                                       {"sha256": "pe"}}},
               "functions": [
                   self.fn(0x401000, "pass"),
                   self.fn(0x401010, "pass-prefix"),
                   self.fn(0x401020, "fail", triage={
                       "pc": 0x401024, "mnemonic": "test",
                       "ops": {"suspect_ops": ["INT_AND", "INT_EQUAL"]}}),
                   self.fn(0x401030, "flags"),
                   self.fn(0x401040, "lift-trap",
                           lift={"static_traps": {"0x401041:INT3-swi": 1},
                                 "trapped_opcodes": {}},
                           first="swi INT3-swi @ 0x00401041"),
                   self.fn(0x401050, "lift-error", error="Boom\nline2"),
               ]}
        rp = self.dir / "report.json"
        rp.write_text(json.dumps(doc))
        md = self.dir / "corpus.md"
        rc = scale.main(["report", f"moda={rp}", "--md", str(md)])
        self.assertEqual(rc, 0)
        text = md.read_text()
        for cat in ["VERIFIED-IDENTICAL", "VERIFIED-PREFIX", "DIVERGED",
                    "DIVERGED-FLAGS", "UNSUPPORTED-OPS", "LIFT-ERROR",
                    "TOTAL"]:
            self.assertIn(cat, text)
        # one column per present category + TOTAL
        self.assertIn("| moda | 1 | 1 | 1 | 1 | 1 | 1 | 6 |", text)
        self.assertIn("| **total** | **1** | **1** | **1** | **1** | **1** "
                      "| **1** | **6** |", text)
        # DIVERGED row carries the reduced first divergence + suspect ops
        self.assertIn("first divergence @ 0x401024 (test) "
                      "[INT_AND,INT_EQUAL]", text)
        # UNSUPPORTED-OPS row names the trapped op
        self.assertIn("unsupported: 0x401041:INT3-swi", text)
        # error verdicts keep their message
        self.assertIn("Boom", text)

    def test_two_modules_sorted_with_totals(self):
        a = {"meta": {"inputs": {}}, "functions": [self.fn(0x401000, "pass")]}
        b = {"meta": {"inputs": {}}, "functions": [
            self.fn(0x10001000, "pass"), self.fn(0x10001010, "fail")]}
        pa = self.dir / "a.json"
        pa.write_text(json.dumps(a))
        pb = self.dir / "b.json"
        pb.write_text(json.dumps(b))
        md = self.dir / "corpus.md"
        rc = scale.main(["report", f"x={pa}", f"y={pb}", "--md", str(md)])
        self.assertEqual(rc, 0)
        text = md.read_text()
        self.assertIn("| x | 1 | 0 | 1 |", text)
        self.assertIn("| y | 1 | 1 | 2 |", text)
        self.assertIn("| **total** | **2** | **1** | **3** |", text)
        fn_rows = [ln for ln in text.splitlines() if "`0x" in ln]
        self.assertEqual(len(fn_rows), 3)
        self.assertIn("`0x00401000`", text)
        self.assertIn("`0x10001000`", text)


class ImportSlotsTest(unittest.TestCase):
    def test_slots_against_independent_layout(self):
        pe_bytes, iats = build_pe([("NT.DLL", "a"), ("NT.DLL", "b"),
                                   ("WS2_32.DLL", 3)], base=0x10000000)
        pe = PEImage(pe_bytes)
        self.assertEqual(pe.image_base, 0x10000000)
        slots = scale.import_slots(pe)
        self.assertEqual([s["iat"] for s in slots], iats)
        self.assertEqual([s["name"] for s in slots], ["a", "b", "Ordinal_3"])
        self.assertEqual([s["library"] for s in slots],
                         ["NT.DLL", "NT.DLL", "WS2_32.DLL"])
        # every slot is inside a mapped section and initially nonzero-backed
        for s in slots:
            self.assertTrue(any(
                sec.contains_rva(s["iat"] - pe.image_base)
                for sec in pe.sections), s)

    def test_census_leaf_rule(self):
        def op(name, tgt_space=None, tgt=0):
            ins = [{"space": tgt_space, "offset": tgt, "size": 4}] \
                if tgt_space else []
            return {"pc": 0x1000, "next": 0x1001, "seq": 0, "op": name,
                    "inputs": ins, "out": []}
        funcs = [
            {"entry": 1, "ops": [op("INT_ADD"), op("RETURN")]},   # leaf
            {"entry": 2, "ops": [op("CALL", "ram", 1)]},          # call out
            {"entry": 3, "ops": [op("CALLIND")]},                 # indirect
            # branch to a pc the body never lists: out-of-body tail jump
            {"entry": 4, "ops": [op("BRANCH", "ram", 0x9999)]},
            # branch to a listed pc: stays in the body
            {"entry": 5, "ops": [op("CBRANCH", "ram", 0x1000),
                                 op("RETURN")]},
        ]
        cen = scale.census(funcs)
        self.assertEqual(cen["leaves"], [1, 5])
        self.assertEqual(cen["ops"], 7)
        self.assertEqual(cen["functions"], 5)


if __name__ == "__main__":
    unittest.main()
