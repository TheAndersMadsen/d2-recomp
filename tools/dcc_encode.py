#!/usr/bin/env python3
"""dcc_encode.py — independent Diablo II DCC decoder + re-encoder with
byte-parity accounting.

Fleet lane glm2-dcc-roundtrip (wave 44). Stdlib only, deterministic.
Clean-room implementation from docs/research/formats.md §2 cross-checked
against runtime/src/dcc.c behavior; no Blizzard code or bytes were read
beyond format layout facts. Mirrors the landed dc6-roundtrip conventions
(tools/dc6_encode.py + docs/fleet/DC6_ROUNDTRIP.md).

The decoder is STRICT and mirrors runtime/src/dcc.c exactly (same checks in
the same order, same overrun latch, same error families — signature, tag,
truncated, absurd count, bad box, bad offset, overflow, unsupported), so
"decodes here" == "decodes in the C runtime".

The re-encoder rebuilds every direction span from decoded state:

  E1  File header + direction-offset table (and the bytes between direction
      spans) pass through verbatim; byte offsets are preserved, so every
      direction keeps its original file span.
  E2  Direction header: out_size_coded, compression flags and the raw 4-bit
      crazy-table indices pass through verbatim; frame header fields re-pack
      at their declared widths (offsets two's-complement).
  E3  The 256-bit palette bitmap re-derives from the compacted palette list
      (bit i set iff palette index i is used — membership, not position).
  E4  Sub-stream sizes re-emit as recorded; well-formed files consume
      exactly their declared sizes, so stream-internal padding is empty.
  E5  The pixel-code stream RE-DERIVES from decoded state: pass-1 cell
      values become 4-bit displacement chains (delta d = k copies of 15
      plus one final code d-15k in [0,14] — a trailing 15 would keep the
      chain running — and a zero displacement is the stop marker); pass-2
      pixel codes are the lowest entry slot holding each pixel's value.
      Raw-pixel codes re-derive as the cell values themselves.
  E6  The encoder-choice bits re-derive under rules pinned empirically on
      the reference corpus: pixel mask = exactly the changed slots (first
      touch is implicit 0xF, never emitted; 776,160/776,160 cells);
      encoding type = raw 8-bit codes iff the raw path is cheaper, one
      byte per coded value plus the stop byte, versus chain_cost(stack)
      displacement nibbles (516,880/516,880 cells, 100.0000%); equal-cell
      bits are a pure policy (decoder output is identical either way when
      the entry matches the cell's previous entry) and are replayed from
      the decode, with the "eq=0 requires entry != prev" assumption
      counted and reported (it does not hold universally).

Verdicts: EXACT (rule-verified semantic re-encode == original bytes),
SEMANTIC_GAP (decoded fine; a coding rule diverged; per-stream counts and
a named root cause in the record), RESERIALIZE_DIFF (even the transcript
re-encode diverged — a decoder bug by construction), DECODE_REJECT /
PARSE_REJECT (classified, mirroring dcc.c). The transcript tier first
re-encodes every stream from the raw decode transcripts: byte parity there
proves the decode accounts for every bit of the file.

CLI:
  python3 tools/dcc_encode.py roundtrip FILE...|--tree DIR [--report F]
  python3 tools/dcc_encode.py probe FILE...|--tree DIR   # rule pinning
  python3 tools/dcc_encode.py info FILE
"""
from __future__ import annotations

import argparse
import json
import os
import struct
import sys
from dataclasses import dataclass, field
from typing import List, Optional, Tuple

# ---------------------------------------------------------------------------
# Format constants (runtime/include/d2r/dcc.h + dcc.c)
# ---------------------------------------------------------------------------

CRAZY_BITS = (0, 1, 2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 26, 28, 30, 32)

MAX_DIRECTIONS = 64            # D2R_DCC_MAX_DIRECTIONS
MAX_FRAMES = 1024              # D2R_DCC_MAX_FRAMES
MAX_DIM = 16384                # D2R_DCC_MAX_DIM
MAX_PIXELS = 64 * 1024 * 1024  # direction box cap

INT32_MIN, INT32_MAX = -(1 << 31), (1 << 31) - 1

# d2r_dcc_errstr() strings — the C cross-check compares these verbatim, so
# "same error family" means "same string".
ERRSTR = {
    "SIGNATURE": "bad signature (want 0x74)",
    "TAG": "bad tag (want 1)",
    "TRUNCATED": "truncated dcc",
    "BAD_COUNT": "absurd direction/frame count",
    "BAD_DIM": "bad frame/direction box",
    "BAD_OFFSET": "direction offset out of range",
    "OVERFLOW": "pixel stream/palette overrun",
    "UNSUPPORTED": "optional bytes / bottom-up frame",
}


class DccError(Exception):
    """Strict-parse or strict-decode rejection, mirroring runtime dcc.c."""

    def __init__(self, code: str, detail: str):
        super().__init__(f"{ERRSTR.get(code, code)}: {detail}")
        self.code = code  # ERRSTR key == D2R_DCC_ERR_* family
        self.detail = detail

    @property
    def errstr(self) -> str:
        return ERRSTR.get(self.code, "unknown error")


# ---------------------------------------------------------------------------
# Bit I/O — LSB-first within each byte, overrun latch (dcc.c bitsrc)
# ---------------------------------------------------------------------------

_BITS_LUT = [format(b, "08b")[::-1] for b in range(256)]


def bits_of(data: bytes) -> str:
    """LSB-first bit string of a byte buffer."""
    return "".join(_BITS_LUT[b] for b in data)


