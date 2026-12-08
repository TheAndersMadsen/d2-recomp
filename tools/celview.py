#!/usr/bin/env python3
"""celview.py — Diablo II sprite viewer / cross-check oracle (stdlib only).

Independent Python implementations of the DC6 and DCC decoders, used to
cross-check the C decoders in runtime/src/{dc6,dcc}.c on real assets
(FNV-1a of the index buffer must match) and to turn the C tools' PPM
output into PNG so a human can look at it.

Usage:
  celview.py dc6 FILE.dc6 --pal pal.dat [--frame N] [-o out.png] [--hash] [--scale S]
  celview.py dcc FILE.dcc --pal pal.dat [--dir D] [--frame F] [-o out.png] [--hash] [--scale S]
  celview.py ppm2png IN.ppm OUT.png [--scale S]

With -o the rendered frame is written as PNG (alpha 0 for index 0).
Without -o, prints dimensions + optional hash only.

Format references: docs/research/formats.md, docs/reversing/GFX_FORMATS.md.
Study-only derivation from GPL decoders (OpenDiablo2/OpenD2) — layout facts,
no code copied. Stdlib only, per fleet rules.
"""
import argparse
import struct
import sys
import zlib


# ----------------------------------------------------------------------
# bit writer/reader (LSB-first within bytes, the DCC bit order)
# ----------------------------------------------------------------------
class BitReader:
    __slots__ = ("data", "bit", "overrun")

    def __init__(self, data, bitpos=0):
        self.data = data
        self.bit = bitpos
        self.overrun = False

    def get(self, n):
        if n == 0:
            return 0
        if self.bit + n > len(self.data) * 8:
            self.overrun = True
            self.bit += n
            return 0
        v = 0
        for i in range(n):
            v |= ((self.data[self.bit >> 3] >> (self.bit & 7)) & 1) << i
            self.bit += 1
        return v

    def get_signed(self, n):
        v = self.get(n)
        if n == 0:
            return 0
        if n == 1:
            return -v
        if v & (1 << (n - 1)):
            v -= 1 << n
        return v


CRAZY = [0, 1, 2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 26, 28, 30, 32]


# ----------------------------------------------------------------------
# palette
# ----------------------------------------------------------------------
def load_pal_dat(path):
    with open(path, "rb") as f:
        raw = f.read()
    if len(raw) < 768:
        raise SystemExit(f"{path}: not a pal.dat (short)")
    pal = []
    for i in range(256):
        b, g, r = raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]  # BGR!
        pal.append((r, g, b))
    return pal


# ----------------------------------------------------------------------
# DC6
# ----------------------------------------------------------------------
def dc6_parse(data):
    if len(data) < 0x18:
        raise SystemExit("dc6: truncated header")
    ver, flags, enc = struct.unpack_from("<iii", data, 0)
    dirs, fpd = struct.unpack_from("<II", data, 0x10)
    count = dirs * fpd
    if count == 0 or count > 65536:
        raise SystemExit("dc6: absurd frame count")
    ptrs = struct.unpack_from(f"<{count}I", data, 0x18)
    frames = []
    for p in ptrs:
        if p + 32 > len(data):
            raise SystemExit("dc6: frame pointer out of range")
        flipped, w, h, ox, oy, unk, nb, ln = struct.unpack_from("<IiIiiIII", data, p)
        if w == 0 or h == 0 or w > 65535 or h > 65535:
            raise SystemExit("dc6: bad frame dims")
        if p + 32 + ln + 3 > len(data):
            raise SystemExit("dc6: frame data truncated")
        frames.append(dict(flipped=flipped, w=w, h=h, ox=ox, oy=oy,
                           rle=data[p + 32:p + 32 + ln]))
    return dict(version=ver, flags=flags, encoding=enc, frames=frames)


def dc6_decode_frame(fr):
    w, h, rle = fr["w"], fr["h"], fr["rle"]
    out = bytearray(w * h)
    pos = 0
    y = 0 if fr["flipped"] else h - 1
    y_last = h - 1 if fr["flipped"] else 0
    step = 1 if fr["flipped"] else -1
    x = 0
    while True:
        if pos >= len(rle):
            raise SystemExit("dc6: rle overrun")
        b = rle[pos]
        pos += 1
        if b == 0x80:
            if y == y_last:
                break
            y += step
            x = 0
        elif b & 0x80:
            x += b & 0x7F
        else:
            if x + b > w or pos + b > len(rle):
                raise SystemExit("dc6: scanline overrun")
            out[y * w + x: y * w + x + b] = rle[pos:pos + b]
            pos += b
            x += b
        if x > w:
            raise SystemExit("dc6: scanline overrun")
    return bytes(out)


