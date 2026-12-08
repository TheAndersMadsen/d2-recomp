#!/usr/bin/env python3
"""REAL level-preset data-wiring verification: Levels.txt / LvlPrest.txt /
LvlSub.txt from the game archives -> act-1 preset -> DS1 references resolved
to real DS1 files -> the landed C DS1 parser (runtime/src/ds1.c) vs an
independent Python reader, field-for-field (wave 44 glm2-drlg-preset-verify).

This is a DATA-VERIFICATION lane, not an engine lane: it verifies that the
excel data wiring (levels -> presets -> DS1 files) is real and that every
referenced DS1 parses cleanly with AGREEMENT between two independent
implementations.  No DRLG generation semantics are claimed.

Wiring model (named links only; column roles follow the self-describing txt
headers — docs/fleet/D2COMMON_SCHEMA.md covers 36 compiled tables but NOT
levels/lvlprest/lvlsub, stated as a gap in docs/fleet/DRLG_PRESET_VERIFY.md):

  chain A: LvlPrest.LevelId == Levels.Id (Levels.Act == 0) -> File1..File6
           are tileset-relative DS1 references (data\\global\\tiles\\...).
  chain B: Levels.SubType / SubTheme are row indices into LvlSub.txt
           (-1 = none; LvlSub ships no Id column) -> the row's File column
           is a DS1 reference.  Treated as CORROBORATED (every act-1 index
           lands in range and resolves to an existing DS1), not asserted as
           engine semantics.

Staging: `python3 tests/glm_wave2/drlg_preset_verify_test.py --stage` extracts
the tables and every referenced DS1 from priv/game/1.14d via tools/mpq.py
(precedence patch_d2 > d2exp > d2data, recorded per file) into
build/glm2-drlg-preset-verify/run-001/ (gitignored, READ-ONLY for the suite;
budget ~25 files / <1 MB).  Real-tier tests SKIP (never FAIL) when staging is
absent — the font-real-pair / d2s-real-verify convention.

Verification per referenced DS1:
  - a generated C harness links the LANDED runtime/src/ds1.c (gcc AND clang,
    -Wall -Wextra -Werror) and prints token-keyed TSV: every scalar field,
    every file-list string, every object/subgroup/npc/path record, and an
    FNV-1a-64 per parsed layer grid.
  - the independent Python reader below (documented layout, mirrors
    docs/reversing/MAP_ASSETS.md) parses the same bytes and must agree on
    EVERY field — scalars and records element-wise, grids by identical FNV.
  - tag consistency: file-list count == parsed strings, orientation bytes
    within the documented 0..25 domain, schema-consumed bytes within the
    documented tail tolerance, version/act histograms pinned.
  - determinism: gcc TSV == clang TSV == rerun TSV (repo-relative paths);
    headline counts and the whole-TSV FNV are pinned in REGRESSION_PINS.

No game bytes in tracked files: evidence is counts, hashes and path names
under build/ only.  Run: python3 tests/glm_wave2/drlg_preset_verify_test.py -v
"""
from __future__ import annotations

import csv
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT_BASE = REPO / "build" / "glm2-drlg-preset-verify"
STAGE = OUT_BASE / "run-001"
MPQ_TOOL = REPO / "tools" / "mpq.py"
GAME_DIR = REPO / "priv" / "game" / "1.14d"
ARCHIVES = ("patch_d2", "d2exp", "d2data")  # search precedence, newest first

# ---------------------------------------------------------------------------
# Independent Python DS1 reader (truth model).  Layout per
# docs/reversing/MAP_ASSETS.md and runtime/include/d2r/ds1.h; the tolerant
# tail semantics mirror runtime/src/ds1.c (group shortfall, absent trailing
# npc-count dword) so both parsers consume identically.
# ---------------------------------------------------------------------------

FNV_OFFSET = 0xCBF29CE484222325
FNV_PRIME = 0x100000001B3
MASK64 = (1 << 64) - 1
MASK32 = 0xFFFFFFFF

# Versions < 7 fold orientation bytes through this documented 25-entry table.
DIR_LOOKUP = (
    0x00, 0x01, 0x02, 0x01, 0x02, 0x03, 0x03, 0x05, 0x05, 0x06,
    0x06, 0x07, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E,
    0x0F, 0x10, 0x11, 0x12, 0x14,
)

# The two engine-tolerated tail overruns (runtime/src/ds1.c design notes):
# a substitution-group dword short-read (v13+ groups have 5 dwords) and the
# absent trailing npc-count dword.  Both cap how far `consumed` may pass EOF.
MAX_TAIL_OVERRUN = 20


def fnv1a64(data: bytes) -> int:
    h = FNV_OFFSET
    for b in data:
        h = ((h ^ b) * FNV_PRIME) & MASK64
    return h


def grid_fnv(words: list[int]) -> int:
    """FNV-1a-64 over the grid's u32 words as little-endian bytes."""
    return fnv1a64(b"".join(struct.pack("<I", w & MASK32) for w in words))


def u32(data: bytes, off: int) -> int | None:
    if off < 0 or off + 4 > len(data):
        return None
    return struct.unpack_from("<I", data, off)[0]


def i32(data: bytes, off: int) -> int | None:
    v = u32(data, off)
    return None if v is None else (v - (1 << 32) if v >= (1 << 31) else v)


class Ds1Error(Exception):
    pass


class Ds1:
    """Independent DS1 parse result. Grid word order: row-major cells."""

    def __init__(self) -> None:
        self.version = 0
        self.width = self.height = 0
        self.act = 0
        self.substitution_type = 0
        self.files: list[str] = []
        self.wall_count = self.floor_count = 0
        self.walls: list[list[int]] = []      # per wall layer
        self.orients: list[list[int]] = []    # per wall layer
        self.floors: list[list[int]] = []
        self.shadow: list[int] | None = None
        self.subst: list[int] | None = None
        self.objects: list[tuple[int, int, int, int, int]] = []
        self.subgroups: list[tuple[int, int, int, int, int]] = []
        self.npcs: list[tuple[int, int, list[tuple[int, int, int]]]] = []
        self.consumed = 0

    def grid(self, name: str) -> list[int]:
        table = {"shadow": self.shadow, "subst": self.subst}
        table.update({f"wall{i}": g for i, g in enumerate(self.walls)})
        table.update({f"orient{i}": g for i, g in enumerate(self.orients)})
        table.update({f"floor{i}": g for i, g in enumerate(self.floors)})
        return table[name]

    def stream_fnvs(self) -> dict[str, int]:
        return {name: grid_fnv(self.grid(name))
                for name in ([f"wall{i}" for i in range(len(self.walls))]
                             + [f"orient{i}" for i in range(len(self.orients))]
                             + [f"floor{i}" for i in range(len(self.floors))]
                             + (["shadow"] if self.shadow is not None else [])
                             + (["subst"] if self.subst is not None else []))}


