#!/usr/bin/env python3
"""menu_native_archive_test.py — d2r_view through the NATIVE MPQ reader.

Usage:  python3 tests/claude_wave4/menu_native_archive_test.py
            [--out DIR] [--archives DIR] [--no-real] [--viewer-src FILE]

--viewer-src builds a different asset_view.c (negative controls: a mutant
or an older revision must FAIL the checks that target its bug).

Part 1 (always runs, no Blizzard bytes): synthetic DC6/palette assets are
packed into tiny archives by tools/mpq.py's writer and into a directory tree.
The viewer is built strictly (-Werror -pedantic) and under ASan/UBSan with
leak checking, then driven headless (SDL_VIDEO_DRIVER=offscreen, software
renderer, unaccelerated window framebuffer):
  * directory source and archive source must give identical, independently
    recomputed pixels (palette, tile sheet, DC6 anchor/offset, clipping,
    transparency, animation frame selection);
  * --mpq-priority patch|base chooses the patch/base copy of a file, and
    --trace-assets reports the same CRC-32 Python computes for that copy;
  * archive ranking ignores ASCII case (patch_d2.mpq, Patch_D2.mpq,
    PATCH_D2.MPQ and the retail D2Data/D2Char/D2Exp spellings), and the
    priority switch is effective for every spelling and long archive names;
  * a 600-byte name is rejected, not truncated onto an existing member
    named by its first 511 bytes (which itself still resolves);
  * a codec error is reported as such (not as "not found"), a DC6 RLE
    overrun skips the screenshot and preserves an existing file, and
    mount failures name the real archive error.

Part 2 (needs a private candidate directory, default
build/claude-wave4/asset_view/intake; skipped with --no-real or when absent):
the real menu assets are read from the real archives by the C reader and
independently by the corrected Python reader (tools/mpq.py, viewer's assumed order
patch > d2exp > d2char > d2data). Frame 1 and animation frame 30 of --menu
are compared PIXEL FOR PIXEL with a Python composition of the Python-read
bytes; trace CRCs must equal the Python CRCs; a real patch-vs-base file
(items\\invrVex.dc6) is checked in both priority modes; the ASan build must
exit cleanly (no leaks).

What this does NOT show: that the original game draws this scene this way
(the placement model is the viewer's documented contract), that every
archive codec/file is correct, or anything about buttons or game boot.
Derived images stay under the ignored output directory.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import mpq  # noqa: E402  (tools/mpq.py: independent reader + tiny writer)
import celview  # noqa: E402  (independent Python DC6 decoder)

W, H = 800, 600
VIEWER_SRC = "platform/host/asset_view.c"
SRC = [VIEWER_SRC, "platform/host/sdl_video.c",
       "platform/host/sdl_input.c", "runtime/src/palette.c",
       "runtime/src/dc6.c", "runtime/src/dcc.c", "runtime/src/d2pal.c",
       "runtime/src/raster.c"]
FE = "data\\global\\ui\\FrontEnd\\"
BG = FE + "gameselectscreenEXP.dc6"
LOGOS = [("black", FE + "D2logoBlackLeft.DC6"), ("black", FE + "D2logoBlackRight.DC6"),
         ("fire", FE + "D2logoFireLeft.DC6"), ("fire", FE + "D2logoFireRight.DC6")]
PAL = "data\\global\\palette\\act1\\pal.dat"
ANCHOR = (400, 118)  # viewer contract: top-left = (ax+ox, ay+oy-h+1)

fails = []
passes = 0


def check(name, cond, detail=""):
    global passes
    if cond:
        passes += 1
        print("  ok   " + name)
    else:
        fails.append(name)
        print("  FAIL " + name + (": " + detail if detail else ""))


# ---------------------------------------------------------------- DC6 / pal
def dc6_encode(frames):
    """frames: list of (w, h, ox, oy, flipped, indices). Own encoder."""
    count = len(frames)
    head = struct.pack("<iiiIII", 6, 1, 0, 0xEEEEEEEE, 1, count)
    body = b""
    ptrs = []
    base = len(head) + 4 * count
    for (w, h, ox, oy, flipped, px) in frames:
        rows = [px[y * w:(y + 1) * w] for y in range(h)]
        if not flipped:
            rows.reverse()  # bottom-up storage
        rle = bytearray()
        for row in rows:
            x = 0
            while x < w:
                if row[x] == 0:
                    n = 1
                    while x + n < w and row[x + n] == 0 and n < 127:
                        n += 1
                    rle.append(0x80 | n)
                else:
                    n = 1
                    while x + n < w and row[x + n] != 0 and n < 127:
                        n += 1
                    rle.append(n)
                    rle += bytes(row[x:x + n])
                x += n
            rle.append(0x80)
        ptrs.append(base + len(body))
        body += struct.pack("<IiIiiIII", flipped, w, h, ox, oy, 0, 0, len(rle))
        body += bytes(rle) + b"\xEE\xEE\xEE"
    return head + struct.pack("<%dI" % count, *ptrs) + body


def pattern(w, h, seed):
    out = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            v = (x * 3 + y * 5 + seed * 17) % 251 + 1
            if (x // 7 + y // 5 + seed) % 11 == 0:
                v = 0  # transparent holes
            out[y * w + x] = v
    return bytes(out)


def sheet_frames(seed):
    ws = [256, 256, 256, 32] * 3
    hs = [256] * 8 + [88] * 4
    return [(w, h, 0, 0, 0, pattern(w, h, seed + i)) for i, (w, h) in enumerate(zip(ws, hs))]


def logo_frames(seed, w, h, ox, oy, n, flipped=0):
    return [(w, h, ox, oy, flipped, pattern(w, h, seed + i)) for i in range(n)]


def make_pal(seed):
    raw = bytearray()
    for i in range(256):  # pal.dat is BGR
        raw += bytes(((i * 7 + seed) & 255, (i * 3 + 5 * seed) & 255, (255 - i + seed) & 255))
    return bytes(raw)


def pal_rgb(raw):
    return [(raw[i * 3 + 2], raw[i * 3 + 1], raw[i * 3]) for i in range(256)]


def synth_assets(variant):
    """variant 0 = base copy, 1 = patch copy of the background."""
    a = {
        PAL: make_pal(1),
        BG: dc6_encode(sheet_frames(40 if variant else 3)),
        LOGOS[0][1]: dc6_encode(logo_frames(5, 160, 80, -169, 0, 1)),
        LOGOS[1][1]: dc6_encode(logo_frames(6, 150, 80, 0, 0, 1, flipped=1)),
        # left fire half: 3 frames, hangs off the left edge (clipping)
        LOGOS[2][1]: dc6_encode(logo_frames(8, 90, 60, -430, 20, 3)),
        # right fire half: 2 frames -> animation cycles at a different period
        LOGOS[3][1]: dc6_encode(logo_frames(9, 70, 50, 100, -10, 2)),
    }
    return a


# ----------------------------------------------------------- python compose
def decode_dc6(data):
    d = celview.dc6_parse(data)
    return [(f["w"], f["h"], f["ox"], f["oy"], celview.dc6_decode_frame(f))
            for f in d["frames"]]


def blit(surf, px, w, h, dx, dy):
    for y in range(h):
        sy = dy + y
        if not 0 <= sy < H:
            continue
        for x in range(w):
            sx = dx + x
            if 0 <= sx < W and px[y * w + x]:
                surf[sy * W + sx] = px[y * w + x]


def compose_menu(read, tick):
    surf = bytearray(W * H)
    frames = decode_dc6(read(BG))
    x = y = rowh = 0
    for i, (w, h, _ox, _oy, px) in enumerate(frames):
        if i > 0 and x + w > W:
            x, y, rowh = 0, y + rowh, 0
        blit(surf, px, w, h, x, y)
        x += w
        rowh = max(rowh, h)
    for kind, name in LOGOS:
        fr = decode_dc6(read(name))
        w, h, ox, oy, px = fr[(tick if kind == "fire" else 0) % len(fr)]
        blit(surf, px, w, h, ANCHOR[0] + ox, ANCHOR[1] + oy - h + 1)
    return surf


def compose_centered(read, name, frame):
    surf = bytearray(W * H)
    w, h, _ox, _oy, px = decode_dc6(read(name))[frame]
    blit(surf, px, w, h, (W - w) // 2, (H - h) // 2)
    return surf


def to_ppm_pixels(surf, pal):
    rgb = pal_rgb(pal)
    return b"".join(bytes(rgb[v]) for v in surf)


def read_ppm(path):
    data = open(path, "rb").read()
    magic, dims, maxv, pix = data.split(b"\n", 3)
    w, h = map(int, dims.split())
    return magic, (w, h), maxv, pix


def first_diff(a, b):
    n = min(len(a), len(b))
    for i in range(0, n, 3):
        if a[i:i + 3] != b[i:i + 3]:
            p = i // 3
            return "first diff at x=%d y=%d got=%s want=%s" % (
                p % W, p // W, tuple(a[i:i + 3]), tuple(b[i:i + 3]))
    return "length %d vs %d" % (len(a), len(b))


# -------------------------------------------------------------------- run
def run(cmd, env=None, expect=0, timeout=120):
    # The pixels are compared with a Python composition, so the machine's GPU
    # stack is kept out of the path: SDL's software renderer, and a window
    # surface presented without SDL's accelerated framebuffer. With that
    # acceleration left on, the viewer loads Mesa and LLVM on GitHub's x86-64
    # Ubuntu runner even under the software renderer, and the leak check
    # reports 240 bytes from them. Measured there on 2026-12-08: 23 failed
    # checks with it, none without.
    e = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", SDL_RENDER_DRIVER="software",
             SDL_FRAMEBUFFER_ACCELERATION="0",
             ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
             UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
    if env:
        e.update(env)
    r = subprocess.run(cmd, cwd=ROOT, env=e, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, timeout=timeout)
    return r.returncode, r.stdout


def build(out, viewer_src):
    cflags = subprocess.check_output(["pkg-config", "--cflags", "sdl3"], text=True).split()
    libs = subprocess.check_output(["pkg-config", "--libs", "sdl3"], text=True).split()
    base = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", "-g"] + cflags + \
           ["-DD2R_VIEW_STANDALONE", "-Iplatform/host", "-Iruntime/include"]
    src = [viewer_src] + SRC[1:]
    bins = {}
    bins["strict"] = os.path.join(out, "d2r_view")
    bins["san"] = os.path.join(out, "d2r_view_san")
    bins["nompq"] = os.path.join(out, "d2r_view_nompq")
    jobs = [
        (bins["strict"], ["-O1"] + src + ["runtime/src/mpq.c"] + libs + ["-lz", "-lbz2"], []),
        (bins["san"], ["-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                       "-fno-sanitize-recover=all"] +
         src + ["runtime/src/mpq.c"] + libs + ["-lz", "-lbz2"], []),
        (bins["nompq"], ["-O1", "-DD2R_VIEW_NO_MPQ"] + src + libs, []),
    ]
    for path, args, _ in jobs:
        cmd = base + args + ["-o", path]
        rc, outp = run(cmd)
        check("build " + os.path.basename(path) + " (-Wall -Wextra -Werror -pedantic)",
              rc == 0 and not outp.strip(), outp[-400:])
        if rc:
            sys.exit(1)
    return bins


def part1(bins, out):
    print("== part 1: synthetic archives / directory")
    d = os.path.join(out, "synth")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    base_assets, patch_assets = synth_assets(0), synth_assets(1)
    pal = base_assets[PAL]

    # directory tree (names lowercase-insensitive, '/' separators)
    dtree = os.path.join(d, "tree")
    for name, data in base_assets.items():
        p = os.path.join(dtree, name.replace("\\", "/"))
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, "wb").write(data)

    # archives: base holds everything (zlib for one member), patch overrides bg
    mdir = os.path.join(d, "mpq")
    os.makedirs(mdir)
    base_files = [(n, v, 0, "zlib" if n == LOGOS[2][1] else None) for n, v in base_assets.items()]
    open(os.path.join(mdir, "d2data.mpq"), "wb").write(mpq.build_test_mpq(base_files))
    open(os.path.join(mdir, "patch_d2.mpq"), "wb").write(
        mpq.build_test_mpq([(BG, patch_assets[BG], 0, None)]))

    for tick, frames in ((0, 1), (6, 7)):
        want = to_ppm_pixels(compose_menu(base_assets.get, tick), pal)
        for label, args in (("dir", ["--from-dir", dtree]),
                            ("mpq base-priority", ["--mpq-dir", mdir, "--mpq-priority", "base"])):
            shot = os.path.join(out, "synth_%s_%d.ppm" % (label.split()[0], frames))
            rc, o = run([bins["san"]] + args + ["--menu", "--frames", str(frames), "--fps", "1000",
                                                  "--novsync", "--screenshot", shot])
            m, dims, mv, pix = read_ppm(shot) if rc == 0 else (b"", (0, 0), b"", b"")
            check("%s frame %d == python composition (rc=%d)" % (label, frames, rc),
                  rc == 0 and (m, dims, mv) == (b"P6", (W, H), b"255") and pix == want,
                  first_diff(pix, want) if rc == 0 else o[-500:])
    # patch priority picks the patched bg; trace CRC equals python's CRC
    want_patch = to_ppm_pixels(compose_menu(lambda n: patch_assets.get(n) or base_assets[n], 0), pal)
    shot = os.path.join(out, "synth_patch.ppm")
    rc, o = run([bins["san"], "--mpq-dir", mdir, "--menu", "--frames", "1", "--novsync",
                 "--trace-assets", "--screenshot", shot])
    pix = read_ppm(shot)[3] if rc == 0 else b""
    check("--mpq-priority patch (default) renders patch background", rc == 0 and pix == want_patch,
          o[-400:])
    check("patch/base images differ", want_patch != to_ppm_pixels(compose_menu(base_assets.get, 0), pal))
    crc_patch = "%08x" % zlib.crc32(patch_assets[BG])
    crc_base = "%08x" % zlib.crc32(base_assets[BG])
    check("trace crc32 of patch bg matches python", "size=%d crc32=%s" % (len(patch_assets[BG]), crc_patch) in o, o[-600:])
    rc, o = run([bins["san"], "--mpq-dir", mdir, "--mpq-priority", "base", "--menu", "--frames", "1",
                 "--novsync", "--trace-assets"])
    check("trace crc32 of base bg matches python", rc == 0 and "crc32=" + crc_base in o and crc_patch not in o, o[-600:])

    # error paths -------------------------------------------------------
    sentinel = os.path.join(out, "sentinel.ppm")
    open(sentinel, "wb").write(b"existing\n")
    bad = dict(patch_assets)
    f0 = bytearray(bad[BG])
    ptr = struct.unpack_from("<I", f0, 0x18)[0]
    struct.pack_into("<I", f0, ptr + 28, 3)  # frame 0 rle length 3 -> overrun
    bad_dir = os.path.join(d, "mpq_badrle")
    os.makedirs(bad_dir)
    open(os.path.join(bad_dir, "d2data.mpq"), "wb").write(mpq.build_test_mpq(base_files))
    open(os.path.join(bad_dir, "patch_d2.mpq"), "wb").write(
        mpq.build_test_mpq([(BG, bytes(f0), 0, None)]))
    rc, o = run([bins["san"], "--mpq-dir", bad_dir, "--menu", "--frames", "1", "--novsync",
                 "--screenshot", sentinel])
    check("corrupt patch DC6 -> rc 1, 'rle overrun', screenshot not written",
          rc == 1 and "rle overrun" in o and open(sentinel, "rb").read() == b"existing\n", o[-400:])

    blob = bytearray(mpq.build_test_mpq(base_files))
    pos = bytes(blob).find(b"\x02" + zlib.compress(base_assets[LOGOS[2][1]])[:2])
    check("fixture: located zlib member", pos > 0)
    for i in range(6, 14):
        blob[pos + i] ^= 0xFF
    cd = os.path.join(d, "mpq_codec")
    os.makedirs(cd)
    open(os.path.join(cd, "d2data.mpq"), "wb").write(blob)
    rc, o = run([bins["san"], "--mpq-dir", cd, "--menu", "--frames", "1", "--novsync",
                 "--screenshot", sentinel])
    check("archive codec error is reported as such (not 'not found')",
          rc == 1 and "decompression failed" in o and "not found" not in o and
          open(sentinel, "rb").read() == b"existing\n", o[-500:])

    nolog = os.path.join(d, "mpq_nologo")
    os.makedirs(nolog)
    open(os.path.join(nolog, "d2data.mpq"), "wb").write(
        mpq.build_test_mpq([(n, v, 0, None) for n, v in base_assets.items() if n != LOGOS[3][1]]))
    rc, o = run([bins["san"], "--mpq-dir", nolog, "--menu", "--frames", "1", "--novsync",
                 "--screenshot", sentinel])
    check("missing required logo -> rc 1, named, no screenshot",
          rc == 1 and "D2logoFireRight" in o and "not found" in o and
          open(sentinel, "rb").read() == b"existing\n", o[-400:])

    gd = os.path.join(d, "garbage")
    os.makedirs(gd)
    open(os.path.join(gd, "d2data.mpq"), "wb").write(b"\0" * 4096)
    rc, o = run([bins["san"], "--mpq-dir", gd, "--menu", "--frames", "1"])
    check("unreadable archive: real error text, rc 1",
          rc == 1 and "no MPQ header found" in o and "no readable .mpq" in o, o[-400:])

    rank_checks(bins, d, base_assets, patch_assets)
    long_name_checks(bins, d, base_assets)
    rc, o = run([bins["san"], "--mpq-dir", mdir, "--mpq-priority", "sideways", "--menu"])
    check("--mpq-priority junk -> usage error 2", rc == 2, o[-300:])
    rc, o = run([bins["nompq"], "--mpq-dir", mdir, "--menu", "--frames", "1"])
    check("-DD2R_VIEW_NO_MPQ build refuses --mpq-dir (rc 1)", rc == 1 and "MPQ support not built" in o, o[-300:])
    return base_assets


def bg_winner(bins, adir, mode, copies):
    """Run the menu with --trace-assets; return (label of the background copy
    that was read, {archive file name: rank} from the mount log, output)."""
    rc, o = run([bins["san"], "--mpq-dir", adir, "--mpq-priority", mode, "--menu",
                 "--frames", "1", "--novsync", "--trace-assets"])
    ranks = {}
    for line in o.splitlines():
        if "d2r_view: mounted " in line and line.endswith(")"):
            path, rk = line.split("d2r_view: mounted ", 1)[1].rsplit(" (rank ", 1)
            ranks[os.path.basename(path)] = int(rk[:-1])
    if rc != 0:
        return None, ranks, o
    hits = [lab for lab, data in copies.items()
            if "size=%d crc32=%08x" % (len(data), zlib.crc32(data)) in o]
    return (hits[0] if len(hits) == 1 else hits), ranks, o


def rank_checks(bins, d, base_assets, patch_assets):
    """Archive ranking must not depend on ASCII case (retail installs ship
    Patch_D2.mpq, D2Data.mpq, D2Char.mpq, D2Exp.mpq). Each background copy is
    distinct, so the trace CRC names the archive that won the lookup.
    Fixture 'char' (patch over d2char) catches a misrank in patch mode;
    fixture 'data' (patch over d2data) catches it in base mode."""
    bg = {"data": base_assets[BG], "patch": patch_assets[BG],
          "char": dc6_encode(sheet_frames(77)), "exp": dc6_encode(sheet_frames(91)),
          "other": dc6_encode(sheet_frames(123))}
    assert len(set(bg.values())) == len(bg)
    full = [(n, v, 0, None) for n, v in base_assets.items()]
    for pname in ("patch_d2.mpq", "Patch_D2.mpq", "PATCH_D2.MPQ"):
        for fx, extra in (("char", ("d2char.mpq", "char")), ("data", None)):
            adir = os.path.join(d, "rank_%s_%s" % (fx, pname.replace(".", "_")))
            os.makedirs(adir)
            open(os.path.join(adir, "d2data.mpq"), "wb").write(mpq.build_test_mpq(full))
            if extra:
                open(os.path.join(adir, extra[0]), "wb").write(
                    mpq.build_test_mpq([(BG, bg[extra[1]], 0, None)]))
            open(os.path.join(adir, pname), "wb").write(
                mpq.build_test_mpq([(BG, bg["patch"], 0, None)]))
            for mode, want, want_rank in (("patch", "patch", 40),
                                          ("base", "char" if extra else "data", 5)):
                got, ranks, o = bg_winner(bins, adir, mode, bg)
                check("rank %s fixture=%s --mpq-priority %s: %s copy wins (%s rank %d)"
                      % (pname, fx, mode, want, pname, want_rank),
                      got == want and ranks.get(pname) == want_rank,
                      "got=%s ranks=%s %s" % (got, ranks, o[-300:]))

    # A suffix beyond a small fixed-size filename copy still sets priority.
    adir = os.path.join(d, "rank_long_archive_name")
    os.makedirs(adir)
    pname = "x" * 230 + "patch_d2.mpq"
    open(os.path.join(adir, "d2data.mpq"), "wb").write(mpq.build_test_mpq(full))
    open(os.path.join(adir, "d2char.mpq"), "wb").write(
        mpq.build_test_mpq([(BG, bg["char"], 0, None)]))
    open(os.path.join(adir, pname), "wb").write(
        mpq.build_test_mpq([(BG, bg["patch"], 0, None)]))
    got, ranks, o = bg_winner(bins, adir, "patch", bg)
    check("242-byte archive name ending in patch_d2.mpq ranks 40 above d2char",
          got == "patch" and ranks.get(pname) == 40,
          "got=%s ranks=%s %s" % (got, ranks, o[-300:]))

    # Retail spelling of the whole set, plus an unclassified archive.
    adir = os.path.join(d, "rank_retail")
    os.makedirs(adir)
    layout = {"D2Data.mpq": full, "D2Char.mpq": [(BG, bg["char"], 0, None)],
              "D2Exp.mpq": [(BG, bg["exp"], 0, None)],
              "Patch_D2.mpq": [(BG, bg["patch"], 0, None)],
              "D2Speech.mpq": [(BG, bg["other"], 0, None)]}
    for n, files in layout.items():
        open(os.path.join(adir, n), "wb").write(mpq.build_test_mpq(files))
    for mode, want, prank in (("patch", "patch", 40), ("base", "exp", 5)):
        got, ranks, o = bg_winner(bins, adir, mode, bg)
        want_ranks = {"D2Data.mpq": 10, "D2Speech.mpq": 15, "D2Char.mpq": 20,
                      "D2Exp.mpq": 30, "Patch_D2.mpq": prank}
        check("retail-cased set --mpq-priority %s: ranks %s, %s copy wins"
              % (mode, sorted(want_ranks.items(), key=lambda kv: kv[1]), want),
              got == want and ranks == want_ranks, "got=%s ranks=%s %s" % (got, ranks, o[-300:]))
    # Unclassified archives (music/speech/video) rank 15: above d2data (10).
    adir = os.path.join(d, "rank_other")
    os.makedirs(adir)
    open(os.path.join(adir, "D2Data.mpq"), "wb").write(mpq.build_test_mpq(full))
    open(os.path.join(adir, "D2Speech.mpq"), "wb").write(
        mpq.build_test_mpq([(BG, bg["other"], 0, None)]))
    got, ranks, o = bg_winner(bins, adir, "patch", bg)
    check("unclassified D2Speech.mpq (rank 15) outranks D2Data.mpq (rank 10)",
          got == "other", "got=%s ranks=%s %s" % (got, ranks, o[-300:]))


def long_name_checks(bins, d, base_assets):
    """A name >= 512 bytes must be rejected. The fixture holds a member named
    by the first 511 bytes, so a truncating viewer would resolve the long
    name to that member (rc 0) and fail this check."""
    adir = os.path.join(d, "longname")
    os.makedirs(adir)
    prefix = "x" * 511
    logo = base_assets[LOGOS[0][1]]
    open(os.path.join(adir, "d2data.mpq"), "wb").write(mpq.build_test_mpq(
        [(n, v, 0, None) for n, v in base_assets.items()] + [(prefix, logo, 0, None)]))
    common = ["--mpq-dir", adir, "--frames", "1", "--novsync", "--trace-assets"]
    hit = "size=%d crc32=%08x" % (len(logo), zlib.crc32(logo))
    rc, o = run([bins["san"], "--dc6", prefix] + common)
    check("511-byte member name resolves (positive control, rc=%d)" % rc,
          rc == 0 and hit in o, o[-300:])
    rc, o = run([bins["san"], "--dc6", "x" * 600] + common)
    check("600-byte name rejected, not truncated onto the 511-byte member (rc=%d)" % rc,
          rc == 1 and "name too long" in o and hit not in o, o[-300:])


def pyread_factory(archive_dir):
    """Viewer's assumed order, limited to the four main menu archives."""
    order = ["patch_d2.mpq", "d2exp.mpq", "d2char.mpq", "d2data.mpq"]
    archives = [(n, mpq.MpqArchive(open(os.path.join(archive_dir, n), "rb").read(), n))
                for n in order if os.path.exists(os.path.join(archive_dir, n))]

    def read(name, only=None):
        for n, a in archives:
            if only and n not in only:
                continue
            if a.find_hash(name):
                return a.read(name)
        raise KeyError(name)
    return read, archives