class Bits:
    """Reader over data[pos_bits, end_bits) with a latched overrun flag.

    Bits beyond len(data)*8 read as zero padding, but the latch trips
    before any read crosses end_bits (dcc.c semantics).
    """

    __slots__ = ("s", "end", "pos", "overrun")

    def __init__(self, data: bytes, end_bits: int, pos_bits: int):
        nbytes = min(len(data), (end_bits + 7) >> 3)
        s = bits_of(data[:nbytes])
        if len(s) < end_bits:
            s += "0" * (end_bits - len(s))
        self.s = s
        self.end = end_bits
        self.pos = pos_bits
        self.overrun = False

    def get(self, n: int) -> int:
        if n == 0:
            return 0
        if self.overrun or self.pos > self.end or n > self.end - self.pos:
            self.overrun = True
            return 0
        v = int(self.s[self.pos:self.pos + n][::-1], 2)
        self.pos += n
        return v

    def get_bulk(self, n: int) -> int:
        """Read n bits as an LSB-first int (bit 0 = first stream bit)."""
        return self.get(n)

    def get_signed(self, n: int) -> int:
        v = self.get(n)
        if n == 0 or n > 32:
            return 0
        if n == 1:
            return -1 if v else 0
        if v >> (n - 1) & 1:
            v -= 1 << n
        return v

    def raw(self, lo: int, hi: int) -> str:
        """Verbatim LSB-first bit string [lo, hi) (padding capture)."""
        lo = max(lo, self.pos)
        hi = min(hi, self.end)
        return self.s[lo:hi] if hi > lo else ""


class BitWriter:
    """LSB-first bit packer (inverse of Bits)."""

    __slots__ = ("buf", "cur", "n")

    def __init__(self):
        self.buf = bytearray()
        self.cur = 0
        self.n = 0

    def put(self, cnt: int, v: int) -> None:
        if cnt == 0:
            return
        v &= (1 << cnt) - 1
        while cnt:
            take = 8 - self.n
            if take > cnt:
                take = cnt
            self.cur |= (v & ((1 << take) - 1)) << self.n
            self.n += take
            v >>= take
            cnt -= take
            if self.n == 8:
                self.buf.append(self.cur)
                self.cur = 0
                self.n = 0

    def put_bits(self, s: str) -> None:
        """Append a verbatim LSB-first bit string (padding)."""
        for ch in s:
            self.put(1, 1 if ch == "1" else 0)

    def getvalue(self) -> bytes:
        out = bytes(self.buf)
        if self.n:
            out += bytes([self.cur])
        return out


def _render(stream: List[Tuple[int, int]]) -> str:
    """(nbits, value) pairs -> LSB-first bit string."""
    return "".join(format(v, f"0{n}b")[::-1] for n, v in stream)


def _delta_codes(delta: int) -> List[int]:
    """4-bit displacement codes for a delta: k copies of 15 then one final
    code in [0,14] (rule E5; the representation is unique). Delta 0 is the
    stop marker (a single zero code)."""
    k, f = divmod(delta, 15)
    return [15] * k + [f]


def _chain_cost(stack: List[int]) -> int:
    """4-bit units the displacement path spends for a value stack."""
    last, units = 0, 0
    for v in stack:
        units += len(_delta_codes(v - last))
        last = v
    return units


# ---------------------------------------------------------------------------
# Decoded structures
# ---------------------------------------------------------------------------


@dataclass
class FrameHdr:
    variable0: int
    width: int
    height: int
    x_offset: int
    y_offset: int
    optional_bytes: int
    coded_bytes: int
    bottom_up: int
    min_x: int = 0          # derived box (direction-relative)
    min_y: int = 0
    box_w: int = 0
    box_h: int = 0
    pixels: bytes = b""     # box_w x box_h palette indices, row-major


@dataclass
class CellVisit:
    """One pass-1 pixel-buffer entry, with its bit transcripts."""
    frame: int
    cell_idx: int           # raster index within the frame's tile grid
    cur: int                # direction-cell index (gx + gy*hcc)
    x: int                  # cell geometry, direction-relative
    y: int
    w: int
    h: int
    first_touch: bool
    eq: Optional[int]       # recorded equal-cell bit (None when not read)
    mask: int               # recorded 4-bit pixel mask (0xF on first touch)
    mask_read: bool         # mask came from the pm stream?
    enc: Optional[int]      # recorded encoding-type bit (None when not read)
    stack: List[int]        # cell values in code space (strictly increasing)
    val_code: List[int]     # 4-slot entry in code space (pre palette map)
    val: List[int]          # 4-slot entry, palette indices (mapped)
    old_val: Optional[List[int]]  # previous entry, code space
    codes: List[int] = field(default_factory=list)  # pass-2 codes, recorded
    code_bits: int = 0


@dataclass
class DirDecode:
    index: int
    start: int              # byte offset of the direction span
    end: int                # exclusive byte end of the span
    out_size_coded: int
    flags: int
    crazy: List[int]        # raw 4-bit indices (8)
    widths: List[int]       # resolved bit widths (8)
    frames: List[FrameHdr] = field(default_factory=list)
    min_x: int = 0
    min_y: int = 0
    width: int = 0          # direction box
    height: int = 0
    palette_map: List[int] = field(default_factory=list)
    palette_count: int = 0
    equal_cells_decl: int = 0
    pixel_mask_decl: int = 0
    encoding_decl: int = 0
    raw_pixels_decl: int = 0
    equal_cells_read: int = 0
    pixel_mask_read: int = 0
    encoding_read: int = 0
    raw_pixels_read: int = 0
    pixel_code_read: int = 0
    streams_exact: bool = False
    # transcripts, in stream order
    eq_stream: List[int] = field(default_factory=list)
    mask_stream: List[int] = field(default_factory=list)
    enc_stream: List[int] = field(default_factory=list)
    raw_stream: List[int] = field(default_factory=list)
    pass1_codes: List[int] = field(default_factory=list)
    pass2_codes: List[int] = field(default_factory=list)
    visits: List[CellVisit] = field(default_factory=list)
    pads: List[str] = field(default_factory=list)  # ec,pm,et,rp,pcd padding
    pixels_fnv: str = ""


@dataclass
class Dcc:
    signature: int
    version: int
    directions: int
    frames_per_direction: int
    tag: int
    total_size_coded: int
    direction_offsets: List[int]
    dirs: List[DirDecode] = field(default_factory=list)


def _u32le(d: bytes, o: int) -> int:
    return struct.unpack_from("<I", d, o)[0]


