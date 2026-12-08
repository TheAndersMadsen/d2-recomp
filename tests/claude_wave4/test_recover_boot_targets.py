#!/usr/bin/env python3
"""Synthetic tests for tools/recomp/recover_boot_targets.py.

Every byte here is hand-assembled for the test (generic x86 encodings and
an invented SEH4 scope table); no game image, Ghidra export or generated
artifact is read. Run: python3 tests/claude_wave4/test_recover_boot_targets.py
"""
import contextlib
import copy
import io
import json
import sys
import tempfile
import types
import unittest
import warnings
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "recomp"))

import recover_boot_targets as R  # noqa: E402

TEXT, RDATA = 0x10000000, 0x10010000
EXEC_CHARS, DATA_CHARS = 0x60000020, 0x40000040


class Image:
    """Sparse byte image + facts builder."""

    def __init__(self):
        self.mem = {}
        self.reloc = {}
        self.functions = {}
        self.instrs = {}

    def put(self, va, data):
        for i, b in enumerate(data):
            self.mem[va + i] = b

    def dword(self, va, value, reloc=True):
        self.put(va, value.to_bytes(4, "little"))
        if reloc:
            self.reloc[va] = value

    def read(self, va, n):
        out = bytearray()
        for i in range(n):
            if va + i not in self.mem:
                return bytes(out)
            out.append(self.mem[va + i])
        return bytes(out)

    def insn(self, pc, data, owner):
        self.put(pc, data)
        self.instrs[pc] = (pc + len(data), owner)
        return pc + len(data)

    def func(self, entry, name, size, thunk=False):
        self.functions[entry] = (name, size, thunk)

    def facts(self, jumptables=None):
        secs = [(TEXT, TEXT + 0x10000, EXEC_CHARS, ".text"),
                (RDATA, RDATA + 0x1000, DATA_CHARS, ".rdata")]
        return R.Facts(secs, self.read, self.reloc, self.functions, self.instrs,
                       jumptables)


def le(v):
    return (v & 0xFFFFFFFF).to_bytes(4, "little")


def switch_function(img, entry, table, case_count=2):
    """f: cmp; ja; jmp [eax*4+table]; cases...; ret; int3 pad; table."""
    pc = img.insn(entry, b"\x83\xf8\x01", entry)                 # cmp eax,1
    pc = img.insn(pc, b"\x77\x10", entry)                        # ja +0x10
    jmp_pc = pc
    pc = img.insn(pc, b"\xff\x24\x85" + le(table), entry)        # jmp [eax*4+T]
    img.reloc[jmp_pc + 3] = table
    cases = []
    for _ in range(case_count):
        cases.append(pc)
        pc = img.insn(pc, b"\x33\xc0", entry)                    # xor eax,eax
        pc = img.insn(pc, b"\xc3", entry)                        # ret
    img.put(pc, b"\xcc" * (table - pc))
    img.func(entry, "sw", pc - entry)
    for i, c in enumerate(cases):
        img.dword(table + 4 * i, c)
    return jmp_pc + 3, cases


class OperandRoles(unittest.TestCase):
    def setUp(self):
        self.img = Image()

    def role(self, data, slot_off):
        self.img.insn(TEXT, data, TEXT)
        return R.operand_role(self.img.facts(), TEXT, TEXT + slot_off)

    def test_push_imm32(self):
        self.assertEqual(self.role(b"\x68" + le(TEXT + 0x40), 1), "push_imm32")

    def test_mov_reg_imm32(self):
        self.assertEqual(self.role(b"\xb9" + le(TEXT + 0x40), 1), "mov_reg_imm32")

    def test_jump_table_sib(self):
        self.assertEqual(self.role(b"\xff\x24\x8d" + le(TEXT + 0x40), 3),
                         "jump_table_base")

    def test_jump_table_needs_scale4(self):
        # jmp [ecx*2+disp32] is not a dword jump table
        self.assertEqual(self.role(b"\xff\x24\x4d" + le(TEXT + 0x40), 3), "other")

    def test_byte_index_disp32(self):
        self.assertEqual(self.role(b"\x0f\xb6\x90" + le(TEXT + 0x40), 3),
                         "byte_index_table")

    def test_byte_index_sib(self):
        self.assertEqual(self.role(b"\x0f\xb6\x14\x05" + le(TEXT + 0x40), 4),
                         "byte_index_table")

    def test_unknown_stays_other(self):
        self.assertEqual(self.role(b"\x8d\x05" + le(TEXT + 0x40), 2), "other")


class Classification(unittest.TestCase):
    def test_inline_switch_table(self):
        img = Image()
        slot, cases = switch_function(img, TEXT, TEXT + 0x20)
        rec = R.classify_target(img.facts({slot - 3: (True, 2)}), TEXT + 0x20,
                                [slot], {TEXT: "s"})
        self.assertEqual(rec["class"], "inline_switch_table")
        self.assertEqual(rec["evidence"][0]["branchind_targets"], 2)
        self.assertTrue(rec["first_case_in_owner"])
        self.assertEqual(rec["first_case"], R.hx(cases[0]))
        self.assertFalse(rec["needs_body"])     # data, even when startup-reached
        self.assertEqual(rec["startup_stages"], ["s"])

    def test_seh4_filter_and_handler(self):
        img = Image()
        table = RDATA + 0x100
        entry = TEXT
        pc = img.insn(entry, b"\x6a\x10", entry)                 # push 10h
        push = pc
        pc = img.insn(pc, b"\x68" + le(table), entry)            # push table
        img.reloc[push + 1] = table
        img.insn(pc, b"\xc3", entry)
        img.func(entry, "guarded", 8)
        img.dword(table, 0xFFFFFFFE, reloc=False)                # GS cookie off
        for off in (4, 8, 12):
            img.dword(table + off, 0, reloc=False)
        img.dword(table + 16, R.SEH4_TOP_LEVEL, reloc=False)     # record 0
        img.dword(table + 20, TEXT + 0x80)                       # filter
        img.dword(table + 24, TEXT + 0x90)                       # handler
        facts = img.facts()
        f = R.classify_target(facts, TEXT + 0x80, [table + 20], {entry: "crt"})
        h = R.classify_target(facts, TEXT + 0x90, [table + 24], {entry: "crt"})
        self.assertEqual(f["class"], "seh4_scope_entry")
        self.assertEqual(f["roles"], ["seh4_filter"])
        self.assertEqual(h["roles"], ["seh4_handler"])
        self.assertEqual(f["evidence"][0]["pushed_by"], R.hx(push))
        self.assertEqual(f["startup_stages"], ["crt"])
        self.assertFalse(f["needs_body"])

    def test_bad_enclosing_level_is_not_seh4(self):
        img = Image()
        table = RDATA + 0x100
        img.insn(TEXT, b"\x68" + le(table), TEXT)
        img.reloc[TEXT + 1] = table
        img.func(TEXT, "f", 5)
        img.dword(table + 16, 7, reloc=False)                    # level 7 at record 0
        img.dword(table + 20, TEXT + 0x80)
        rec = R.classify_target(img.facts(), TEXT + 0x80, [table + 20], {})
        self.assertEqual(rec["roles"], ["data_pointer"])

    def test_unowned_region_without_references(self):
        img = Image()
        img.insn(TEXT, b"\xc3", TEXT)
        img.func(TEXT, "f", 1)
        img.put(TEXT + 1, b"\xcc" * 15)
        # unexported code at +0x10 holding `jmp [ecx*4+T]`, T at +0x40
        img.put(TEXT + 0x10, b"\x56\xff\x24\x8d" + le(TEXT + 0x40))
        img.insn(TEXT + 0x80, b"\xc3", TEXT + 0x80)
        img.func(TEXT + 0x80, "g", 1)
        rec = R.classify_target(img.facts(), TEXT + 0x40, [TEXT + 0x14], {TEXT: "s"})
        self.assertEqual(rec["class"], "unowned_code_region")
        self.assertEqual(rec["evidence"][0]["region"], [R.hx(TEXT + 0x10), R.hx(TEXT + 0x80)])
        self.assertEqual(rec["evidence"][0]["region_refs"], [])
        self.assertFalse(rec["needs_body"])

    def test_unowned_region_called_from_startup_needs_body(self):
        img = Image()
        pc = img.insn(TEXT, b"\xe8" + le(0x10 - 5), TEXT)        # call +0x10
        img.insn(pc, b"\xc3", TEXT)
        img.func(TEXT, "caller", 6)
        img.put(TEXT + 6, b"\xcc" * 10)
        img.put(TEXT + 0x10, b"\x56\xff\x24\x8d" + le(TEXT + 0x40))
        img.insn(TEXT + 0x80, b"\xc3", TEXT + 0x80)
        img.func(TEXT + 0x80, "g", 1)
        rec = R.classify_target(img.facts(), TEXT + 0x40, [TEXT + 0x14],
                                {TEXT: "boot"})
        refs = rec["evidence"][0]["region_refs"]
        self.assertEqual([(r["kind"], r["owner"]) for r in refs], [("branch", R.hx(TEXT))])
        self.assertTrue(rec["needs_body"])
        self.assertEqual(rec["startup_stages"], ["boot"])

    def test_interior_label(self):
        img = Image()
        pc = img.insn(TEXT, b"\x90", TEXT)
        img.insn(pc, b"\xc3", TEXT)
        img.func(TEXT, "f", 2)
        img.insn(TEXT + 0x20, b"\x68" + le(pc), TEXT + 0x20)
        img.reloc[TEXT + 0x21] = pc
        img.func(TEXT + 0x20, "registrar", 5)
        rec = R.classify_target(img.facts(), pc, [TEXT + 0x21], {TEXT + 0x20: "boot"})
        self.assertEqual(rec["class"], "interior_entry")
        self.assertEqual(rec["owner"], R.hx(TEXT))
        self.assertTrue(rec["needs_body"])