def parse_ds1(data: bytes) -> Ds1:
    d = Ds1()
    if len(data) < 12:
        raise Ds1Error("truncated header")
    version = i32(data, 0)
    if version is None or not 1 <= version <= 18:
        raise Ds1Error(f"bad version {version}")
    d.version = version
    sw, sh = i32(data, 4), i32(data, 8)
    if sw is None or sh is None or sw < 0 or sh < 0:
        raise Ds1Error("bad size header")
    w, h = sw + 1, sh + 1
    if w > 4096 or h > 4096 or w * h > (1 << 20):
        raise Ds1Error("size beyond caps")
    d.width, d.height = w, h
    off = 12
    if version >= 8:
        act = i32(data, off)
        if act is None:
            raise Ds1Error("truncated act")
        d.act = act
        off += 4
    if version >= 10:
        st = i32(data, off)
        if st is None:
            raise Ds1Error("truncated substitution type")
        d.substitution_type = st
        off += 4
    if version >= 3:
        n = i32(data, off)
        if n is None or n < 0 or n > 1024:
            raise Ds1Error("bad file count")
        off += 4
        for _ in range(n):
            end = data.find(b"\0", off)
            if end < 0 or end - off >= 256:
                raise Ds1Error("bad file-list string")
            d.files.append(data[off:end].decode("latin-1"))
            off = end + 1
    if 9 <= version <= 13:
        if len(data) - off < 8:
            raise Ds1Error("truncated unknown-8")
        off += 8
    walls, floors = 1, 1
    have_subst = False
    if version < 4:
        walls = floors = 1
        have_subst = True  # fixed 5-stream schema
    else:
        v = i32(data, off)
        if v is None or v < 0 or v > 4:
            raise Ds1Error("bad wall count")
        walls = v
        off += 4
        if version >= 16:
            v = i32(data, off)
            if v is None or v < 0 or v > 2:
                raise Ds1Error("bad floor count")
            floors = v
            off += 4
        if version >= 10 and d.substitution_type in (1, 2):
            have_subst = True
    d.wall_count, d.floor_count = walls, floors
    cells = w * h

    def read_stream() -> list[int]:
        nonlocal off
        if len(data) - off < cells * 4:
            raise Ds1Error("truncated layer stream")
        words = list(struct.unpack_from(f"<{cells}I", data, off))
        off += cells * 4
        return words

    def fold(words: list[int]) -> list[int]:
        if version >= 7:
            return words
        return [((wd & ~0xFF)
                 | (DIR_LOOKUP[wd & 0xFF] if (wd & 0xFF) < 25 else wd & 0xFF))
                for wd in words]

    if version < 4:
        # wall1, floor1, orient1, subst, shadow — the fixed early schema.
        d.walls.append(read_stream())
        d.floors.append(read_stream())
        d.orients.append(fold(read_stream()))
        d.subst = read_stream()
        d.shadow = read_stream()
    else:
        for _ in range(walls):
            d.walls.append(read_stream())
            d.orients.append(fold(read_stream()))
        for _ in range(floors):
            d.floors.append(read_stream())
        d.shadow = read_stream()
        if have_subst:
            d.subst = read_stream()

    if version >= 3:
        n = i32(data, off)
        if n is None or n < 0 or n > 65536:
            raise Ds1Error("bad object count")
        off += 4
        for _ in range(n):
            rec = [i32(data, off + 4 * k) for k in range(5)]
            if any(v is None for v in rec):
                raise Ds1Error("truncated object")
            d.objects.append(tuple(rec))  # type: ignore[arg-type]
            off += 20

    if version >= 12 and have_subst:
        if version >= 18:
            if len(data) - off < 4:
                raise Ds1Error("truncated unknown2")
            off += 4
        n = i32(data, off)
        if n is None or n < 0 or n > 65536:
            raise Ds1Error("bad subgroup count")
        off += 4
        dwords = 5 if version >= 13 else 4
        for _ in range(n):
            rec = []
            for _k in range(dwords):
                v = i32(data, off)
                rec.append(0 if v is None else v)  # absent -> 0 (tolerant)
                off += 4
            if dwords == 4:
                rec.append(0)
            d.subgroups.append(tuple(rec))  # type: ignore[arg-type]

    if version > 14:
        n = 0
        if off < len(data):
            v = i32(data, off)
            if v is None:
                raise Ds1Error("truncated npc count")
            n = v
        off += 4
        if n < 0 or n > 4096:
            raise Ds1Error("bad npc count")
        stride = 12 if version > 15 else 8
        for _ in range(n):
            head = [i32(data, off), i32(data, off + 4), i32(data, off + 8)]
            if any(v is None for v in head):
                raise Ds1Error("truncated npc header")
            npaths, px, py = head
            off += 12
            if npaths < 0 or npaths > 256:
                raise Ds1Error("bad path count")
            paths = []
            for _p in range(npaths):
                x, y = i32(data, off), i32(data, off + 4)
                if x is None or y is None:
                    raise Ds1Error("truncated path")
                action = 0
                if version > 15:
                    action = i32(data, off + 8)
                    if action is None:
                        raise Ds1Error("truncated path action")
                paths.append((x, y, action))
                off += stride
            d.npcs.append((px, py, paths))
    d.consumed = off
    return d


# ---------------------------------------------------------------------------
# Synthetic fixtures (authored bytes only — no Blizzard data).
# ---------------------------------------------------------------------------

def _i32s(*values: int) -> bytes:
    return b"".join(struct.pack("<i", v) for v in values)


def _grid(words: list[int]) -> bytes:
    return b"".join(struct.pack("<I", w) for w in words)