# ---------------------------------------------------------------------------
# Strict parse (mirrors d2r_dcc_parse checks and their order)
# ---------------------------------------------------------------------------


def parse(data: bytes) -> Dcc:
    if len(data) < 15:
        raise DccError("TRUNCATED", f"{len(data)} < 15 header bytes")
    signature = data[0]
    if signature != 0x74:
        raise DccError("SIGNATURE", f"got 0x{signature:02X}")
    version = data[1]
    directions = data[2]
    if directions < 1 or directions > MAX_DIRECTIONS:
        raise DccError("BAD_COUNT", f"directions {directions}")
    fpd = _u32le(data, 3)
    if fpd < 1 or fpd > MAX_FRAMES:
        raise DccError("BAD_COUNT", f"frames-per-direction {fpd}")
    tag = _u32le(data, 7)
    if tag != 1:
        raise DccError("TAG", f"got {tag}")
    total_size_coded = _u32le(data, 11)  # decoded-size hint, not enforced
    if 15 + directions * 4 > len(data):
        raise DccError("TRUNCATED", "direction offset table")
    offsets: List[int] = []
    for i in range(directions):
        off = _u32le(data, 15 + i * 4)
        if off >= len(data):
            raise DccError("BAD_OFFSET", f"direction {i} offset 0x{off:X}")
        offsets.append(off)
    return Dcc(signature, version, directions, fpd, tag, total_size_coded,
               offsets)


# ---------------------------------------------------------------------------
# Cell tiling (mirrors frame_cell_count / frame_cell_sizes / tiles_build)
# ---------------------------------------------------------------------------


def _cell_count(pos: int, size: int) -> int:
    first = 4 - (pos & 3)
    rem = size - first
    if rem <= 1:
        return 1
    tmp = rem - 1
    n = 2 + tmp // 4
    if tmp & 3 == 0:
        n -= 1
    return n


def _cell_sizes(pos: int, size: int, n: int) -> List[int]:
    first = 4 - (pos & 3)
    if n == 1:
        return [size]
    out = [first] + [4] * (n - 2)
    out.append(size - first - 4 * (n - 2))
    return out


def _frame_cells(dir_min_x: int, dir_min_y: int, fr: FrameHdr) -> Tuple[int, int, List[tuple]]:
    """Tile a frame's box with 4-px cells (partial first column/row),
    offsets relative to the direction box origin (dcc.c tiles_build)."""
    fx = fr.min_x - dir_min_x
    fy = fr.min_y - dir_min_y
    nw = _cell_count(fx, fr.box_w)
    nh = _cell_count(fy, fr.box_h)
    ws = _cell_sizes(fx, fr.box_w, nw)
    hs = _cell_sizes(fy, fr.box_h, nh)
    cells: List[tuple] = []
    cy = fy
    for y in range(nh):
        cx = fx
        for x in range(nw):
            cells.append((cx, cy, ws[x], hs[y]))
            cx += ws[x]
        cy += hs[y]
    return nw, nh, cells


def _popcount4(m: int) -> int:
    return (m & 1) + ((m >> 1) & 1) + ((m >> 2) & 1) + ((m >> 3) & 1)


def _fnv_chain(h: int, b: bytes) -> int:
    for c in b:
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


# ---------------------------------------------------------------------------
# Strict direction decode (mirrors d2r_dcc_decode_direction + recording)
# ---------------------------------------------------------------------------