# ----------------------------------------------------------------------
# DCC (same pipeline as runtime/src/dcc.c, written independently)
# ----------------------------------------------------------------------
def dcc_parse(data):
    if len(data) < 15:
        raise SystemExit("dcc: truncated header")
    if data[0] != 0x74:
        raise SystemExit("dcc: bad signature")
    dirs = data[2]
    fpd = struct.unpack_from("<i", data, 3)[0]
    tag = struct.unpack_from("<i", data, 7)[0]
    total = struct.unpack_from("<i", data, 11)[0]
    if not 1 <= dirs <= 64:
        raise SystemExit("dcc: bad direction count")
    if not 1 <= fpd <= 1024:
        raise SystemExit("dcc: bad frame count")
    if tag != 1:
        raise SystemExit("dcc: bad tag")
    offs = list(struct.unpack_from(f"<{dirs}I", data, 15))
    for o in offs:
        if o >= len(data):
            raise SystemExit("dcc: direction offset out of range")
    return dict(data=data, dirs=dirs, fpd=fpd, total=total, offs=offs)


def dcc_decode_direction(dcc, di):
    data = dcc["data"]
    bs = BitReader(data, dcc["offs"][di] * 8)
    outsize = bs.get(32)
    flags = bs.get(2)
    bits = [CRAZY[bs.get(4)] for _ in range(7)]
    var0b, wb, hb, xb, yb, ob, cb = bits
    fpd = dcc["fpd"]

    frames = []
    for _ in range(fpd):
        bs.get(var0b)
        w, h = bs.get(wb), bs.get(hb)
        xo, yo = bs.get_signed(xb), bs.get_signed(yb)
        opt, coded = bs.get(ob), bs.get(cb)
        bu = bs.get(1)
        if opt != 0 or bu != 0:
            raise SystemExit("dcc: optional bytes / bottom-up not supported")
        frames.append(dict(w=w, h=h, xo=xo, yo=yo, pixels=None))

    minx = min(f["xo"] for f in frames)
    miny = min(f["yo"] - f["h"] + 1 for f in frames)
    maxx = max(f["xo"] + f["w"] for f in frames)
    maxy = max(f["yo"] + 1 for f in frames)
    W, H = maxx - minx, maxy - miny
    if W < 1 or H < 1 or W * H > 64 << 20:
        raise SystemExit("dcc: bad direction box")

    ec_decl = bs.get(20) if flags & 2 else 0
    pm_decl = bs.get(20)
    et_decl = rp_decl = 0
    if flags & 1:
        et_decl = bs.get(20)
        rp_decl = bs.get(20)
    pal_map, pc = [], 0
    for i in range(256):
        if bs.get(1):
            pal_map.append(i)
            pc += 1

    base = bs.bit
    ec = BitReader(data, base)
    pm = BitReader(data, base + ec_decl)
    et = BitReader(data, base + ec_decl + pm_decl)
    rp = BitReader(data, base + ec_decl + pm_decl + et_decl)
    pcd = BitReader(data, base + ec_decl + pm_decl + et_decl + rp_decl)

    def ncells(pos, size):
        first = 4 - (pos & 3)
        rem = size - first
        if rem <= 1:
            return 1
        tmp = rem - 1
        n = 2 + tmp // 4
        if tmp % 4 == 0:
            n -= 1
        return n

    def cell_sizes(pos, size, n):
        first = 4 - (pos & 3)
        if n == 1:
            return [size]
        ws = [first] + [4] * (n - 2)
        ws.append(size - first - 4 * (n - 2))
        return ws

    def tiles(fr):
        fx, fy = fr["xo"] - minx, fr["yo"] - fr["h"] + 1 - miny
        nw, nh = ncells(fx, fr["w"]), ncells(fy, fr["h"])
        xs, ys = cell_sizes(fx, fr["w"], nw), cell_sizes(fy, fr["h"], nh)
        cells, cy = [], fy
        for yy in range(nh):
            cx = fx
            for xx in range(nw):
                cells.append((cx, cy, xs[xx], ys[yy]))
                cx += xs[xx]
            cy += ys[yy]
        return cells

    hcc = 1 + (W - 1) // 4
    vcc = 1 + (H - 1) // 4

    cellbuf = {}  # grid index -> [val0..3]
    pb = []       # entries: (frame, cell_idx, [val0..3])

    for fi, fr in enumerate(frames):
        ox = (fr["xo"] - minx) // 4
        oy = (fr["yo"] - fr["h"] + 1 - miny) // 4
        tcells = tiles(fr)
        for ci, (cx, cy, cw, chh) in enumerate(tcells):
            cur = (cx // 4) + (cy // 4) * hcc
            mask = 0xF
            if cur in cellbuf:
                eq = ec.get(1) if ec_decl > 0 else 0
                if eq:
                    continue
                mask = pm.get(4)
            last = 0
            decoded = 0
            stack = [0] * 4
            nbits = bin(mask).count("1")
            enc = et.get(1) if (nbits > 0 and et_decl > 0) else 0
            for i in range(nbits):
                if enc:
                    stack[i] = rp.get(8)
                else:
                    v = last
                    while True:
                        d = pcd.get(4)
                        v += d
                        if d != 15:
                            break
                    stack[i] = v
                if stack[i] == last:
                    stack[i] = 0
                    break
                last = stack[i]
                decoded += 1
            old = cellbuf.get(cur, [0, 0, 0, 0])
            e = [0, 0, 0, 0]
            cur_i = decoded - 1
            for s in range(4):
                if mask & (1 << s):
                    e[s] = stack[cur_i] if cur_i >= 0 else 0
                    cur_i -= 1
                else:
                    e[s] = old[s]
            if any(v >= pc for v in e):
                raise SystemExit("dcc: pixel value out of palette range")
            cellbuf[cur] = e
            pb.append((fi, ci, e))
            if pcd.overrun or pm.overrun or ec.overrun:
                raise SystemExit("dcc: stream overrun")

    # map raw codes -> real palette indices once, after the whole pass
    for _, _, e in pb:
        for s in range(4):
            e[s] = pal_map[e[s]]

    # pass 2
    dbuf = bytearray(W * H)
    lastgeom = {}
    pbi = 0
    for fi, fr in enumerate(frames):
        tcells = tiles(fr)
        for ci, (cx, cy, cw, chh) in enumerate(tcells):
            gi = (cx // 4) + (cy // 4) * hcc
            matched = pbi < len(pb) and pb[pbi][0] == fi and pb[pbi][1] == ci
            if cw == 0 or chh == 0:
                if matched:
                    pbi += 1
                continue
            if not matched:
                lg = lastgeom.get(gi)
                if lg and lg[2] == cw and lg[3] == chh:
                    lx, ly = lg[0], lg[1]
                    for y in range(chh):
                        src = (ly + y) * W + lx
                        dst = (cy + y) * W + cx
                        dbuf[dst:dst + cw] = dbuf[src:src + cw]
                else:
                    for y in range(chh):
                        dst = (cy + y) * W + cx
                        dbuf[dst:dst + cw] = bytes(cw)
            else:
                e = pb[pbi][2]
                if e[0] == e[1]:
                    for y in range(chh):
                        dst = (cy + y) * W + cx
                        dbuf[dst:dst + cw] = bytes([e[0]]) * cw
                else:
                    nbits = 2 if e[1] != e[2] else 1
                    for y in range(chh):
                        row = (cy + y) * W + cx
                        for x in range(cw):
                            code = pcd.get(nbits)
                            dbuf[row + x] = e[code]
                    if pcd.overrun:
                        raise SystemExit("dcc: pixel code overrun")
                pbi += 1
            lastgeom[gi] = (cx, cy, cw, chh)

        for fi_i, fr_i in enumerate(frames):
            pass
        # crop frame box
        fx, fy = fr["xo"] - minx, fr["yo"] - fr["h"] + 1 - miny
        px = bytearray()
        for y in range(fr["h"]):
            px += dbuf[(fy + y) * W + fx: (fy + y) * W + fx + fr["w"]]
        fr["pixels"] = bytes(px)
        fr["minx"], fr["miny"] = fr["xo"], fr["yo"] - fr["h"] + 1

    et_start = base + ec_decl + pm_decl
    rp_start = et_start + et_decl
    pcd_start = rp_start + rp_decl
    stats = dict(
        W=W, H=H, minx=minx, miny=miny, palette=pc,
        ec=(ec.bit - base, ec_decl), pm=(pm.bit - (base + ec_decl), pm_decl),
        et=(et.bit - et_start, et_decl), rp=(rp.bit - rp_start, rp_decl),
        pcd_read=pcd.bit - pcd_start,
        exact=(ec.bit - base == ec_decl and pm.bit - (base + ec_decl) == pm_decl
               and et.bit - et_start == et_decl
               and rp.bit - rp_start == rp_decl),
    )
    return frames, stats


# ----------------------------------------------------------------------
# PNG writer (stdlib: zlib + struct)
# ----------------------------------------------------------------------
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
    with open(path, "wb") as f:
        f.write(png)


def fnv1a(buf):
    h = 2166136261
    for b in buf:
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def render_to_png(indices, w, h, pal, out, scale):
    rgb = bytearray()
    for v in indices:
        r, g, b = pal[v]
        rgb += bytes((r, g, b))
    write_png(out, w, h, bytes(rgb), scale)


# ----------------------------------------------------------------------
# CLI
# ----------------------------------------------------------------------
def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    d6 = sub.add_parser("dc6", help="decode a DC6 frame")
    d6.add_argument("file")
    d6.add_argument("--pal", help="pal.dat for PNG output")
    d6.add_argument("--frame", type=int, default=0)
    d6.add_argument("-o", dest="out")
    d6.add_argument("--hash", action="store_true")
    d6.add_argument("--scale", type=int, default=1)

    dc = sub.add_parser("dcc", help="decode a DCC direction/frame")
    dc.add_argument("file")
    dc.add_argument("--pal")
    dc.add_argument("--dir", type=int, default=0)
    dc.add_argument("--frame", type=int, default=0)
    dc.add_argument("-o", dest="out")
    dc.add_argument("--hash", action="store_true")
    dc.add_argument("--scale", type=int, default=1)

    pp = sub.add_parser("ppm2png", help="convert the C tools' PPM output")
    pp.add_argument("inp")
    pp.add_argument("outp")
    pp.add_argument("--scale", type=int, default=1)

    a = ap.parse_args(argv)

    if a.cmd == "ppm2png":
        with open(a.inp, "rb") as f:
            data = f.read()
        if not data.startswith(b"P6"):
            raise SystemExit("not a binary PPM")
        parts = data.split(b"\n", 3)
        w, h = map(int, parts[1].split())
        rgb = parts[3]
        write_png(a.outp, w, h, rgb, a.scale)
        print(f"{a.outp}: {w}x{h} (scale {a.scale})")
        return 0

    with open(a.file, "rb") as f:
        data = f.read()

    if a.cmd == "dc6":
        d = dc6_parse(data)
        n = len(d["frames"])
        fi = a.frame % n
        fr = d["frames"][fi]
        idx = dc6_decode_frame(fr)
        print(f"{a.file}: {n} frame(s); frame {fi}: {fr['w']}x{fr['h']} at "
              f"({fr['ox']},{fr['oy']}) flipped={fr['flipped']} "
              f"idxhash={fnv1a(idx):08x}")
        if a.out:
            if not a.pal:
                raise SystemExit("-o needs --pal")
            render_to_png(idx, fr["w"], fr["h"], load_pal_dat(a.pal),
                          a.out, a.scale)
            print(f"wrote {a.out}")
        return 0

    dcc = dcc_parse(data)
    print(f"{a.file}: v{data[1]} dirs={dcc['dirs']} frames/dir={dcc['fpd']} "
          f"total_size_coded={dcc['total']}")
    di = a.dir % dcc["dirs"]
    frames, st = dcc_decode_direction(dcc, di)
    print(f"  dir {di}: box {st['W']}x{st['H']} at ({st['minx']},{st['miny']}) "
          f"palette={st['palette']} streams_exact={int(st['exact'])} "
          f"ec={st['ec'][0]}/{st['ec'][1]} pm={st['pm'][0]}/{st['pm'][1]} "
          f"et={st['et'][0]}/{st['et'][1]} rp={st['rp'][0]}/{st['rp'][1]} "
          f"pcd={st['pcd_read']} bits")
    n = len(frames)
    fi = a.frame % n
    fr = frames[fi]
    print(f"  frame {fi}: {fr['w']}x{fr['h']} at ({fr['xo']},{fr['yo']}) "
          f"idxhash={fnv1a(fr['pixels']):08x}")
    if a.out:
        if not a.pal:
            raise SystemExit("-o needs --pal")
        render_to_png(fr["pixels"], fr["w"], fr["h"], load_pal_dat(a.pal),
                      a.out, a.scale)
        print(f"wrote {a.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
