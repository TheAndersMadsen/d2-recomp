#!/usr/bin/env python3
"""RENDER_STRING_ORACLE — the 1.14d string render chain vs our ink (wave 44).

Lane glm2-render-string-oracle. Predecessor (RENDER_LANE_COMPARE) proved the
leaf: the real Game.exe cel-blit FUN_00608540 writes exactly the tracked
decode's ink for 12 glyph probes. This lane upgrades to STRING tier: the
full chain

    DrawUnicodeText 0x502320 -> worker 0x501a80 -> D2Gfx slot-34 0x4f64b0
    -> GDI impl 0x6c85a0 -> frame resolve 0x6001f0/0x601840
    -> D2CMP dispatcher 0x6014c0 -> blit table [0x6e3688] -> 0x608540

is driven end-to-end in the difftest Unicorn oracle over REAL font TBL+DC6
data and compared per row against the landed render-path compose (pen
advance = TBL width byte @+3, whole frame top-left at pen, transparent
index 0). Result: 12/12 strings x 2 seeds EXACT, byte-exact ink, zero stub
calls, seed-deterministic (build/glm2-render-string-oracle/
string_probe_results.json; fonts font16/8/exocet8/formal10/42/24/30).

RE that made it drivable (facts in docs/fleet/RENDER_STRING_ORACLE.md):
font-slot table (0x502ef0), glyph getter 0x501690 + width 0x501840, the
worker's 0x48-byte cel ctx (ctx[0]=frame idx, +0x34 celinfo, +0x3c resolved
frame, +0x40 dir), the dispatcher's dst = surface + y*pitch + x, and the
blit table [0x6e3688] reached with subtype celinfo[+8]=0.

Staging (all optional, SKIP-not-fail when absent):
  build/glm2-difftest-round5/sandbox/Game.exe     reflink sandbox (sha-pinned)
  build/ghidra/game114d_meta.json                 PE imports for image.py
  build/glm2-render-string-oracle/scout/chain_v2.jsonl   extracted ops
  build/glm2-render-string-oracle/string_probe_results.json  the 12-row run
  build/glm2-fonts-latin-widen/run-001/font/data/local/font/latin  (READ-ONLY)
  build/venv with unicorn                         the difftest oracle venv
Rebuild the ops cache with RUN_RENDER_STRING_EXTRACT=1 (one 823 MB grep
pass over the frozen export; entry list in ENTRY_VAS below). No Blizzard
bytes are read from tracked files; everything game-derived lives under
gitignored build/.
"""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SANDBOX = ROOT / "build/glm2-difftest-round5/sandbox/Game.exe"
META = ROOT / "build/ghidra/game114d_meta.json"
FONTS = ROOT / ("build/glm2-fonts-latin-widen/run-001/font/data"
                "/local/font/latin")
FONTS_ALT = ROOT / ("build/glm2-font-real-pair/run-001/font/data"
                    "/local/font/latin")
ARTIFACT = ROOT / "build/glm2-render-string-oracle/string_probe_results.json"
CACHE = ROOT / "build/glm2-render-string-oracle/scout/chain_v2.jsonl"
PCODE = ROOT / "build/ghidra/game114d_pcode.jsonl"
VENV = ROOT / "build/venv/bin/python"
SANDBOX_SHA256 = ("631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a799"
                  "82589adaaf")

ENTRY_VAS = (
    0x4f64b0, 0x501690, 0x501840, 0x501910, 0x501a80, 0x502320, 0x517abb,
    0x526540, 0x526800, 0x6001f0, 0x6014c0, 0x601840, 0x6018c0, 0x6018f0,
    0x601920, 0x601950, 0x606d10, 0x606d40, 0x606da0, 0x606e40, 0x607060,
    0x6072f0, 0x607480, 0x607680, 0x6077c0, 0x607970, 0x607b90, 0x607e20,
    0x607f60, 0x608110, 0x6082e0, 0x608540, 0x681a48, 0x681ef0, 0x6c8250,
    0x6c85a0, 0x502ef0,
)