class Thunks(unittest.TestCase):
    def test_prologue_then_tail_jump(self):
        img = Image()
        # mov ecx,[G]; jmp short +2 -> body
        img.put(TEXT, b"\x8b\x0d" + le(RDATA) + b"\xeb\x02")
        img.func(TEXT, "thunk_body", 8, thunk=True)
        img.func(TEXT + 10, "body", 4)
        rec = R.classify_thunk(img.facts(), TEXT, "thunk_body", 8,
                               {TEXT + 0x100}, {TEXT + 0x100: "crt"})
        self.assertEqual(rec["class"], "prologue_then_tail_jump")
        self.assertEqual(rec["tail_target"], R.hx(TEXT + 10))
        self.assertTrue(rec["tail_target_exported"])
        self.assertEqual(rec["prefix_bytes"], 6)
        self.assertTrue(rec["needs_body"])
        self.assertEqual(rec["startup_stages"], ["crt"])

    def test_pure_jump_needs_no_body(self):
        img = Image()
        img.put(TEXT, b"\xe9" + le(0x20 - 5))
        img.func(TEXT, "j", 5, thunk=True)
        img.func(TEXT + 0x20, "t", 1)
        rec = R.classify_thunk(img.facts(), TEXT, "j", 5, {TEXT + 0x40}, {})
        self.assertEqual(rec["class"], "pure_jump")
        self.assertFalse(rec["needs_body"])

    def test_unknown_shape(self):
        img = Image()
        img.put(TEXT, b"\x8b\xc1\xc3")
        img.func(TEXT, "odd", 3, thunk=True)
        rec = R.classify_thunk(img.facts(), TEXT, "odd", 3, {TEXT + 9}, {})
        self.assertEqual(rec["class"], "unknown_shape")
        self.assertTrue(rec["needs_body"])


class Requests(unittest.TestCase):
    report = [
        {"target": "0x10000040", "class": "unowned_code", "needs_body": True,
         "evidence": [{"slot": "0x10000101"}]},
        {"target": "0x10000050", "class": "inline_switch_table", "needs_body": False,
         "evidence": [{"slot": "0x10000103"}]},
        {"target": "0x10000060", "class": "interior_entry", "needs_body": True,
         "evidence": [{"slot": "0x10000105"}]},
    ]
    thunks = [{"entry": "0x10000000", "needs_body": True},
              {"entry": "0x10000010", "needs_body": False}]

    def test_build_request(self):
        req = R.build_request(self.report, self.thunks)
        self.assertEqual(req["seeds"], {"0x10000040": ["0x10000101"]})
        self.assertEqual(req["unthunk"], ["0x10000000"])
        self.assertEqual(req["interior_entries_pending"], ["0x10000060"])
        R.validate_request(req)

    def test_rejects_malformed(self):
        good = R.build_request(self.report, self.thunks)
        for bad in ({}, dict(good, schema="x"), dict(good, seeds=[]),
                    dict(good, seeds={"0x10": []}), dict(good, seeds={"16": ["0x1"]}),
                    dict(good, unthunk=[True]), dict(good, unthunk=["0x1" + "0" * 9])):
            with self.assertRaises(ValueError):
                R.validate_request(bad)

    def test_facts_checks(self):
        img = Image()
        img.func(TEXT, "t", 4, thunk=True)
        img.func(TEXT + 0x10, "f", 4)
        facts = img.facts()
        req = {"schema": "d2r-boot-recovery/2", "seeds": {}, "unthunk": [R.hx(TEXT)],
               "interior_entries_pending": [], "blocked": []}
        R.validate_request(req, facts)
        with self.assertRaises(ValueError):            # not a thunk
            R.validate_request(dict(req, unthunk=[R.hx(TEXT + 0x10)]), facts)
        with self.assertRaises(ValueError):            # already an entry
            R.validate_request(dict(req, seeds={R.hx(TEXT + 0x10): ["0x1"]}), facts)
        with self.assertRaises(ValueError):            # not executable
            R.validate_request(dict(req, seeds={R.hx(RDATA): ["0x1"]}), facts)


