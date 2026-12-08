#!/usr/bin/env python3
"""mapview.py — Diablo II map (DS1+DT1) viewer / cross-check oracle (stdlib only).

Independent Python implementations of the DT1 and DS1 decoders, used to
cross-check the C decoders in runtime/src/{dt1,ds1}.c on real assets
(FNV-1a hashes must match), plus an isometric compositor that renders a
level preset into a PNG (floors -> shadows -> lower walls -> upper walls
-> roofs, the same painter order as the game).

Usage:
  mapview.py dt1 FILE.dt1 [--pal pal.dat] [--tile N] [-o out.png] [--hash]
  mapview.py ds1 FILE.ds1 [--hash]
  mapview.py render FILE.ds1 --tiles a.dt1 [b.dt1 ...] --pal pal.dat \
          [--pl2 Pal.pl2] [--scale S] -o out.png

Format references: docs/reversing/MAP_ASSETS.md (DT1/DS1 layout and the C
decoders this tool cross-checks), docs/research/formats.md.
Study-only derivation from GPL decoders (OpenDiablo2/OpenD2/Diablerie) and
public format docs — layout facts, no code copied. Stdlib only.

Error contract: input/path problems exit non-zero with a one-line
"tool: path: reason" message on stderr (never a traceback). Exit 0 on
success, 1 on data/input errors, 2 on usage errors (argparse).
"""
import argparse
import struct
import sys
import zlib


# ----------------------------------------------------------------------
# shared helpers
# ----------------------------------------------------------------------
def fnv1a(buf):
    h = 2166136261
    for b in buf:
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def read_bytes(path):
    """Read a whole file; a missing/unreadable path is a clean CLI error."""
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError as e:
        raise SystemExit(f"mapview: {path}: {e.strerror or e}")


def write_png(path, w, h, rgb, scale=1):
    def chunk(tag, payload):
        c = struct.pack(">I", len(payload)) + tag + payload
        return c + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)

    sw, sh = w * scale, h * scale
    raw = bytearray()
    for y in range(sh):
        raw.append(0)
        sy = y // scale
        line = bytearray()
        for x in range(sw):
            p = (sy * w + x // scale) * 3
            line += rgb[p:p + 3]
        raw += line

    def be32(v):
        return struct.pack(">I", v)

    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", be32(sw) + be32(sh) + bytes([8, 2, 0, 0, 0]))
           + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
           + chunk(b"IEND", b""))
    try:
        with open(path, "wb") as f:
            f.write(png)
    except OSError as e:
        raise SystemExit(f"mapview: {path}: {e.strerror or e}")


def load_pal_dat(path):
    """768 bytes, 256 x (B,G,R) — blue first."""
    raw = read_bytes(path)
    if len(raw) < 768:
        raise SystemExit(f"{path}: not a pal.dat (short)")
    pal = []
    for i in range(256):
        b, g, r = raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]
        pal.append((r, g, b))
    return pal


class Pl2:
    """Palette transforms at fixed offsets (see d2r/d2pal.h). We only use
    the 50% alpha-blend table for shadows: out = blend50[src][dst]."""
    BLEND50 = 0x13500

    def __init__(self, path):
        data = read_bytes(path)
        if len(data) < 443175:
            raise SystemExit(f"{path}: not a Pal.pl2 (short)")
        self.data = data

    def blend50(self, src, dst):
        off = self.BLEND50 + src * 256 + dst
        return self.data[off]


# ----------------------------------------------------------------------
# DT1
# ----------------------------------------------------------------------
# isometric sub-tile: 15 rows of a 32-wide diamond, 256 pixels total
XJUMP = (14, 12, 10, 8, 6, 4, 2, 0, 2, 4, 6, 8, 10, 12, 14)
NBPIX = (4, 8, 12, 16, 20, 24, 28, 32, 28, 24, 20, 16, 12, 8, 4)
BLOCK_W = 32
BLOCK_H = 32