# ---- chain facts pinned against sandbox bytes (all stdlib-checkable) ------
CHAIN = [
    # (va, expected bytes, what)
    (0x50234b, bytes.fromhex("e830f7ffff"),
     "DrawUnicodeText calls worker 0x501a80"),
    (0x4f64c9, bytes.fromhex("a1c08c7c00"),
     "slot-34 wrapper reads driver-table ptr [0x7c8cc0]"),
    (0x4f64ce, bytes.fromhex("8b8088"),
     "wrapper loads table slot [eax+0x88] (34)"),
    (0x4f64d4, bytes.fromhex("ffd0"), "wrapper calls the slot"),
    (0x6c8682, bytes.fromhex("e8398ef3ff"),
     "GDI slot-34 impl calls D2CMP dispatcher 0x6014c0"),
    (0x6c85b4, bytes.fromhex("e8377cf3ff"),
     "GDI impl calls cel lock/resolve 0x6001f0 first"),
    (0x60022b, bytes.fromhex("e810160000"),
     "0x6001f0 calls frame resolver 0x601840 (cdecl, ctx pushed)"),
    (0x601513, bytes.fromhex("8b493c"),
     "dispatcher loads the resolved frame [ctx+0x3c]"),
    (0x601589, bytes.fromhex("8b1c8588366e00"),
     "dispatcher loads blit [0x6e3688 + subtype*4]"),
    (0x6018c0, bytes.fromhex("558bec8b450885c0"),
     "cel accessor takes the frame on the stack and null-checks it"),
    (0x501696, bytes.fromhex("a1fcdf7200"),
     "glyph getter reads font id global [0x72dffc]"),
    (0x50169b, bytes.fromhex("8d048053"),
     "getter scales font id by the 20-byte slot stride"),
    (0x502ef8, bytes.fromhex("8b3dfcdf7200"),
     "SetUnicodeTextFont reads font id global [0x72dffc]"),
    (0x608540 + 1194 - 3, bytes.fromhex("c22400"),
     "blit FUN_00608540 ends ret 0x24"),
]
GDI_TABLE = 0x74C4A8                  # community name: WindowedFunctionTable
GDI_SLOT34 = GDI_TABLE + 0x88
GDI_IMPL = 0x6C85A0
BLIT = 0x608540
BLIT_TABLE = 0x6E3688                 # per-cel-subtype blit dispatch table
ROW_TABLE = 0x6E45A0                  # celinfo flags -> frame-row stride
SECURITY_COOKIE_FN = 0x681A48         # __security_check_cookie

# live probe rows (font, text) — re-run in the oracle, compared to pins
LIVE_ROWS = (("font16", "CHAT COMMANDS"), ("fontexocet8", "CREATE"))