class Generation(unittest.TestCase):
    req = {"schema": "d2r-boot-recovery/2", "seeds": {"0x20": ["0x1"]},
           "unthunk": ["0x10"], "interior_entries_pending": [], "blocked": []}
    base = {0x10: ("t", 4, True), 0x30: ("f", 4, False)}

    def test_consistent(self):
        new = {0x10: ("t", 4, False), 0x20: ("s", 4, False), 0x30: ("f", 4, False)}
        bodies = {e: {"pcs": {e}, "branches": set(), "pcodefail": 0} for e in (0x10, 0x20, 0x30)}
        self.assertEqual(R.validate_generation(self.base, new, bodies, self.req,
                                               base_bodies={0x30: bodies[0x30]}), [])

    def test_problems(self):
        new = {0x10: ("t", 4, True), 0x20: ("s", 4, True)}
        bodies = {0x20: {"pcs": {0x20}, "branches": set(), "pcodefail": 2}}
        probs = R.validate_generation(self.base, new, bodies, self.req,
                                      base_bodies={0x30: {"pcs": {0x30}, "branches": set(),
                                                          "pcodefail": 0}})
        text = "\n".join(probs)
        self.assertIn("lost function 0x00000030", text)
        self.assertIn("seed 0x20 became a thunk", text)
        self.assertIn("unthunk 0x10 is still a thunk", text)
        self.assertIn("PCODEFAIL", text)


class PostScript(unittest.TestCase):
    def test_refuses_tracked_destination_and_renders(self):
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as d:
            req = Path(d) / "req.json"
            req.write_text(json.dumps({"schema": "d2r-boot-recovery/2", "seeds": {},
                                       "unthunk": ["0x10"],
                                       "interior_entries_pending": [], "blocked": []}))
            base = Path(d) / "base.json"
            base.write_text(json.dumps({"0x20": ["0x30"]}))
            out = Path(d) / "ps.py"
            self.assertEqual(R.main(["postscript", "--request", str(req),
                                     "--base-seeds", str(base), "-o", str(out)]), 0)
            src = out.read_text()
            compile(src, str(out), "exec")
            self.assertIn(str(base.resolve()), src)
            self.assertIn("setThunkedFunction(None)", src)
            with self.assertRaises(SystemExit):
                R.main(["postscript", "--request", str(req),
                        "-o", str(ROOT / "tools" / "x.py")])


# ---------------------------------------------------------------------------
# Round-2 controls. Everything below is authored for this file: a synthetic
# three-function program, its P-code, a minimal PE32 and fake Ghidra objects.

REQ2 = {"schema": "d2r-boot-recovery/2", "seeds": {}, "unthunk": [],
        "interior_entries_pending": [], "blocked": []}


class RequestHardening(unittest.TestCase):
    def test_needed_unowned_region_is_blocked_not_dropped(self):
        img = Image()
        pc = img.insn(TEXT, b"\xe8" + le(0x10 - 5), TEXT)        # call +0x10
        img.insn(pc, b"\xc3", TEXT)
        img.func(TEXT, "caller", 6)
        img.put(TEXT + 6, b"\xcc" * 10)
        img.put(TEXT + 0x10, b"\x56\xff\x24\x8d" + le(TEXT + 0x40))
        img.insn(TEXT + 0x80, b"\xc3", TEXT + 0x80)
        img.func(TEXT + 0x80, "g", 1)
        rec = R.classify_target(img.facts(), TEXT + 0x40, [TEXT + 0x14], {TEXT: "boot"})
        self.assertTrue(rec["needs_body"])
        req = R.build_request([rec], [])
        self.assertEqual(req["seeds"], {})                 # never seed the table
        self.assertEqual([(b["target"], b["class"]) for b in req["blocked"]],
                         [(R.hx(TEXT + 0x40), "unowned_code_region")])
        self.assertIn("never the table address", req["blocked"][0]["reason"])
        R.validate_request(req)

    def test_every_needs_body_record_is_accounted_for(self):
        report = [
            {"target": "0x10000040", "class": "unowned_code", "needs_body": True,
             "evidence": []},
            {"target": "0x10000050", "class": "authored_new_class", "needs_body": True,
             "evidence": [{"slot": "0x10000103"}]},
        ]
        req = R.build_request(report, [])
        self.assertEqual(req["seeds"], {})
        self.assertEqual({b["target"]: b["reason"] for b in req["blocked"]},
                         {"0x10000040": "no evidence slot",
                          "0x10000050": "no recovery rule for this class"})

    def test_build_rejects_duplicates_and_conflicts(self):
        r = {"target": "0x10000040", "class": "unowned_code", "needs_body": True,
             "evidence": [{"slot": "0x10000101"}]}
        with self.assertRaises(ValueError):
            R.build_request([r, dict(r, target="0x10000040")], [])
        with self.assertRaises(ValueError):                # same VA, other spelling
            R.build_request([r], [{"entry": "0X10000040", "needs_body": True}])
        with self.assertRaises(ValueError):
            R.build_request([dict(r, needs_body="yes")], [])

    def test_schema_canonical_and_conflicts(self):
        good = dict(REQ2, seeds={"0X1A": ["0x0000000000002", "0x1"]}, unthunk=["0x10"])
        canon = R.validate_request(good)
        self.assertEqual(canon["seeds"], {"0x0000001a": ["0x00000001", "0x00000002"]})
        self.assertEqual(canon["unthunk"], ["0x00000010"])
        bad = [
            dict(REQ2, schema="d2r-boot-recovery/1"),
            {k: v for k, v in REQ2.items() if k != "blocked"},
            dict(REQ2, extra=[]),
            dict(REQ2, unthunk=[0x10]),                    # int: script needs text
            dict(REQ2, seeds={"0x20": [0x1]}),
            dict(REQ2, unthunk=["0x10", "0x00000010"]),
            dict(REQ2, seeds={"0x20": ["0x1"]}, unthunk=["0x20"]),
            dict(REQ2, seeds={"0x20": ["0x1"]}, interior_entries_pending=["0x020"]),
            dict(REQ2, seeds={"0x20": ["0x1", "0x01"]}),
            dict(REQ2, blocked=[{"target": "0x10", "class": "c"}]),
            dict(REQ2, blocked=[{"target": "0x10", "class": "c", "reason": ""}]),
            dict(REQ2, unthunk=["0x10"],
                 blocked=[{"target": "0x10", "class": "c", "reason": "r"}]),
        ]
        for b in bad:
            with self.subTest(b=b), self.assertRaises(ValueError):
                R.validate_request(b)

    def test_evidence_must_be_matching_relocation(self):
        img = Image()
        img.insn(TEXT, b"\x8b\xc1", TEXT)                    # mov eax,ecx
        img.insn(TEXT + 2, b"\xc3", TEXT)                     # ret
        img.func(TEXT, "f", 3)
        img.put(TEXT + 0x20, b"\xc3")                         # unexported ret
        img.dword(RDATA, TEXT + 0x20)                      # relocated, holds the seed
        img.dword(RDATA + 4, TEXT + 0x20, reloc=False)     # same bytes, no relocation
        img.dword(RDATA + 8, TEXT + 0x30)                  # relocated, other target
        img.dword(RDATA + 16, TEXT + 0x40)                 # relocated, unbacked target
        img.dword(RDATA + 20, TEXT + 1)                    # relocated, mid-instruction
        facts = img.facts()
        R.validate_request(dict(REQ2, seeds={R.hx(TEXT + 0x20): [R.hx(RDATA)]}), facts)
        for slot in (RDATA + 4, RDATA + 8, RDATA + 12):
            with self.subTest(slot=hex(slot)), self.assertRaises(ValueError):
                R.validate_request(dict(REQ2, seeds={R.hx(TEXT + 0x20): [R.hx(slot)]}),
                                   facts)
        for target, slot, why in ((TEXT + 0x40, RDATA + 16, "file-backed"),
                                  (TEXT + 1, RDATA + 20, "interior entry")):
            with self.subTest(why), self.assertRaisesRegex(ValueError, why):
                R.validate_request(dict(REQ2, seeds={R.hx(target): [R.hx(slot)]}), facts)


