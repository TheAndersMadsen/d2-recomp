#!/usr/bin/env python3
"""boot_tail_test.py — synthetic regression for tools/recomp/
recover_shared_tails.py (shared-tail / cross-body branch recovery).

Every fixture here is authored from scratch: fake addresses, fake
instruction bytes, fake function tables. No game bytes, no canonical
export. The x86 encodings used are only the few the tool decodes
(rel8/rel32 jmp/jcc/call, ret, mov [ebp-4],-2, jmp eax, call [disp32]).
"""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import copy
import contextlib
import io
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools" / "recomp"))

import recover_shared_tails as rst  # noqa: E402
import recover_boot_targets as rbt  # noqa: E402


class BytesImage:
    """Authored sparse byte provider over disjoint (va, bytes) chunks."""

    def __init__(self, chunks):
        self.chunks = [(va, data) for va, data in chunks]

    def read(self, va, n):
        out = bytearray(n)
        for base, data in self.chunks:
            for i in range(n):
                j = va + i - base
                if 0 <= j < len(data):
                    out[i] = data[j]
        return bytes(out)


def img(*chunks):
    return BytesImage(chunks)


# --------------------------------------------------------------- decode --

DECODE_IMG = img((0x1000, b"\xeb\x05" b"\xe9\x02\x10\x00\x00"
                  b"\x75\x07" b"\x0f\x84\x11\x11\x00\x00"
                  b"\xe8\x99\x99\x99\x00" b"\x90"))


class DecodeBranch(unittest.TestCase):
    def read_at(self, va, n):
        return DECODE_IMG.read(va, n)

    def test_jmp_rel8(self):
        self.assertEqual(rst.decode_branch(self.read_at, 0x1000, 0x1002),
                         ("jmp", [0x1007]))

    def test_jmp_rel32(self):
        self.assertEqual(rst.decode_branch(self.read_at, 0x1002, 0x1007),
                         ("jmp", [0x2009]))

    def test_jcc_rel8_and_rel32(self):
        self.assertEqual(rst.decode_branch(self.read_at, 0x1007, 0x1009),
                         ("jcc", [0x1010]))
        self.assertEqual(rst.decode_branch(self.read_at, 0x1009, 0x100f),
                         ("jcc", [0x2120]))

    def test_call_decodes_as_call(self):
        self.assertEqual(rst.decode_branch(self.read_at, 0x100f, 0x1014),
                         ("call", [0x99A9AD]))

    def test_non_branch_is_none(self):
        self.assertIsNone(rst.decode_branch(self.read_at, 0x1014, 0x1015))
        self.assertIsNone(rst.decode_branch(self.read_at, 0x9999, 0x999b))


# --------------------------------------------------------------- walker --

def mk_instrs(rows):
    """rows of (pc, next, owner, ret, fail) — the op signature defaults."""
    out = {}
    for pc, nxt, owner, ret, fail in rows:
        out[pc] = (nxt, owner, ret, fail, "OP")
    return out