def part2(bins, out, archive_dir):
    print("== part 2: real archives in", os.path.relpath(archive_dir, ROOT))
    read, archives = pyread_factory(archive_dir)
    pal = read(PAL)
    names = [PAL, BG] + [n for _, n in LOGOS]
    pyb = {n: read(n) for n in names}

    for tick, frames in ((0, 1), (29, 30)):
        shot = os.path.join(out, "real_menu_%d.ppm" % frames)
        if os.path.exists(shot):
            os.remove(shot)
        rc, o = run([bins["san"], "--mpq-dir", archive_dir, "--menu", "--frames", str(frames),
                     "--fps", "1000", "--novsync", "--trace-assets", "--screenshot", shot])
        want = to_ppm_pixels(compose_menu(pyb.get, tick), pal)
        got = read_ppm(shot)[3] if rc == 0 and os.path.exists(shot) else b""
        check("real menu frame %d: C reader+viewer == Python reader+composition (ASan/UBSan clean, rc=%d)"
              % (frames, rc), rc == 0 and got == want,
              first_diff(got, want) if got else o[-600:])
        crcs_ok = all(("size=%d crc32=%08x" % (len(pyb[n]), zlib.crc32(pyb[n]))) in o for n in names)
        check("frame %d trace sizes/CRC-32 match Python for palette + 5 menu assets" % frames, crcs_ok, o[-900:])
        if tick == 0:
            first = got
        else:
            last = got
    check("first and animated frame differ (fire advances)", first != last and any(first))
    nz = [i for i in range(0, len(last), 3) if last[i:i + 3] != first[i:i + 3]]
    ys = [i // 3 // W for i in nz]
    xs = [i // 3 % W for i in nz]
    print("       animated region bbox x=%d..%d y=%d..%d (%d px changed)" %
          (min(xs), max(xs), min(ys), max(ys), len(nz)))

    # DC6 coordinates: report the real offsets the model used
    for kind, n in LOGOS:
        fr = decode_dc6(pyb[n])
        w, h, ox, oy, _ = fr[0]
        print("       %-34s %d frame(s) frame0 %dx%d off=(%d,%d) -> top-left (%d,%d)" %
              (n.rsplit("\\", 1)[1], len(fr), w, h, ox, oy, ANCHOR[0] + ox, ANCHOR[1] + oy - h + 1))

    # patch vs base on a real differing file
    target = "data\\global\\items\\invrVex.dc6"
    try:
        pd = read(target, only=["patch_d2.mpq"])
        bs = read(target, only=["d2exp.mpq", "d2char.mpq", "d2data.mpq"])
    except KeyError:
        pd = bs = None
    if pd is None or pd == bs:
        check("real patch/base differing item found", False, target)
        return
    for mode, want_bytes in (("patch", pd), ("base", bs)):
        shot = os.path.join(out, "real_vex_%s.ppm" % mode)
        rc, o = run([bins["san"], "--mpq-dir", archive_dir, "--mpq-priority", mode, "--dc6", target,
                     "--frame", "0", "--frames", "1", "--novsync", "--trace-assets", "--screenshot", shot])
        want = to_ppm_pixels(compose_centered(lambda n, b=want_bytes: b, target, 0), pal)
        got = read_ppm(shot)[3] if rc == 0 else b""
        check("real %s copy of invrVex.dc6 (%d bytes) == Python render, crc32 matches"
              % (mode, len(want_bytes)),
              rc == 0 and got == want and "size=%d crc32=%08x" % (len(want_bytes), zlib.crc32(want_bytes)) in o,
              o[-500:])
    check("real patch and base copies differ", pd != bs)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "build/claude-wave4/menu_native_archive"))
    ap.add_argument("--archives", default=os.path.join(ROOT, "build/claude-wave4/asset_view/intake"))
    ap.add_argument("--no-real", action="store_true")
    ap.add_argument("--viewer-src", default=VIEWER_SRC)
    args = ap.parse_args()
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    bins = build(out, os.path.relpath(os.path.abspath(args.viewer_src), ROOT))
    part1(bins, out)
    if args.no_real:
        print("== part 2 skipped (--no-real)")
    elif not os.path.exists(os.path.join(args.archives, "patch_d2.mpq")):
        print("== part 2 SKIPPED: no candidate archives in %s" % args.archives)
    else:
        part2(bins, out, args.archives)
    print("%d checks passed, %d failed" % (passes, len(fails)))
    for f in fails:
        print("FAILED: " + f)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
