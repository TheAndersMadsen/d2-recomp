#!/usr/bin/env python3
"""excel_cubemain_test.py — INDEPENDENT cross-check of the cubemain
txt -> bin grammar (wave 44 glm2-excel-cubemain lane).

The C compiler path (runtime/src/excel_compile.c + its acceptance
harness) reached 32/36 bit-exact once the cubemain residual closed. Per
the fleet cross-check rule (a single-path check is not enough — the
monstats2 terminator bug was caught exactly this way), this module
RE-DERIVES the whole cubemain compile with a structurally different
implementation: dict pools, pure cell->spans functions, struct.pack
assembly, no shared code with the C path. Agreement of BOTH paths with
the real 1.14b reference payload is the bit-exact claim.

Grammar ground truth: Game.exe 1.14d FUN_00668600 (input callback
0x00669080) and FUN_00668a90 (output callback 0x006690B0), decompiled
and cross-checked against all 151 rows of the real 1.14b cubemain.bin
(u32 count + 151 x 328 B records).

Layers:
  1. Synthetic units: hand-derived bytes for every grammar branch
     (head resolution order, length gate, tag->flag/quality maps,
     pre/suf packing, portals, set/unique extras, unknown-tag stop).
  2. Real tier: compile build cubemain.txt -> cubemain.bin and compare
     with the reference payload AND the C harness emission.
     SKIPPED — never failed — when those inputs are absent.

Run:  python3 tests/glm_wave2/excel_cubemain_test.py
"""
from __future__ import annotations

import os
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

EXTRACT = ROOT / "build" / "glm2-txt-census" / "run-001" / "extract"
BINS = ROOT / "build" / "glm2-txt-bin" / "run-001" / "bins"
CEMIT = ROOT / "build" / "glm2-txtbin" / "acceptance-run"
LANE = ROOT / "build" / "glm2-excel-cubemain"

STRIDE = 328
IN_BASE = 0x14
OUT_BASES = (0x4C, 0xA0, 0xF4)

# Quality enum (both callbacks): low..tmp, forced 7/5 on unique/set names
QUALITY = {"low": 1, "nor": 2, "hiq": 3, "mag": 4, "set": 5,
           "rar": 6, "uni": 7, "crf": 8, "tmp": 9}
IN_FLAGS = {"nos": 0x4, "sock": 0x8, "eth": 0x10, "noe": 0x20,
            "upg": 0x80, "bas": 0x100, "exc": 0x200, "eli": 0x400,
            "nru": 0x800}
OUT_FLAGS = {"mod": 0x1, "sock": 0x2, "eth": 0x4, "uns": 0x10,
             "rem": 0x20, "reg": 0x40, "exc": 0x80, "eli": 0x100,
             "rep": 0x200, "rch": 0x400}
PORTALS = {"cow portal": 1, "pandemonium portal": 2,
           "pandemonium finale portal": 3}


def split_cell(cell: str):
    """The exe's cell pre-pass: strip one leading '"', truncate at the
    next '"', split at the first ',' -> (head, tags-or-None)."""
    s = cell[1:] if cell.startswith('"') else cell
    i = s.find('"')
    if i >= 0:
        s = s[:i]
    if "," in s:
        head, tags = s.split(",", 1)
        return head, tags
    return s, None


def iter_tags(tags: str | None):
    """Yield (name, value-or-None) per ','-token; value after '='."""
    if tags is None:
        return
    for tok in tags.split(","):
        if "=" in tok:
            n, v = tok.split("=", 1)
            yield n, v
        else:
            yield tok, None