def decode_direction(data: bytes, dcc: Dcc, di: int) -> DirDecode:
    start = dcc.direction_offsets[di]
    end = len(data)
    for off in dcc.direction_offsets:
        if start < off < end:
            end = off
    if start >= end:
        raise DccError("BAD_OFFSET", f"direction {di} empty span")
    out = DirDecode(index=di, start=start, end=end, out_size_coded=0,
                    flags=0, crazy=[], widths=[])
    bs = Bits(data, end * 8, start * 8)

    out.out_size_coded = bs.get(32)
    out.flags = bs.get(2)
    # seven 4-bit crazy-table indices: var0, width, height, xoffset,
    # yoffset, optional-bytes, coded-bytes (dcc.c order)
    out.crazy = [bs.get(4) for _ in range(7)]
    out.widths = [CRAZY_BITS[c] for c in out.crazy]
    if bs.overrun:
        raise DccError("TRUNCATED", f"direction {di} header")
    (var0_bits, width_bits, height_bits, xoffset_bits, yoffset_bits,
     optional_bits, coded_bytes_bits) = out.widths
    if (optional_bits > 32 or coded_bytes_bits > 32 or width_bits > 32 or
            height_bits > 32 or xoffset_bits > 32 or yoffset_bits > 32):
        raise DccError("TRUNCATED", f"direction {di} absurd widths")

    minx, miny = 1 << 62, 1 << 62
    maxx, maxy = -(1 << 62), -(1 << 62)
    for f in range(dcc.frames_per_direction):
        fr = FrameHdr(
            variable0=bs.get(var0_bits),
            width=bs.get(width_bits),
            height=bs.get(height_bits),
            x_offset=bs.get_signed(xoffset_bits),
            y_offset=bs.get_signed(yoffset_bits),
            optional_bytes=bs.get(optional_bits),
            coded_bytes=bs.get(coded_bytes_bits),
            bottom_up=bs.get(1),
        )
        if bs.overrun:
            raise DccError("TRUNCATED", f"direction {di} frame {f} header")
        if fr.optional_bytes != 0 or fr.bottom_up != 0:
            raise DccError(
                "UNSUPPORTED",
                f"direction {di} frame {f}: optional={fr.optional_bytes} "
                f"bottom_up={fr.bottom_up}")
        top = fr.y_offset - fr.height + 1
        if (fr.width == 0 or fr.height == 0 or fr.width > MAX_DIM or
                fr.height > MAX_DIM or top < INT32_MIN or top > INT32_MAX):
            raise DccError("BAD_DIM",
                           f"direction {di} frame {f} box "
                           f"{fr.width}x{fr.height}@{fr.x_offset},{top}")
        fr.min_x, fr.min_y = fr.x_offset, top
        fr.box_w, fr.box_h = fr.width, fr.height
        minx, miny = min(minx, fr.min_x), min(miny, fr.min_y)
        maxx = max(maxx, fr.min_x + fr.box_w)
        maxy = max(maxy, fr.min_y + fr.box_h)
        out.frames.append(fr)

    bw_, bh_ = maxx - minx, maxy - miny
    if (bw_ < 1 or bh_ < 1 or bw_ > MAX_DIM or bh_ > MAX_DIM or
            bw_ * bh_ > MAX_PIXELS):
        raise DccError("BAD_DIM", f"direction {di} box {bw_}x{bh_}")
    out.min_x, out.min_y = minx, miny
    out.width, out.height = bw_, bh_

    if out.flags & 2:
        out.equal_cells_decl = bs.get(20)
    out.pixel_mask_decl = bs.get(20)
    if out.flags & 1:
        out.encoding_decl = bs.get(20)
        out.raw_pixels_decl = bs.get(20)
    if bs.overrun:
        raise DccError("TRUNCATED", f"direction {di} stream sizes")

    for i in range(256):
        if bs.get(1):
            if len(out.palette_map) >= 256:
                raise DccError("TRUNCATED", f"direction {di} palette bitmap")
            out.palette_map.append(i)
    out.palette_count = len(out.palette_map)
    if bs.overrun:
        raise DccError("TRUNCATED", f"direction {di} palette bitmap")

    # ---- split the five sub-streams, preserving bit phase (dcc.c) --------
    base = bs.pos
    declared = (out.equal_cells_decl + out.pixel_mask_decl +
                out.encoding_decl + out.raw_pixels_decl)
    if declared > end * 8 - base:
        raise DccError("TRUNCATED", f"direction {di} declared sizes overrun")
    ec_pos = base
    pm_pos = ec_pos + out.equal_cells_decl
    et_pos = pm_pos + out.pixel_mask_decl
    rp_pos = et_pos + out.encoding_decl
    pcd_pos = rp_pos + out.raw_pixels_decl

    ec = Bits(data, pm_pos, ec_pos)
    pm = Bits(data, et_pos, pm_pos)
    et = Bits(data, rp_pos, et_pos)
    rp = Bits(data, pcd_pos, rp_pos)
    pcd = Bits(data, end * 8, pcd_pos)

    W, H = out.width, out.height
    hcc = 1 + (W - 1) // 4
    vcc = 1 + (H - 1) // 4
    tiles = [_frame_cells(out.min_x, out.min_y, fr) for fr in out.frames]

    # ---- pass 1: fill the pixel buffer (records one visit per entry) -----
    cellbuf: List[Optional[List[int]]] = [None] * (hcc * vcc)
    for f in range(dcc.frames_per_direction):
        nw, nh, cells = tiles[f]
        fr = out.frames[f]
        ox = (fr.min_x - out.min_x) // 4
        oy = (fr.min_y - out.min_y) // 4
        for cy in range(nh):
            for cx in range(nw):
                c = cx + cy * nw
                cur = (ox + cx) + (oy + cy) * hcc
                old = cellbuf[cur]
                first_touch = old is None
                eq = None
                if not first_touch:
                    if out.flags & 2:
                        eq = ec.get(1)
                        out.equal_cells_read += 1
                        out.eq_stream.append(eq)
                        if eq:
                            continue  # equal cell: copied at pass 2
                    mask = pm.get(4)
                    out.pixel_mask_read += 4
                    out.mask_stream.append(mask)
                    mask_read = True
                else:
                    mask = 0xF
                    mask_read = False
                nbits = _popcount4(mask)
                enc = None
                if nbits > 0 and out.flags & 1:
                    enc = et.get(1)
                    out.encoding_read += 1
                    out.enc_stream.append(enc)
                stack: List[int] = []
                last = 0
                for _ in range(nbits):
                    if enc:
                        v = rp.get(8)
                        out.raw_pixels_read += 8
                        out.raw_stream.append(v)
                    else:
                        v = last
                        while True:
                            disp = pcd.get(4)
                            out.pixel_code_read += 4
                            out.pass1_codes.append(disp)
                            v += disp
                            if not (disp == 15 and not pcd.overrun and
                                    v < out.palette_count):
                                break
                    if v == last:
                        break  # zero displacement: stop (slot value 0)
                    if v >= out.palette_count:
                        raise DccError(
                            "OVERFLOW",
                            f"direction {di} frame {f} cell value {v} >= "
                            f"palette {out.palette_count}")
                    stack.append(v)
                    last = v
                if (ec.overrun or pm.overrun or et.overrun or rp.overrun or
                        pcd.overrun):
                    raise DccError("TRUNCATED",
                                   f"direction {di} frame {f} cell streams")
                # entry: stack values fill the set mask bits low -> high,
                # largest first; unset slots inherit the previous entry.
                cur_idx = len(stack) - 1
                val = [0, 0, 0, 0]
                for i in range(4):
                    if mask & (1 << i):
                        val[i] = stack[cur_idx] if cur_idx >= 0 else 0
                        cur_idx -= 1
                    else:
                        val[i] = old[i] if old is not None else 0
                cellbuf[cur] = val
                x, y, w, h = cells[c]
                out.visits.append(CellVisit(
                    frame=f, cell_idx=c, cur=cur, x=x, y=y, w=w, h=h,
                    first_touch=first_touch, eq=eq, mask=mask,
                    mask_read=mask_read, enc=enc, stack=stack,
                    val_code=list(val), val=val,
                    old_val=list(old) if old is not None else None))

    # map raw codes -> real palette indices (dcc.c re-checks, then maps)
    for v in out.visits:
        for k in range(4):
            if v.val[k] >= out.palette_count:
                raise DccError("OVERFLOW",
                               f"direction {di} entry code {v.val[k]} >= "
                               f"palette {out.palette_count}")
            v.val[k] = out.palette_map[v.val[k]]

    # ---- pass 2: generate frame pixels ------------------------------------
    dbuf = bytearray(W * H)
    last_x = [-1] * (hcc * vcc)
    last_y = [-1] * (hcc * vcc)
    last_w = [0] * (hcc * vcc)
    last_h = [0] * (hcc * vcc)
    pbi = 0
    for f in range(dcc.frames_per_direction):
        nw, nh, cells = tiles[f]
        for cy in range(nh):
            for cx in range(nw):
                c = cx + cy * nw
                x, y, w, h = cells[c]
                gx, gy = x // 4, y // 4
                gi = gx + gy * hcc
                matched = (pbi < len(out.visits) and
                           out.visits[pbi].frame == f and
                           out.visits[pbi].cell_idx == c)
                if w == 0 or h == 0:
                    if matched:
                        pbi += 1
                    continue
                if not matched:
                    # equal-cell path: copy from the cell's previous
                    # placement (same size) or clear it.
                    if last_w[gi] == w and last_h[gi] == h and last_x[gi] >= 0:
                        src = [
                            bytes(dbuf[(last_y[gi] + r) * W + last_x[gi]:
                                       (last_y[gi] + r) * W + last_x[gi] + w])
                            for r in range(h)]
                        for r in range(h):
                            rr = h - 1 - r if y > last_y[gi] else r
                            dbuf[(y + rr) * W + x:(y + rr) * W + x + w] = \
                                src[rr]
                    else:
                        for r in range(h):
                            dbuf[(y + r) * W + x:(y + r) * W + x + w] = \
                                bytes(w)
                else:
                    v = out.visits[pbi]
                    if v.val[0] == v.val[1]:
                        fill = bytes([v.val[0]]) * w
                        for r in range(h):
                            dbuf[(y + r) * W + x:(y + r) * W + x + w] = fill
                    else:
                        code_bits = 2 if v.val[1] != v.val[2] else 1
                        v.code_bits = code_bits
                        cmask = (1 << code_bits) - 1
                        total = w * h
                        blob = pcd.get_bulk(total * code_bits)
                        out.pixel_code_read += total * code_bits
                        for k in range(total):
                            code = (blob >> (k * code_bits)) & cmask
                            out.pass2_codes.append(code)
                            v.codes.append(code)
                        for r in range(h):
                            roff = (y + r) * W + x
                            for xx in range(w):
                                dbuf[roff + xx] = v.val[v.codes[
                                    r * w + xx] & cmask]
                    pbi += 1
                last_x[gi], last_y[gi] = x, y
                last_w[gi], last_h[gi] = w, h

        # crop this frame's box out of the direction buffer NOW: the
        # buffer persists across frames, so later frames would otherwise
        # overwrite earlier frames' views (dcc.c crops inside the loop).
        fr = out.frames[f]
        if fr.box_w and fr.box_h:
            fx = fr.min_x - out.min_x
            fy = fr.min_y - out.min_y
            fr.pixels = b"".join(
                bytes(dbuf[(fy + r) * W + fx:(fy + r) * W + fx + fr.box_w])
                for r in range(fr.box_h))

    if pcd.overrun:
        raise DccError("OVERFLOW", f"direction {di} pixel-code overrun")

    out.streams_exact = (
        out.equal_cells_read == out.equal_cells_decl and
        out.pixel_mask_read == out.pixel_mask_decl and
        out.encoding_read == out.encoding_decl and
        out.raw_pixels_read == out.raw_pixels_decl)

    # verbatim padding after each stream's consumed bits (E7)
    out.pads = [
        ec.raw(ec_pos + out.equal_cells_read, pm_pos),
        pm.raw(pm_pos + out.pixel_mask_read, et_pos),
        et.raw(et_pos + out.encoding_read, rp_pos),
        rp.raw(rp_pos + out.raw_pixels_read, pcd_pos),
        pcd.raw(pcd_pos + out.pixel_code_read, end * 8),
    ]
    h = 0xCBF29CE484222325
    for fr in out.frames:
        h = _fnv_chain(h, fr.pixels)
    out.pixels_fnv = f"{h:016X}"
    return out