DRIVER = r'''
import json, struct, sys
sys.path.insert(0, sys.argv[1])
sys.path.insert(0, sys.argv[2])
from emu import Oracle
from image import Image
from state import Plausible, SeedState

ROOT = sys.argv[3]
FONTS = sys.argv[4]
CHAIN = sys.argv[5]
ENTRY = 0x502320
TEXT_VA, TBL_VA, DC6_VA = 0x2A000000, 0x2A001000, 0x2A002000
CEL_VA, DST_VA, PITCH = 0x2A030000, 0x2B000000, 640
PAGE = 0x1000
ROWS = [("font16", "CHAT COMMANDS"), ("fontexocet8", "CREATE")]


def fnv1a64(data, h=0xCBF29CE484222325):
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def dc6_frames(path):
    data = open(path, "rb").read()
    dirs, fpd = struct.unpack_from("<ii", data, 16)
    offs = struct.unpack_from("<%dI" % (dirs * fpd), data, 24)
    out = []
    for p in offs:
        flipped, w, h = struct.unpack_from("<III", data, p)
        length, = struct.unpack_from("<I", data, p + 28)
        out.append((flipped, w, h, data[p + 32:p + 32 + length]))
    return data, list(offs), out


def decode(flipped, w, h, rle):
    px = bytearray(w * h)
    row, pos, x = (h - 1 if not flipped else 0), 0, 0
    for _ in range(h):
        while True:
            b = rle[pos]; pos += 1
            if b == 0x80:
                break
            if b & 0x80:
                x += b & 0x7F
            else:
                px[row * w + x:row * w + x + b] = rle[pos:pos + b]
                pos += b; x += b
        row = row - 1 if not flipped else row + 1
        x = 0
    return bytes(px)


ops = []
own = set()
for line in open(CHAIN, "rb"):
    if line.strip():
        d = json.loads(line)
        ops.extend(d["ops"])
        if d["entry"] == ENTRY:
            own = {o["pc"] for o in d["ops"]}
meta = json.load(open(ROOT + "/build/ghidra/game114d_meta.json"))
img = Image(ROOT + "/build/glm2-difftest-round5/sandbox/Game.exe", meta,
            {"functions": {}})
img.write(0x8F03C8, struct.pack("<I", 1))

for font, text in ROWS:
    tbl = open("%s/%s.tbl" % (FONTS, font), "rb").read()
    count = struct.unpack_from("<H", tbl, 8)[0]
    dc6, foffs, frames = dc6_frames("%s/%s.DC6" % (FONTS, font))
    recs = {}
    for i in range(count):
        off = 0xC + i * 14
        recs[struct.unpack_from("<H", tbl, off)[0]] = (
            tbl[off + 3], struct.unpack_from("<H", tbl, off + 8)[0])
    fh = next(f[2] for f in frames if f[2])
    y0 = fh - 1
    plan, pen = [], 0
    for ch in text:
        adv, fidx = recs[ord(ch)]
        plan.append((pen, fidx))
        pen += adv
    exp = bytearray(b"\xaa" * (PITCH * (fh + 2)))
    ink = set()
    for pen_x, fidx in plan:
        flipped, w, h, rle = frames[fidx]
        if not w or not h:
            continue
        px = decode(flipped, w, h, rle)
        for r in range(h):
            for gx in range(w):
                v = px[r * w + gx]
                if v:
                    off = r * PITCH + pen_x + gx
                    exp[off] = v
                    ink.add(off)
    cel = struct.pack("<6I", 6, 0, 0, 0, 0, len(frames))
    cel += b"".join(struct.pack("<I", DC6_VA + off) for off in foffs)
    img.write(0x841d88, struct.pack("<I", 0x841da8))
    img.write(0x841da0, struct.pack("<I", 0x501690))
    img.write(0x7c8cc0, struct.pack("<I", 0x74C4A8))
    img.write(0x841da8, struct.pack("<5I", CEL_VA, 0, TBL_VA,
                                    TBL_VA + 0xC, 0))
    img.write(0x72dffc, struct.pack("<I", 0))
    img.write(0x7c9138, struct.pack("<I", PITCH))
    img.write(0x7c913c, struct.pack("<I", 480))
    img.write(0x7c9154, struct.pack("<I", DST_VA))
    img.write(0x98a168, struct.pack("<I", 0))
    img.write(0x98a16c, struct.pack("<I", PITCH))
    esp = 0x0FF0000 - 0x100000

    class S(SeedState):
        def __init__(s):
            SeedState.__init__(s, ENTRY, 0, Plausible(0x7400000, 0x7500000))
            s.regs.update({"EAX": 0, "ECX": TEXT_VA, "EDX": 0, "EBX": 0,
                           "EBP": 0, "ESI": 0, "EDI": 0, "ESP": esp})
            s.overrides.update({
                esp: struct.pack("<I", 0x00FEF000),
                esp + 4: struct.pack("<I", y0),
                esp + 8: struct.pack("<I", 0),
                esp + 12: struct.pack("<I", 0),
                esp + 16: struct.pack("<I", 0),
                TEXT_VA: text.encode("utf-16-le") + b"\0\0",
                TBL_VA: tbl,
                CEL_VA: cel,
            })
            for q in range(8):
                s.overrides[DST_VA + q * PAGE] = b"\xaa" * PAGE
            for i in range(0, len(dc6), PAGE):
                s.overrides[DC6_VA + i] = dc6[i:i + PAGE]
    res = Oracle(img, {"entry": ENTRY, "ret_n": 0}, ops,
                 insn_limit=40_000_000, own_pcs=own).run(S())
    dst = bytearray(b"\xaa" * len(exp))
    for a, v in res.dirty.items():
        if DST_VA <= a < DST_VA + len(dst):
            dst[a - DST_VA] = v
    bad = sum(1 for i in range(len(exp)) if dst[i] != exp[i])
    print("%s %-16r %s calls=%d badpx=%d fnv=%016x"
          % (font, text, "EXACT" if (res.status == "ok" and not res.calls
                                     and not bad) else "DIFFERS",
             len(res.calls), bad, fnv1a64(bytes(dst))))
'''