def compile_input(cell: str | None, pools: dict) -> bytes:
    """8-byte input subrecord per FUN_00668600. Empty/missing -> zeros."""
    if not cell:
        return b"\0" * 8
    head, tags = split_cell(cell)
    if head == "":
        return b"\0" * 8
    flags = 0
    idx = 0
    uid = 0
    qual = 0
    qty = 0
    low = len(head) < 5
    ity, items = pools["itemtypes"], pools["items"]
    uniq, sets = pools["uniqnames"], pools["setnames"]
    if low and head.lower() == "any":
        flags |= 1
        idx = 0xFFFF
    elif low and head.lower() in ity:
        flags |= 2
        idx = ity[head.lower()]
    elif low and head.lower() in items:
        flags |= 1
        idx = items[head.lower()]
    elif head.lower() in uniq:
        row = uniq[head.lower()]
        flags |= 0x41
        qual = 7
        uid = row + 1
        code = pools["uniqcode"].get(row, "")
        idx = items.get(code.lower(), idx)
    elif head.lower() in sets:
        row = sets[head.lower()]
        flags |= 0x41
        qual = 5
        uid = row + 1
        code = pools["setcode"].get(row, "")
        idx = items.get(code.lower(), idx)
    else:
        return b"\0" * 8  # exe returns 0: nothing written
    for name, val in iter_tags(tags):
        if name == "qty":
            qty = int(val or 0) & 0xFF
        elif name in QUALITY:
            qual = QUALITY[name]
        elif name in IN_FLAGS:
            flags |= IN_FLAGS[name]
        else:
            break  # unknown tag stops the scan
    return struct.pack("<HHHBB", flags, idx, uid, qual, qty)


def compile_output(cell: str | None, pools: dict) -> bytes:
    """84-byte output container per FUN_00668a90. Empty/missing -> zeros.

    Only the callback's own bytes are written (+0..+8, pre/suf lists,
    +0xb); the mod-slot -1s come from the mod columns' pool-miss path,
    exactly like the exe.
    """
    out = bytearray(84)
    if not cell:
        return bytes(out)
    head, tags = split_cell(cell)
    if head == "":
        return bytes(out)
    flags = 0
    idx = 0
    uid = 0
    qual = 0
    qty = 0
    typ = 0
    lvlb = 0
    low = len(head) < 5
    ity, items = pools["itemtypes"], pools["items"]
    uniq, sets = pools["uniqnames"], pools["setnames"]
    hl = head.lower()
    if hl in PORTALS:
        typ = PORTALS[hl]
    elif head == "usetype":
        typ = 0xFF
    elif head == "useitem":
        typ = 0xFE
    elif low and hl in items:
        typ = 0xFC
        idx = items[hl]
    elif low and hl in ity:
        typ = 0xFD
        idx = ity[hl]
    elif hl in uniq:
        row = uniq[hl]
        flags |= 8
        typ = 0xFC
        qual = 7
        uid = row + 1
        idx = items.get(pools["uniqcode"].get(row, "").lower(), idx)
        lvlb = pools["uniqlvl"].get(row, 0) & 0xFF
    elif hl in sets:
        row = sets[hl]
        flags |= 8
        typ = 0xFC
        qual = 5
        uid = row + 1
        idx = items.get(pools["setcode"].get(row, "").lower(), idx)
        lvlb = pools["setlvl"].get(row, 0) & 0xFF
    else:
        return bytes(out)
    preoff, sufoff = 0x0C, 0x12
    for name, val in iter_tags(tags):
        if name == "qty":
            qty = int(val or 0) & 0xFF
        elif name == "pre":
            if preoff + 2 <= 84:
                out[preoff:preoff + 2] = struct.pack("<H", int(val or 0) & 0xFFFF)
            preoff += 2
        elif name == "suf":
            if sufoff + 2 <= 84:
                out[sufoff:sufoff + 2] = struct.pack("<H", int(val or 0) & 0xFFFF)
            sufoff += 2
        elif name in QUALITY:
            qual = QUALITY[name]
        elif name == "sock":
            flags |= OUT_FLAGS[name]
            qty = int(val or 0) & 0xFF  # sock=N seeds the qty byte
        elif name == "reg":
            flags |= OUT_FLAGS[name]
            typ = 0xFF
        elif name in OUT_FLAGS:
            flags |= OUT_FLAGS[name]
        else:
            break
    struct.pack_into("<HHH", out, 0, flags, idx, uid)
    out[6] = qual
    out[7] = qty
    out[8] = typ
    out[0xB] = lvlb
    return bytes(out)