def build_v3() -> tuple[bytes, dict]:
    """v3: fixed 5-stream schema (wall,floor,orient,subst,shadow), file list,
    objects, v<7 orientation fold."""
    w, h = 4, 3
    cells = w * h
    body = _i32s(3, w - 1, h - 1)          # version, stored w-1, h-1
    body += _i32s(2) + b"a.dt1\0b.tg1\0"   # file list
    body += _grid([0x1000005] * cells)     # wall1
    body += _grid([0x200000A] * cells)     # floor1
    body += _grid([5] * cells)             # orient1: raw byte 5 -> fold to 3
    body += _grid([7] * cells)             # subst
    body += _grid([0] * cells)             # shadow
    body += _i32s(2)                       # objects
    body += _i32s(1, 2, 3, 4, 5) + _i32s(6, 7, 8, 9, 10)
    want = dict(version=3, width=w, height=h, act=0, substitution_type=0,
                files=["a.dt1", "b.tg1"], wall_count=1, floor_count=1,
                orient_first=(DIR_LOOKUP[5],),
                objects=[(1, 2, 3, 4, 5), (6, 7, 8, 9, 10)],
                consumed_extra=0)
    return body, want


def build_v9() -> tuple[bytes, dict]:
    """v9: act field, no substitution-type field, 8 unknown bytes after the
    file list, two wall layers, one floor, no subst."""
    w, h = 2, 2
    cells = w * h
    body = _i32s(9, w - 1, h - 1, 0)       # version, sizes, act
    body += _i32s(1) + b"x.tg1\0"
    body += b"\0" * 8                      # v9-13 unknown bytes
    body += _i32s(2)                       # wall count (no floor count < v16)
    body += _grid([0x11] * cells) + _grid([9] * cells)   # wall0 + orient0
    body += _grid([0x22] * cells) + _grid([10] * cells)  # wall1 + orient1
    body += _grid([0x33] * cells) + _grid([0] * cells)   # floor0 + shadow
    body += _i32s(1) + _i32s(2, 3, 0, 1, 4)              # one object
    want = dict(version=9, width=w, height=h, act=0, substitution_type=0,
                files=["x.tg1"], wall_count=2, floor_count=1,
                orient_first=(9, 10),  # v>=7: no fold
                objects=[(2, 3, 0, 1, 4)], consumed_extra=0)
    return body, want


def build_v18() -> tuple[bytes, dict]:
    """v18: act + substitution-type(2), two walls, two floors, substitution
    groups with the v13+ 5th dword, v18 unknown2, npc paths with actions."""
    w, h = 3, 2
    cells = w * h
    body = _i32s(18, w - 1, h - 1, 4, 2)   # version, sizes, act, subst
    body += _i32s(1) + b"y.dt1\0"
    body += _i32s(2) + _i32s(2)            # walls, floors
    body += _grid([1] * cells) + _grid([20] * cells)   # wall0 + orient0
    body += _grid([2] * cells) + _grid([21] * cells)   # wall1 + orient1
    body += _grid([3] * cells) + _grid([4] * cells)    # floor0 + floor1
    body += _grid([5] * cells) + _grid([6] * cells)    # shadow + subst
    body += _i32s(1) + _i32s(9, 8, 1, 1, 0)            # one object
    body += _i32s(0xAABBCCDD - (1 << 32))              # v18 unknown2 (i32)
    body += _i32s(2)                                   # group count
    body += _i32s(0, 0, 2, 1, 7) + _i32s(1, 0, 1, 1, 8)
    body += _i32s(1) + _i32s(2, 5, 6)                  # 1 npc at (5,6)
    body += _i32s(1, 2, 42) + _i32s(3, 4, 43)          # paths with actions
    want = dict(version=18, width=w, height=h, act=4, substitution_type=2,
                files=["y.dt1"], wall_count=2, floor_count=2,
                orient_first=(20, 21),
                objects=[(9, 8, 1, 1, 0)],
                subgroups=[(0, 0, 2, 1, 7), (1, 0, 1, 1, 8)],
                npcs=[(5, 6, [(1, 2, 42), (3, 4, 43)])],
                consumed_extra=0)
    return body, want


def build_v15_no_tail() -> tuple[bytes, dict]:
    """v15 ending right after the object block: the trailing npc-count dword
    is absent (engine-tolerated, xtransition.ds1 shape) -> 0 npcs, and the
    reader consumes a tolerated 4 bytes past EOF."""
    w, h = 1, 1
    body = _i32s(15, w - 1, h - 1, 0, 0)   # v8+ act; v10+ substitution_type=0
    body += _i32s(0)                       # empty file list
    body += _i32s(1)                       # walls
    body += _grid([1]) + _grid([2])        # wall0 + orient0 (v>=7: no fold)
    body += _grid([3])                     # floor0
    body += _grid([0])                     # shadow
    body += _i32s(0)                       # no objects; EOF (npc dword absent)
    want = dict(version=15, width=w, height=h, act=0, substitution_type=0,
                files=[], wall_count=1, floor_count=1,
                orient_first=(2,), objects=[], subgroups=[], npcs=[],
                consumed_extra=4)
    return body, want


# ---------------------------------------------------------------------------
# Excel wiring model.
# ---------------------------------------------------------------------------

def read_table(path: Path) -> tuple[list[str], list[list[str]]]:
    with open(path, encoding="latin-1") as fh:
        rows = list(csv.reader(fh, delimiter="\t"))
    if len(rows) < 3:
        raise Ds1Error(f"{path}: need header+defaults+data rows")
    return rows[0], [r for r in rows[2:] if len(r) >= len(rows[0])]


def col_index(header: list[str]) -> dict[str, int]:
    return {name: i for i, name in enumerate(header)}


def act1_level_ids(levels: Path) -> dict[str, dict]:
    header, rows = read_table(levels)
    c = col_index(header)
    out = {}
    for r in rows:
        if r[c["Act"]] == "0":
            out[r[c["Id"]]] = {"name": r[c["Name"]],
                               "drlg_type": r[c["DrlgType"]],
                               "sub_type": r[c["SubType"]],
                               "sub_theme": r[c["SubTheme"]]}
    return out