# --- synthetic program -------------------------------------------------------
BASE = 0x00400000
T_ENTRY, F_ENTRY, S_ENTRY, G_ENTRY = 0x401000, 0x401010, 0x401020, 0x401030
EVIDENCE, GLOBAL = 0x402000, 0x402010


def vn(space, offset, size=4):
    return (space, offset, size)


# pc -> (length, bytes, [(mnemonic, [inputs], output or None)])
INSTRS = {
    0x401000: (5, b"\xa1" + le(GLOBAL),
               [("LOAD", [vn("const", 0), vn("ram", GLOBAL)], vn("register", 0))]),
    0x401005: (2, b"\xeb\x09", [("BRANCH", [vn("ram", F_ENTRY, 1)], None)]),
    0x401010: (1, b"\xc3", [("RETURN", [vn("register", 0)], None)]),
    0x401020: (2, b"\x31\xc0", [("INT_XOR", [vn("register", 0), vn("register", 0)],
                                 vn("register", 0))]),
    0x401022: (1, b"\xc3", [("RETURN", [vn("register", 0)], None)]),
    0x401030: (5, b"\xe8" + le(T_ENTRY - 0x401035),
               [("CALL", [vn("ram", T_ENTRY, 1)], None)]),
    0x401035: (1, b"\xc3", [("RETURN", [vn("register", 0)], None)]),
}
# entry -> (name, [(lo, hi)], is_thunk)
FUNCS = {
    T_ENTRY: ("thunk_FUN_00401010", [(0x401000, 0x401007)], True),
    F_ENTRY: ("FUN_00401010", [(0x401010, 0x401011)], False),
    G_ENTRY: ("FUN_00401030", [(0x401030, 0x401036)], False),
}
CREATABLE = {S_ENTRY: [(0x401020, 0x401023)]}


def authored_pe():
    """Minimal PE32: .text (code above), .data (relocated evidence dword),
    .reloc (one HIGHLOW entry at EVIDENCE)."""
    pe = bytearray(0xA00)
    pe[:2] = b"MZ"
    pe[0x3C:0x40] = le(0x80)
    pe[0x80:0x84] = b"PE\0\0"
    coff = 0x84
    pe[coff:coff + 20] = (0x14C).to_bytes(2, "little") + (3).to_bytes(2, "little") \
        + bytes(12) + (224).to_bytes(2, "little") + (0x102).to_bytes(2, "little")
    opt = coff + 20
    pe[opt:opt + 2] = (0x10B).to_bytes(2, "little")
    for off, v in ((16, 0x1000), (28, BASE), (32, 0x1000), (36, 0x200),
                   (56, 0x4000), (60, 0x400), (92, 16)):
        pe[opt + off:opt + off + 4] = le(v)
    pe[opt + 96 + 5 * 8:opt + 96 + 5 * 8 + 8] = le(0x3000) + le(12)
    for i, (name, rva, raw, chars) in enumerate(((b".text", 0x1000, 0x400, 0x60000020),
                                                 (b".data", 0x2000, 0x600, 0xC0000040),
                                                 (b".reloc", 0x3000, 0x800, 0x42000040))):
        s = opt + 224 + 40 * i
        pe[s:s + 8] = name.ljust(8, b"\0")
        pe[s + 8:s + 24] = le(0x200) + le(rva) + le(0x200) + le(raw)
        pe[s + 36:s + 40] = le(chars)
    for pc, (_n, data, _ops) in INSTRS.items():
        off = 0x400 + pc - (BASE + 0x1000)
        pe[off:off + len(data)] = data
    pe[0x600:0x604] = le(S_ENTRY)
    pe[0x800:0x80C] = le(0x2000) + le(12) + (0x3000).to_bytes(2, "little") + bytes(2)
    return bytes(pe)


class FakeSpace:
    def __init__(self, name):
        self.name = name

    def getName(self):
        return self.name


class FakeAddr:
    def __init__(self, offset, space="ram"):
        self.offset, self.space = offset, space

    def getOffset(self):
        return self.offset

    def getAddressSpace(self):
        return FakeSpace(self.space)

    def isMemoryAddress(self):
        return self.space == "ram"

    def __eq__(self, other):
        return isinstance(other, FakeAddr) and (self.offset, self.space) == \
            (other.offset, other.space)

    def __hash__(self):
        return hash((self.offset, self.space))


class FakeFactory:
    def getDefaultAddressSpace(self):
        return self

    def getAddress(self, offset):
        if not 0 <= offset < 1 << 32:
            raise ValueError("address out of space")
        return FakeAddr(offset)


class FakeVarnode:
    def __init__(self, t):
        self.space, self.offset, self.size = t

    def getAddress(self):
        return FakeAddr(self.offset, self.space)

    def getSize(self):
        return self.size


class FakeOp:
    def __init__(self, mnem, inputs, out):
        self.mnem = mnem
        self.inputs = [FakeVarnode(v) for v in inputs]
        self.out = FakeVarnode(out) if out else None

    def getMnemonic(self):
        return self.mnem

    def getNumInputs(self):
        return len(self.inputs)

    def getInput(self, i):
        return self.inputs[i]

    def getOutput(self):
        return self.out


class FakeInstr:
    def __init__(self, pc):
        self.pc = pc
        self.length, _data, self.ops = INSTRS[pc]

    def getAddress(self):
        return FakeAddr(self.pc)

    def getLength(self):
        return self.length

    def getPcode(self):
        return [FakeOp(*o) for o in self.ops]


class FakeBody:
    def __init__(self, ranges):
        self.ranges = list(ranges)

    def getNumAddresses(self):
        return sum(hi - lo for lo, hi in self.ranges)

    def getMinAddress(self):
        return FakeAddr(min(lo for lo, _ in self.ranges))

    def getMaxAddress(self):
        return FakeAddr(max(hi for _, hi in self.ranges) - 1)

    def __str__(self):
        return str([[hex(lo), hex(hi - 1)] for lo, hi in self.ranges])


class FakeFunction:
    def __init__(self, prog, entry, name, ranges, thunk):
        self.prog, self.entry, self.name = prog, entry, name
        self.ranges, self.thunk = list(ranges), thunk

    def getName(self):
        return self.name

    def getEntryPoint(self):
        return FakeAddr(self.entry)

    def getBody(self):
        return FakeBody(self.ranges)

    def getCallingConventionName(self):
        return "__cdecl"

    def getParameterCount(self):
        return 0

    def isThunk(self):
        return self.thunk

    def setThunkedFunction(self, target):
        assert target is None and self.prog.tx_open
        if not self.prog.keep_thunk:
            self.thunk = False
            self.name = "FUN_%08x" % self.entry


class FakeFunctionManager:
    def __init__(self, prog):
        self.prog = prog

    def getFunctions(self, forward):
        return [self.prog.funcs[e] for e in sorted(self.prog.funcs)]

    def getFunctionAt(self, addr):
        return self.prog.funcs.get(addr.getOffset())

    def getFunctionCount(self):
        return len(self.prog.funcs)


