#!/usr/bin/env python3
"""excel_microdigs_test.py — INDEPENDENT cross-check of the recovered
decimal fold parse (the excel->bin microdigs lane, wave 44 bench #33).

Closes the last two named excel->bin residuals, which share ONE root
cause: the exe's decimal conversion is NOT atol-like. Game.exe 1.14d
FUN_006bd780 numeric case (disassembly 0x006bde15..0x006bde31) folds
EVERY byte up to the NUL — acc = acc*10 + (signed char)c - '0', 32-bit
wraparound, no whitespace skip / digit filter / '+' rule — and a single
leading '-' negates the whole fold (0x006bde39/0x006bde3e). The write
dispatch (0x006bde4f/0x006bde56 via jump table 0x006be0f4 / index bytes
0x006be10c) stores that value per descriptor type: 2/8 int, 3 word,
4/6 byte (0x006bde06), 5 conditional byte (0x006bde64), 26 bit
set/clear (0x006bde7c) through 0x00410b10/0x00410b50 with mask tables
0x006ce268/0x006ce2e8 (byte dst + aux>>3, bit aux&7).

The two residuals, both ' ' cells folding to -16 (nonzero):
  - misc rec45-47 TMogMin/TMogMax (type 6, bytes 0x13a/0x13b):
    (char)-16 = 0xF0 = 240 -> 6 bytes
  - skills rec159 MaggotEgg 'scroll' (type 26, aux 36 -> bit 4 of
    byte 0x8): fold != 0 -> SET bit -> 0x10 -> 1 byte (the 'warp'
    column was never involved; its cells fold identically to atol)

Layers:
  1. Synthetic units: hand-derived fold values from the disassembly,
     and the bit set/clear rule.
  2. THE CENSUS: fold vs atol over every numeric-bound cell (descriptor
     types 2/3/4/6/8/26) of all 36 registry tables, schemas parsed
     independently out of excel_compile.c — proves exactly seven cells
     read differently, the seven residual bytes.
  3. Real tier (SKIPPED, never failed, when build data is absent):
     per-record provenance for misc bytes 0x13a/0x13b (all 151
     records) and skills byte 0x8 (all 357 records) against BOTH the
     real 1.14b reference payloads and the C harness emission —
     the fleet three-way python == C == reference row.

Run:  python3 tests/glm_wave2/excel_microdigs_test.py
"""
from __future__ import annotations

import hashlib
import os
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

EXTRACT = ROOT / "build" / "glm2-txt-census" / "run-001" / "extract"
BINS = ROOT / "build" / "glm2-txt-bin" / "run-001" / "bins"
CEMIT = ROOT / "build" / "glm2-txtbin" / "acceptance-run"
REGISTRY = ROOT / "runtime" / "src" / "excel_compile.c"

U32 = 1 << 32


def fold(s: str | None) -> int:
    """The exe's fold conversion, structurally independent of the C
    implementation (signed-char fold, single leading '-', u32 wrap)."""
    if s is None:
        return 0
    acc = 0
    body = s[1:] if s.startswith("-") else s
    for ch in body:
        code = ord(ch) - 128 if ord(ch) >= 128 else ord(ch)  # MOVSX
        acc = (acc * 10 + code - 48) % U32
    if s.startswith("-"):
        acc = (-acc) % U32
    return acc - U32 if acc >= (1 << 31) else acc


def atol(s: str | None) -> int:
    """The pre-microdigs model (excel_compile.c xc_parse_ll)."""
    if s is None:
        return 0
    i = 0
    while i < len(s) and s[i] in " \t":
        i += 1
    neg = False
    if i < len(s) and s[i] in "+-":
        neg = s[i] == "-"
        i += 1
    v = 0
    while i < len(s) and "0" <= s[i] <= "9":
        v = v * 10 + (ord(s[i]) - 48)
        i += 1
    return -v if neg else v


def registry_schemas() -> dict[str, list[dict]]:
    """Parse the 36-table schema registry out of excel_compile.c.
    Independent of the C compile path (regex over the transcription)."""
    src = REGISTRY.read_text()
    blocks = dict(re.findall(
        r"static const d2r_xc_col (k_cols_\w+)\[\] = \{(.*?)\n\};",
        src, re.S))
    schemas: dict[str, list[dict]] = {}
    for cols_name, block in blocks.items():
        cols = []
        for m in re.finditer(
                r'XC_C\("([^"]*)",\s*(\d+),\s*(\d+),\s*(0x[0-9a-fA-F]+|\d+)'
                r",\s*(\d+),\s*(0x[0-9a-fA-F]+|\d+),\s*(\d+)\)", block):
            cols.append({"name": m.group(1), "type": int(m.group(2)),
                         "aux": int(m.group(3)), "off": int(m.group(4), 0),
                         "width": int(m.group(5))})
        schemas[cols_name] = cols
    tab2cols = re.findall(
        r'\{\s*"(\w+)",\s*\d+,\s*(k_cols_\w+)\s*\}',
        re.search(r"static const d2r_xc_schema k_schemas\[\] = \{(.*?)\n\};",
                  src, re.S).group(1))
    assert len(tab2cols) == 36, len(tab2cols)
    return {t: schemas[c] for t, c in tab2cols}