def preset_references(levels: Path, lvlprest: Path,
                      lvlsub: Path) -> list[dict]:
    """Named act-1 preset -> DS1 references (chains A and B)."""
    ids = act1_level_ids(levels)
    refs: list[dict] = []

    header, rows = read_table(lvlprest)
    c = col_index(header)
    for r in rows:
        if r[c["LevelId"]] not in ids:
            continue
        for i in range(1, 7):
            v = r[c[f"File{i}"]]
            if v and v != "0":
                refs.append({"ref": v.replace("\\", "/").lower(),
                             "chain": "lvlprest",
                             "level_id": r[c["LevelId"]], "def": r[c["Def"]],
                             "preset_name": r[c["Name"]], "column": f"File{i}",
                             "level_name": ids[r[c["LevelId"]]]["name"]})

    header, rows = read_table(lvlsub)
    c = col_index(header)
    for lid, info in sorted(ids.items(), key=lambda kv: int(kv[0])):
        for key, colname in (("sub_type", "SubType"), ("sub_theme", "SubTheme")):
            v = info[key]
            if not re.fullmatch(r"\d+", v or ""):
                continue  # -1 or empty = none
            idx = int(v)
            if idx >= len(rows):
                refs.append({"ref": f"<lvlsub row {idx} out of range>",
                             "chain": "lvlsub", "level_id": lid, "def": "",
                             "preset_name": info["name"], "column": colname,
                             "level_name": info["name"]})
                continue
            f = rows[idx][c["File"]]
            if f and f != "0":
                refs.append({"ref": f.replace("\\", "/").lower(),
                             "chain": "lvlsub", "level_id": lid,
                             "def": f"row {idx}",
                             "preset_name": rows[idx][c["Name"]],
                             "column": colname, "level_name": info["name"]})
    return refs


def archive_index(staging: Path, archive: str) -> dict[str, int]:
    """name(lower) -> uncompressed size from a cached mpq.py listing."""
    idx: dict[str, int] = {}
    with open(staging / f"list.{archive}.txt", encoding="latin-1") as fh:
        for line in fh:
            m = re.match(
                r"\s*\d+\s+0x[0-9A-Fa-f]+\s+[\d,]+\s+([\d,]+)\s+\S+\s+(.*)\r?$",
                line.rstrip("\n"))
            if m:
                idx[m.group(2).lower()] = int(m.group(1).replace(",", ""))
    return idx


def resolve_archive(ref: str, indexes: dict[str, dict[str, int]]) -> str | None:
    mpq_path = ("data\\global\\tiles\\" + ref.replace("/", "\\")).lower()
    for archive in ARCHIVES:  # precedence order
        if mpq_path in indexes[archive]:
            return archive
    return None


# ---------------------------------------------------------------------------
# C harness (generated; links the landed runtime/src/ds1.c).
# ---------------------------------------------------------------------------

HARNESS_C = r"""
/* Generated by tests/glm_wave2/drlg_preset_verify_test.py — do not edit.
 * Links the landed runtime/src/ds1.c and prints token-keyed TSV evidence:
 * every scalar field, every file-list string, every object/subgroup/npc/
 * path record, and an FNV-1a-64 per parsed layer grid.  No game bytes. */
#include "d2r/ds1.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static uint64_t fnv = 0xCBF29CE484222325ULL;
static void fnv_byte(uint8_t b) { fnv = (fnv ^ b) * 0x100000001B3ULL; }
static uint64_t fnv_done(void) { uint64_t v = fnv; fnv = 0xCBF29CE484222325ULL; return v; }

static void emit_grid(uint32_t idx, const char *name,
                      const uint32_t *g, uint32_t cells) {
    for (uint32_t c = 0; c < cells; c++) {
        uint32_t w = g[c];
        fnv_byte((uint8_t)(w & 0xFF));         fnv_byte((uint8_t)((w >> 8) & 0xFF));
        fnv_byte((uint8_t)((w >> 16) & 0xFF)); fnv_byte((uint8_t)((w >> 24) & 0xFF));
    }
    printf("G\t%u\t%s\t%016" PRIx64 "\n", idx, name, fnv_done());
}

int main(int argc, char **argv) {
    printf("K\tdrlg-preset-verify-harness\t1\n");
    for (int i = 1; i < argc; i++) {
        d2r_ds1 d;
        uint8_t *bytes = NULL;
        size_t len = 0;
        int rc = d2r_ds1_from_file(&d, argv[i], &bytes, &len);
        printf("F\t%d\t%s\t%zu\n", i, argv[i], len);
        if (rc != D2R_DS1_OK) {
            printf("E\t%d\t%d\n", i, rc);
            continue;
        }
        printf("V\t%d\t%d\t%u\t%u\t%d\t%d\t%u\t%u\t%u\t%u\t%u\t%u\n", i,
               d.version, d.width, d.height, d.act, d.substitution_type,
               d.wall_count, d.floor_count, d.file_count, d.object_count,
               d.subgroup_count, d.npc_count);
        for (uint32_t k = 0; k < d.file_count; k++)
            printf("N\t%d\t%u\t%s\n", i, k, d.files[k]);
        uint32_t cells = d.width * d.height;
        for (uint32_t k = 0; k < D2R_DS1_MAX_WALL_LAYERS; k++) {
            char name[16];
            if (k < d.wall_count && d.wall_words[k]) {
                snprintf(name, sizeof name, "wall%u", k);
                emit_grid((uint32_t)i, name, d.wall_words[k], cells);
            }
            if (k < d.wall_count && d.orient_words[k]) {
                snprintf(name, sizeof name, "orient%u", k);
                emit_grid((uint32_t)i, name, d.orient_words[k], cells);
            }
        }
        for (uint32_t k = 0; k < D2R_DS1_MAX_FLOOR_LAYERS; k++) {
            if (k < d.floor_count && d.floor_words[k]) {
                char name[16];
                snprintf(name, sizeof name, "floor%u", k);
                emit_grid((uint32_t)i, name, d.floor_words[k], cells);
            }
        }
        if (d.shadow_words) emit_grid((uint32_t)i, "shadow", d.shadow_words, cells);
        if (d.subst_words) emit_grid((uint32_t)i, "subst", d.subst_words, cells);
        for (uint32_t k = 0; k < d.object_count; k++)
            printf("O\t%d\t%u\t%d\t%d\t%d\t%d\t%d\n", i, k, d.objects[k].type,
                   d.objects[k].id, d.objects[k].x, d.objects[k].y,
                   d.objects[k].flags);
        for (uint32_t k = 0; k < d.subgroup_count; k++)
            printf("S\t%d\t%u\t%d\t%d\t%d\t%d\t%d\n", i, k, d.subgroups[k].x,
                   d.subgroups[k].y, d.subgroups[k].width,
                   d.subgroups[k].height, d.subgroups[k].unknown);
        for (uint32_t k = 0; k < d.npc_count; k++) {
            printf("C\t%d\t%u\t%d\t%d\t%u\n", i, k, d.npcs[k].x, d.npcs[k].y,
                   d.npcs[k].path_count);
            for (uint32_t p = 0; p < d.npcs[k].path_count; p++)
                printf("P\t%d\t%u\t%u\t%d\t%d\t%d\n", i, k, p,
                       d.npcs[k].paths[p].x, d.npcs[k].paths[p].y,
                       d.npcs[k].paths[p].action);
        }
        d2r_ds1_free(&d);
        free(bytes);
    }
    return 0;
}
"""