def dt1_parse(data):
    if len(data) < 8 + 260 + 8:
        raise SystemExit("dt1: truncated header")
    major, minor = struct.unpack_from("<ii", data, 0)
    tile_count, body = struct.unpack_from("<ii", data, 8 + 260)
    if tile_count < 0 or tile_count > 16384:
        raise SystemExit("dt1: absurd tile count")
    if body < 0 or body + tile_count * 96 > len(data):
        raise SystemExit("dt1: body out of range")
    tiles = []
    for i in range(tile_count):
        o = body + i * 96
        (orientation,) = struct.unpack_from("<i", data, o)
        roof_height, material = struct.unpack_from("<hH", data, o + 4)
        height, width = struct.unpack_from("<ii", data, o + 8)
        ttype, style, seq, rarity = struct.unpack_from("<iiii", data, o + 20)
        subtile = data[o + 40:o + 65]
        bh_ptr, bh_size, nblocks = struct.unpack_from("<iii", data, o + 72)
        if bh_ptr < 0 or bh_ptr + nblocks * 20 > len(data):
            raise SystemExit("dt1: block headers out of range")
        blocks = []
        for b in range(nblocks):
            bo = bh_ptr + b * 20
            x, y = struct.unpack_from("<hh", data, bo)
            grid_x, grid_y = data[bo + 6], data[bo + 7]
            (fmt,) = struct.unpack_from("<h", data, bo + 8)
            (blen,) = struct.unpack_from("<i", data, bo + 10)
            (foff,) = struct.unpack_from("<i", data, bo + 16)
            if foff < 0 or bh_ptr + foff + blen > len(data):
                raise SystemExit("dt1: block data out of range")
            blocks.append(dict(x=x, y=y, gx=grid_x, gy=grid_y,
                               fmt=1 if fmt == 1 else 0, len=blen,
                               data=data[bh_ptr + foff:bh_ptr + foff + blen]))
        tiles.append(dict(orientation=orientation, roof_height=roof_height,
                          material=material, height=height, width=width,
                          type=ttype, style=style, sequence=seq,
                          rarity=rarity, subtile=subtile, blocks=blocks))
    return dict(major=major, minor=minor, tiles=tiles, data=data)


def dt1_block_extent(tile):
    lo = hi = 0
    if tile["blocks"]:
        lo = min(b["y"] for b in tile["blocks"])
        hi = max(b["y"] + BLOCK_H for b in tile["blocks"])
    return lo, hi


def dt1_decode_tile(tile, width, canvas_h, y_offset):
    """8-bit indexed canvas width x canvas_h; 0 = transparent.
    Returns (bytes, pixels_written). Out-of-canvas writes are clipped."""
    out = bytearray(width * canvas_h)
    written = 0
    for blk in tile["blocks"]:
        by = blk["y"] + y_offset
        if blk["fmt"] == 1:  # isometric diamond
            enc, idx = blk["data"], 0
            if len(enc) < 256:
                raise SystemExit("dt1: iso block short")
            for row in range(15):
                y = by + row
                if 0 <= y < canvas_h:
                    line = y * width
                    for k in range(NBPIX[row]):
                        x = blk["x"] + XJUMP[row] + k
                        if 0 <= x < width:
                            out[line + x] = enc[idx + k]
                            written += 1
                idx += NBPIX[row]
        else:  # RLE: (skip, run) pairs; (0,0) advances the row
            enc, idx = blk["data"], 0
            x = y = 0
            while idx < len(enc):
                if len(enc) - idx < 2:
                    raise SystemExit("dt1: rle truncated")
                skip, run = enc[idx], enc[idx + 1]
                idx += 2
                if skip == 0 and run == 0:
                    x, y = 0, y + 1
                    continue
                x += skip
                if len(enc) - idx < run:
                    raise SystemExit("dt1: rle run truncated")
                if run:
                    py = by + y
                    if 0 <= py < canvas_h:
                        line = py * width
                        for k in range(run):
                            px = x + k
                            if 0 <= px < width:
                                out[line + px] = enc[idx + k]
                                written += 1
                    idx += run
                    x += run
    return bytes(out), written


def dt1_tile_canvas(tile):
    """The (width, height, y_offset, indices) canvas convention shared with
    build/dt1_test FILE mode: h = max(|tile height|, block extent)."""
    lo, hi = dt1_block_extent(tile)
    h = abs(tile["height"])
    if hi - lo > h:
        h = hi - lo
    w = tile["width"]
    if w < 1 or w > 4096 or h < 1 or h > 4096:
        return None
    idx, _ = dt1_decode_tile(tile, w, h, -lo)
    return w, h, -lo, idx