def decode_file(data: bytes) -> Dcc:
    dcc = parse(data)
    for di in range(dcc.directions):
        dcc.dirs.append(decode_direction(data, dcc, di))
    return dcc


# ---------------------------------------------------------------------------
# Re-encode (rules E1-E7)
# ---------------------------------------------------------------------------

def derive_enc(v: CellVisit) -> int:
    """Pinned rule E6 (corpus: 516,880/516,880 cells, 100.0000%).

    Raw 8-bit codes win when they are cheaper: the raw path writes one byte
    per coded value plus the stop byte (a zero displacement still consumes
    its byte), while the code path writes chain_cost(stack) displacement
    nibbles and its stop marker is not charged.
    """
    stop = 1 if _popcount4(v.mask) > len(v.stack) else 0
    return 1 if _chain_cost(v.stack) > 2 * len(v.stack) + stop else 0


def derive_mask(v: CellVisit) -> int:
    """Rule E6 minimal mask: exactly the slots whose value changed
    (compared in code space, where the encoder worked)."""
    mask = 0
    if v.old_val is not None:
        for i in range(4):
            if v.val_code[i] != v.old_val[i]:
                mask |= 1 << i
    return mask


def derive_pass1_codes(v: CellVisit) -> List[int]:
    """Rule E5 displacement chain for one cell's value stack.

    popcount(mask) values are coded; a stack shorter than that means the
    chain ended with the zero-displacement stop marker (one 0 code).
    """
    codes: List[int] = []
    last = 0
    for sv in v.stack:
        codes.extend(_delta_codes(sv - last))
        last = sv
    if _popcount4(v.mask) > len(v.stack):
        codes.append(0)  # stop marker
    return codes


def derive_pass2_codes(v: CellVisit, d: DirDecode) -> List[int]:
    """Rule E5 per-pixel codes: lowest entry slot holding the pixel value."""
    if v.w == 0 or v.h == 0 or v.val[0] == v.val[1]:
        return []
    fr = d.frames[v.frame]
    fx = fr.min_x - d.min_x  # frame box origin within the direction box
    fy = fr.min_y - d.min_y
    codes: List[int] = []
    for r in range(v.h):
        base = ((v.y - fy) + r) * fr.box_w + (v.x - fx)
        for xx in range(v.w):
            px = fr.pixels[base + xx]
            codes.append(next(i for i in range(4) if v.val[i] == px))
    return codes