def bind(headers: list[str], name: str) -> int:
    """xc_bind_header: case-insensitive, first match wins."""
    low = name.lower()
    for i, h in enumerate(headers):
        if h is not None and h.lower() == low:
            return i
    return -1


def load(table: str) -> tuple[list[str], list[list[str | None]]]:
    rows = [ln.rstrip("\n").split("\t") for ln in
            (EXTRACT / ("data__global__excel__%s.txt" % table))
            .read_text(errors="replace").splitlines()]
    headers = rows[0]
    body = [r if r else [] for r in rows[1:]]
    body = [r for r in body if not (r and r[0] == "Expansion")]
    return headers, body


def cell(row: list[str], idx: int) -> str | None:
    return row[idx] if idx < len(row) else None


def payload(path: Path) -> bytes:
    b = path.read_bytes()
    n = struct.unpack("<I", b[:4])[0]
    return b


class FoldUnits(unittest.TestCase):
    """Layer 1 — hand-derived from the disassembly."""

    VECTORS = [
        ("", 0),                # NUL at once
        (" ", -16),             # 0x20 - 0x30: THE residual cell
        ("5", 5), ("12", 12),
        ("-5", -5),             # leading '-' skips one char, negates
        ("-", 0),
        ("+5", -45),            # no '+' rule: 0x2b-0x30 = -5 folds first
        (" 12", -1588),         # fold continues through whitespace
        ("--1", 29),            # '-' folds as -3, then negated
        ("4294967296", 0),      # 2^32 wraps to 0 in the u32 accumulator
        ("99999999999", 1215752191),
        ("0", 0),
    ]

    def test_fold_vectors(self):
        for cell_text, want in self.VECTORS:
            self.assertEqual(fold(cell_text), want, repr(cell_text))

    def test_byte_write_shape(self):
        # 0x006bde06: rec[off] = (char)acc — ' ' stores 0xF0 = 240
        self.assertEqual(fold(" ") & 0xFF, 0xF0)

    def test_bit_shape(self):
        # 0x006bde7c: acc != 0 sets bit (aux&7) of byte dst + aux>>3,
        # acc == 0 clears it; distinct descriptors touch distinct bits.
        b = 0
        for nonzero, bit in ((True, 4), (True, 6), (False, 4), (True, 3)):
            if nonzero:
                b |= 1 << bit
            else:
                b &= ~(1 << bit) & 0xFF
        self.assertEqual(b, 0x48)  # scroll set, warp set, scroll cleared,
        #                            general set -> 0x40 | 0x08


class FoldCensus(unittest.TestCase):
    """Layer 2 — exactly seven cells of 279,724 fold differently."""

    NUMERIC = {2, 3, 4, 6, 8, 26}

    def test_exactly_seven_residual_cells(self):
        schemas = registry_schemas()
        diffs = []
        scanned = 0
        for table, cols in schemas.items():
            headers, rows = load(table)
            for col in cols:
                if col["type"] not in self.NUMERIC:
                    continue
                idx = bind(headers, col["name"])
                if idx < 0:
                    continue
                for ri, row in enumerate(rows):
                    scanned += 1
                    c = cell(row, idx)
                    a, f = atol(c), fold(c)
                    if col["type"] == 26:
                        if (a != 0) != (f != 0):
                            diffs.append((table, ri, col["name"], c))
                    else:
                        mask = (1 << (8 * col["width"])) - 1
                        if (a & mask) != (f & mask):
                            diffs.append((table, ri, col["name"], c))
        self.assertEqual(scanned, 279724, "numeric-bound cell count")
        self.assertEqual(diffs, [
            ("skills", 159, "scroll", " "),
            ("misc", 45, "TMogMin", " "),
            ("misc", 46, "TMogMin", " "),
            ("misc", 47, "TMogMin", " "),
            ("misc", 45, "TMogMax", " "),
            ("misc", 46, "TMogMax", " "),
            ("misc", 47, "TMogMax", " "),
        ], "the fold rule must change EXACTLY the seven residual cells")

    def test_warp_never_involved(self):
        # The formula lane's named guess ('warp' bit source) is refuted:
        # warp cells are 355 x '' + 2 x '1' — every one reads the same
        # under fold and atol, so the registry type-26 writer was and is
        # exact for warp; the bit-4 source is scroll's ' '.
        headers, rows = load("skills")
        idx = bind(headers, "warp")
        self.assertGreaterEqual(idx, 0)
        cells = [cell(r, idx) for r in rows]
        self.assertEqual(cells.count(" "), 0, "no whitespace warp cells")
        self.assertEqual(
            [(fold(c) != 0) for c in cells],
            [(atol(c) != 0) for c in cells], "warp nonzero-ness identical")