# ----------------------------------------------------------------------
# DS1
# ----------------------------------------------------------------------
DIR_LOOKUP = (0x00, 0x01, 0x02, 0x01, 0x02, 0x03, 0x03, 0x05, 0x05, 0x06,
              0x06, 0x07, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E,
              0x0F, 0x10, 0x11, 0x12, 0x14)


def _ds1_need(data, off, n, what):
    """Bounds guard so a truncated DS1 is a clean error, not a traceback."""
    if off < 0 or off + n > len(data):
        raise SystemExit(f"ds1: {what} truncated")


def ds1_parse(data):
    if len(data) < 12:
        raise SystemExit("ds1: truncated header")
    (version,) = struct.unpack_from("<i", data, 0)
    if not 1 <= version <= 18:
        raise SystemExit(f"ds1: unsupported version {version}")
    sw, sh = struct.unpack_from("<ii", data, 4)
    w, h = sw + 1, sh + 1
    if not (0 < w <= 4096 and 0 < h <= 4096 and w * h <= (1 << 20)):
        raise SystemExit("ds1: bad grid size")
    off = 12
    act = subst_type = 0
    if version >= 8:
        (act,) = struct.unpack_from("<i", data, off); off += 4
    if version >= 10:
        (subst_type,) = struct.unpack_from("<i", data, off); off += 4

    files = []
    if version >= 3:
        (nfiles,) = struct.unpack_from("<i", data, off); off += 4
        if nfiles < 0 or nfiles > 1024:
            raise SystemExit("ds1: absurd file count")
        for _ in range(nfiles):
            end = data.find(b"\0", off)
            if end < 0:
                raise SystemExit("ds1: file name not terminated")
            files.append(data[off:end].decode("latin1"))
            off = end + 1

    if 9 <= version <= 13:
        off += 8  # unknown

    walls, floors, have_subst = 1, 1, False
    if version < 4:
        have_subst = True  # fixed 5-stream schema
    else:
        (walls,) = struct.unpack_from("<i", data, off); off += 4
        if not 0 <= walls <= 4:
            raise SystemExit("ds1: absurd wall count")
        if version >= 16:
            (floors,) = struct.unpack_from("<i", data, off); off += 4
            if not 0 <= floors <= 2:
                raise SystemExit("ds1: absurd floor count")
        have_subst = version >= 10 and subst_type in (1, 2)

    # stream schema, in file order
    L_WALL, L_ORIENT, L_FLOOR, L_SHADOW, L_SUBST = range(5)
    if version < 4:
        schema = [L_WALL, L_FLOOR, L_ORIENT, L_SUBST, L_SHADOW]
    else:
        schema = []
        for _ in range(walls):
            schema += [L_WALL, L_ORIENT]
        schema += [L_FLOOR] * floors + [L_SHADOW]
        if have_subst:
            schema += [L_SUBST]

    cells = w * h
    grids = {k: [] for k in range(5)}
    for s in schema:
        if off + cells * 4 > len(data):
            raise SystemExit("ds1: truncated layer stream")
        words = list(struct.unpack_from(f"<{cells}I", data, off))
        off += cells * 4
        if s == L_ORIENT and version < 7:
            words = [(v & ~0xFF) | (DIR_LOOKUP[v & 0xFF] if (v & 0xFF) < 25
                                    else (v & 0xFF)) for v in words]
        grids[s].append(words)

    objects = []
    if version >= 3:
        (nobj,) = struct.unpack_from("<i", data, off); off += 4
        if nobj < 0 or nobj > 65536:
            raise SystemExit("ds1: absurd object count")
        for _ in range(nobj):
            _ds1_need(data, off, 20, "object table")
            otype, oid, ox, oy, oflags = struct.unpack_from("<iiiii", data, off)
            off += 20
            objects.append(dict(type=otype, id=oid, x=ox, y=oy, flags=oflags))

    subgroups = []
    if version >= 12 and have_subst:
        if version >= 18:
            _ds1_need(data, off, 4, "substitution header")
            off += 4  # unknown2
        _ds1_need(data, off, 4, "substitution header")
        (nsub,) = struct.unpack_from("<i", data, off); off += 4
        if nsub < 0 or nsub > 65536:
            raise SystemExit("ds1: absurd subgroup count")
        for _ in range(nsub):
            _ds1_need(data, off, 20, "substitution group table")
            gx, gy, gw, gh, gu = struct.unpack_from("<iiiii", data, off)
            off += 20
            subgroups.append(dict(x=gx, y=gy, width=gw, height=gh, unknown=gu))

    npcs = []
    if version > 14:
        _ds1_need(data, off, 4, "npc table")
        (nnpc,) = struct.unpack_from("<i", data, off); off += 4
        if nnpc < 0 or nnpc > 4096:
            raise SystemExit("ds1: absurd npc count")
        for _ in range(nnpc):
            _ds1_need(data, off, 12, "npc table")
            npaths, px, py = struct.unpack_from("<iii", data, off)
            off += 12
            if npaths < 0 or npaths > 256:
                raise SystemExit("ds1: absurd path count")
            paths = []
            for _ in range(npaths):
                _ds1_need(data, off, 8, "npc path")
                pxx, pyy = struct.unpack_from("<ii", data, off)
                action = 0
                off += 8
                if version > 15:
                    _ds1_need(data, off, 4, "npc path")
                    (action,) = struct.unpack_from("<i", data, off)
                    off += 4
                paths.append(dict(x=pxx, y=pyy, action=action))
            npcs.append(dict(x=px, y=py, paths=paths))

    return dict(version=version, w=w, h=h, act=act, subst_type=subst_type,
                files=files, walls=grids[0], orients=grids[1],
                floors=grids[2], shadow=grids[3][0] if grids[3] else None,
                subst=grids[4][0] if grids[4] else None,
                objects=objects, subgroups=subgroups, npcs=npcs,
                data=data)