def _dir_span(d: DirDecode, data: bytes, semantic: bool) -> bytes:
    """Re-encode one direction span.

    semantic=False: pure transcript — every stream re-emitted from the
    decode transcripts (structure tier; bit-accounting proof).
    semantic=True: the pixel-code and raw-pixel streams re-derive from the
    decoded values/pixels (rules E5) — caller has verified the rules.
    """
    bw = BitWriter()
    bw.put(32, d.out_size_coded)
    bw.put(2, d.flags)
    for c in d.crazy:
        bw.put(4, c)
    (var0_bits, width_bits, height_bits, xoffset_bits, yoffset_bits,
     optional_bits, coded_bytes_bits) = d.widths
    for fr in d.frames:
        bw.put(var0_bits, fr.variable0)
        bw.put(width_bits, fr.width)
        bw.put(height_bits, fr.height)
        bw.put(xoffset_bits, fr.x_offset & ((1 << xoffset_bits) - 1))
        bw.put(yoffset_bits, fr.y_offset & ((1 << yoffset_bits) - 1))
        bw.put(optional_bits, fr.optional_bytes)
        bw.put(coded_bytes_bits, fr.coded_bytes)
        bw.put(1, fr.bottom_up)
    if d.flags & 2:
        bw.put(20, d.equal_cells_decl)
    bw.put(20, d.pixel_mask_decl)
    if d.flags & 1:
        bw.put(20, d.encoding_decl)
        bw.put(20, d.raw_pixels_decl)
    used = [0] * 256
    for idx in d.palette_map:
        used[idx] = 1
    for i in range(256):
        bw.put(1, used[i])

    if semantic:
        ec = _render([(1, b) for b in d.eq_stream])
        pm = _render([(4, m) for m in d.mask_stream])
        et = _render([(1, e) for e in d.enc_stream])
        rp_bits: List[Tuple[int, int]] = []
        for v in d.visits:
            if not v.enc:
                continue
            rp_bits.extend((8, r) for r in v.stack)
            if _popcount4(v.mask) > len(v.stack):
                rp_bits.append((8, v.stack[-1] if v.stack else 0))
        rp = _render(rp_bits)
        p1: List[int] = []
        for v in d.visits:
            if v.enc:
                continue
            p1.extend(derive_pass1_codes(v))
        pcd1 = _render([(4, c) for c in p1])
        p2: List[Tuple[int, int]] = []
        for v in d.visits:
            codes = derive_pass2_codes(v, d)
            cb = 2 if v.val[1] != v.val[2] else 1
            p2.extend((cb, c) for c in codes)
        pcd2 = _render(p2)
    else:
        ec = _render([(1, b) for b in d.eq_stream])
        pm = _render([(4, m) for m in d.mask_stream])
        et = _render([(1, e) for e in d.enc_stream])
        rp = _render([(8, r) for r in d.raw_stream])
        pcd1 = _render([(4, c) for c in d.pass1_codes])
        pcd2 = _render([(v.code_bits, c) for v in d.visits
                        for c in v.codes])

    bw.put_bits(ec + d.pads[0])
    bw.put_bits(pm + d.pads[1])
    bw.put_bits(et + d.pads[2])
    bw.put_bits(rp + d.pads[3])
    bw.put_bits(pcd1 + pcd2 + d.pads[4])
    out = bw.getvalue()
    if len(out) != d.end - d.start:
        raise DccError("BAD_OFFSET",
                       f"direction {d.index} re-encode {len(out)} != span "
                       f"{d.end - d.start}")
    return out


def _encode_file(data: bytes, dcc: Dcc, semantic: bool) -> bytes:
    """Rules E1/E7: header + inter-span bytes verbatim; spans re-encoded."""
    out = bytearray(data)
    for d in dcc.dirs:
        span = _dir_span(d, data, semantic)
        out[d.start:d.end] = span
    return bytes(out)


# ---------------------------------------------------------------------------
# Choice-rule verification + roundtrip driver
# ---------------------------------------------------------------------------


def verify_rules(d: DirDecode) -> dict:
    """Per-direction coding-rule verification (the gap analysis)."""
    g = {
        "pcd1_ok": True, "pcd2_ok": True, "raw_ok": True,
        "mask_ok": True, "enc_ok": True,
        "eq0_bad": 0, "eq0_total": 0, "eq1_total": 0,
        "mask_bad": 0, "mask_total": 0,
        "enc_bad": 0, "enc_total": 0,
        "pcd2_dup": 0,
    }
    g["eq1_total"] = sum(1 for b in d.eq_stream if b == 1)
    for v in d.visits:
        if v.eq == 0:
            g["eq0_total"] += 1
            if v.old_val is not None and v.val_code == v.old_val:
                g["eq0_bad"] += 1  # encoder re-coded an identical entry
        if v.mask_read:
            g["mask_total"] += 1
            if v.mask != derive_mask(v):
                g["mask_bad"] += 1
        if v.enc is not None:
            g["enc_total"] += 1
            if v.enc != derive_enc(v):
                g["enc_bad"] += 1
        if v.w and v.h and v.val[0] != v.val[1]:
            codes = derive_pass2_codes(v, d)
            if codes != v.codes:
                g["pcd2_ok"] = False
                if len({v.val[0], v.val[1], v.val[2], v.val[3]}) < 4:
                    g["pcd2_dup"] += 1
    # stream-wide pass-1 / raw derivations
    flat: List[int] = []
    raw: List[int] = []
    for v in d.visits:
        if v.enc:
            raw.extend(v.stack)
            if _popcount4(v.mask) > len(v.stack):
                raw.append(v.stack[-1] if v.stack else 0)  # stop byte
            continue
        flat.extend(derive_pass1_codes(v))
    g["pcd1_ok"] = flat == d.pass1_codes
    g["raw_ok"] = raw == d.raw_stream
    g["mask_ok"] = g["mask_bad"] == 0
    g["enc_ok"] = g["enc_bad"] == 0
    return g