class FakeBlock:
    def __init__(self, name, lo, hi, execute, write):
        self.name, self.lo, self.hi = name, lo, hi
        self.execute, self.write = execute, write

    def getName(self):
        return self.name

    def getStart(self):
        return FakeAddr(self.lo)

    def getEnd(self):
        return FakeAddr(self.hi - 1)

    def isInitialized(self):
        return True

    def isExecute(self):
        return self.execute

    def isWrite(self):
        return self.write


class FakeMemory:
    def __init__(self, prog):
        self.prog = prog
        self.blocks = [FakeBlock(".text", 0x401000, 0x401200, True, False),
                       FakeBlock(".data", 0x402000, 0x402200, False, True)]

    def getBlocks(self):
        return list(self.blocks)

    def getBlock(self, addr):
        return next((b for b in self.blocks if b.lo <= addr.getOffset() < b.hi), None)

    def contains(self, addr):
        return self.getBlock(addr) is not None

    def getInt(self, addr):
        raw = bytes(self.prog.mem.get(addr.getOffset() + i, 0) for i in range(4))
        return int.from_bytes(raw, "little", signed=True)


class FakeListing:
    def __init__(self, prog):
        self.prog = prog

    def getInstructions(self, body, forward):
        return [FakeInstr(pc) for pc in sorted(INSTRS)
                if any(lo <= pc < hi for lo, hi in body.ranges)]

    def getInstructionAt(self, addr):
        return FakeInstr(addr.getOffset()) if addr.getOffset() in INSTRS else None

    def getDefinedData(self, forward):
        return []


class FakeEmpty:
    def getAllSymbols(self, forward):
        return []

    def getExternalLibraryNames(self):
        return []

    def getReferencesFrom(self, addr):
        return []

    def getReferencesTo(self, addr):
        return []


class FakeNamed:
    def __init__(self, text):
        self.text = text

    def getName(self):
        return self.text

    def getCompilerSpecID(self):
        return self.text

    def __str__(self):
        return self.text


class FakeProgram:
    """Just enough of Program for seed_functions.py, the two tracked
    exporters and the rendered post-script; transactions snapshot and
    restore function state so a rollback is observable."""

    def __init__(self):
        self.funcs = {e: FakeFunction(self, e, n, r, t) for e, (n, r, t) in FUNCS.items()}
        self.mem = {}
        for pc, (_n, data, _ops) in INSTRS.items():
            for i, b in enumerate(data):
                self.mem[pc + i] = b
        for i, b in enumerate(le(S_ENTRY)):
            self.mem[EVIDENCE + i] = b
        self.keep_thunk = False
        self.creatable = dict(CREATABLE)
        self.tx_open = False
        self.tx_log = []
        self.mutations = 0

    def snapshot(self):
        return {e: (f.name, list(f.ranges), f.thunk) for e, f in self.funcs.items()}

    def startTransaction(self, name):
        assert not self.tx_open
        self.tx_open = True
        self.saved = self.snapshot()
        self.tx_log.append(("start", name))
        return 7

    def endTransaction(self, tx, commit):
        assert self.tx_open and tx == 7
        self.tx_open = False
        self.tx_log.append(("end", commit))
        if not commit:
            self.funcs = {e: FakeFunction(self, e, n, r, t)
                          for e, (n, r, t) in self.saved.items()}

    def getAddressFactory(self):
        return FakeFactory()

    def getFunctionManager(self):
        return FakeFunctionManager(self)

    def getListing(self):
        return FakeListing(self)

    def getMemory(self):
        return FakeMemory(self)

    def getReferenceManager(self):
        return FakeEmpty()

    def getSymbolTable(self):
        return FakeEmpty()

    def getExternalManager(self):
        return FakeEmpty()

    def getImageBase(self):
        return FakeAddr(BASE)

    def getDomainFile(self):
        return FakeNamed("AUTHORED.exe")

    def getLanguageID(self):
        return FakeNamed("x86:LE:32:default")

    def getCompilerSpec(self):
        return FakeNamed("windows")

    def getRegister(self, vnode):
        return FakeNamed("EAX") if vnode.offset == 0 else None


class FakeDisassemble:
    def __init__(self, addr, restrict, follow):
        self.addr = addr

    def applyTo(self, prog, monitor):
        return True


class FakeCreateFunction:
    def __init__(self, addr):
        self.addr = addr

    def applyTo(self, prog, monitor):
        assert prog.tx_open, "mutation outside the recovery transaction"
        ranges = prog.creatable.get(self.addr.getOffset())
        if ranges is None:
            return False
        e = self.addr.getOffset()
        prog.funcs[e] = FakeFunction(prog, e, "FUN_%08x" % e, ranges, False)
        prog.mutations += 1
        return True


def fake_ghidra_modules():
    mods = {n: types.ModuleType(n) for n in ("ghidra", "ghidra.app", "ghidra.app.cmd",
                                             "ghidra.app.cmd.disassemble",
                                             "ghidra.app.cmd.function")}
    mods["ghidra.app.cmd.disassemble"].DisassembleCommand = FakeDisassemble
    mods["ghidra.app.cmd.function"].CreateFunctionCmd = FakeCreateFunction
    return mods


def quiet(fn, *args):
    """Run tracked exporter code: hide its console report and the summary
    file handle export_pcode_jsonl.py leaves to the garbage collector."""
    with contextlib.redirect_stdout(io.StringIO()), warnings.catch_warnings():
        warnings.simplefilter("ignore", ResourceWarning)
        return fn(*args)


def tracked_seed_module():
    seed = ROOT / "tools" / "ghidra" / "seed_functions.py"
    g = {"__name__": "d2r_seed_functions_test", "__file__": str(seed)}
    exec(compile(seed.read_text(), str(seed), "exec"), g)
    return g


def export_base(prog, d):
    """The canonical analogue: tracked exporters over the unmodified program."""
    g = tracked_seed_module()
    tools = ROOT / "tools" / "ghidra"
    meta, pcode, summary = d / "base_meta.json", d / "base_pcode.jsonl", d / "base_summary.txt"
    quiet(g["run_export"], tools / "export_meta.py", [meta], prog, None)
    quiet(g["run_export"], tools / "export_pcode_jsonl.py", [pcode, summary], prog, None)
    return meta, pcode