@unittest.skipUnless(BINS.is_dir(), "reference bins not staged")
class RealTier(unittest.TestCase):
    """Layer 3 — per-record three-way python == C == reference."""

    @classmethod
    def setUpClass(cls):
        cls.schemas = registry_schemas()

    @staticmethod
    def _load_bin(path: Path) -> bytes:
        b = path.read_bytes()
        n = struct.unpack("<I", b[:4])[0]
        stride = (len(b) - 4) // n
        assert 4 + n * stride == len(b)
        return b

    def _emit(self, table: str) -> bytes:
        return self._load_bin(BINS / ("%s.bin" % table))

    def _cemitted(self, table: str) -> bytes | None:
        p = CEMIT / ("%s.bin" % table)
        return self._load_bin(p) if p.exists() else None

    def test_misc_tmog_bytes_all_records(self):
        ref = self._emit("misc")
        cem = self._cemitted("misc")
        headers, rows = load("misc")
        cols = self.schemas["misc"]
        # ownership: only TMogMin/TMogMax may target 0x13a/0x13b
        for col in cols:
            span = range(col["off"], col["off"] + col["width"])
            if col["name"] not in ("TMogMin", "TMogMax"):
                self.assertNotIn(0x13A, span)
                self.assertNotIn(0x13B, span)
        i_min = bind(headers, "TMogMin")
        i_max = bind(headers, "TMogMax")
        self.assertGreaterEqual(i_min, 0)
        self.assertGreaterEqual(i_max, 0)
        count = struct.unpack("<I", ref[:4])[0]
        stride = (len(ref) - 4) // count
        self.assertEqual(count, len(rows))
        mism = []
        for ri, row in enumerate(rows):
            rec = ref[4 + ri * stride: 4 + (ri + 1) * stride]
            want0 = fold(cell(row, i_min)) & 0xFF
            want1 = fold(cell(row, i_max)) & 0xFF
            if rec[0x13A] != want0 or rec[0x13B] != want1:
                mism.append((ri, rec[0x13A], want0, rec[0x13B], want1))
        self.assertEqual(mism, [], "python fold model vs reference")
        self.assertEqual(ref[4 + 45 * stride + 0x13A], 0xF0)
        self.assertEqual(ref[4 + 45 * stride + 0x13B], 0xF0)
        if cem is not None:
            self.assertEqual(
                hashlib.sha256(cem).hexdigest(),
                hashlib.sha256(ref).hexdigest(),
                "C emission == reference (misc, whole file)")

    def test_skills_byte0x8_all_records(self):
        ref = self._emit("skills")
        cem = self._cemitted("skills")
        headers, rows = load("skills")
        cols = self.schemas["skills"]
        # the seven bit descriptors sharing record byte 0x8
        bits = [(c["name"], c["aux"] % 8) for c in cols
                if c["type"] == 26 and c["off"] == 0x8]
        self.assertEqual(len(bits), 7)
        self.assertEqual(sorted(b for _, b in bits), list(range(7)))
        self.assertIn(("scroll", 4), bits)
        binds = [(bind(headers, nm), b) for nm, b in bits]
        self.assertTrue(all(i >= 0 for i, _ in binds))
        count = struct.unpack("<I", ref[:4])[0]
        stride = (len(ref) - 4) // count
        self.assertEqual(count, len(rows))
        mism = []
        for ri, row in enumerate(rows):
            byte = 0
            for idx, bit in binds:
                if fold(cell(row, idx)) != 0:
                    byte |= 1 << bit
            if ref[4 + ri * stride + 0x8] != byte:
                mism.append((ri, ref[4 + ri * stride + 0x8], byte))
        self.assertEqual(mism, [], "python bit model vs reference")
        # the named residual row: rec159 MaggotEgg = 0x10 (scroll bit)
        self.assertEqual(ref[4 + 159 * stride + 0x8], 0x10)
        if cem is not None:
            self.assertEqual(
                hashlib.sha256(cem).hexdigest(),
                hashlib.sha256(ref).hexdigest(),
                "C emission == reference (skills, whole file)")

    def test_residual_bytes_before_after(self):
        # the documented before/after: 7 bytes at named offsets
        ref = self._emit("misc")
        count = struct.unpack("<I", ref[:4])[0]
        mstride = (len(ref) - 4) // count
        for ri in (45, 46, 47):
            self.assertEqual(ref[4 + ri * mstride + 0x13A], 240)
            self.assertEqual(ref[4 + ri * mstride + 0x13B], 240)
        sk = self._emit("skills")
        self.assertEqual(sk[4 + 159 * ((len(sk) - 4) // struct.unpack("<I", sk[:4])[0]) + 0x8], 0x10)


if __name__ == "__main__":
    unittest.main(verbosity=2)