class CHarnessResult(Ds1):
    """C-side parse result rebuilt from harness TSV (adds count fields)."""


def parse_harness_tsv(text: str, index: dict[int, str]) -> dict[str, CHarnessResult]:
    """Rebuild per-file parse results from the harness TSV."""
    out: dict[str, CHarnessResult] = {}
    cur: CHarnessResult | None = None
    for line in text.splitlines():
        f = line.split("\t")
        tok = f[0]
        if tok == "F":
            idx = int(f[1])
            assert f[2].endswith(index[idx]), (f[2], index[idx])
            cur = CHarnessResult()
            out[index[idx]] = cur
        elif tok == "E":
            raise Ds1Error(f"{index[int(f[1])]}: harness parse error {f[2]}")
        elif tok == "V":
            (cur.version, cur.width, cur.height, cur.act,
             cur.substitution_type, cur.wall_count, cur.floor_count,
             cur.file_count_field, cur.object_count_field,
             cur.subgroup_count_field, cur.npc_count_field) = (
                int(f[2]), int(f[3]), int(f[4]), int(f[5]), int(f[6]),
                int(f[7]), int(f[8]), int(f[9]), int(f[10]), int(f[11]),
                int(f[12]))
        elif tok == "N":
            cur.files.append(f[3])
        elif tok == "G":
            cur._grids = getattr(cur, "_grids", {})
            cur._grids[f[2]] = int(f[3], 16)
        elif tok == "O":
            cur.objects.append(tuple(int(v) for v in f[3:8]))
        elif tok == "S":
            cur.subgroups.append(tuple(int(v) for v in f[3:8]))
        elif tok == "C":
            cur.npcs.append((int(f[3]), int(f[4]), []))
        elif tok == "P":
            cur.npcs[-1][2].append((int(f[4]), int(f[5]), int(f[6])))
    return out


# ---------------------------------------------------------------------------
# Regression pins (headline facts only — counts and hashes, no game bytes).
# TSV_FNV is the FNV-1a-64 of the complete harness TSV; it pins the whole
# parse (every field, every grid hash) against drift.  Update ONLY via the
# documented re-verification in DRLG_PRESET_VERIFY.md.
# ---------------------------------------------------------------------------

REGRESSION_PINS = {
    "resolutions_min": 20,       # evidence bar
    "unique_refs": 25,           # run-001 staged set
    "chain_counts": {"lvlprest": 19, "lvlsub": 12},
    "found_refs": 25,
    "missing_refs": 0,
    "parse_ok": 25,
    "version_hist": {"17": 4, "18": 21},
    "act_hist": {"0": 25},
    "tsv_fnv": 5351249002359623842,  # whole-harness-TSV FNV-1a-64
    "file_versions": {"act1/town/townn1.ds1": 18,
                      "act1/outdoors/borderborder.ds1": 17,
                      "act1/crypt/cryptcountess1.ds1": 18,
                      "act1/outdoors/waysmall.ds1": 18},
}


class TruthModelTest(unittest.TestCase):
    """Authored fixtures through the independent Python reader."""

    def _check(self, body: bytes, want: dict) -> Ds1:
        d = parse_ds1(body)
        self.assertEqual(d.version, want["version"])
        self.assertEqual((d.width, d.height), (want["width"], want["height"]))
        self.assertEqual(d.act, want["act"])
        self.assertEqual(d.substitution_type, want["substitution_type"])
        self.assertEqual(d.files, want["files"])
        self.assertEqual(d.wall_count, want["wall_count"])
        self.assertEqual(d.floor_count, want["floor_count"])
        self.assertEqual([g[0] & 0xFF for g in d.orients], list(want["orient_first"]))
        self.assertEqual(d.objects, want["objects"])
        self.assertEqual(d.consumed, len(body) + want["consumed_extra"],
                         "reader must consume exactly the schema bytes")
        return d

    def test_v3_fixed_schema_and_orientation_fold(self):
        body, want = build_v3()
        d = self._check(body, want)
        # raw orientation byte 5 folds through DIR_LOOKUP to 3
        self.assertEqual(d.orients[0][0] & 0xFF, DIR_LOOKUP[5])
        self.assertIsNotNone(d.subst, "v<4 always carries a substitution layer")
        self.assertIsNotNone(d.shadow)

    def test_v9_unknown8_and_two_walls(self):
        body, want = build_v9()
        d = self._check(body, want)
        self.assertIsNone(d.subst, "v9 has no substitution layer")

    def test_v18_subgroups_npcs_actions(self):
        body, want = build_v18()
        d = self._check(body, want)
        self.assertEqual(d.subgroups, want["subgroups"])
        self.assertEqual(d.npcs, want["npcs"])
        self.assertEqual(d.floors[1], [4] * 6, "second floor layer must parse")

    def test_v15_absent_npc_tail_is_tolerated(self):
        body, want = build_v15_no_tail()
        d = self._check(body, want)
        self.assertEqual(d.npcs, [])
        self.assertEqual(d.consumed, len(body) + 4)

    def test_rejects_garbage(self):
        with self.assertRaises(Ds1Error):
            parse_ds1(_i32s(19, 0, 0) + b"\0" * 8)         # version 19
        with self.assertRaises(Ds1Error):
            parse_ds1(b"")                                  # truncated
        with self.assertRaises(Ds1Error):
            parse_ds1(_i32s(18, 0, 0, 0, 0) + b"\1")       # truncated stream

    def test_fnv_reference_vectors(self):
        self.assertEqual(fnv1a64(b""), 0xCBF29CE484222325)
        self.assertEqual(fnv1a64(b"a"), 0xAF63DC4C8601EC8C)
        self.assertEqual(grid_fnv([0]), fnv1a64(b"\0\0\0\0"))