class RenderedPostScript(unittest.TestCase):
    """Executes the rendered script with fake Ghidra objects only: no
    Ghidra process, no export of any real program."""

    def setUp(self):
        (ROOT / "build").mkdir(exist_ok=True)
        self._tmp = tempfile.TemporaryDirectory(dir=ROOT / "build")
        self.d = Path(self._tmp.name)
        self.mods = mock.patch.dict(sys.modules, fake_ghidra_modules())
        self.mods.start()
        self.exe = self.d / "authored.exe"
        self.exe.write_bytes(authored_pe())
        self.base_meta, self.base_pcode = export_base(FakeProgram(), self.d)
        self.base_seeds = self.d / "base_seeds.json"
        self.base_seeds.write_text(json.dumps({"0x401010": ["0x402000"]}))
        self.req = dict(REQ2, seeds={R.hx(S_ENTRY): [R.hx(EVIDENCE)]},
                        unthunk=[R.hx(T_ENTRY)])
        self.req_path = self.d / "request.json"
        self.req_path.write_text(json.dumps(self.req))
        self.gen = self.d / "gen"

    def tearDown(self):
        self.mods.stop()
        self._tmp.cleanup()

    def render(self, name="ps.py", req=None):
        req_path = self.req_path
        if req is not None:
            req_path = self.d / (name + ".request.json")
            req_path.write_text(json.dumps(req))
        out = self.d / name
        with contextlib.redirect_stdout(io.StringIO()):
            rc = R.main(["postscript", "--request", str(req_path), "--meta",
                         str(self.base_meta), "--exe", str(self.exe),
                         "--base-seeds", str(self.base_seeds), "-o", str(out)])
        self.assertEqual(rc, 0)
        return out.read_text()

    def outputs(self):
        return [self.gen / n for n in ("meta.json", "pcode.jsonl", "summary.txt")]

    def run_script(self, src, prog, analyze=lambda p: None):
        ns = {"__name__": "__main__", "currentProgram": prog, "monitor": None,
              "analyzeChanges": analyze,
              "getScriptArgs": lambda: [str(p) for p in self.outputs()]}
        quiet(exec, compile(src, "recover_and_export.py", "exec"), ns)

    def validate_cli(self, extra=()):
        meta, pcode, _ = self.outputs()
        with contextlib.redirect_stdout(io.StringIO()) as out:
            rc = R.main(["validate", "--base-meta", str(self.base_meta), "--base-pcode",
                         str(self.base_pcode), "--meta", str(meta), "--pcode", str(pcode),
                         "--request", str(self.req_path), *extra])
        return rc, out.getvalue()

    def assert_untouched(self, prog):
        self.assertFalse(self.gen.exists() and any(self.gen.iterdir()),
                         sorted(p.name for p in self.gen.iterdir()) if self.gen.exists() else [])
        self.assertEqual(prog.snapshot(), FakeProgram().snapshot())
        self.assertFalse(prog.tx_open)

    def test_positive_generation_validates(self):
        prog = FakeProgram()
        self.run_script(self.render(), prog)
        self.assertEqual(prog.tx_log, [("start", "d2r boot-target recovery"), ("end", True)])
        self.assertTrue(all(p.is_file() for p in self.outputs()))
        seeds = json.loads((self.gen / "recovery_seeds.json").read_text())
        self.assertEqual(seeds, {"0x00401010": ["0x00402000"], "0x00401020": ["0x00402000"]})
        rc, out = self.validate_cli(["--exe", str(self.exe)])
        self.assertEqual(rc, 0, out)
        self.assertIn("0 problems", out)
        self.assertIn("0x00401000: exported 2 instructions, ram branch/call targets "
                      "['0x00401010']", out)

    def test_failures_roll_back_and_leave_no_outputs(self):
        def keep(p):
            p.keep_thunk = True

        def no_seed(p):
            p.creatable = {}

        def grow(p):
            p.creatable = dict(CREATABLE)
        cases = {
            "ghidra keeps thunk status": (keep, None),
            "seed creation fails": (no_seed, None),
            "analysis raises": (None, lambda p: 1 / 0),
            "analysis changes the un-thunked body":
                (None, lambda p: p.funcs[T_ENTRY].ranges.append((0x401007, 0x401008))),
            "analysis re-thunks": (None, lambda p: setattr(p.funcs[T_ENTRY], "thunk", True)),
        }
        src = self.render()
        for label, (prep, analyze) in cases.items():
            with self.subTest(label):
                prog = FakeProgram()
                if prep:
                    prep(prog)
                with self.assertRaises((ValueError, ZeroDivisionError)):
                    self.run_script(src, prog, analyze or (lambda p: None))
                self.assertEqual(prog.tx_log[-1], ("end", False))
                prog.keep_thunk = False
                self.assert_untouched(prog)

    def test_export_failure_removes_seed_file(self):
        src = self.render()
        prog = FakeProgram()
        broken = mock.patch.object(FakeListing, "getInstructions",
                                   side_effect=RuntimeError("authored export failure"))
        with broken, self.assertRaises(RuntimeError):
            self.run_script(src, prog)
        self.assertEqual(prog.tx_log[-1], ("end", True))
        self.assertEqual(sorted(p.name for p in self.gen.iterdir()), [])

    def test_preflight_refuses_before_any_mutation(self):
        src = self.render()

        def existing_output():
            self.gen.mkdir()
            (self.gen / "summary.txt").write_text("sentinel\n")
        cases = {
            "existing output": (existing_output, lambda s: s),
            "existing seed file": (lambda: (self.gen.mkdir(), (self.gen / "recovery_seeds.json")
                                            .write_text("{}\n")), lambda s: s),
            "base seeds changed": (lambda: self.base_seeds.write_text("{}"), lambda s: s),
            "embedded request edited":
                (None, lambda s: s.replace(R.hx(EVIDENCE), R.hx(EVIDENCE + 4), 1)),
        }
        for label, (prep, edit) in cases.items():
            with self.subTest(label):
                if self.gen.exists():
                    for p in self.gen.iterdir():
                        p.unlink()
                    self.gen.rmdir()
                self.base_seeds.write_text(json.dumps({"0x401010": ["0x402000"]}))
                if prep:
                    prep()
                prog = FakeProgram()
                with self.assertRaises(ValueError):
                    self.run_script(edit(src), prog)
                self.assertEqual(prog.tx_log, [])
                self.assertEqual(prog.snapshot(), FakeProgram().snapshot())
                kept = {"existing output": ("summary.txt", "sentinel\n"),
                        "existing seed file": ("recovery_seeds.json", "{}\n")}.get(label)
                if kept:
                    self.assertEqual((self.gen / kept[0]).read_text(), kept[1])
                    self.assertEqual([p.name for p in self.gen.iterdir()], [kept[0]])

    def test_preflight_checks_program_facts(self):
        src = self.render()
        cases = {
            "unthunk target is not a thunk":
                lambda p: setattr(p.funcs[T_ENTRY], "thunk", False),
            "seed already a function":
                lambda p: p.funcs.__setitem__(S_ENTRY, FakeFunction(p, S_ENTRY, "x",
                                                                    CREATABLE[S_ENTRY], False)),
            "evidence bytes differ": lambda p: p.mem.__setitem__(EVIDENCE, 0),
            "outside executable memory": None,
        }
        for label, prep in cases.items():
            with self.subTest(label):
                prog = FakeProgram()
                patch = contextlib.nullcontext()
                if prep is None:
                    patch = mock.patch.object(FakeBlock, "isExecute", return_value=False)
                else:
                    prep(prog)
                with patch, self.assertRaises(ValueError):
                    self.run_script(src, prog)
                self.assertEqual(prog.tx_log, [])
                self.assertFalse(self.gen.exists())

    def test_cli_refusals(self):
        out = self.d / "once.py"
        ok = ["postscript", "--request", str(self.req_path), "--meta", str(self.base_meta),
              "--exe", str(self.exe), "-o", str(out)]
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(R.main(ok), 0)
        first = out.read_text()
        with self.assertRaises(SystemExit):                     # never overwrite
            R.main(ok)
        self.assertEqual(out.read_text(), first)
        cases = {
            "seeds without PE facts": (self.req, ["--meta", None]),
            "pending work": (dict(self.req, interior_entries_pending=["0x401025"]), []),
            "blocked work": (dict(self.req, blocked=[{"target": "0x401040", "class": "c",
                                                      "reason": "r"}]), []),
            "empty request": (REQ2, []),
            "evidence slot not relocated":
                (dict(self.req, seeds={R.hx(S_ENTRY): [R.hx(EVIDENCE + 4)]}), []),
            "integer unthunk": (dict(self.req, unthunk=[T_ENTRY]), []),
            "unthunk of a non-thunk": (dict(self.req, unthunk=[R.hx(F_ENTRY)]), []),
        }
        for i, (label, (req, drop)) in enumerate(cases.items()):
            with self.subTest(label):
                p = self.d / f"bad{i}.json"
                p.write_text(json.dumps(req))
                argv = ["postscript", "--request", str(p), "--meta", str(self.base_meta),
                        "--exe", str(self.exe), "-o", str(self.d / f"bad{i}.py")]
                if drop:
                    argv = argv[:3] + argv[7:]
                with self.assertRaises((SystemExit, ValueError)):
                    R.main(argv)
                self.assertFalse((self.d / f"bad{i}.py").exists())