def ds1_layer_hash(d):
    """FNV-1a over every layer word, low byte first, in stream order:
    (wall, orient) pairs interleaved, then floors, shadow, subst — the
    same order as the build/ds1_test FILE-mode layerhash, so the Python
    and C decoders cross-check on real assets."""
    h = 2166136261
    grids = []
    for i, wall in enumerate(d["walls"]):
        grids.append(wall)
        if i < len(d["orients"]):
            grids.append(d["orients"][i])
    grids += list(d["floors"])
    grids += [g for g in (d["shadow"], d["subst"]) if g is not None]
    for grid in grids:
        for v in grid:
            for shift in (0, 8, 16, 24):
                h ^= (v >> shift) & 0xFF
                h = (h * 16777619) & 0xFFFFFFFF
    return h


# ----------------------------------------------------------------------
# isometric composition
# ----------------------------------------------------------------------
LOWER_WALLS = set(range(16, 20))
UPPER_WALLS = set(range(1, 10)) | {12, 14}
ROOF = 15


class TileSet:
    def __init__(self, paths):
        self.by_key = {}
        for p in paths:
            dt1 = dt1_parse(read_bytes(p))
            for t in dt1["tiles"]:
                self.by_key.setdefault(
                    (t["orientation"], t["style"], t["sequence"]), []).append(t)
        self.cache = {}
        for key, tiles in self.by_key.items():
            for t in tiles:
                c = dt1_tile_canvas(t)
                if c:
                    self.cache[(id(t))] = c

    def options(self, orientation, style, sequence):
        return self.by_key.get((orientation, style, sequence), [])

    def canvas(self, tile):
        return self.cache.get(id(tile))