def fresh_harness_tsv() -> str:
    """Compile (gcc AND clang, -Wall -Wextra -Werror) and run the harness over
    the staged tiles; returns the TSV and asserts cross-compiler identity."""
    run_dir = Path(tempfile.mkdtemp(prefix="pins-", dir=OUT_BASE))
    (run_dir / "drlg_preset_harness.c").write_text(HARNESS_C)
    staged = sorted(p.relative_to(STAGE / "tiles").as_posix()
                    for p in (STAGE / "tiles").rglob("*.ds1"))
    rel_paths = [(STAGE / "tiles" / rel).relative_to(REPO).as_posix()
                 for rel in staged]
    tsvs = []
    for cc in ("gcc", "clang"):
        if not shutil.which(cc):
            continue
        binary = run_dir / f"harness-{cc}"
        subprocess.run([cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
                        "-Iruntime/include",
                        str(run_dir / "drlg_preset_harness.c"),
                        "runtime/src/ds1.c", "-o", str(binary)],
                       check=True, cwd=REPO, timeout=120)
        proc = subprocess.run([str(binary)] + rel_paths, cwd=REPO,
                              capture_output=True, text=True, timeout=300,
                              check=True)
        tsvs.append(proc.stdout)
    assert len(set(tsvs)) == 1, "gcc/clang TSVs differ"
    return tsvs[0]


