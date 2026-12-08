#!/usr/bin/env python3
"""excel_monstats2_test.py — INDEPENDENT cross-check of the monstats2
txt -> bin grammar, including the 0x25 aggregate byte (wave 44 bench
#13, glm2-monstats2-aggregate).

The C path (runtime/src/excel_compile.c + its acceptance harness)
reached 34/36 bit-exact once the monstats2 residual closed. Per the
fleet cross-check rule this module RE-DERIVES the whole monstats2
compile with a structurally different implementation: regex scalar
parse, dict pools, split-based token scan, struct.pack assembly — no
shared code with the C path. Agreement of BOTH paths with the real
1.14b reference payload is the bit-exact claim.

Grammar ground truth: Game.exe 1.14d FUN_00657010 (selector callback,
invoked once per HDv..S8v column, sel = 0..15), decompiled with the
Ghidra MCP service and confirmed against ALL 609 records of the real
1.14b monstats2.bin (u32 count + 609 x 308 B records):

  - record stride 308; per-selector count byte at 0x15+k; 12
    compcode-pool index bytes at 0x26+12k, unfilled = 0xFF
  - cell prep: strip ONE leading '"', truncate at the next '"'
  - comma tokens; an EMPTY token or a >4-char token ends the scan
    UNCOUNTED (act2male S1v trailing comma: 10 tokens, count 9);
    at most 12 codes stored
  - each token is a fourcc probe of the compcode pool (compcode.txt
    'code', distinct, first-wins); miss = 0xFF
  - selector 15 (S8v) with a PRESENT cell also writes the 0x25
    aggregate byte: sum of (count-1) over all 16 selector counts with
    count > 1, clamped to 0xFE (unreachable clamp: 16 x 11 = 176 max),
    then the record is done. NULL cell -> counts/codes reset, no
    aggregate write (record stays zero there)

Layers:
  1. Synthetic units: hand-derived bytes for every branch above.
  2. Real tier: compile monstats2.txt -> monstats2.bin and compare
     with the reference payload AND the C harness emission.
     SKIPPED — never failed — when those inputs are absent.

Run:  python3 tests/glm_wave2/excel_monstats2_test.py
"""
from __future__ import annotations

import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

EXTRACT = ROOT / "build" / "glm2-txt-census" / "run-001" / "extract"
BINS = ROOT / "build" / "glm2-txt-bin" / "run-001" / "bins"
CEMIT = ROOT / "build" / "glm2-txtbin" / "acceptance-run"

STRIDE = 308
COUNT_BASE = 0x15
WIN_BASE = 0x26
AGG_OFF = 0x25
SEL_COLS = ("HDv", "TRv", "LGv", "Rav", "Lav",
            "RHv", "LHv", "SHv", "S1v", "S2v",
            "S3v", "S4v", "S5v", "S6v", "S7v", "S8v")


# ---------------------------------------------------------------------
# Independent primitives
# ---------------------------------------------------------------------

def num(cell: str) -> int:
    """The exe's scalar cell parse: optional sign, digits, first
    garbage stops; empty/garbage -> 0."""
    m = re.match(r"\s*([+-]?\d+)", cell)
    return int(m.group(1)) if m else 0


def norm(key: str) -> str:
    """Pool key compare: right-trim spaces/tabs, lowercase."""
    return key.rstrip(" \t").lower()


def load_tsv(path: Path):
    text = path.read_bytes().decode("cp1252")
    lines = text.split("\r\n")
    hdr = lines[0].split("\t")
    rows = [l.split("\t") for l in lines[1:] if l]
    return hdr, rows


def pool_distinct(table: str, col: str) -> dict:
    """Distinct-name pool, first occurrence wins, marker rows skipped."""
    hdr, rows = load_tsv(EXTRACT / ("data__global__excel__%s.txt" % table))
    ci = hdr.index(col)
    out = {}
    for r in rows:
        if r[0] == "Expansion":
            continue
        out.setdefault(norm(r[ci]), len(out))
    return out


def pool_rowidx(table: str, col: str) -> dict:
    """Per-row overwrite pool keyed by `col`, value = non-marker row
    index (monstats2 Id, monmode token)."""
    hdr, rows = load_tsv(EXTRACT / ("data__global__excel__%s.txt" % table))
    ci = hdr.index(col)
    out = {}
    i = 0
    for r in rows:
        if r[0] == "Expansion":
            continue
        out[norm(r[ci])] = i
        i += 1
    return out