# ---------------------------------------------------------------------
# Whole-table compile (independent schema transcription, struct.pack)
# ---------------------------------------------------------------------

# (name, kind, off, extra) — scalar kinds u8/u16/u32 take decimal cells;
# 'class13' is the 1-byte charclass lookup; 'mod19' the 4-byte
# properties-code lookup; the input/output containers are callbacks.
SCHEMA = ([("enabled", "u8", 0x0), ("ladder", "u8", 0x1),
           ("min diff", "u8", 0x2), ("class", "class13", 0x3),
           ("op", "u8", 0x4), ("param", "u32", 0x8), ("value", "u32", 0xC),
           ("numinputs", "u8", 0x10), ("version", "u16", 0x12)]
          + [("input %d" % k, "input", IN_BASE + 8 * (k - 1))
             for k in range(1, 8)]
          + [("output", "output", OUT_BASES[0]),
             ("lvl", "u8", 0x55), ("plvl", "u8", 0x56), ("ilvl", "u8", 0x57)]
          + [("output b", "output", OUT_BASES[1]),
             ("b lvl", "u8", 0xA9), ("b plvl", "u8", 0xAA),
             ("b ilvl", "u8", 0xAB)]
          + [("output c", "output", OUT_BASES[2]),
             ("c lvl", "u8", 0xFD), ("c plvl", "u8", 0xFE),
             ("c ilvl", "u8", 0xFF)])
# mod groups per output: mod id (4-byte properties-code lookup) +
# param/min/max u16s + chance u8, 12-byte stride — the exe schema's own
# overlay on the 84-byte output container
for _pre, _b0 in (("mod", 0x64), ("b mod", 0xB8), ("c mod", 0x10C)):
    for _k in range(1, 6):
        _b = _b0 + 12 * (_k - 1)
        SCHEMA += [("%s %d" % (_pre, _k), "mod19", _b),
                   ("%s %d param" % (_pre, _k), "u16", _b + 4),
                   ("%s %d min" % (_pre, _k), "u16", _b + 6),
                   ("%s %d max" % (_pre, _k), "u16", _b + 8),
                   ("%s %d chance" % (_pre, _k), "u8", _b + 10)]


def compile_row(cells: dict, pools: dict) -> bytes:
    rec = bytearray(STRIDE)
    for name, kind, off, *rest in SCHEMA:
        cell = cells.get(name, "")
        if kind in ("u8", "u16", "u32"):
            v = int(cell) & ((1 << (8 * {"u8": 1, "u16": 2, "u32": 4}[kind])) - 1) \
                if cell.strip() else 0
            struct.pack_into({"u8": "<B", "u16": "<H", "u32": "<I"}[kind],
                             rec, off, v)
        elif kind == "class13":
            v = pools["charclass"].get(cell.strip().lower(), 0xFF) \
                if cell.strip() else 0xFF
            rec[off] = v
        elif kind == "mod19":
            v = pools["properties"].get(cell.strip().lower(), 0xFFFFFFFF) \
                if cell.strip() else 0xFFFFFFFF
            struct.pack_into("<I", rec, off, v)
        elif kind == "input":
            rec[off:off + 8] = compile_input(cell or None, pools)
        elif kind == "output":
            rec[off:off + 84] = compile_output(cell or None, pools)
    return bytes(rec)


def load_tsv(path: Path, encoding: str = "utf-8"):
    data = path.read_bytes()
    try:
        text = data.decode(encoding)
    except UnicodeDecodeError:
        text = data.decode("cp1252")  # 2 of the 62 tables are cp1252
    lines = text.split("\r\n")
    hdr = lines[0].split("\t")
    rows = [l.split("\t") for l in lines[1:] if l]
    return hdr, rows