class DrlgPresetVerify(unittest.TestCase):
    """Real tier: SKIPs when the staging sandbox is absent."""

    staged: list[str] = []
    skip_reason = ("staging absent — run: "
                   "python3 tests/glm_wave2/drlg_preset_verify_test.py --stage")
    run_dir: Path | None = None
    references: list[dict] = []
    resolutions: list[dict] = []
    unique_refs: list[str] = []
    chain_counts: dict[str, int] = {}
    c_results: dict[str, CHarnessResult] = {}
    py_results: dict[str, Ds1] = {}
    tsv_by_cc: dict[str, str] = {}

    @classmethod
    def setUpClass(cls):
        cls.available = ((STAGE / "tiles").is_dir()
                         and (STAGE / "excel" / "levels.patch_d2.txt").is_file()
                         and (STAGE / "excel" / "lvlprest.patch_d2.txt").is_file()
                         and (STAGE / "excel" / "lvlsub.patch_d2.txt").is_file())
        if not cls.available:
            return
        cls.staged = sorted(
            p.relative_to(STAGE / "tiles").as_posix()
            for p in (STAGE / "tiles").rglob("*.ds1"))
        cls.references = preset_references(
            STAGE / "excel" / "levels.patch_d2.txt",
            STAGE / "excel" / "lvlprest.patch_d2.txt",
            STAGE / "excel" / "lvlsub.patch_d2.txt")
        cls._prepare_harness()
        cls._run_harness()
        for rel in cls.staged:
            data = (STAGE / "tiles" / rel).read_bytes()
            cls.py_results[rel] = parse_ds1(data)
        cls._compute_resolutions()
        cls._write_evidence()

    # -- harness ----------------------------------------------------------

    @classmethod
    def _prepare_harness(cls):
        OUT_BASE.mkdir(parents=True, exist_ok=True)
        cls.run_dir = Path(tempfile.mkdtemp(prefix="verify-", dir=OUT_BASE))
        (cls.run_dir / "drlg_preset_harness.c").write_text(HARNESS_C)
        cls.compilers = []
        for cc in ("gcc", "clang"):
            if not shutil.which(cc):
                continue
            binary = cls.run_dir / f"harness-{cc}"
            cmd = [cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
                   "-Iruntime/include",
                   str(cls.run_dir / "drlg_preset_harness.c"),
                   "runtime/src/ds1.c", "-o", str(binary)]
            proc = subprocess.run(cmd, cwd=REPO, capture_output=True,
                                  text=True, timeout=120)
            if proc.returncode == 0:
                cls.compilers.append((cc, binary))
            else:
                (cls.run_dir / f"compile-{cc}.log").write_text(
                    " ".join(cmd) + "\n" + proc.stdout + proc.stderr)
        if not cls.compilers:
            raise AssertionError("no compiler could build the DS1 harness "
                                 f"(logs in {cls.run_dir})")

    @classmethod
    def _run_harness(cls):
        # repo-relative paths so the pinned TSV (and its FNV) is stable
        rel_paths = [(STAGE / "tiles" / rel).relative_to(REPO).as_posix()
                     for rel in cls.staged]
        index = {i + 1: rel for i, rel in enumerate(cls.staged)}
        cls._harness_index = index
        cls._harness_paths = {i + 1: p for i, p in enumerate(rel_paths)}
        cls.tsv_by_cc = {}
        for _run in range(2):  # determinism across reruns
            for cc, binary in cls.compilers:
                proc = subprocess.run([str(binary)] + rel_paths, cwd=REPO,
                                      capture_output=True, text=True, timeout=300)
                if proc.returncode != 0:
                    raise AssertionError(f"harness {cc} failed: {proc.stderr[:400]}")
                cls.tsv_by_cc[f"{cc}#{_run}"] = proc.stdout
        cls.c_results = parse_harness_tsv(
            cls.tsv_by_cc[f"{cls.compilers[0][0]}#0"], index)

    # -- wiring -----------------------------------------------------------

    @classmethod
    def _compute_resolutions(cls):
        indexes = {a: archive_index(STAGE, a) for a in ARCHIVES}
        cls.resolutions = []
        seen: dict[str, set[str]] = {}
        for ref in cls.references:
            r = dict(ref)
            r["archive"] = resolve_archive(ref["ref"], indexes)
            r["staged"] = ref["ref"] in set(cls.staged)
            cls.resolutions.append(r)
            seen.setdefault(ref["ref"], set()).add(ref["chain"])
        cls.unique_refs = sorted(seen)
        cls.chain_counts = {
            chain: sum(1 for r in cls.resolutions if r["chain"] == chain)
            for chain in ("lvlprest", "lvlsub")}

    # -- field agreement --------------------------------------------------

    @classmethod
    def compare_fields(cls, rel: str) -> dict:
        c = cls.c_results[rel]
        py = cls.py_results[rel]
        fields = 0
        mismatches: list[str] = []

        def eq(name, a, b):
            nonlocal fields
            fields += 1
            if a != b:
                mismatches.append(f"{name}: c={a!r} py={b!r}")

        eq("version", c.version, py.version)
        eq("width", c.width, py.width)
        eq("height", c.height, py.height)
        eq("act", c.act, py.act)
        eq("substitution_type", c.substitution_type, py.substitution_type)
        eq("wall_count", c.wall_count, py.wall_count)
        eq("floor_count", c.floor_count, py.floor_count)
        # C count fields must match both implementations' record sets
        eq("file_count_field", c.file_count_field, len(c.files))
        eq("object_count_field", c.object_count_field, len(c.objects))
        eq("subgroup_count_field", c.subgroup_count_field, len(c.subgroups))
        eq("npc_count_field", c.npc_count_field, len(c.npcs))
        eq("file_count", len(c.files), len(py.files))
        for i, (a, b) in enumerate(zip(c.files, py.files)):
            eq(f"files[{i}]", a, b)
        cg, pg = c._grids, py.stream_fnvs()
        eq("stream_set", sorted(cg), sorted(pg))
        for name in sorted(set(cg) & set(pg)):
            eq(f"grid:{name}", cg[name], pg[name])
        eq("object_count", len(c.objects), len(py.objects))
        for i, (a, b) in enumerate(zip(c.objects, py.objects)):
            eq(f"object[{i}]", a, b)
        eq("subgroup_count", len(c.subgroups), len(py.subgroups))
        for i, (a, b) in enumerate(zip(c.subgroups, py.subgroups)):
            eq(f"subgroup[{i}]", a, b)
        eq("npc_count", len(c.npcs), len(py.npcs))
        for i, (a, b) in enumerate(zip(c.npcs, py.npcs)):
            eq(f"npc[{i}].x", a[0], b[0])
            eq(f"npc[{i}].y", a[1], b[1])
            eq(f"npc[{i}].path_count", len(a[2]), len(b[2]))
            for j, (pa, pb) in enumerate(zip(a[2], b[2])):
                eq(f"npc[{i}].path[{j}]", pa, pb)
        return {"fields_compared": fields, "mismatches": mismatches}

    # -- evidence ---------------------------------------------------------

    @classmethod
    def _write_evidence(cls):
        evidence = {
            "generator": "tests/glm_wave2/drlg_preset_verify_test.py",
            "note": "counts, sizes, hashes and path names only; no game bytes",
            "resolutions_total": len(cls.resolutions),
            "chain_counts": cls.chain_counts,
            "unique_refs": len(cls.unique_refs),
            "per_reference": [
                {"ref": r["ref"], "chain": r["chain"], "level_id": r["level_id"],
                 "def": r["def"], "column": r["column"],
                 "level_name": r["level_name"], "preset_name": r["preset_name"],
                 "archive": r["archive"], "staged": r["staged"]}
                for r in cls.resolutions],
            "agreement": [],
        }
        total = 0
        for rel in cls.staged:
            data = (STAGE / "tiles" / rel).read_bytes()
            diffs = cls.compare_fields(rel)
            total += diffs["fields_compared"]
            evidence["agreement"].append({
                "ref": rel, "size": len(data),
                "sha256": hashlib.sha256(data).hexdigest(),
                "version": cls.py_results[rel].version,
                "fields_compared": diffs["fields_compared"],
                "mismatches": diffs["mismatches"]})
        evidence["fields_compared_total"] = total
        (OUT_BASE / "preset_verify_evidence.json").write_text(
            json.dumps(evidence, indent=1))

    # -- tests ------------------------------------------------------------

    def test_00_staging_present(self):
        if not self.available:
            self.skipTest(self.skip_reason)
        self.assertGreaterEqual(
            len(self.staged), REGRESSION_PINS["unique_refs"],
            "staging must contain the pinned reference set")

    def test_01_resolution_table(self):
        if not self.available:
            self.skipTest(self.skip_reason)
        found_refs = {r["ref"] for r in self.resolutions if r["archive"]}
        missing = [r for r in self.resolutions if not r["archive"]]
        self.assertGreaterEqual(len(self.resolutions),
                                REGRESSION_PINS["resolutions_min"],
                                f"only {len(self.resolutions)} resolutions")
        self.assertGreaterEqual(len(self.unique_refs),
                                REGRESSION_PINS["unique_refs"])
        self.assertEqual(self.chain_counts, REGRESSION_PINS["chain_counts"])
        self.assertEqual(len(found_refs), REGRESSION_PINS["found_refs"])
        self.assertEqual(len(missing), REGRESSION_PINS["missing_refs"],
                         [r["ref"] for r in missing])
        for r in self.resolutions:
            self.assertTrue(r["staged"], f"reference not staged: {r['ref']}")

    def test_02_field_level_c_python_agreement(self):
        if not self.available:
            self.skipTest(self.skip_reason)
        total_fields = 0
        for rel in self.staged:
            diffs = self.compare_fields(rel)
            total_fields += diffs["fields_compared"]
            self.assertEqual(
                diffs["mismatches"], [],
                f"C/Python disagreement on {rel}: "
                + "; ".join(diffs["mismatches"][:5]))
        self.assertGreaterEqual(len(self.py_results), REGRESSION_PINS["parse_ok"])
        self.assertGreater(total_fields, 1000)
        print(f"\n   field-level C==Python agreement: {len(self.py_results)} files, "
              f"{total_fields} fields compared, 0 mismatches")

    def test_03_tag_consistency(self):
        if not self.available:
            self.skipTest(self.skip_reason)
        version_hist: dict[str, int] = {}
        act_hist: dict[str, int] = {}
        for rel in self.staged:
            py = self.py_results[rel]
            data = (STAGE / "tiles" / rel).read_bytes()
            # file-list tag: count field == parsed strings (both parsers)
            self.assertEqual(len(py.files),
                             len(self.c_results[rel].files),
                             f"file-list count disagreement on {rel}")
            # size consistency: schema consumption within documented tolerance
            self.assertLessEqual(py.consumed, len(data) + MAX_TAIL_OVERRUN,
                                 f"schema over-consumes {rel}")
            # orientation tag: folded low byte within the documented domain
            for name in self.c_results[rel]._grids:
                if name.startswith("orient"):
                    for wd in py.grid(name):
                        self.assertLessEqual(
                            wd & 0xFF, 25,
                            f"orientation byte > 25 in {rel}:{name}")
            version_hist[str(py.version)] = version_hist.get(str(py.version), 0) + 1
            act_hist[str(py.act)] = act_hist.get(str(py.act), 0) + 1
        self.assertEqual(version_hist, REGRESSION_PINS["version_hist"])
        self.assertEqual(act_hist, REGRESSION_PINS["act_hist"])

    def test_04_determinism_and_pins(self):
        if not self.available:
            self.skipTest(self.skip_reason)
        values = list(self.tsv_by_cc.values())
        self.assertEqual(len(set(values)), 1,
                         "harness TSV must be identical across reruns/gcc/clang")
        tsv_fnv = fnv1a64(values[0].encode("utf-8"))
        self.assertEqual(tsv_fnv, REGRESSION_PINS["tsv_fnv"],
                         "whole-TSV FNV drifted — re-verify before re-pinning "
                         "(see DRLG_PRESET_VERIFY.md)")
        for rel, want in REGRESSION_PINS["file_versions"].items():
            self.assertEqual(self.py_results[rel].version, want)

    def test_05_provenance_integrity(self):
        if not self.available:
            self.skipTest(self.skip_reason)
        manifest = STAGE / "provenance.json"
        if not manifest.is_file():
            self.skipTest("provenance.json absent (pre-existing staging)")
        prov = json.loads(manifest.read_text())
        for entry in prov["tiles"]:
            path = STAGE / "tiles" / entry["ref"]
            self.assertTrue(path.is_file(), f"missing staged tile {entry['ref']}")
            self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(),
                             entry["sha256"], f"staging drift on {entry['ref']}")