def render(ds1_path, tile_paths, pal, out, scale=1, pl2=None):
    d = ds1_parse(read_bytes(ds1_path))
    ts = TileSet(tile_paths)
    W, H = d["w"], d["h"]

    def orient(x, y):
        return d["orients"][0][y * W + x] & 0xFF if d["orients"] else 0

    # pre-pick tiles per cell (deterministic: options[prop1 % n]; the game
    # rolls a seeded random here)
    picks = {}  # (x, y, kind) -> (w, h, indices, y_adjust, yoff)
    missing = set()
    for y in range(H):
        for x in range(W):
            for kind in ("lower", "floor", "shadow", "upper", "roof"):
                if kind == "lower":
                    ov = orient(x, y)
                    if ov not in LOWER_WALLS:
                        continue
                elif kind == "upper":
                    ov = orient(x, y)
                    if ov not in UPPER_WALLS:
                        continue
                elif kind == "floor":
                    ov = 0
                elif kind == "shadow":
                    ov = 13
                else:
                    ov = ROOF
                if kind == "floor":
                    src = d["floors"][0][y * W + x]
                elif kind == "shadow":
                    src = d["shadow"][y * W + x] if d["shadow"] else 0
                else:
                    src = d["walls"][0][y * W + x]
                if src & 0xFF == 0 or (src >> 31) & 1:  # empty / hidden
                    continue
                opts = ts.options(ov, (src >> 20) & 0x3F, (src >> 8) & 0x3F)
                if not opts:
                    missing.add((kind, ov, (src >> 20) & 0x3F,
                                 (src >> 8) & 0x3F))
                    continue
                tile = opts[(src & 0xFF) % len(opts)]
                canv = ts.canvas(tile)
                if not canv:
                    continue
                iw, ih, yoff, indices = canv
                if kind == "floor":
                    y_adjust = 0
                else:  # walls and shadows hang below the cell top
                    lo, _ = dt1_block_extent(tile)
                    y_adjust = lo + 80
                picks[(x, y, kind)] = (iw, ih, indices, y_adjust, yoff)

    max_bottom = 0
    for (x, y, kind), (iw, ih, _idx, y_adjust, _yoff) in picks.items():
        bottom = (x + y) * 40 + y_adjust - _yoff + ih
        max_bottom = max(max_bottom, bottom)
    cw = (W + H) * 80
    ch = max(max_bottom + 8, (W + H) * 40 + 8)
    rgb = bytearray(b"\x00" * (cw * ch * 3))

    # painter's passes (row-major like the game): floors+lowers+shadows,
    # then uppers, then roofs
    def draw(kindset):
        for (x, y, kind), (iw, ih, indices, y_adjust, yoff) in picks.items():
            if kind not in kindset:
                continue
            bx = (x - y + H) * 80 - 80
            by = (x + y) * 40 + y_adjust - yoff
            blend = None
            if kind == "shadow" and pl2 is not None:
                blend = "shadow"
            for row in range(ih):
                py = by + row
                if py < 0 or py >= ch:
                    continue
                srow = row * iw
                for col in range(iw):
                    px = bx + col
                    if px < 0 or px >= cw:
                        continue
                    v = indices[srow + col]
                    if v == 0:
                        continue
                    o = (py * cw + px) * 3
                    if blend:
                        # dst index: recover from current RGB via a small
                        # reverse map (built once below)
                        dst_i = revmap.get(bytes(rgb[o:o + 3]), 0)
                        v2 = pl2.blend50(v, dst_i)
                        r, g, b = pal[v2]
                    else:
                        r, g, b = pal[v]
                    rgb[o] = r
                    rgb[o + 1] = g
                    rgb[o + 2] = b

    revmap = {}
    if pl2 is not None:
        for i, (r, g, b) in enumerate(pal):
            revmap.setdefault(bytes((r, g, b)), i)

    draw(("lower", "floor", "shadow"))
    draw(("upper",))
    draw(("roof",))

    write_png(out, cw, ch, bytes(rgb), scale)
    print(f"rendered {ds1_path}: ds1 v{d['version']} {W}x{H} cells, "
          f"{len(tile_paths)} dt1 file(s), canvas {cw}x{ch} -> {out}")
    if missing:
        print(f"  WARNING {len(missing)} tile key(s) had no DT1 match, e.g. "
              + ", ".join(f"{k}:{o}/s{s}q{q}" for k, o, s, q in
                          sorted(missing)[:8]))
    return d