def build_pools(extract: Path) -> dict:
    """Registration pools, plain dicts, lowercase keys. Marker rows
    ('Expansion' first cell) are compiled out and excluded, EXCEPT the
    set/unique name pools which mirror the exe's pre-filter registration
    (every txt row, 0-based here, +1 at write time)."""
    def codes(*tables, col="code"):
        out, n = {}, 0
        for t in tables:
            hdr, rows = load_tsv(extract / ("data__global__excel__%s.txt" % t))
            ci = hdr.index(col)
            for r in rows:
                if r[0] == "Expansion":
                    continue
                out.setdefault(r[ci].lower(), n)
                n += 1
        return out

    ity = {}
    hdr, rows = load_tsv(extract / "data__global__excel__itemtypes.txt")
    ci = hdr.index("Code")
    n = 0
    for r in rows:
        if r[0] == "Expansion":
            continue
        # the exe's itemtypes pool is per-row overwrite keyed by code:
        # the stored index is the ROW index, duplicates last-wins
        ity[r[ci].lower()] = n
        n += 1

    props = {}
    hdr, rows = load_tsv(extract / "data__global__excel__properties.txt")
    ci = hdr.index("code")
    for r in rows:
        if r[0] == "Expansion":
            continue
        props.setdefault(r[ci].lower(), len(props))

    def names(txt, namecol, codecol, lvlcol):
        nm, cd, lv = {}, {}, {}
        hdr, rows = load_tsv(
            extract / ("data__global__excel__%s.txt" % txt))
        ni, cc, li = hdr.index(namecol), hdr.index(codecol), hdr.index(lvlcol)
        for i, r in enumerate(rows):
            nm.setdefault(r[ni].lower(), i)
            cd[i] = r[cc]
            try:
                lv[i] = int(r[li])
            except ValueError:
                lv[i] = 0
        return nm, cd, lv

    un, uc, ul = names("uniqueitems", "index", "code", "lvl")
    sn, sc, sl = names("setitems", "index", "item", "lvl")
    return {"items": codes("weapons", "armor", "misc"),
            "itemtypes": ity, "properties": props,
            "charclass": {k: i for i, k in enumerate(
                ["ama", "sor", "nec", "pal", "bar", "dru", "ass"])},
            "uniqnames": un, "uniqcode": uc, "uniqlvl": ul,
            "setnames": sn, "setcode": sc, "setlvl": sl}


def compile_table(txt: Path, pools: dict, encoding: str = "utf-8"):
    hdr, rows = load_tsv(txt, encoding)
    out = bytearray()
    n = 0
    for r in rows:
        if r and r[0] == "Expansion":
            continue  # LoD marker row compiles out
        n += 1
        out += compile_row(dict(zip(hdr, r)), pools)
    return struct.pack("<I", n) + bytes(out)


# ---------------------------------------------------------------------
# Layer 1 — synthetic grammar units (hand-derived bytes)
# ---------------------------------------------------------------------

POOL1 = {"items": {"rin": 522, "msf": 92, "amu": 0x208},
         "itemtypes": {"axe": 28},
         "properties": {}, "charclass": {},
         "uniqnames": {"the stone of jordan": 122},
         "uniqcode": {122: "rin"}, "uniqlvl": {122: 1},
         "setnames": {}, "setcode": {}, "setlvl": {}}