class ExportGate(unittest.TestCase):
    """validate_export over authored documents: one complete positive
    control and one negative per conservation rule."""

    def setUp(self):
        self.mods = mock.patch.dict(sys.modules, fake_ghidra_modules())
        self.mods.start()
        (ROOT / "build").mkdir(exist_ok=True)
        self._tmp = tempfile.TemporaryDirectory(dir=ROOT / "build")
        d = Path(self._tmp.name)
        base_meta, base_pcode = export_base(FakeProgram(), d)
        prog = FakeProgram()
        prog.tx_open = True
        prog.funcs[T_ENTRY].setThunkedFunction(None)
        FakeCreateFunction(FakeAddr(S_ENTRY)).applyTo(prog, None)
        new = d / "new"
        new.mkdir()
        new_meta, new_pcode = export_base(prog, new)
        self.base_meta = json.loads(base_meta.read_text())
        self.new_meta = json.loads(new_meta.read_text())
        self.base_lines = base_pcode.read_text().splitlines()
        self.new_recs = [json.loads(x) for x in new_pcode.read_text().splitlines()]
        self.req = R.validate_request(dict(REQ2, seeds={R.hx(S_ENTRY): [R.hx(EVIDENCE)]},
                                           unthunk=[R.hx(T_ENTRY)]))

    def tearDown(self):
        self.mods.stop()
        self._tmp.cleanup()

    def check(self, meta=None, recs=None, req=None, base_lines=None):
        lines = [json.dumps(r) for r in (self.new_recs if recs is None else recs)]
        return R.validate_export(self.base_meta, self.base_lines if base_lines is None
                                 else base_lines, self.new_meta if meta is None else meta,
                                 lines, self.req if req is None else req)[0]

    def rec(self, recs, entry):
        return next(r for r in recs if r["entry"] == entry)

    def test_positive_control(self):
        self.assertEqual(self.check(), [])
        self.assertEqual(sorted(r["entry"] for r in self.new_recs),
                         [T_ENTRY, F_ENTRY, S_ENTRY, G_ENTRY])

    def expect(self, cases, **kw):
        """cases: {label: (edit, expected problem substring)}; kw names the
        document each edit receives (meta or recs)."""
        (key, doc), = kw.items()
        for label, (edit, needle) in cases.items():
            with self.subTest(label):
                d = copy.deepcopy(doc)
                edit(d)
                problems = self.check(**{key: d})
                self.assertTrue(any(needle in p for p in problems), (needle, problems))

    def test_metadata_changes_fail(self):
        def func(m, e):
            return next(f for f in m["functions"] if f["entry"] == e)
        changed = "function 0x00401010 metadata changed"
        self.expect({
            "name": (lambda m: func(m, F_ENTRY).update(name="renamed"), changed),
            "size": (lambda m: func(m, F_ENTRY).update(size=99), changed),
            "thunkness": (lambda m: func(m, G_ENTRY).update(is_thunk=True),
                          "function 0x00401030 metadata changed"),
            "calling convention": (lambda m: func(m, F_ENTRY).update(
                calling_convention="__stdcall"), changed),
            "parameters": (lambda m: func(m, F_ENTRY).update(parameter_count=3), changed),
            "unthunk size": (lambda m: func(m, T_ENTRY).update(size=8),
                             "unthunk 0x00401000 size changed 7 -> 8"),
            "image base": (lambda m: m.update(image_base=0x500000), "field image_base"),
            "language": (lambda m: m.update(language_id="authored"), "field language_id"),
            "compiler": (lambda m: m.update(compiler_spec="authored"), "field compiler_spec"),
            "binary": (lambda m: m.update(binary="OTHER.exe"), "field binary"),
            "sections": (lambda m: m.update(sections=[]), "field sections"),
            "imports": (lambda m: m.update(imports=[{"library": "A", "name": "B",
                                                     "address": 1, "iat": EVIDENCE}]),
                        "field imports"),
            "exports": (lambda m: m.update(exports=[{"name": "x", "address": F_ENTRY}]),
                        "field exports"),
            "strings": (lambda m: m.update(strings=[{"address": GLOBAL, "value": "abcd"}]),
                        "field strings changed"),
            "strings capped": (lambda m: m.update(strings_capped=True),
                               "field strings_capped"),
            "function_count": (lambda m: m.update(function_count=99), "function_count 99"),
            "duplicate metadata": (lambda m: m["functions"].insert(
                0, dict(func(m, T_ENTRY), is_thunk=True)), "duplicate metadata for 0x00401000"),
            "lost function": (lambda m: m["functions"].remove(func(m, G_ENTRY)),
                              "lost function 0x00401030"),
            "unapproved new function": (lambda m: m["functions"].append(
                {"name": "x", "entry": 0x401100, "size": 1, "calling_convention": "c",
                 "parameter_count": 0, "is_thunk": True}), "unapproved new function 0x00401100"),
            "extra key": (lambda m: m.update(extra=1), "metadata keys must be exactly"),
            "bad field type": (lambda m: func(m, F_ENTRY).update(is_thunk=0),
                               "function record 1 has malformed fields"),
        }, meta=self.new_meta)

    def test_body_changes_fail(self):
        def op(recs, e, i=0):
            return self.rec(recs, e)["ops"][i]
        f_changed, s = "body 0x00401010 changed", "0x00401020: "
        self.expect({
            "lost existing body": (lambda rs: rs.remove(self.rec(rs, G_ENTRY)),
                                   "lost body 0x00401030"),
            "empty seed body": (lambda rs: self.rec(rs, S_ENTRY).update(ops=[], op_count=0),
                                s + "body has no ops"),
            "seed without entry pc": (lambda rs: self.rec(rs, S_ENTRY).update(
                ops=[dict(op(rs, S_ENTRY, 1), seq=0)], op_count=1),
                "seed 0x00401020 has no exported body at its entry"),
            "RETURN becomes COPY": (lambda rs: op(rs, F_ENTRY).update(
                op="COPY", out=[{"space": "register", "offset": 0, "size": 4}]), f_changed),
            "operand changed": (lambda rs: op(rs, F_ENTRY)["inputs"][0].update(offset=8),
                                f_changed),
            "output added": (lambda rs: op(rs, F_ENTRY).update(
                out=[{"space": "register", "offset": 0, "size": 4}]), f_changed),
            "calls altered": (lambda rs: self.rec(rs, G_ENTRY).update(calls=[]),
                              "body 0x00401030 changed"),
            "jumptables altered": (lambda rs: self.rec(rs, F_ENTRY).update(
                jumptables=[{"pc": F_ENTRY, "targets": [], "resolved": False}]),
                "jumptables must have one record per BRANCHIND"),
            "PCODEFAIL": (lambda rs: op(rs, S_ENTRY, 1).update(op="PCODEFAIL", inputs=[]),
                          "0x00401020 has 1 PCODEFAIL ops"),
            "PCODEFAIL hidden by duplicate": (lambda rs: rs.insert(0, dict(
                copy.deepcopy(self.rec(rs, F_ENTRY)),
                ops=[dict(op(rs, F_ENTRY), op="PCODEFAIL", inputs=[])])),
                "0x00401010 has 1 PCODEFAIL ops"),
            "clean duplicate": (lambda rs: rs.append(copy.deepcopy(self.rec(rs, F_ENTRY))),
                                "duplicate body record for 0x00401010"),
            "orphan body": (lambda rs: rs.append(dict(copy.deepcopy(self.rec(rs, F_ENTRY)),
                                                      entry=0x401100)),
                            "unapproved new body 0x00401100"),
            "unknown mnemonic": (lambda rs: op(rs, S_ENTRY, 1).update(op="AUTHORED_OP"),
                                 "unknown mnemonic 'AUTHORED_OP'"),
            "invalid next": (lambda rs: op(rs, S_ENTRY, 1).update(next=0x401022),
                             "op 1 has invalid pc/next"),
            "invalid seq": (lambda rs: op(rs, S_ENTRY, 1).update(seq=5), "op 1 has seq 5"),
            "op_count": (lambda rs: self.rec(rs, S_ENTRY).update(op_count=9),
                         "op_count 9 != 2 ops"),
            "body/meta name": (lambda rs: self.rec(rs, S_ENTRY).update(name="other"),
                               "body 0x00401020 name/size disagree"),
            "body/meta size": (lambda rs: self.rec(rs, S_ENTRY).update(size=9),
                               "body 0x00401020 name/size disagree"),
            "seed branches into nowhere": (lambda rs: op(rs, S_ENTRY, 1).update(
                op="BRANCH", inputs=[{"space": "ram", "offset": 0x401005, "size": 1}]),
                "seed 0x00401020 transfers to 0x00401005"),
            "missing key": (lambda rs: self.rec(rs, S_ENTRY).pop("calls"),
                            "body record keys must be exactly"),
            "bad varnode": (lambda rs: op(rs, F_ENTRY)["inputs"].append({"space": "ram"}),
                            "op 0 has malformed varnodes"),
            "unsorted calls": (lambda rs: self.rec(rs, G_ENTRY).update(
                calls=[T_ENTRY, T_ENTRY]), "calls must be the sorted, unique"),
        }, recs=self.new_recs)

    def test_request_and_base_problems_fail(self):
        cases = {
            "pending": (dict(self.req, interior_entries_pending=["0x00401025"]),
                        "interior entry 0x00401025 is still pending"),
            "blocked": (dict(self.req, blocked=[{"target": "0x00401040", "class": "c",
                                                 "reason": "r"}]), "blocked 0x00401040 (c): r"),
            "unthunk of a base non-thunk": (dict(self.req, unthunk=[R.hx(F_ENTRY)]),
                                            "unthunk 0x00401010 was not a base metadata thunk"),
            "seed already in base": (dict(self.req, seeds={R.hx(G_ENTRY): [R.hx(EVIDENCE)]}),
                                     "seed 0x00401030 was already a base function"),
            "request omits the seed": (dict(self.req, seeds={}),
                                       "unapproved new function 0x00401020"),
        }
        for label, (req, needle) in cases.items():
            with self.subTest(label):
                problems = self.check(req=req)
                self.assertTrue(any(needle in p for p in problems), (needle, problems))
        bad_base = self.base_lines + ["not json"]
        self.assertTrue(any("base pcode:3: not a JSON record" in p
                            for p in self.check(base_lines=bad_base)))

    def test_cli_requires_base_pcode(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            R.main(["validate", "--base-meta", "m", "--meta", "m", "--pcode", "p",
                    "--request", "r"])

    def test_cli_malformed_inputs_are_diagnostics(self):
        d = Path(self._tmp.name)
        files = {"m.json": json.dumps(self.base_meta), "p.jsonl": "\n".join(self.base_lines),
                 "old.json": json.dumps({"schema": "d2r-boot-recovery/1", "seeds": {},
                                         "unthunk": ["0x00401000"],
                                         "interior_entries_pending": []}),
                 "list.json": "[]"}
        for name, text in files.items():
            (d / name).write_text(text)
        for req in ("old.json", "list.json", "missing.json"):
            with self.subTest(req), contextlib.redirect_stdout(io.StringIO()) as out:
                rc = R.main(["validate", "--base-meta", str(d / "m.json"), "--base-pcode",
                             str(d / "p.jsonl"), "--meta", str(d / "m.json"), "--pcode",
                             str(d / "p.jsonl"), "--request", str(d / req)])
                self.assertEqual(rc, 1)
                self.assertIn("unusable input", out.getvalue())


class Outputs(unittest.TestCase):
    def test_instrs_conflicts_fail_closed(self):
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as d:
            recs = [{"entry": 0x10, "ops": [{"pc": 0x10, "next": 0x11}], "jumptables": []},
                    {"entry": 0x20, "ops": [{"pc": 0x10, "next": 0x12}], "jumptables": []}]
            src = Path(d) / "p.jsonl"
            src.write_text("".join(json.dumps(r) + "\n" for r in recs))
            out = Path(d) / "i.json"
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(R.main(["instrs", str(src), "-o", str(out)]), 1)
            self.assertEqual(len(json.loads(out.read_text())["conflicts"]), 1)
            with open(src, "w") as fh:
                fh.write(json.dumps(recs[0]) + "\n")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(R.main(["instrs", str(src), "-o", str(out)]), 0)
            with self.assertRaises(SystemExit):
                R.main(["instrs", str(src), "-o", str(ROOT / "tools" / "x.json")])

    def test_seeds_exit_status_and_private_output(self):
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as d:
            rep, th = Path(d) / "r.json", Path(d) / "t.json"
            th.write_text(json.dumps([{"entry": "0x10", "needs_body": True}]))
            rep.write_text(json.dumps([]))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(R.main(["seeds", "--report", str(rep), "--thunks", str(th),
                                         "-o", str(Path(d) / "ok.json")]), 0)
            rep.write_text(json.dumps(Requests.report))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(R.main(["seeds", "--report", str(rep), "--thunks", str(th),
                                         "-o", str(Path(d) / "pending.json")]), 2)
            with self.assertRaises(SystemExit):
                R.main(["seeds", "--report", str(rep), "--thunks", str(th),
                        "-o", str(ROOT / "tools" / "x.json")])


if __name__ == "__main__":
    unittest.main(verbosity=1)