# ----------------------------------------------------------------------
# CLI
# ----------------------------------------------------------------------
def cmd_dt1(a):
    data = read_bytes(a.file)
    dt1 = dt1_parse(data)
    print(f"{a.file}: version {dt1['major']}.{dt1['minor']}, "
          f"{len(dt1['tiles'])} tiles")
    if a.tile is not None and a.tile >= len(dt1["tiles"]):
        raise SystemExit(f"{a.file}: tile {a.tile} out of range "
                         f"(0..{len(dt1['tiles']) - 1})")
    pal = load_pal_dat(a.pal) if a.pal else None
    for i, t in enumerate(dt1["tiles"]):
        c = dt1_tile_canvas(t)
        if not c:
            print(f"  tile {i}: orient={t['orientation']} {t['width']}x"
                  f"{t['height']} style={t['style']} seq={t['sequence']} "
                  "bad dims")
            continue
        w, h, yoff, idx = c
        line = (f"  tile {i}: orient={t['orientation']:2d} {w:4d}x{h:<4d} "
                f"style={t['style']:2d} seq={t['sequence']:3d} "
                f"blocks={len(t['blocks']):3d} hash={fnv1a(idx):08x}")
        print(line)
        if a.out and i == (a.tile or 0):
            rgb = bytearray(w * h * 3)
            for p, v in enumerate(idx):
                r, g, b = pal[v]
                rgb[p * 3] = r
                rgb[p * 3 + 1] = g
                rgb[p * 3 + 2] = b
            write_png(a.out, w, h, bytes(rgb), a.scale)
            print(f"  wrote {a.out} (tile {i})")
    if a.hash:
        pass  # per-tile hashes already printed


def cmd_ds1(a):
    d = ds1_parse(read_bytes(a.file))
    print(f"{a.file}: version {d['version']}, {d['w']}x{d['h']} cells, "
          f"act={d['act']} subst={d['subst_type']}")
    print(f"  walls={len(d['walls'])} floors={len(d['floors'])} "
          f"shadow={int(d['shadow'] is not None)} "
          f"subst={int(d['subst'] is not None)} objects={len(d['objects'])} "
          f"subgroups={len(d['subgroups'])} npcs={len(d['npcs'])}")
    for i, name in enumerate(d["files"][:8]):
        print(f"  ref[{i}]: {name}")
    nonzero = sum(1 for g in list(d["walls"]) + list(d["orients"])
                  + list(d["floors"]) + [g for g in (d["shadow"], d["subst"])
                                          if g is not None]
                  for v in g if v)
    streams = (len(d["walls"]) * 2 + len(d["floors"])
               + int(d["shadow"] is not None) + int(d["subst"] is not None))
    print(f"  layer streams={streams} nonzero-cells={nonzero} "
          f"layerhash={ds1_layer_hash(d):08x}")
    if a.hash:
        pass  # layerhash already printed


def positive_int(text):
    """--scale/--tile type: >= 1, so write_png never divides by zero."""
    try:
        v = int(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"invalid int value: {text!r}")
    if v < 1:
        raise argparse.ArgumentTypeError(f"must be >= 1, got {text}")
    return v


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    d1 = sub.add_parser("dt1", help="decode a DT1 (per-tile hashes)")
    d1.add_argument("file")
    d1.add_argument("--pal")
    d1.add_argument("--tile", type=positive_int)
    d1.add_argument("-o", dest="out")
    d1.add_argument("--hash", action="store_true")
    d1.add_argument("--scale", type=positive_int, default=1)

    d2 = sub.add_parser("ds1", help="dump a DS1 (layer hash)")
    d2.add_argument("file")
    d2.add_argument("--hash", action="store_true")

    r = sub.add_parser("render", help="compose a DS1 + DT1s into a PNG")
    r.add_argument("file")
    r.add_argument("--tiles", nargs="+", required=True)
    r.add_argument("--pal", required=True)
    r.add_argument("--pl2")
    r.add_argument("--scale", type=positive_int, default=1)
    r.add_argument("-o", dest="out", required=True)

    a = ap.parse_args(argv)
    if a.cmd == "dt1" and a.out and not a.pal:
        ap.error("-o requires --pal (a tile PNG needs a palette)")
    if a.cmd == "dt1":
        cmd_dt1(a)
    elif a.cmd == "ds1":
        cmd_ds1(a)
    else:
        pal = load_pal_dat(a.pal)
        pl2 = Pl2(a.pl2) if a.pl2 else None
        render(a.file, a.tiles, pal, a.out, a.scale, pl2)
    return 0


if __name__ == "__main__":
    sys.exit(main())