class InputGrammar(unittest.TestCase):
    def test_bare_item(self):
        self.assertEqual(compile_input("msf", POOL1),
                         bytes.fromhex("01 00 5c 00 00 00 00 00".replace(" ", "")))

    def test_itemtypes_wins_when_in_both(self):
        # 'axe' is weapons[1] AND itemtypes[28]: the exe checks types first
        self.assertEqual(compile_input("axe", POOL1),
                         bytes.fromhex("02001c0000000000"))

    def test_any_with_tags(self):
        self.assertEqual(compile_input('"any,rar,nos"', POOL1),
                         bytes.fromhex("0500ffff00000600"))
        self.assertEqual(compile_input('"any,sock"', POOL1),
                         bytes.fromhex("0900ffff00000000"))

    def test_qty_and_quality(self):
        self.assertEqual(compile_input('"rin,mag,qty=3"', POOL1),
                         bytes.fromhex("01000a0200000403"))
        self.assertEqual(compile_input('"weap,bas,uni"', POOL1)
                         if False else compile_input('"axe,bas,uni"', POOL1),
                         bytes.fromhex("02011c0000000700"))

    def test_upgrade_flags_high_byte(self):
        # itemtypes-resolved code: flags = 2|0x80; items codes give 0x81
        self.assertEqual(compile_input('"axe,mag,upg"', POOL1),
                         bytes.fromhex("82001c0000000400"))

    def test_unique_name(self):
        # len>=5 skips pool lookups; unique adds 0x40, q=7, id=row+1,
        # index = base item's items code
        self.assertEqual(compile_input("The Stone of Jordan", POOL1),
                         bytes.fromhex("41000a027b000700"))

    def test_unknown_tag_stops(self):
        # 'zzz' is unknown: the scan stops BEFORE a later valid tag
        self.assertEqual(compile_input('"any,zzz,mag"', POOL1),
                         bytes.fromhex("0100ffff00000000"))

    def test_empty_and_quotes_only(self):
        self.assertEqual(compile_input("", POOL1), b"\0" * 8)
        self.assertEqual(compile_input('""', POOL1), b"\0" * 8)
        self.assertEqual(compile_input(None, POOL1), b"\0" * 8)

    def test_no_match_writes_nothing(self):
        self.assertEqual(compile_input('"zzz,mag"', POOL1), b"\0" * 8)


class OutputGrammar(unittest.TestCase):
    def test_bare_items_code(self):
        pools = dict(POOL1)
        self.assertEqual(compile_output("rin", pools)[:10],
                         bytes.fromhex("00000a0200000000fc00"))

    def test_usetype_useitem(self):
        self.assertEqual(compile_output('"usetype,mag"', POOL1)[6:9],
                         bytes.fromhex("04 00 ff".replace(" ", "")))
        self.assertEqual(compile_output('"useitem"', POOL1)[8],
                         0xFE)

    def test_portals(self):
        self.assertEqual(compile_output("Cow Portal", POOL1)[8], 1)
        self.assertEqual(compile_output("Pandemonium Portal", POOL1)[8], 2)
        self.assertEqual(compile_output("Pandemonium Finale Portal",
                                        POOL1)[8], 3)

    def test_flags_word(self):
        # mod+exc = 0x8081 -> bytes 81 80? no: 1|0x80 = 0x81 (little endian)
        self.assertEqual(compile_output('"useitem,mod,exc"', POOL1)[0:2],
                         b"\x81\x00")
        # mod+eli = 1|0x100 = 0x101 -> 01 01
        self.assertEqual(compile_output('"useitem,mod,eli"', POOL1)[0:2],
                         b"\x01\x01")
        # rep+rch = 0x600 -> 00 06
        self.assertEqual(compile_output('"useitem,rep,rch,qty=255"',
                                        POOL1)[0:2], b"\x00\x06")
        self.assertEqual(compile_output('"useitem,rep,rch,qty=255"',
                                        POOL1)[7], 0xFF)

    def test_sock_seeds_qty(self):
        r = compile_output('"useitem,sock=1"', POOL1)
        self.assertEqual(r[0], 0x02)
        self.assertEqual(r[7], 0x01)
        self.assertEqual(r[8], 0xFE)

    def test_crafted_quality_eight(self):
        self.assertEqual(compile_output('"usetype,crf"', POOL1)[6], 8)

    def test_pre_suf_packing(self):
        r = compile_output('"amu,mag,pre=331"', POOL1)
        self.assertEqual(r[0x0C:0x0E], struct.pack("<H", 331))
        r = compile_output('"amu,mag,pre=331,suf=162"', POOL1)
        self.assertEqual(r[0x0C:0x0E], struct.pack("<H", 331))
        self.assertEqual(r[0x12:0x14], struct.pack("<H", 162))
        # two pre= tags pack successively
        r = compile_output('"amu,mag,pre=10,pre=20"', POOL1)
        self.assertEqual(r[0x0C:0x0E], struct.pack("<H", 10))
        self.assertEqual(r[0x0E:0x10], struct.pack("<H", 20))

    def test_itemtypes_code_output_fd(self):
        # outputs resolve ITEMS first; 'axe' is not in POOL1.items, so it
        # takes the itemtypes branch: 0xFD with the itemtypes index
        r = compile_output('"axe,mag"', POOL1)
        self.assertEqual(r[2:4], struct.pack("<H", 28))
        self.assertEqual(r[8], 0xFD)
        pools = dict(POOL1)
        self.assertEqual(compile_output('"weap,mag"', pools)[8], 0x00)  # miss

    def test_unique_output_extras(self):
        r = compile_output("The Stone of Jordan", POOL1)
        self.assertEqual(r[0:2], b"\x08\x00")          # flags |8
        self.assertEqual(r[2:4], struct.pack("<H", 522))  # rin
        self.assertEqual(r[4:6], struct.pack("<H", 123))  # row+1
        self.assertEqual(r[6], 7)                       # qual unique
        self.assertEqual(r[8], 0xFC)
        self.assertEqual(r[0xB], 1)                     # lvl byte

    def test_mod_slots_untouched(self):
        # the callback does NOT write the mod -1 slots (mod columns do)
        self.assertEqual(compile_output('"usetype,mag"', POOL1)[24:28],
                         b"\x00\x00\x00\x00")