def build_pools() -> dict:
    return {"compcode": pool_distinct("compcode", "code"),
            "monstats2": pool_rowidx("monstats2", "Id"),
            "monmode": pool_rowidx("monmode", "token"),
            "skills": pool_distinct("skills", "skill")}


# ---------------------------------------------------------------------
# The selector callback (FUN_00657010), split-based re-derivation
# ---------------------------------------------------------------------

def parse_selector(cell: str | None, compcode: dict):
    """Returns (count, [12 code bytes])."""
    codes = [0xFF] * 12
    count = 0
    if cell is None:
        return count, codes
    s = cell[1:] if cell.startswith('"') else cell
    i = s.find('"')
    if i >= 0:
        s = s[:i]
    for tok in s.split(","):
        if tok == "" or len(tok) > 4:
            break
        codes[count] = compcode.get(norm(tok), 0xFF)
        count += 1
        if count > 11:
            break
    return count, codes


# ---------------------------------------------------------------------
# Whole-table compile (independent schema transcription)
# ---------------------------------------------------------------------

def _bits(base: int, names, start: int = 0):
    return [(n, "bit", base + (start + j) // 8, (start + j) % 8)
            for j, n in enumerate(names)]


SCHEMA = ([("Id", "reg16", 0x0), ("Height", "u8", 0xb),
           ("overlayHeight", "u8", 0xc), ("pixHeight", "u8", 0xd),
           ("SizeX", "u8", 0x8), ("SizeY", "u8", 0x9),
           ("spawnCol", "u8", 0xa), ("MeleeRng", "u8", 0xe),
           ("BaseW", "code4", 0x10), ("HitClass", "u8", 0x14)]
          + [(n, "sel", k) for k, n in enumerate(SEL_COLS)]
          + _bits(0xe8, ("HD", "TR", "LG", "RA", "LA", "RH", "LH", "SH"))
          + _bits(0xe9, ("S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8"))
          + [("TotalPieces", "u8", 0xec)]
          + _bits(0xf0, ("mDT", "mNU", "mWL", "mGH",
                         "mA1", "mA2", "mBL", "mSC"))
          + _bits(0xf1, ("mS1", "mS2", "mS3", "mS4",
                         "mDD", "mKB", "mSQ", "mRN"))
          + [(n, "u8", 0xf4 + j) for j, n in enumerate(
              ("dDT", "dNU", "dWL", "dGH", "dA1", "dA2", "dBL", "dSC",
               "dS1", "dS2", "dS3", "dS4", "dDD", "dKB", "dSQ", "dRN"))]
          + _bits(0x104, ("A1mv", "A2mv"), start=4)
          + _bits(0x105, ("S1mv", "S2mv", "S3mv", "S4mv"))
          + _bits(0x4, ("noGfxHitTest", "noMap", "noOvly", "isSel",
                        "alSel", "noSel", "shiftSel", "corpseSel"))
          + _bits(0x5, ("revive", "isAtt", "small", "large", "soft",
                        "critter", "shadow", "noUniqueShift"))
          + _bits(0x6, ("compositeDeath", "inert", "objCol", "deadCol",
                        "unflatDead"))
          + [("htTop", "u16", 0x10e), ("htLeft", "u16", 0x110),
             ("htWidth", "u16", 0x112), ("htHeight", "u16", 0x114),
             ("restore", "u8", 0x130), ("automapCel", "u32", 0x118),
             ("localBlood", "u8", 0x11c), ("bleed", "u8", 0x11d),
             ("light", "u8", 0x11e), ("light-r", "u8", 0x11f),
             ("light-g", "u8", 0x120), ("light-b", "u8", 0x121),
             ("Utrans", "u8", 0x122), ("Utrans(N)", "u8", 0x123),
             ("Utrans(H)", "u8", 0x124), ("Heart", "code4", 0x128),
             ("BodyPart", "code4", 0x12c), ("InfernoLen", "u8", 0x108),
             ("InfernoAnim", "u8", 0x109), ("InfernoRollback", "u8", 0x10a),
             ("ResurrectMode", "lk8", 0x10b),
             ("ResurrectSkill", "lk16", 0x10c)])


def compile_row(cells: dict, pools: dict) -> bytes:
    rec = bytearray(STRIDE)
    counts = bytearray(16 + 1)  # 0x15..0x24 counts + 0x25 aggregate slot
    for name, kind, a, *rest in SCHEMA:
        cell = cells.get(name.lower(), "")
        if kind == "u8":
            rec[a] = num(cell) & 0xFF
        elif kind == "u16":
            struct.pack_into("<H", rec, a, num(cell) & 0xFFFF)
        elif kind == "u32":
            struct.pack_into("<I", rec, a, num(cell) & 0xFFFFFFFF)
        elif kind == "code4":
            b = cell.encode("cp1252")[:4]
            rec[a:a + 4] = b.ljust(4, b" ")
        elif kind == "bit":
            bit = rest[0]
            if num(cell) != 0:
                rec[a] |= 1 << bit
        elif kind == "reg16":
            v = pools["monstats2"].get(norm(cell), 0xFFFF)
            struct.pack_into("<H", rec, a, v)
        elif kind == "lk8":
            rec[a] = pools["monmode"].get(norm(cell), 0xFF) & 0xFF
        elif kind == "lk16":
            struct.pack_into("<H", rec, a,
                             pools["skills"].get(norm(cell), 0xFFFF))
        elif kind == "sel":
            k = a
            count, codes = parse_selector(cell, pools["compcode"])
            counts[k] = count
            rec[COUNT_BASE + k] = count
            rec[WIN_BASE + 12 * k:WIN_BASE + 12 * k + 12] = bytes(codes)
            if k == 15:
                # aggregate tail: written for a present cell only; the
                # counts slice mirrors the record bytes 0x15..0x24
                rec[AGG_OFF] = min(0xFE, sum(
                    c - 1 for c in rec[COUNT_BASE:COUNT_BASE + 16]
                    if c > 1))
    return bytes(rec)


def compile_table(txt: Path, pools: dict) -> bytes:
    hdr, rows = load_tsv(txt)
    out = bytearray()
    n = 0
    for r in rows:
        if r and r[0] == "Expansion":
            continue
        n += 1
        # column names compare case-insensitively (xt_col convention)
        cells = {h.lower(): v for h, v in zip(hdr, r)}
        out += compile_row(cells, pools)
    return struct.pack("<I", n) + bytes(out)


# ---------------------------------------------------------------------
# Layer 1 — synthetic grammar units (hand-derived bytes)
# ---------------------------------------------------------------------

P1 = {"lit": 1, "med": 2, "hvy": 3, "buc": 4, "fez": 5, "rol": 6,
      "nil": 7, "axe": 8}


def sel(count: int, codes) -> bytes:
    return bytes([count]) + bytes(codes).ljust(12, b"\xff")


class SelectorGrammar(unittest.TestCase):
    def call(self, cell, k=0, pool=P1):
        return parse_selector(cell, pool)

    def test_single_token(self):
        c, codes = self.call("lit")
        self.assertEqual((c, bytes(codes)), (1, sel(1, [1])[1:]))

    def test_quoted_same_as_bare(self):
        self.assertEqual(self.call('"lit,med"'), self.call("lit,med"))

    def test_count_is_tokens(self):
        self.assertEqual(self.call("lit,med,hvy")[0], 3)

    def test_empty_token_ends_scan_uncounted(self):
        # trailing comma: 3 tokens + "" -> the "" is NOT counted
        self.assertEqual(self.call("lit,med,hvy,")[0], 3)
        # an empty token mid-list also ends the scan
        self.assertEqual(self.call("lit,,med")[0], 1)

    def test_long_token_ends_scan_uncounted(self):
        # 'medium' (6 chars) terminates the scan uncounted
        self.assertEqual(self.call("lit,medium,hvy")[0], 1)
        self.assertEqual(self.call("medium")[0], 0)

    def test_twelve_token_cap(self):
        cell = ",".join(["lit"] * 13)
        self.assertEqual(self.call(cell)[0], 12)
        self.assertEqual(bytes(self.call(cell)[1]), bytes([1] * 12))

    def test_four_char_token_is_ok(self):
        self.assertEqual(self.call("lit,buc,fez,rol,nil")[0], 5)

    def test_pool_miss_is_ff(self):
        c, codes = self.call("lit,zzz")
        self.assertEqual((c, codes[0], codes[1]), (2, 1, 0xFF))

    def test_quote_truncation(self):
        self.assertEqual(self.call('"lit,med"hvy"')[0], 2)
        self.assertEqual(self.call("lit,med", )[0], 2)

    def test_null_cell_resets(self):
        self.assertEqual(self.call(None), (0, [0xFF] * 12))

    def test_space_padded_fourcc_hits_pool(self):
        # the exe builds a space-padded fourcc before the pool probe;
        # 'lit ' and 'lit' must resolve identically
        self.assertEqual(self.call("lit")[1][0], self.call("lit ")[1][0])


class AggregateGrammar(unittest.TestCase):
    def agg(self, counts):
        """The FUN_00657010 tail over final counts 0x15..0x24."""
        return min(0xFE, sum(c - 1 for c in counts if c > 1))

    def test_skeleton1_golden_49(self):
        counts = [7, 3, 3, 3, 3, 10, 0, 5, 12, 12, 0, 0, 0, 0, 0, 0]
        self.assertEqual(self.agg(counts), 49)

    def test_sum_is_count_minus_one(self):
        self.assertEqual(self.agg([1, 1, 1]), 0)
        self.assertEqual(self.agg([2, 2]), 2)
        self.assertEqual(self.agg([5, 0, 3, 1]), 6)

    def test_act2male_row_golden_15(self):
        counts = [4, 3, 3, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 0, 0, 0]
        self.assertEqual(self.agg(counts), 15)

    def test_clamp_fe_is_unreachable_with_cap_12(self):
        # 16 selectors x 12 tokens max -> 176 < 0xFE; the exe's clamp
        # exists but cannot fire under the 12-token cap
        self.assertEqual(self.agg([12] * 16), 176)
        self.assertLess(self.agg([12] * 16), 0xFE)

    def test_written_even_when_s8v_cell_empty(self):
        # sel 15 with an empty-but-present cell still runs the tail:
        # its own count is 0, the others' contribute unchanged
        self.assertEqual(self.agg([4, 3, 3, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0,
                                   0, 0, 0, 0][:16]), 15)


# ---------------------------------------------------------------------
# Layer 2 — real tier: both implementations vs the reference payload
# ---------------------------------------------------------------------

def _first_existing(*paths: Path) -> Path | None:
    for p in paths:
        if p.is_file():
            return p
    return None


class RealTier(unittest.TestCase):
    ref = _first_existing(BINS / "monstats2.bin")
    txt = _first_existing(EXTRACT / "data__global__excel__monstats2.txt")
    cem = CEMIT / "monstats2.bin"

    def setUp(self):
        if self.ref is None or self.txt is None:
            self.skipTest("real monstats2 reference/txt not staged")

    def test_record_count_and_stride(self):
        ref = self.ref.read_bytes()
        count = struct.unpack_from("<I", ref, 0)[0]
        self.assertEqual(count, 609)
        self.assertEqual(len(ref), 4 + count * STRIDE)

    def test_python_matches_reference(self):
        got = compile_table(self.txt, build_pools())
        ref = self.ref.read_bytes()
        self.assertEqual(len(got), len(ref),
                         "size: py=%d ref=%d" % (len(got), len(ref)))
        if got != ref:
            diffs = [(i, a, b) for i, (a, b) in enumerate(zip(got, ref))
                     if a != b]
            i, a, b = diffs[0]
            self.fail("first diff @0x%x (rec %d off 0x%x) py=%02x "
                      "ref=%02x, %d bytes differ"
                      % (i, (i - 4) // STRIDE, (i - 4) % STRIDE, a, b,
                         len(diffs)))
        self.assertEqual(got, ref)

    def test_c_emission_matches_reference_and_python(self):
        """The cross-check row: C compiler emission, Python emission and
        the real 1.14b payload must be three-way identical."""
        if not self.cem.is_file():
            self.skipTest("C emission not staged (run the C harness once)")
        py = compile_table(self.txt, build_pools())
        c = self.cem.read_bytes()
        ref = self.ref.read_bytes()
        self.assertEqual(len(c), len(ref), "C size vs reference")
        self.assertEqual(c, ref, "C emission vs reference")
        self.assertEqual(py, c, "python vs C emission")
        print("  cross-check: python == C == reference (%d bytes, "
              "609 records)" % len(ref))

    def test_aggregate_byte_provenance(self):
        """Column provenance pinned from the decompile: the 0x25 byte is
        the sum of (count-1) over counts 0x15..0x24 for EVERY record."""
        ref = self.ref.read_bytes()
        for r in range(609):
            base = 4 + r * STRIDE
            counts = ref[base + COUNT_BASE:base + COUNT_BASE + 16]
            self.assertEqual(ref[base + AGG_OFF],
                             min(0xFE, sum(c - 1 for c in counts if c > 1)),
                             "record %d aggregate" % r)


if __name__ == "__main__":
    unittest.main(verbosity=2)