def roundtrip_bytes(data: bytes, name: str) -> dict:
    """One file's decode -> re-encode -> byte-compare report record."""
    rec: dict = {"file": name, "size": len(data)}
    try:
        dcc = parse(data)
    except DccError as e:
        rec.update(verdict="PARSE_REJECT", error=str(e), errstr=e.errstr,
                   root_cause=_classify_reject(e))
        return rec
    rec["version"] = dcc.version
    rec["directions"] = dcc.directions
    rec["frames_per_direction"] = dcc.frames_per_direction
    try:
        dcc = decode_file(data)
    except DccError as e:
        rec.update(verdict="DECODE_REJECT", error=str(e), errstr=e.errstr,
                   root_cause=_classify_reject(e))
        return rec
    rec["palette_counts"] = [d.palette_count for d in dcc.dirs]
    rec["streams_exact"] = all(d.streams_exact for d in dcc.dirs)
    rec["pixels_fnv"] = [d.pixels_fnv for d in dcc.dirs]

    # tier 1 — structure: transcript re-encode must reproduce the bytes
    try:
        rs = _encode_file(data, dcc, semantic=False)
    except DccError as e:
        rec.update(verdict="RESERIALIZE_DIFF", error=str(e),
                   root_cause="transcript re-encode failed: " + e.detail)
        return rec
    rec["structure_verified"] = rs == data
    if not rec["structure_verified"]:
        i = _first_diff(rs, data)
        rec.update(verdict="RESERIALIZE_DIFF", first_diff_offset=i,
                   root_cause="transcript re-encode diverged (decoder "
                              "bit-accounting bug)")
        return rec

    # tier 2 — coding rules E5/E6. The pixel-code, raw-code, pixel-mask and
    # encoding-type streams must re-derive exactly; equal-cell bits are an
    # encoder policy not recoverable from pixels (the decoder output is
    # identical either way when entry==prev) and are replayed.
    rules = [verify_rules(d) for d in dcc.dirs]
    rec["rules"] = rules
    ok = all(r["pcd1_ok"] and r["pcd2_ok"] and r["raw_ok"] and
             r["mask_ok"] and r["enc_ok"] for r in rules)
    if not ok:
        rec.update(verdict="SEMANTIC_GAP", divergence=_divergence_summary(
            rules, dcc),
            root_cause=_gap_root_cause(rules, dcc))
        return rec
    try:
        reenc = _encode_file(data, dcc, semantic=True)
    except DccError as e:
        rec.update(verdict="SEMANTIC_GAP", error=str(e),
                   root_cause="semantic re-encode failed: " + e.detail)
        return rec
    if reenc == data:
        rec["verdict"] = "EXACT"
    else:
        i = _first_diff(reenc, data)
        rec.update(verdict="SEMANTIC_GAP", first_diff_offset=i,
                   reencoded_size=len(reenc),
                   root_cause="rule-verified re-encode still diverges at "
                              f"byte {i} (unexpected)")
    return rec


def _first_diff(a: bytes, b: bytes) -> int:
    n = min(len(a), len(b))
    for i in range(n):
        if a[i] != b[i]:
            return i
    return n


def _divergence_summary(rules: List[dict], dcc: Dcc) -> dict:
    out: dict = {}
    for d, r in zip(dcc.dirs, rules):
        g: dict = {}
        if not r["pcd1_ok"]:
            g["pass1_codes"] = "displacement-chain derivation differs"
        if not r["pcd2_ok"]:
            g["pass2_codes"] = (f"pixel-code derivation differs "
                                f"({r['pcd2_dup']} duplicate-slot cells)")
        if not r["raw_ok"]:
            g["raw_pixels"] = "raw-code derivation differs"
        if r["mask_bad"]:
            g["pixel_mask"] = (f"non-minimal mask on {r['mask_bad']}/"
                               f"{r['mask_total']} cells")
        if r["enc_bad"]:
            g["encoding_type"] = (f"raw-vs-code policy differs on "
                                  f"{r['enc_bad']}/{r['enc_total']} cells")
        if r["eq0_bad"]:
            g["equal_cell"] = (f"eq=0 with entry==prev on {r['eq0_bad']}/"
                               f"{r['eq0_total']} revisits")
        if g:
            out[f"dir{d.index}"] = g
    return out


def _gap_root_cause(rules: List[dict], dcc: Dcc) -> str:
    s = _divergence_summary(rules, dcc)
    if not s:
        return "byte-level divergence after decode"
    parts = []
    for k in sorted(s):
        for stream, why in s[k].items():
            parts.append(f"{k}/{stream}: {why}")
    return "; ".join(parts)


def _classify_reject(e: DccError) -> str:
    """Named root causes for strict rejections (mirrors dcc.c families)."""
    return {
        "UNSUPPORTED": ("optional bytes / bottom-up frame: stock files "
                        "never use them (runtime dcc.c rejects; the Go "
                        "reference panics)"),
        "SIGNATURE": "not a DCC (signature byte != 0x74)",
        "TAG": "tag field != 1 (strict decoders reject)",
        "BAD_COUNT": "directions/frames-per-direction outside the sane range",
        "BAD_OFFSET": "direction offset outside the buffer",
        "BAD_DIM": "frame/direction box empty or oversized",
        "OVERFLOW": ("pixel-code chain overran the compacted palette "
                     "(strict decoders reject)"),
        "TRUNCATED": "bit stream ran past the end of the buffer",
    }.get(e.code, f"strict decode rejected ({e.errstr})")


# ---------------------------------------------------------------------------
# Probe — encoder-rule pinning statistics over a corpus
# ---------------------------------------------------------------------------