# ---------------------------------------------------------------------
# Layer 2 — real tier: both implementations vs the reference payload
# ---------------------------------------------------------------------

def _first_existing(*paths: Path) -> Path | None:
    for p in paths:
        if p.is_file():
            return p
    return None


class RealTier(unittest.TestCase):
    ref = _first_existing(LANE / "cubemain_ref.bin", BINS / "cubemain.bin")
    txt = _first_existing(LANE / "cubemain.txt",
                          EXTRACT / "data__global__excel__cubemain.txt")
    cem = CEMIT / "cubemain.bin"

    def setUp(self):
        if self.ref is None or self.txt is None:
            self.skipTest("real cubemain reference/txt not staged")

    def test_python_matches_reference(self):
        pools = build_pools(EXTRACT)
        got = compile_table(self.txt, pools)
        ref = self.ref.read_bytes()
        self.assertEqual(len(got), len(ref),
                         "size: py=%d ref=%d" % (len(got), len(ref)))
        if got != ref:
            for i, (a, b) in enumerate(zip(got, ref)):
                if a != b:
                    self.fail("first diff @0x%x py=%02x ref=%02x"
                              % (i, a, b))
        self.assertEqual(got, ref)

    def test_c_emission_matches_reference_and_python(self):
        """The cross-check row: C compiler emission, Python emission and
        the real 1.14b payload must be three-way identical."""
        if not self.cem.is_file():
            self.skipTest("C emission not staged (run the C harness once)")
        pools = build_pools(EXTRACT)
        py = compile_table(self.txt, pools)
        c = self.cem.read_bytes()
        ref = self.ref.read_bytes()
        self.assertEqual(len(c), len(ref), "C size vs reference")
        self.assertEqual(c, ref, "C emission vs reference")
        self.assertEqual(py, c, "python vs C emission")
        print("  cross-check: python == C == reference (%d bytes, "
              "151 records)" % len(ref))

    def test_record_count_and_stride(self):
        ref = self.ref.read_bytes()
        count = struct.unpack_from("<I", ref, 0)[0]
        self.assertEqual(count, 151)
        self.assertEqual(len(ref), 4 + count * STRIDE)


if __name__ == "__main__":
    unittest.main(verbosity=2)