def stage(budget_files: int = 64, budget_bytes: int = 4_000_000) -> int:
    """Extract the staging sandbox from priv/game/1.14d via tools/mpq.py."""
    if not GAME_DIR.is_dir():
        print(f"ABORT: {GAME_DIR} not found", file=sys.stderr)
        return 1
    (STAGE / "excel").mkdir(parents=True, exist_ok=True)
    (STAGE / "tiles").mkdir(parents=True, exist_ok=True)

    def mpq(archive: str, name: str, out: Path) -> None:
        subprocess.run([sys.executable, "-B", str(MPQ_TOOL), "extract",
                        str(GAME_DIR / f"{archive}.mpq"), name, str(out)],
                       check=True, cwd=REPO, stdout=subprocess.DEVNULL)

    tables = [("levels", a) for a in ARCHIVES]
    tables += [("lvlprest", a) for a in ARCHIVES]
    tables += [("lvlmaze", "patch_d2"), ("lvlsub", "patch_d2"),
               ("lvltypes", "patch_d2")]
    in_name = {"levels": "Levels", "lvlprest": "LvlPrest", "lvlmaze": "LvlMaze",
               "lvlsub": "LvlSub", "lvltypes": "LvlTypes"}
    prov = {"generator": "tests/glm_wave2/drlg_preset_verify_test.py --stage",
            "game_dir": str(GAME_DIR.relative_to(REPO)),
            "excel": [], "tiles": []}
    for base, archive in tables:
        out = STAGE / "excel" / f"{base}.{archive}.txt"
        mpq(archive, f"data\\global\\excel\\{in_name[base]}.txt", out)
        data = out.read_bytes()
        prov["excel"].append({"file": out.relative_to(STAGE).as_posix(),
                              "archive": archive, "size": len(data),
                              "sha256": hashlib.sha256(data).hexdigest()})

    for archive in ARCHIVES:
        listing = subprocess.run(
            [sys.executable, "-B", str(MPQ_TOOL), "list",
             str(GAME_DIR / f"{archive}.mpq")],
            check=True, cwd=REPO, capture_output=True, text=True)
        (STAGE / f"list.{archive}.txt").write_text(listing.stdout)

    references = preset_references(STAGE / "excel" / "levels.patch_d2.txt",
                                   STAGE / "excel" / "lvlprest.patch_d2.txt",
                                   STAGE / "excel" / "lvlsub.patch_d2.txt")
    indexes = {a: archive_index(STAGE, a) for a in ARCHIVES}
    total_bytes = 0
    extracted: dict[str, str] = {}
    for ref in references:
        if ref["ref"] in extracted:
            continue
        if len(extracted) >= budget_files or total_bytes >= budget_bytes:
            print(f"BUDGET: stopping at {len(extracted)} files / {total_bytes} bytes")
            break
        archive = resolve_archive(ref["ref"], indexes)
        if archive is None:
            print(f"MISSING: {ref['ref']} not in any archive", file=sys.stderr)
            continue
        out = STAGE / "tiles" / ref["ref"]
        out.parent.mkdir(parents=True, exist_ok=True)
        mpq(archive, "data\\global\\tiles\\" + ref["ref"].replace("/", "\\"),
            out)
        extracted[ref["ref"]] = archive
        data = out.read_bytes()
        total_bytes += len(data)
        prov["tiles"].append({"ref": ref["ref"], "archive": archive,
                              "size": len(data),
                              "sha256": hashlib.sha256(data).hexdigest()})
    (STAGE / "provenance.json").write_text(json.dumps(prov, indent=1))
    print(f"staged {len(prov['excel'])} excel tables + {len(prov['tiles'])} tiles "
          f"({total_bytes:,} B) under {STAGE.relative_to(REPO)}")
    return 0


def record_pins() -> int:
    """Recompute the whole-TSV FNV from a fresh gcc+clang harness run and
    print the REGRESSION_PINS line to paste into this file (documented
    procedure in DRLG_PRESET_VERIFY.md)."""
    if not (STAGE / "tiles").is_dir():
        print("ABORT: staging absent", file=sys.stderr)
        return 1
    tsv = fresh_harness_tsv()
    print(f'    "tsv_fnv": {fnv1a64(tsv.encode("utf-8"))!r},')
    return 0


if __name__ == "__main__":
    if "--stage" in sys.argv:
        sys.exit(stage())
    elif "--record-pins" in sys.argv:
        sys.exit(record_pins())
    else:
        unittest.main(verbosity=2)