WALK_IMG = img(
    # 0x2000 mov [ebp-4],-2 ; 0x2007 mov again ; 0x200E ret
    (0x2000, b"\xc7\x45\xfc\xfe\xff\xff\xff"
             b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xc3"),
    # 0x2200 mov ; 0x2207 jmp 0x2229 (outside every export)
    (0x2200, b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xeb\x20"),
    # 0x2300 mov ; 0x2305 jmp eax (FF E0) ; 0x2307 ret
    (0x2300, b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xff\xe0" b"\xc3"),
    # 0x2400 mov ; 0x2407 call [disp32] (FF 15) ; 0x240D ret
    (0x2400, b"\xc7\x45\xfc\xfe\xff\xff\xff"
             b"\xff\x15\x00\x10\x40\x00" b"\xc3"),
    # 0x2500 mov ; 0x2507 jmp rel32 -> 0x2000 (an entry, no row in the map)
    (0x2500, b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xe9\xf4\xfa\xff\xff"),
    # 0x4000 jmp -2 (self-loop)
    (0x4000, b"\xeb\xfe"),
    # 0x3000+: a long run of 90 90 (2-byte non-branches)
    (0x3000, b"\x90\x90" * 400),
)


class WalkClosure(unittest.TestCase):
    ENTRIES = {0x2000}

    def walk(self, start, instrs):
        return rst.walk_closure(WALK_IMG.read, instrs, self.ENTRIES, start)

    def test_plain_tail_returns(self):
        i = mk_instrs([(0x2000, 0x2007, 0x2000, 0, 0),
                       (0x2007, 0x200E, 0x2000, 0, 0),
                       (0x200E, 0x200F, 0x2000, 1, 0)])
        status, seen = self.walk(0x2007, i)
        self.assertEqual(status, "return")
        self.assertEqual(seen, [0x2007, 0x200E])

    def test_tail_through_indirect_call_returns(self):
        # FF 15 (call [disp32]) is not a terminal: the walk continues to ret.
        i = mk_instrs([(0x2400, 0x2407, 0x2400, 0, 0),
                       (0x2407, 0x240D, 0x2400, 0, 0),
                       (0x240D, 0x240E, 0x2400, 1, 0)])
        status, _ = self.walk(0x2407, i)
        self.assertEqual(status, "return")

    def test_branch_to_entry_closes(self):
        i = mk_instrs([(0x2500, 0x2507, 0x2500, 0, 0),
                       (0x2507, 0x250C, 0x2500, 0, 0)])
        status, _ = self.walk(0x2507, i)
        self.assertEqual(status, "entry")

    def test_exit_from_export_fails_closure(self):
        i = mk_instrs([(0x2200, 0x2207, 0x2200, 0, 0),
                       (0x2207, 0x2209, 0x2200, 0, 0)])
        status, _ = self.walk(0x2207, i)
        self.assertEqual(status, "exits_export")

    def test_indirect_jump_fails_closure(self):
        i = mk_instrs([(0x2300, 0x2307, 0x2300, 0, 0),
                       (0x2307, 0x2309, 0x2300, 0, 0),
                       (0x2309, 0x230A, 0x2300, 1, 0)])
        status, _ = self.walk(0x2307, i)
        self.assertEqual(status, "indirect")

    def test_pcodefail_fails_closure(self):
        i = mk_instrs([(0x2000, 0x2007, 0x2000, 0, 0),
                       (0x2007, 0x2008, 0x2000, 0, 1)])
        status, _ = self.walk(0x2007, i)
        self.assertEqual(status, "pcodefail")

    def test_self_loop_is_closed(self):
        # An in-body cycle is not a RETURN proof.
        i = mk_instrs([(0x4000, 0x4002, 0x4000, 0, 0)])
        status, _ = self.walk(0x4000, i)
        self.assertEqual(status, "cycle")

    def test_walk_budget_bounds_the_walk(self):
        rows = [(0x3000 + 2 * k, 0x3002 + 2 * k, 0x3000, 0, 0)
                for k in range(rst.MAX_WALK_INSTRS + 10)]
        status, _ = self.walk(0x3000, mk_instrs(rows))
        self.assertEqual(status, "unbounded")


# ---------------------------------------------------------------- census --

CENSUS_IMAGE = img(
    # A 0x1000: jmp rel32 -> 0x2007 (interior of B)
    (0x1000, b"\xe9\x02\x10\x00\x00"),
    # A2 0x1100: jmp rel32 -> 0x2000 (B's entry: must NOT appear)
    (0x1100, b"\xe9\xfb\x0e\x00\x00"),
    # A3 0x1200: jmp rel32 -> 0x1300 (own body's second range)
    (0x1200, b"\xe9\xfb\x00\x00\x00"),
    (0x1300, b"\xc3"),
    # B 0x2000: mov ; 0x2007 mov ; 0x200E ret  (shared tail starts 0x2007)
    (0x2000, b"\xc7\x45\xfc\xfe\xff\xff\xff"
             b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xc3"),
    # C 0x2100: one 7-byte mov (interior data at 0x2103, no boundary there)
    (0x2100, b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xc3"),
    # D 0x2200 body: 0x2207 jmp 0x2229 (outside every export)
    (0x2200, b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xeb\x20"),
    # brancher for D's tail: F 0x21C0: jcc8 -> 0x2207
    (0x21C0, b"\x75\x45"),
    # H 0x2500: mov ; 0x2507 jmp rel32 -> entry 0x2900 (no export rows)
    (0x2500, b"\xc7\x45\xfc\xfe\xff\xff\xff" b"\xe9\xf4\x03\x00\x00"),
    # J 0x2600: jmp rel32 -> 0x2507 (H's shared tail, closure via entry)
    (0x2600, b"\xe9\x02\xff\xff\xff"),
)

CENSUS_FUNCS = {
    0x1000: ("f_A", 5, False),
    0x1100: ("f_A2", 5, False),
    0x1200: ("f_A3", 0x104, False),      # multi-range body
    0x2000: ("f_B", 0xF, False),
    0x2100: ("f_C", 8, False),
    0x2200: ("f_D", 0x2a, False),
    0x21C0: ("f_F", 2, False),
    0x2500: ("f_H", 0xC, False),
    0x2600: ("f_J", 5, False),
    0x2900: ("f_E", 4, False),           # entry with no exported rows
    0x9000: ("tk", 6, True),             # a thunk entry (not an entry)
}

CENSUS_INSTRS = mk_instrs([
    (0x1000, 0x1005, 0x1000, 0, 0),
    (0x1100, 0x1105, 0x1100, 0, 0),
    (0x1200, 0x1205, 0x1200, 0, 0),
    (0x1300, 0x1301, 0x1200, 1, 0),
    (0x2000, 0x2007, 0x2000, 0, 0),
    (0x2007, 0x200E, 0x2000, 0, 0),
    (0x200E, 0x200F, 0x2000, 1, 0),
    (0x2100, 0x2107, 0x2100, 0, 0),
    (0x2107, 0x2108, 0x2100, 1, 0),
    (0x2200, 0x2207, 0x2200, 0, 0),
    (0x2207, 0x2209, 0x2200, 0, 0),
    (0x21C0, 0x21C2, 0x21C0, 0, 0),
    (0x2500, 0x2507, 0x2500, 0, 0),
    (0x2507, 0x250C, 0x2500, 0, 0),
    (0x2600, 0x2605, 0x2600, 0, 0),
])


class ScanCensus(unittest.TestCase):
    def scan(self, startup=None):
        return rst.scan_census(CENSUS_IMAGE.read, CENSUS_FUNCS,
                               CENSUS_INSTRS, startup or {})

    def rows(self, startup=None):
        return {r["target"]: r for r in self.scan(startup)}

    def test_shared_tail_detected_with_shape(self):
        rec = self.rows({0x1000: "stage_a"})["0x00002007"]
        self.assertEqual(rec["class"], "shared_tail")
        self.assertEqual(rec["closure"], "return")
        self.assertEqual(rec["owner"], "0x00002000")
        self.assertEqual(rec["owner_name"], "f_B")
        self.assertEqual(rec["branchers"], ["0x00001000"])
        self.assertIn("seh4_leave_scope", rec["shape"])
        self.assertTrue(rec["returns_in_tail"])
        self.assertTrue(rec["needs_entry"])
        self.assertEqual(rec["startup_stages"], ["stage_a"])
        self.assertEqual(rec["branches"][0]["kind"], "jmp")

    def test_branch_to_entry_not_listed(self):
        self.assertNotIn("0x00002000", self.rows())

    def test_own_body_range_not_listed(self):
        self.assertNotIn("0x00001300", self.rows())

    def test_mid_instruction_target_not_listed(self):
        self.assertNotIn("0x00002103", self.rows())

    def test_broken_closure_not_seedable_even_in_slice(self):
        rec = self.rows({0x21C0: "stage_b"})["0x00002207"]
        self.assertEqual(rec["class"], "not_seedable:exits_export")
        self.assertFalse(rec["needs_entry"])

    def test_closure_via_entry_is_seedable(self):
        rec = self.rows({0x2600: "stage_c"})["0x00002507"]
        self.assertEqual(rec["closure"], "entry")
        self.assertEqual(rec["class"], "shared_tail")
        self.assertTrue(rec["needs_entry"])
        self.assertFalse(rec["returns_in_tail"])

    def test_no_startup_stage_means_no_entry(self):
        rows = self.rows({})
        for rec in rows.values():
            self.assertFalse(rec["needs_entry"])
        # but the shared-tail class is still recorded for root to extend
        self.assertEqual(rows["0x00002007"]["class"], "shared_tail")

    def test_brancher_with_no_stage_is_reported_without_need(self):
        rec = self.rows({0x1000: "stage_a"})["0x00002507"]
        self.assertEqual(rec["class"], "shared_tail")
        self.assertFalse(rec["needs_entry"])


class ScanDataPointer(unittest.TestCase):
    def facts(self):
        image = img((0x5000, b"\xc7\x05\x00\x90\x00\x00\x00\x60\x00\x00"),
                    (0x6000, b"\xc3"))
        sections = [(0x1000, 0x10000, 0x20000000, ".text")]
        reloc = {0x5006: 0x6000}
        functions = {0x5000: ("f_store", 10, False)}
        instrs = {0x5000: (0x500A, 0x5000, 0, 0, "COPY|INT_SUB|STORE")}
        return (rbt.Facts(sections, image.read, reloc, functions,
                          {pc: (r[0], r[1]) for pc, r in instrs.items()}),
                instrs)

    def test_unowned_fallback_classified(self):
        facts, instrs = self.facts()
        rec = rst.scan_data_pointer(facts, instrs, {0x5000: "stage_x"},
                                    0x6000, [0x5006])
        self.assertEqual(rec["class"], "data_pointer_fallback")
        self.assertEqual(rec["closure"], "unowned")
        self.assertEqual(rec["evidence"][0]["role"], "mov_mem_imm32")
        self.assertEqual(rec["referenced_from"], ["0x00005000"])
        self.assertEqual(rec["startup_stages"], ["stage_x"])
        self.assertTrue(rec["needs_entry"])

    def test_no_stage_no_need(self):
        facts, instrs = self.facts()
        rec = rst.scan_data_pointer(facts, instrs, {}, 0x6000, [0x5006])
        self.assertFalse(rec["needs_entry"])


# -------------------------------------------------------------- request --

REPORT = [
    {"target": "0x00002007", "owner": "0x00002000",
     "branchers": ["0x00001000"], "startup_stages": ["stage_a"],
     "closure": "return", "shape": ["seh4_leave_scope"], "class": "shared_tail",
     "branches": [{"from": "0x00001000", "owner": "0x00001000",
                   "kind": "jmp"}], "needs_entry": True},
    {"target": "0x00002207", "owner": "0x00002200",
     "branchers": ["0x00002300"], "startup_stages": ["stage_b"],
     "closure": "exits_export", "shape": [],
     "class": "not_seedable:exits_export",
     "branches": [], "needs_entry": False},
]


class RequestFlow(unittest.TestCase):
    def test_build_and_validate(self):
        req = rst.validate_request(rst.build_request(REPORT))
        self.assertEqual(req["schema"], rst.SCHEMA)
        self.assertEqual(req["tail_entries"], ["0x00002007"])
        self.assertEqual(req["evidence"]["0x00002007"]["closure"], "return")
        self.assertEqual(req["data_pointer_seeds"], [])

    def test_data_pointer_seeds_flow(self):
        report = REPORT + [{
            "target": "0x00006000", "class": "data_pointer_fallback",
            "evidence": [{"slot": "0x00005002", "role": "mov_mem_imm32"}],
            "referenced_from": ["0x00005000"], "startup_stages": ["stage_a"],
            "closure": "unowned", "closure_len": 0, "needs_entry": True}]
        req = rst.validate_request(rst.build_request(report))
        self.assertEqual(req["data_pointer_seeds"], ["0x00006000"])
        self.assertEqual(req["data_pointer_evidence"]["0x00006000"]["slots"],
                         ["0x00005002"])
        with_data = dict(req)
        with_data["data_pointer_seeds"].append("0x00007000")
        with self.assertRaises(ValueError):
            rst.validate_request(with_data)   # evidence mismatch

    def test_rejects_overlap_between_classes(self):
        report = REPORT + [{
            "target": "0x00002007", "class": "data_pointer_fallback",
            "evidence": [{"slot": "0x00005002", "role": "mov_mem_imm32"}],
            "referenced_from": ["0x00005000"], "startup_stages": ["stage_a"],
            "closure": "unowned", "closure_len": 0, "needs_entry": True}]
        req = rst.build_request(report)
        with self.assertRaises(ValueError):
            rst.validate_request(req)

    def test_rejects_bad_data_pointer_closure(self):
        req = {
            "schema": rst.SCHEMA, "tail_entries": [], "evidence": {},
            "data_pointer_seeds": ["0x00006000"],
            "data_pointer_evidence": {"0x00006000": {
                "slots": ["0x00005002"], "stages": ["stage_a"],
                "closure": "indirect", "referenced_from": ["0x00005000"]}}}
        with self.assertRaises(ValueError):
            rst.validate_request(req)

    def test_only_needs_entry_rows_become_tails(self):
        req = rst.build_request(REPORT)
        self.assertNotIn("0x00002207", req["tail_entries"])

    def test_rejects_wrong_schema(self):
        with self.assertRaises(ValueError):
            rst.validate_request({"schema": "nope"})

    def test_rejects_evidence_mismatch(self):
        req = rst.build_request(REPORT)
        req["tail_entries"].append("0x00009999")
        with self.assertRaises(ValueError):
            rst.validate_request(req)

    def test_rejects_open_closure(self):
        req = rst.build_request(REPORT)
        req["evidence"]["0x00002007"]["closure"] = "indirect"
        with self.assertRaises(ValueError):
            rst.validate_request(req)

    def test_rejects_existing_entry(self):
        req = rst.build_request(REPORT)
        with self.assertRaises(ValueError):
            rst.validate_request(req, entries={0x2007})

    def test_rejects_bad_address(self):
        req = rst.build_request(REPORT)
        req["tail_entries"] = ["0xzzzz"]
        with self.assertRaises(ValueError):
            rst.validate_request(req)

    def test_rejects_missing_branchers(self):
        req = rst.build_request(REPORT)
        req["evidence"]["0x00002007"]["branchers"] = []
        with self.assertRaises(ValueError):
            rst.validate_request(req)


# -------------------------------------------------------------- bodies --

TWO_BODIES = [
    {"entry": 0x1000, "size": 8, "name": "f_a", "calls": [], "jumptables": [],
     "ops": [{"pc": 0x1000, "next": 0x1002, "seq": 0, "op": "BRANCH"},
             {"pc": 0x1002, "next": 0x1003, "seq": 1, "op": "RETURN"}]},
    {"entry": 0x2000, "size": 4, "name": "f_b", "calls": [], "jumptables": [],
     "ops": [{"pc": 0x1002, "next": 0x1003, "seq": 0, "op": "STORE"},
             {"pc": 0x2000, "next": 0x2001, "seq": 1, "op": "RETURN"}]},
]


class BodiesRoundtrip(unittest.TestCase):
    def test_bodies_map_and_flags(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "p.jsonl"
            src.write_text("".join(json.dumps(f) + "\n" for f in TWO_BODIES))
            out = Path(tmp) / "bodies.json"
            rc = rst.main(["bodies", str(src), "-o", str(out)])
            self.assertEqual(rc, 0)
            instrs, funcs, _watch = rst.load_bodies(out)
            # overlapping pc 0x1002 keeps the RETURN from either body and
            # the first body's op signature
            self.assertEqual(instrs[0x1002], (0x1003, 0x1000, 1, 0, "RETURN"))
            self.assertEqual(instrs[0x2000], (0x2001, 0x2000, 1, 0, "RETURN"))
            self.assertEqual(instrs[0x1000][4], "BRANCH")
            self.assertIn("0x00001000", funcs)
            self.assertEqual(funcs["0x00001000"]["ops"], 2)

    def test_watch_keeps_whole_bodies(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "p.jsonl"
            src.write_text("".join(json.dumps(f) + "\n" for f in TWO_BODIES))
            out = Path(tmp) / "bodies.json"
            rst.main(["bodies", str(src), "--watch", "0x2000", "-o", str(out)])
            _i, _f, watch = rst.load_bodies(out)
            self.assertEqual(watch["0x00002000"]["ops"][0]["op"], "STORE")

    def test_digest_sensitive_to_ops_not_names(self):
        a = json.loads(json.dumps(TWO_BODIES[0]))
        b = json.loads(json.dumps(TWO_BODIES[0]))
        self.assertEqual(rst.func_digest(a), rst.func_digest(b))
        b["ops"][0]["op"] = "CBRANCH"
        self.assertNotEqual(rst.func_digest(a), rst.func_digest(b))
        b["ops"][0]["op"] = "BRANCH"
        b["name"] = "renamed"
        self.assertNotEqual(rst.func_digest(a), rst.func_digest(b))

    def test_pcodefail_flag_recorded(self):
        rows = [{"entry": 0x5000, "size": 2, "name": "f", "calls": [],
                 "jumptables": [],
                 "ops": [{"pc": 0x5000, "next": 0x5001, "seq": 0,
                          "op": "PCODEFAIL"}]}]
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "p.jsonl"
            src.write_text("".join(json.dumps(f) + "\n" for f in rows))
            out = Path(tmp) / "bodies.json"
            rst.main(["bodies", str(src), "-o", str(out)])
            instrs, _f, _w = rst.load_bodies(out)
            self.assertEqual(instrs[0x5000][3], 1)


# ------------------------------------------------------------ validate --

BASE_ROWS = [
    {"entry": 0x1000, "size": 8, "name": "f_a", "calls": [], "jumptables": [],
     "ops": [{"pc": 0x1000, "next": 0x1005, "seq": 0, "op": "BRANCH"}]},
    {"entry": 0x2000, "size": 8, "name": "f_B", "calls": [], "jumptables": [],
     "ops": [{"pc": 0x2000, "next": 0x2007, "seq": 0, "op": "STORE"},
             {"pc": 0x2007, "next": 0x2008, "seq": 1, "op": "RETURN"}]},
]
NEW_TAIL = {"entry": 0x2007, "size": 1, "name": "f_002007", "calls": [],
            "jumptables": [],
            "ops": [{"pc": 0x2007, "next": 0x2008, "seq": 0,
                     "op": "RETURN"}]}
GOOD_REQUEST = {
    "schema": "d2r-shared-tail/1", "tail_entries": ["0x00002007"],
    "evidence": {"0x00002007": {
        "owner": "0x00002000", "branchers": ["0x00001000"],
        "stages": ["stage_a"], "closure": "return",
        "shape": ["seh4_leave_scope"], "branches": ["0x00001000"]}}}


class Validate(unittest.TestCase):
    def run_validate(self, tmp, new_rows, req, watch=(0x2007,),
                     base_rows=None):
        paths = []
        for tag, rows in (("base", base_rows or BASE_ROWS),
                          ("new", new_rows)):
            src = tmp / f"{tag}.jsonl"
            src.write_text("".join(json.dumps(f) + "\n" for f in rows))
            out = tmp / f"{tag}.bodies.json"
            argv = ["bodies", str(src), "-o", str(out)]
            if tag == "new" and watch:
                argv += ["--watch", ",".join(hex(e) for e in watch)]
            rst.main(argv)
            paths.append(out)
        req_p = tmp / "req.json"
        req_p.write_text(json.dumps(req))
        base_rows = base_rows or BASE_ROWS
        def meta(rows):
            return {"functions": [{"entry": f["entry"], "name": f["name"],
                                    "size": f["size"], "is_thunk": False}
                                   for f in rows]}
        bm, nm = tmp / "base.meta", tmp / "new.meta"
        bm.write_text(json.dumps(meta(base_rows)))
        nm.write_text(json.dumps(meta(new_rows)))
        image = img((0x1000, b"\xe9\x02\x10\x00\x00"),
                    (0x2000, b"\x90" * 7 + b"\xc3"))
        reloc = {}
        # Data fixtures supply a real synthetic relocated operand.
        if req.get("data_pointer_seeds"):
            target = rst.parse_va(req["data_pointer_seeds"][0])
            slot = rst.parse_va(req["data_pointer_evidence"][rst.hx(target)]["slots"][0])
            image.chunks.append((slot, target.to_bytes(4, "little")))
            reloc[slot] = target
        def facts(_exe, functions, instrs):
            return rbt.Facts([(0x1000, 0x3000, rbt.EXEC, ".text")],
                             image.read, reloc, functions,
                             {pc: (r[0], r[1]) for pc, r in instrs.items()})
        with patch.object(rst, "_pe_facts", facts):
            return rst.main(["validate", "--request", str(req_p),
                             "--base-bodies", str(paths[0]),
                             "--bodies", str(paths[1]), "--base-meta", str(bm),
                             "--meta", str(nm), "--exe", "synthetic"])

    def test_happy_path(self):
        with tempfile.TemporaryDirectory() as tmp:
            new = BASE_ROWS + [NEW_TAIL]
            # Overlapping ownership is now rejected, not silently collapsed.
            self.assertEqual(self.run_validate(Path(tmp), new,
                                                GOOD_REQUEST), 1)

    def test_truncated_container_happy_path(self):
        # the shape Ghidra really produces (gen2): the container keeps its
        # instructions before the tail and the tail takes the shared ones
        with tempfile.TemporaryDirectory() as tmp:
            head = json.loads(json.dumps(BASE_ROWS[1]))
            head["ops"] = [head["ops"][0]]
            head["size"] = 7
            new = [BASE_ROWS[0], head, NEW_TAIL]
            self.assertEqual(self.run_validate(Path(tmp), new,
                                                GOOD_REQUEST), 0)

    def test_tail_stole_from_wrong_owner(self):
        with tempfile.TemporaryDirectory() as tmp:
            tail = json.loads(json.dumps(NEW_TAIL))
            tail["ops"] = [{"pc": 0x1000, "next": 0x1005, "seq": 0,
                            "op": "RETURN"}]     # belonged to f_a, not f_B
            self.assertEqual(self.run_validate(Path(tmp), BASE_ROWS + [tail],
                                               GOOD_REQUEST), 1)

    def test_unexpected_new_function(self):
        with tempfile.TemporaryDirectory() as tmp:
            extra = {"entry": 0x7000, "size": 1, "name": "f_stray",
                     "calls": [], "jumptables": [],
                     "ops": [{"pc": 0x7000, "next": 0x7001, "seq": 0,
                              "op": "RETURN"}]}
            self.assertEqual(self.run_validate(Path(tmp),
                                               BASE_ROWS + [NEW_TAIL, extra],
                                               GOOD_REQUEST), 1)

    def test_missing_tail_function(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(self.run_validate(Path(tmp), BASE_ROWS,
                                               GOOD_REQUEST, watch=()), 1)

    def test_changed_base_body(self):
        with tempfile.TemporaryDirectory() as tmp:
            changed = json.loads(json.dumps(BASE_ROWS))
            changed[1]["ops"][0]["op"] = "COPY"
            self.assertEqual(self.run_validate(Path(tmp), changed + [NEW_TAIL],
                                               GOOD_REQUEST), 1)

    def test_lost_base_function(self):
        with tempfile.TemporaryDirectory() as tmp:
            new = [BASE_ROWS[1], NEW_TAIL]
            self.assertEqual(self.run_validate(Path(tmp), new,
                                               GOOD_REQUEST), 1)

    def test_tail_body_without_return(self):
        with tempfile.TemporaryDirectory() as tmp:
            tail = json.loads(json.dumps(NEW_TAIL))
            tail["ops"] = [{"pc": 0x2007, "next": 0x2008, "seq": 0,
                            "op": "STORE"}]
            self.assertEqual(self.run_validate(Path(tmp), BASE_ROWS + [tail],
                                               GOOD_REQUEST), 1)

    def test_tail_body_not_starting_at_entry(self):
        with tempfile.TemporaryDirectory() as tmp:
            tail = json.loads(json.dumps(NEW_TAIL))
            tail["ops"] = [{"pc": 0x2006, "next": 0x2007, "seq": 0,
                            "op": "RETURN"},
                           {"pc": 0x2007, "next": 0x2008, "seq": 1,
                            "op": "RETURN"}]
            self.assertEqual(self.run_validate(Path(tmp), BASE_ROWS + [tail],
                                               GOOD_REQUEST), 1)

    def test_tail_body_with_pcodefail(self):
        with tempfile.TemporaryDirectory() as tmp:
            tail = json.loads(json.dumps(NEW_TAIL))
            tail["ops"] = [{"pc": 0x2007, "next": 0x2008, "seq": 0,
                            "op": "PCODEFAIL"}]
            self.assertEqual(self.run_validate(Path(tmp), BASE_ROWS + [tail],
                                               GOOD_REQUEST), 1)

    def test_fallthrough_into_entry_is_a_sound_terminal(self):
        # a tail that falls off its body into another lifted entry is
        # sound (LIFTER.md §2 tail call), no RETURN required
        tail = {"entry": 0x2007, "size": 5, "name": "f_0020072",
                "calls": [], "jumptables": [],
                "ops": [{"pc": 0x2007, "next": 0x200C, "seq": 0,
                         "op": "COPY"}]}
        nxt = {"entry": 0x200C, "size": 1, "name": "f_00200c", "calls": [],
               "jumptables": [],
               "ops": [{"pc": 0x200C, "next": 0x200D, "seq": 0,
                        "op": "RETURN"}]}
        entries = {0x200C}
        instrs = mk_instrs([(0x2007, 0x200C, 0x2007, 0, 0),
                            (0x200C, 0x200D, 0x200C, 1, 0)])
        self.assertFalse(rst._tail_terminal_ok(tail["ops"], instrs, entries,
                                               None))
        image = img((0x2007, b"\x90" * 5))
        self.assertTrue(rst._tail_terminal_ok(tail["ops"], instrs, entries,
                                              image.read))
        # and a dead end without RETURN or entry continuation is rejected
        bad = mk_instrs([(0x2007, 0x200C, 0x2007, 0, 0)])
        bad[0x200C] = (0x200D, 0x2007, 0, 0, "STORE")
        self.assertFalse(rst._tail_terminal_ok(tail["ops"], bad, set(),
                                               None))


    def test_data_pointer_seed_happy_path(self):
        request = {
            "schema": rst.SCHEMA, "tail_entries": [], "evidence": {},
            "data_pointer_seeds": ["0x00002007"],
            "data_pointer_evidence": {"0x00002007": {
                "slots": ["0x00001000"], "stages": ["stage_a"],
                "closure": "unowned",
                "referenced_from": ["0x00001000"]}}}
        # a NEW body over previously unowned code at 0x2007
        tail = {"entry": 0x2007, "size": 1, "name": "f_fls", "calls": [],
                "jumptables": [],
                "ops": [{"pc": 0x2007, "next": 0x2008, "seq": 0,
                         "op": "RETURN"}]}
        base = [{"entry": 0x1000, "size": 5, "name": "f_a", "calls": [],
                 "jumptables": [],
                 "ops": [{"pc": 0x1000, "next": 0x1005, "seq": 0,
                          "op": "STORE"}]}]
        base += [
            {"entry": 0x2006, "size": 1, "name": "left", "ops": [
                {"pc": 0x2006, "next": 0x2007, "seq": 0, "op": "RETURN"}]},
            {"entry": 0x2008, "size": 1, "name": "right", "ops": [
                {"pc": 0x2008, "next": 0x2009, "seq": 0, "op": "RETURN"}]}]
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(self.run_validate(Path(tmp), base + [tail],
                                               request, base_rows=base), 0)

    def test_data_pointer_seed_rejects_owned_code(self):
        request = {
            "schema": rst.SCHEMA, "tail_entries": [], "evidence": {},
            "data_pointer_seeds": ["0x00002000"],
            "data_pointer_evidence": {"0x00002000": {
                "slots": ["0x00001000"], "stages": ["stage_a"],
                "closure": "unowned",
                "referenced_from": ["0x00001000"]}}}
        # BASE_ROWS already exports 0x2000 (f_B): a data seed may not own it
        seed = {"entry": 0x2000, "size": 8, "name": "f_dup", "calls": [],
                "jumptables": [],
                "ops": [{"pc": 0x2000, "next": 0x2007, "seq": 0,
                         "op": "STORE"},
                        {"pc": 0x2007, "next": 0x2008, "seq": 1,
                         "op": "RETURN"}]}
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(self.run_validate(Path(tmp), BASE_ROWS + [seed],
                                               request), 1)


# ----------------------------------------------------------- postscript --

class Postscript(unittest.TestCase):
    def test_rejects_output_outside_build_priv(self):
        with tempfile.TemporaryDirectory() as tmp:
            req = Path(tmp) / "req.json"
            req.write_text(json.dumps(GOOD_REQUEST))
            with self.assertRaises(SystemExit):
                rst.main(["postscript", "--request", str(req),
                          "-o", str(ROOT / "forbidden-postscript.py")])

    def test_generates_seed_replay_script(self):
        outdir = ROOT / "build" / "astra-fleet-wave5-20261007" / "shared_tail_control_repairs_round5" / "synthetic"
        outdir.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=outdir) as tmp:
            tmp_path = Path(tmp)
            req = tmp_path / "req.json"
            req.write_text(json.dumps(GOOD_REQUEST))
            seeds = tmp_path / "base_seeds.json"
            seeds.write_text(json.dumps({"0x00009000": ["0x00009100"]}))
            out = tmp_path / "gen" / "seed_and_export.py"
            self.assertEqual(rst.main(
                ["postscript", "--request", str(req),
                 "--base-seeds", str(seeds), "-o", str(out)]), 0)
            text = out.read_text()
            self.assertIn("shared_tail_seeds.json", text)
            self.assertIn("seed_functions.py", text)
            compile(text, str(out), "exec")   # valid python


# --------------------------------------------------------- end-to-end --

class EndToEndSynthetic(unittest.TestCase):
    """scan -> request -> postscript against the synthetic census."""

    def test_pipeline(self):
        outdir = ROOT / "build" / "astra-fleet-wave5-20261007" / "shared_tail_control_repairs_round5" / "synthetic"
        outdir.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=outdir) as tmp:
            tmp_path = Path(tmp)
            report = rst.scan_census(CENSUS_IMAGE.read, CENSUS_FUNCS,
                                     CENSUS_INSTRS, {0x1000: "stage_a"})
            rp = tmp_path / "report.json"
            rp.write_text(json.dumps(report))
            req_p = tmp_path / "request.json"
            self.assertEqual(rst.main(["request", "--report", str(rp),
                                       "-o", str(req_p)]), 0)
            req = json.loads(req_p.read_text())
            self.assertEqual(req["tail_entries"], ["0x00002007"])
            script = tmp_path / "gen" / "seed_and_export.py"
            self.assertEqual(rst.main(["postscript", "--request",
                                       str(req_p), "-o", str(script)]), 0)
            self.assertIn("seed_functions.py", script.read_text())

    def test_cli_help_runs(self):
        p = subprocess.run([sys.executable, "-B",
                            str(ROOT / "tools" / "recomp" /
                                "recover_shared_tails.py"), "--help"],
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 0)
        self.assertIn("recover_shared_tails", p.stdout)


class GateRepairs(unittest.TestCase):
    def test_full_digest_fields(self):
        f = copy.deepcopy(TWO_BODIES[0])
        for field, value in [('inputs', [{'space': 'const', 'offset': 999, 'size': 4}]),
                             ('out', [{'space': 'register', 'offset': 5, 'size': 4}]),
                             ('next', 0x9999), ('seq', 9), ('extra', {'a': [2]})]:
            with self.subTest(field=field):
                g = copy.deepcopy(f)
                g['ops'][0][field] = value
                self.assertNotEqual(rst.func_digest(f), rst.func_digest(g))
        for key in ('name', 'size', 'calls', 'jumptables', 'unknown_metadata'):
            g = copy.deepcopy(f)
            g[key] = ['changed']
            self.assertNotEqual(rst.func_digest(f), rst.func_digest(g))

    def walk(self, chunks, rows, entries=(), start=0x100):
        return rst.walk_closure(img(*chunks).read, mk_instrs(rows), set(entries), start)[0]

    def test_cross_body_interior(self):
        self.assertEqual(self.walk([(0x100, b'\xeb\x0e'), (0x110, b'\xc3')],
            [(0x100, 0x102, 0x100, 0, 0), (0x110, 0x111, 0x108, 1, 0)],
            [0x100, 0x108]), 'cross_body')

    def test_entry_does_not_hide_queued_unsafe_path(self):
        self.assertEqual(self.walk([(0x100, b'\x75\x1e')],
            [(0x100, 0x102, 0x100, 0, 0)], [0x102]), 'exits_export')

    def test_exported_entry_stops_its_path(self):
        self.assertEqual(self.walk([(0x100, b'\xeb\x0e')],
            [(0x100, 0x102, 0x100, 0, 0), (0x110, 0x112, 0x110, 0, 1)],
            [0x110]), 'entry')

    def test_return_does_not_hide_alternative(self):
        ops = [{'pc': 0x100, 'op': 'CBRANCH'}, {'pc': 0x102, 'op': 'RETURN'}]
        rows = mk_instrs([(0x100, 0x102, 0x100, 0, 0), (0x102, 0x103, 0x100, 1, 0)])
        self.assertFalse(rst._tail_terminal_ok(ops, rows, {0x100},
                           img((0x100, b'\x75\x1e\xc3')).read))

    def test_cycle_with_return_alternative(self):
        self.assertEqual(self.walk([(0x100, b'\x75\xfe\xc3')],
            [(0x100, 0x102, 0x100, 0, 0), (0x102, 0x103, 0x100, 1, 0)]), 'cycle')

    def test_diamond_is_not_cycle(self):
        self.assertEqual(self.walk([(0x100, b'\x75\x02\xeb\x00\xc3')],
            [(0x100, 0x102, 0x100, 0, 0), (0x102, 0x104, 0x100, 0, 0),
             (0x104, 0x105, 0x100, 1, 0)]), 'return')

    def test_ff_group_and_prefix_lengths(self):
        for opcode, is_jump, status in [(b'\xff\xe0', True, 'indirect'),
                                       (b'\xff\x28', True, 'indirect'),
                                       (b'\xff\x18', False, 'unsupported'),
                                       (b'\xff\xf8', False, 'unsupported'),
                                       (b'\x66\xff\xe0', False, 'unsupported'),
                                       (b'\xff', False, 'unsupported'),
                                       (b'\xff\x25', True, 'unsupported')]:
            with self.subTest(opcode=opcode):
                read = img((0x100, opcode)).read
                self.assertEqual(rst.indirect_jump(read, 0x100, 0x100 + len(opcode)), is_jump)
                self.assertEqual(self.walk([(0x100, opcode)],
                    [(0x100, 0x100 + len(opcode), 0x100, 0, 0)]), status)

    def test_forged_return_flag_and_unmodeled_branch(self):
        for opcode in (b'\x90', b'\x75\x00', b'\x66\xc3'):
            self.assertEqual(self.walk([(0x100, opcode)],
                [(0x100, 0x100 + len(opcode), 0x100, 1, 0)]), 'unsupported')
        self.assertEqual(self.walk([(0x100, b'\xe2\x00')],
            [(0x100, 0x102, 0x100, 0, 0)]), 'unsupported')

    def test_short_read(self):
        rows = mk_instrs([(0x100, 0x102, 0x100, 0, 0)])
        self.assertEqual(rst.walk_closure(lambda p, n: b'\xff', rows, set(), 0x100)[0],
                         'unsupported')

    def test_explicit_slot_relocation_value_and_ownership(self):
        for mutation in ('relocation', 'value', 'owner', 'partial'):
            facts, instrs = ScanDataPointer().facts()
            if mutation == 'relocation':
                facts.reloc_all.clear()
            elif mutation == 'value':
                facts.read = lambda p, n: b'\x00' * n
            elif mutation == 'owner':
                facts.instrs.clear()
                facts._ipcs = []
            else:
                facts.instrs[0x5000] = (0x5008, 0x5000)
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                rst.scan_data_pointer(facts, instrs, {}, 0x6000, [0x5006])

    def fixture(self):
        def f(e, size, ops):
            return {'entry': e, 'size': size, 'name': 'synthetic_' + str(e),
                    'calls': [], 'jumptables': [], 'ops': ops}
        def op(pc, nxt, seq=0, name='RETURN'):
            return {'pc': pc, 'next': nxt, 'seq': seq, 'op': name}
        base = [f(0x100, 5, [op(0x100, 0x105, name='COPY')]),
                f(0x1ff, 1, [op(0x1ff, 0x200)]),
                f(0x202, 1, [op(0x202, 0x203)])]
        seed = f(0x200, 2, [op(0x200, 0x201, name='COPY'), op(0x201, 0x202, 1)])
        req = {'schema': rst.SCHEMA, 'tail_entries': [], 'evidence': {},
               'data_pointer_seeds': ['0x00000200'], 'data_pointer_evidence': {
                   '0x00000200': {'slots': ['0x00000101'], 'closure': 'unowned',
                                  'referenced_from': ['0x00000100']}}}
        return base, seed, req

    def data_validate(self, mutation=None):
        base, seed, req = self.fixture()
        image = img((0x100, b'\xb8\x00\x02\x00\x00'),
                    (0x1ff, b'\xc3\x90\xc3\xc3'))
        reloc = {0x101: 0x200}
        # Complete new-seed fixtures isolate control agreement: all maps,
        # metadata, relocation/value/owner and gap bounds remain valid.
        control_modes = {
            'branch_correct', 'branch_wrong_target', 'branch_wrong_kind',
            'conditional_correct', 'conditional_wrong_kind',
            'call_correct', 'call_wrong_target', 'call_wrong_kind',
            'indirect_call_correct', 'indirect_call_wrong_kind',
            'internal_correct', 'internal_cycle', 'internal_oob',
            'internal_machine_space', 'internal_hidden_branch',
            'internal_skips_call', 'internal_unsigned_backedge',
            'internal_diamond', 'internal_budget', 'internal_unreachable',
        }
        def control(name, target=None, space='ram'):
            op = {'op': name}
            if target is not None:
                op['inputs'] = [{'space': space, 'offset': target, 'size': 4}]
            if name == 'CBRANCH':
                op['inputs'].append({'space': 'register', 'offset': 0, 'size': 1})
            return op
        if mutation in control_modes:
            if mutation.startswith('branch_'):
                raw = b'\xeb\x00'
                ops = [control('BRANCH', 0x202)]
                if mutation == 'branch_wrong_target':
                    ops[0]['inputs'][0]['offset'] = 0x900
                if mutation == 'branch_wrong_kind':
                    ops[0]['op'] = 'BRANCHIND'
            elif mutation.startswith('conditional_'):
                raw = b'\x74\x00'
                ops = [control('CBRANCH', 0x202)]
                if mutation == 'conditional_wrong_kind':
                    ops = [control('BRANCH', 0x202)]
            elif mutation.startswith('call_'):
                raw = b'\xe8\xfb\x06\x00\x00'
                ops = [control('CALL', 0x900)]
                if mutation == 'call_wrong_target':
                    ops[0]['inputs'][0]['offset'] = 0x901
                if mutation == 'call_wrong_kind':
                    ops[0]['op'] = 'BRANCH'
            elif mutation.startswith('indirect_call_'):
                raw = b'\xff\xd0'
                ops = [control('CALLIND', 0, 'register')]
                if mutation == 'indirect_call_wrong_kind':
                    ops[0] = control('CALL', 0x900)
            else:
                # Authored CMOV-shaped conditional copy. The internal edge
                # to op 2 is the end of this machine instruction, not VA 2.
                raw = b'\x0f\x44\xc1'
                ops = [control('CBRANCH', 2, 'const'), {'op': 'COPY'}]
                if mutation == 'internal_cycle':
                    ops[0]['inputs'][0]['offset'] = 0
                elif mutation == 'internal_oob':
                    ops[0]['inputs'][0]['offset'] = 3
                elif mutation == 'internal_machine_space':
                    ops[0]['inputs'][0]['space'] = 'ram'
                elif mutation == 'internal_hidden_branch':
                    ops.append(control('BRANCH', 0x900))
                elif mutation == 'internal_skips_call':
                    raw = b'\xe8\xfb\x06\x00\x00'
                    ops[1] = control('CALL', 0x900)
                elif mutation == 'internal_diamond':
                    ops = [control('CBRANCH', 2, 'const'),
                           control('BRANCH', 2, 'const'),
                           control('BRANCH', -1, 'const'), {'op': 'COPY'}]
                elif mutation == 'internal_budget':
                    ops = [{'op': 'COPY'}] * (rst.MAX_INSTRUCTION_OPS + 1)
                    ops = [dict(op) for op in ops]
                elif mutation == 'internal_unreachable':
                    ops = [control('BRANCH', 2, 'const'), {'op': 'COPY'}]
                elif mutation == 'internal_unsigned_backedge':
                    ops[1] = control('BRANCH', (1 << 64) - 1, 'const')
            end = 0x200 + len(raw)
            for i, op in enumerate(ops):
                op.update(pc=0x200, next=end, seq=i)
            ops.append({'pc': end, 'next': end + 1, 'seq': len(ops), 'op': 'RETURN'})
            seed.update(size=len(raw) + 1, ops=ops,
                        calls=sorted({op['inputs'][0]['offset'] for op in ops
                                      if op['op'] == 'CALL'}))
            base[2]['entry'] = end + 1
            base[2]['ops'][0].update(pc=end + 1, next=end + 2)
            image = img((0x100, b'\xb8\x00\x02\x00\x00'),
                        (0x1ff, b'\xc3' + raw + b'\xc3\xc3'))
        elif mutation in ('hidden_pcode_branch', 'after_return_branch'):
            op = {'pc': 0x201, 'next': 0x202, 'op': 'BRANCH',
                  'inputs': [{'space': 'ram', 'offset': 0x900, 'size': 4}]}
            seed['ops'].insert(1 if mutation == 'hidden_pcode_branch' else 2, op)
            for i, row in enumerate(seed['ops']):
                row['seq'] = i
        elif mutation == 'unknown_pcode':
            seed['ops'][0]['op'] = 'UNKNOWN_CONTROL'
        elif mutation == 'hidden_call':
            seed['ops'][0] = dict(seed['ops'][0], **control('CALL', 0x900))

        if mutation == 'disconnected':
            seed['ops'].append({'pc': 0x900, 'next': 0x901, 'seq': 2, 'op': 'PCODEFAIL'})
        elif mutation == 'fail':
            seed['ops'][1]['op'] = 'PCODEFAIL'
        elif mutation == 'incomplete':
            seed['ops'].pop()
        elif mutation == 'overlap':
            base[1]['ops'][0]['next'] = 0x201
            base[1]['size'] = 2
        elif mutation == 'extent':
            base[1]['size'] = 3
        elif mutation == 'no_relocation':
            reloc.clear()
        elif mutation == 'bad_value':
            image.chunks.append((0x101, b'\x01\x02\x00\x00'))
        elif mutation == 'wrong_owner':
            req['data_pointer_evidence']['0x00000200']['referenced_from'] = ['0x000001ff']
        elif mutation == 'unowned_slot':
            req['data_pointer_evidence']['0x00000200']['slots'] = ['0x00000900']
            reloc[0x900] = 0x200
        elif mutation == 'terminal':
            image.chunks.append((0x200, b'\xeb\x40'))
            seed['ops'] = [{'pc': 0x200, 'next': 0x202, 'seq': 0, 'op': 'BRANCH'}]
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            p = Path(tmp)
            for tag, rows in [('base', base), ('new', base + [seed])]:
                src = p / (tag + '.jsonl')
                src.write_text(''.join(json.dumps(f) + '\n' for f in rows))
                rst.main(['bodies', str(src), '--watch', '0x200', '-o', str(p / (tag + '.json'))])
                meta = {'functions': [{k: f[k] for k in ('entry', 'size', 'name')} |
                                     {'is_thunk': mutation == 'thunk' and f['entry'] == 0x200}
                                     for f in rows]}
                if mutation == 'metadata' and tag == 'new':
                    meta['functions'][0]['calling_convention'] = 'changed'
                (p / (tag + '.meta')).write_text(json.dumps(meta))
            (p / 'request').write_text(json.dumps(req))
            def facts(_exe, functions, instrs):
                return rbt.Facts([(0x100, 0xa00, rbt.EXEC, '.text')], image.read,
                                 reloc, functions, {pc: (r[0], r[1]) for pc, r in instrs.items()})
            with patch.object(rst, '_pe_facts', facts):
                return rst.main(['validate', '--request', str(p / 'request'),
                    '--base-bodies', str(p / 'base.json'), '--bodies', str(p / 'new.json'),
                    '--base-meta', str(p / 'base.meta'), '--meta', str(p / 'new.meta'),
                    '--exe', 'synthetic'])

    def test_data_positive_control(self):
        self.assertEqual(self.data_validate(), 0)

    def test_data_negative_controls(self):
        for mutation in ('disconnected', 'fail', 'incomplete', 'overlap', 'extent',
                         'no_relocation', 'bad_value', 'wrong_owner', 'unowned_slot',
                         'terminal', 'thunk', 'metadata'):
            with self.subTest(mutation=mutation):
                self.assertEqual(self.data_validate(mutation), 1)

    def test_raw_pcode_branch_destination_mismatch(self):
        self.assertEqual(self.data_validate('branch_correct'), 0)
        self.assertEqual(self.data_validate('branch_wrong_target'), 1)

    def test_raw_direct_jump_pcode_indirect(self):
        self.assertEqual(self.data_validate('branch_wrong_kind'), 1)

    def test_same_instruction_return_hides_branch(self):
        self.assertEqual(self.data_validate('hidden_pcode_branch'), 1)
        self.assertEqual(self.data_validate('after_return_branch'), 1)

    def test_constant_space_internal_control(self):
        self.assertEqual(self.data_validate('internal_correct'), 0)
        self.assertEqual(self.data_validate('internal_diamond'), 0)
        for mutation in ('internal_cycle', 'internal_oob', 'internal_machine_space',
                         'internal_hidden_branch', 'internal_unsigned_backedge',
                         'internal_budget', 'internal_unreachable'):
            with self.subTest(mutation=mutation):
                self.assertEqual(self.data_validate(mutation), 1)

    def test_calls_and_conditionals_agree(self):
        for mutation in ('call_correct', 'indirect_call_correct', 'conditional_correct'):
            with self.subTest(mutation=mutation):
                self.assertEqual(self.data_validate(mutation), 0)
        for mutation in ('call_wrong_target', 'call_wrong_kind',
                         'indirect_call_wrong_kind', 'conditional_wrong_kind',
                         'internal_skips_call', 'hidden_call', 'unknown_pcode'):
            with self.subTest(mutation=mutation):
                self.assertEqual(self.data_validate(mutation), 1)

    def test_sequence_and_operand_mutations_rejected(self):
        for mutation in ('seq', 'inputs', 'out', 'next', 'metadata', 'metadata_removed'):
            new = copy.deepcopy([BASE_ROWS[0], BASE_ROWS[1], NEW_TAIL])
            new[1]['ops'].pop()
            new[1]['size'] = 7
            if mutation == 'metadata':
                new[1]['custom'] = 'changed'
            elif mutation == 'metadata_removed':
                new[1].pop('calls')
            elif mutation == 'seq':
                new[1]['ops'][0]['seq'] = 99  # unchanged instruction
            else:
                new[2]['ops'][0][mutation] = 123
            with self.subTest(mutation=mutation), tempfile.TemporaryDirectory() as tmp:
                self.assertEqual(Validate().run_validate(Path(tmp), new, GOOD_REQUEST), 1)

    def test_new_census_target_rejected(self):
        base, seed, req = self.fixture()
        # The full positive fixture passes; force only the census to report an
        # unexpected target in the new generation, isolating this gate.
        with patch.object(rst, 'scan_census', side_effect=[[], [{'target': '0x00000999'}]]):
            self.assertEqual(self.data_validate(), 1)

    def test_duplicate_definition_removed(self):
        import ast
        tree = ast.parse(Path(rst.__file__).read_text())
        self.assertEqual(sum(isinstance(n, ast.FunctionDef) and n.name == 'cmd_bodies'
                             for n in tree.body), 1)

    def test_legacy_maps_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            (p / 'req').write_text(json.dumps(GOOD_REQUEST))
            (p / 'map').write_text(json.dumps({'instrs': {}, 'funcs': {}}))
            self.assertEqual(rst.main(['validate', '--request', str(p / 'req'),
                '--base-bodies', str(p / 'map'), '--bodies', str(p / 'map')]), 1)


if __name__ == "__main__":
    unittest.main(verbosity=1)