def read_pe_section(path: Path, want: bytes):
    """(vaddr-virtual-bytes provider) minimal PE reader."""
    data = path.read_bytes()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    optsz = struct.unpack_from("<H", data, pe + 20)[0]
    secs = []
    off = pe + 24 + optsz
    base = struct.unpack_from("<I", data, pe + 24 + 28)[0]
    for _ in range(nsec):
        name = data[off:off + 8].rstrip(b"\0")
        vsz, va, rsz, ra = struct.unpack_from("<IIII", data, off + 8)
        secs.append((name, base + va, data[ra:ra + rsz] if rsz else b""))
        off += 40
    for name, va, raw in secs:
        if want in name:
            return lambda a, n, va=va, raw=raw: raw[a - va:a - va + n]
    raise AssertionError("section %r not found" % want)


class RenderStringOracle(unittest.TestCase):
    """String-tier ground truth: the real chain vs our compose, SKIP-able."""

    def test_design_facts_in_tracked_machinery(self):
        """The oracle-design load-bearing points exist in tracked code."""
        state = (ROOT / "tools/recomp/difftest/state.py").read_text()
        self.assertIn("self.overrides = {STACK_TOP:", state,
                      "SeedState page-override injection point moved")
        emu = (ROOT / "tools/recomp/difftest/emu.py").read_text()
        self.assertIn("own_pcs: set[int] | None = None", emu,
                      "Oracle chain runs (own_pcs) removed")
        self.assertIn("self.dirty: dict[int, int] = {}", emu,
                      "EmuResult.dirty (final-memory diff) removed")
        image = (ROOT / "tools/recomp/difftest/image.py").read_text()
        self.assertIn("def write(self, va: int, blob: bytes)", image,
                      "Image.write (crafted image bytes) removed")

    def test_chain_addresses_in_sandbox(self):
        """The named 1.14d string/cel draw chain, byte-pinned."""
        if not SANDBOX.is_file():
            self.skipTest("no sandbox Game.exe (reflink staging absent)")
        import hashlib
        h = hashlib.sha256(SANDBOX.read_bytes()).hexdigest()
        self.assertEqual(h, SANDBOX_SHA256, "sandbox bytes drifted")
        text = read_pe_section(SANDBOX, b".text")
        rdata = read_pe_section(SANDBOX, b".rdata")
        data = read_pe_section(SANDBOX, b".data")
        for va, expect, what in CHAIN:
            self.assertEqual(text(va, len(expect)), expect, what)
        slot = struct.unpack("<I", data(GDI_SLOT34, 4))[0]
        self.assertEqual(slot, GDI_IMPL, "GDI table slot 34 moved")
        sub = struct.unpack("<I", rdata(BLIT_TABLE, 4))[0]
        self.assertEqual(sub, BLIT, "cel-blit dispatch table[0] moved")
        # the flags->frame-row stride table is flat zeros for flags=0:
        # celinfo{type 6, flags 0} resolves frames[ctx[0]] with no stride.
        rows = struct.unpack("<8I", rdata(ROW_TABLE, 32))
        self.assertEqual(rows, (0,) * 8, "frame-row stride table moved")
        # the resolve path is guarded by __security_check_cookie (fastcall,
        # cookie in ECX): stubbing it in the oracle is safe (no-op unless
        # the stack cookie differs).
        self.assertEqual(text(SECURITY_COOKIE_FN, 6),
                         bytes.fromhex("3b0de09d7400"),
                         "security cookie fn moved")

    def test_string_probe_artifact(self):
        """The landed comparison: >=8 real strings, EXACT x 2 seeds."""
        if not ARTIFACT.is_file():
            self.skipTest("no probe results (string run not done)")
        doc = json.loads(ARTIFACT.read_text())
        rows = doc["rows"]
        self.assertGreaterEqual(len(rows), 8, "meaningful-subset contract")
        fonts = {r["font"] for r in rows}
        self.assertGreaterEqual(len(fonts), 4, "font coverage")
        for r in rows:
            for seed in ("seed0", "seed1"):
                cell = r["seeds"][seed]
                self.assertEqual(cell["verdict"], "EXACT",
                                 "%s %r %s" % (r["font"], r["text"], seed))
                self.assertEqual(cell["status"], "ok")
                self.assertEqual(cell["stub_calls"], 0)
                self.assertEqual(cell["badpx"], 0)
                self.assertTrue(cell["touched_eq_ink"],
                                "spurious writes outside ink")
            self.assertEqual(r["seeds"]["seed0"]["dst_fnv"],
                             r["seeds"]["seed1"]["dst_fnv"],
                             "seed-determinism")
            self.assertGreater(r["ink"], 0)

    def test_live_probe_reproducible(self):
        """Re-run two rows in the oracle now; agree with the artifact."""
        for need, msg in ((SANDBOX, "sandbox"), (META, "meta json"),
                          (VENV, "build/venv"), (CACHE, "chain ops cache")):
            if not need.is_file():
                self.skipTest("no %s (staging absent)" % msg)
        fontdir = FONTS if FONTS.is_dir() else FONTS_ALT
        if not (fontdir / "font16.DC6").is_file():
            self.skipTest("no real font staging")
        with tempfile.TemporaryDirectory() as td:
            driver = Path(td) / "driver.py"
            driver.write_text(DRIVER)
            env = dict(os.environ)
            env["PYTHONHASHSEED"] = "0"
            r = subprocess.run(
                [str(VENV), str(driver), str(ROOT / "tools/recomp/difftest"),
                 str(ROOT / "tools/recomp"), str(ROOT), str(fontdir),
                 str(CACHE)],
                capture_output=True, text=True, timeout=900, env=env)
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
            lines = r.stdout.strip().splitlines()
        self.assertEqual(len(lines), len(LIVE_ROWS))
        pins = {}
        for ln in lines:
            head, verdict, calls, badpx, fnv = ln.rsplit(None, 4)
            font, text = head.split(" ", 1)
            self.assertEqual(verdict, "EXACT", ln)
            self.assertEqual(calls, "calls=0", ln)
            self.assertEqual(badpx, "badpx=0", ln)
            pins[(font, text)] = fnv.split("=", 1)[1]
        if ARTIFACT.is_file():
            doc = json.loads(ARTIFACT.read_text())
            for row in doc["rows"]:
                key = (row["font"], repr(row["text"]))
                if key in pins:
                    self.assertEqual(pins[key],
                                     row["seeds"]["seed0"]["dst_fnv"],
                                     "live FNV vs artifact: %r" % (key,))

    def test_ops_cache_matches_export(self):
        """The cached chain ops come from the frozen 1.14d export."""
        if not CACHE.is_file() or not PCODE.is_file():
            self.skipTest("no cached ops or export")
        want = {0x502320, 0x501a80, 0x6014c0, 0x608540, 0x601840, 0x6c85a0}
        got = {}
        for raw in CACHE.read_bytes().splitlines():
            if raw.strip():
                d = json.loads(raw)
                got[d["entry"]] = d
        self.assertTrue(want <= set(got), "cache misses core bodies")
        self.assertEqual(got[0x608540]["size"], 1194)
        self.assertEqual(got[0x502320]["entry"], 0x502320)
        # every entry the live driver needs is in the cache
        self.assertTrue(set(ENTRY_VAS) <= set(got),
                        "cache missing: %r" % (set(ENTRY_VAS) - set(got),))


if __name__ == "__main__":
    unittest.main(verbosity=2)