def _cmd_probe(args) -> int:
    files = _iter_files(args, ".dcc")
    if not files:
        print("probe: no input files", file=sys.stderr)
        return 2
    flags = {0: 0, 1: 0, 2: 0, 3: 0}
    n_files = n_dirs = 0
    p1_match = p1_total = p2_match = p2_total = raw_match = raw_total = 0
    mask_bad = mask_total = enc_bad = enc_total = 0
    eq0_bad = eq0_total = eq1_total = 0
    for p in files:
        with open(p, "rb") as f:
            data = f.read()
        try:
            dcc = decode_file(data)
        except DccError:
            continue
        n_files += 1
        for d in dcc.dirs:
            n_dirs += 1
            flags[d.flags] = flags.get(d.flags, 0) + 1
            r = verify_rules(d)
            p1_total += 1
            p1_match += 1 if r["pcd1_ok"] else 0
            p2_total += 1
            p2_match += 1 if r["pcd2_ok"] else 0
            raw_total += 1
            raw_match += 1 if r["raw_ok"] else 0
            mask_bad += r["mask_bad"]
            mask_total += r["mask_total"]
            enc_bad += r["enc_bad"]
            enc_total += r["enc_total"]
            eq0_bad += r["eq0_bad"]
            eq0_total += r["eq0_total"]
            eq1_total += r["eq1_total"]
    print(f"probe: files={n_files} directions={n_dirs}")
    print(f"  compression flags 0/1/2/3: "
          f"{flags[0]}/{flags[1]}/{flags[2]}/{flags[3]}")
    print(f"  pass-1 chain derivation (dir-level):  {p1_match}/{p1_total}")
    print(f"  pass-2 code derivation (dir-level):   {p2_match}/{p2_total}")
    print(f"  raw-code derivation (dir-level):      {raw_match}/{raw_total}")
    print(f"  minimal-mask rule (cells):  {mask_total - mask_bad}/{mask_total}")
    print(f"  encoding rule raw-if-cheaper (cells): "
          f"{enc_total - enc_bad}/{enc_total}")
    print(f"  eq=0 requires entry!=prev:  {eq0_total - eq0_bad}/{eq0_total} "
          f"(eq=1 cells [policy, replayed]: {eq1_total})")
    return 0


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def _iter_files(args, ext: str) -> List[str]:
    files: List[str] = []
    if getattr(args, "tree", None):
        for dirpath, _, names in os.walk(args.tree):
            for n in sorted(names):
                if n.lower().endswith(ext):
                    files.append(os.path.join(dirpath, n))
    files.extend(args.files)
    return files


def _summary_line(recs: List[dict]) -> str:
    c = {"EXACT": 0, "SEMANTIC_GAP": 0, "RESERIALIZE_DIFF": 0,
         "DECODE_REJECT": 0, "PARSE_REJECT": 0}
    for r in recs:
        c[r["verdict"]] = c.get(r["verdict"], 0) + 1
    total = len(recs)
    decoded = total - c["DECODE_REJECT"] - c["PARSE_REJECT"]
    dec_pct = 100.0 * c["EXACT"] / decoded if decoded else 0.0
    struct_ok = sum(1 for r in recs if r.get("structure_verified"))
    return (f"--- files={total} exact={c['EXACT']} "
            f"semantic_gap={c['SEMANTIC_GAP']} "
            f"reserialize_diff={c['RESERIALIZE_DIFF']} "
            f"decode_rejected={c['DECODE_REJECT']} "
            f"parse_rejected={c['PARSE_REJECT']} "
            f"exact_pct={100.0 * c['EXACT'] / total:.3f} "
            f"decoded_exact_pct={dec_pct:.3f} "
            f"structure_verified={struct_ok}/{decoded}")


def _cmd_roundtrip(args) -> int:
    files = _iter_files(args, ".dcc")
    if not files:
        print("roundtrip: no input files", file=sys.stderr)
        return 2
    fh = open(args.report, "w") if args.report else None
    recs: List[dict] = []
    try:
        for p in files:
            with open(p, "rb") as f:
                data = f.read()
            rec = roundtrip_bytes(data, p)
            recs.append(rec)
            if fh:
                fh.write(json.dumps(rec) + "\n")
            v = rec["verdict"]
            if v == "SEMANTIC_GAP":
                print(f"GAP {p}: {rec.get('root_cause')}")
            elif v == "RESERIALIZE_DIFF":
                print(f"RSER {p}: {rec.get('root_cause')}")
            elif v.endswith("REJECT"):
                print(f"REJECT {p}: {rec.get('error')}")
    finally:
        if fh:
            fh.close()
    print(_summary_line(recs))
    return 0


def _cmd_info(args) -> None:
    with open(args.file, "rb") as f:
        data = f.read()
    dcc = parse(data)
    print(f"{args.file}: sig=0x{dcc.signature:02X} version={dcc.version} "
          f"dirs={dcc.directions} fpd={dcc.frames_per_direction} "
          f"tag={dcc.tag} total_size_coded={dcc.total_size_coded}")
    for di in range(dcc.directions):
        d = decode_direction(data, dcc, di)
        print(f"  [{di}] @0x{d.start:X}..0x{d.end:X} flags={d.flags} "
              f"box={d.width}x{d.height}@({d.min_x},{d.min_y}) "
              f"palette={d.palette_count} streams_exact={d.streams_exact} "
              f"frames={len(d.frames)} visits={len(d.visits)}")


def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    rt = sub.add_parser("roundtrip", help="decode -> re-encode -> compare")
    rt.add_argument("files", nargs="*", help=".dcc files")
    rt.add_argument("--tree", help="recurse a directory for .dcc files")
    rt.add_argument("--report", help="write JSONL report here")

    pr = sub.add_parser("probe", help="encoder-rule pinning statistics")
    pr.add_argument("files", nargs="*")
    pr.add_argument("--tree")

    info = sub.add_parser("info", help="print structure facts")
    info.add_argument("file")

    args = ap.parse_args(argv)
    if args.cmd == "info":
        _cmd_info(args)
        return 0
    if args.cmd == "probe":
        return _cmd_probe(args)
    return _cmd_roundtrip(args)


if __name__ == "__main__":
    sys.exit(main())
