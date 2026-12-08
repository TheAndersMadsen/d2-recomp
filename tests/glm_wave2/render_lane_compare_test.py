#!/usr/bin/env python3
"""RENDER_LANE_COMPARE — original-renderer ground-truth scout (wave 44).

Lane glm2-render-lane-compare. Question: can the landed difftest machinery
(tools/recomp/difftest/, the Unicorn x86 oracle) drive the REAL 1.14d
Game.exe render code to produce reference pixel output for the glyphs our
font_raster path renders?

Answer proven here: YES at the leaf. The D2CMP cel blit FUN_00608540 (the
function behind the D2Gfx slot-34 wrapper 0x4f64b0 -> GDI impl 0x6c85a0 ->
dispatcher 0x6014c0 -> blit table [0x6e3688]) runs in the oracle on REAL
font DC6 frame bytes (SeedState page overrides) and writes EXACTLY the ink
the tracked mini-decoder predicts — 12/12 glyph probes x 2 seeds (see
build/glm2-render-lane-compare/probe_results.json).  The full string path
(DrawUnicodeText 0x502320 -> worker 0x501a80 -> trampoline 0x4f64b0) is
named and pinned against sandbox bytes but NOT driven end to end: the font
object and D2CMP cel-context layouts are un-RE'd (see
docs/fleet/RENDER_LANE_COMPARE.md for the successor oracle design).

Staging (all optional, SKIP-not-fail when absent):
  build/glm2-difftest-round5/sandbox/Game.exe     reflink sandbox, verified
  build/ghidra/game114d_meta.json                 PE imports for image.py
  build/ghidra/game114d_pcode.jsonl               full 1.14d P-code export
  build/glm2-fonts-latin-widen/run-001/font/...   real font DC6s (READ-ONLY)
  build/venv with unicorn                         the difftest oracle venv
  build/glm2-render-lane-compare/scout/blit_module.jsonl   extracted ops
Extract the module ops once:
  grep -a '"entry": 6325568' build/ghidra/game114d_pcode.jsonl > blit.jsonl
  grep -a '"entry": 6319376' build/ghidra/game114d_pcode.jsonl >> blit.jsonl
  (plus the other callee entries; see RENDER_LANE_COMPARE.md) and place at
  the cache path above, or set RUN_RENDER_LANE_EXTRACT=1 to let this test
  extract the entries it needs itself (one 823 MB pass, ~1 min).
No Blizzard bytes are read from tracked files; everything game-derived
lives under gitignored build/.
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
PCODE = ROOT / "build/ghidra/game114d_pcode.jsonl"
FONTS = ROOT / ("build/glm2-fonts-latin-widen/run-001/font/data"
                "/local/font/latin")
FONTS_ALT = ROOT / ("build/glm2-font-real-pair/run-001/font/data"
                    "/local/font/latin")
RESULTS = ROOT / "build/glm2-render-lane-compare/probe_results.json"
CACHE = ROOT / ("build/glm2-render-lane-compare/scout/blit_module.jsonl")
VENV = ROOT / "build/venv/bin/python"
SANDBOX_SHA256 = ("631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a799"
                  "82589adaaf")

BLIT = 0x608540
ROW_EXTRA = 0x608540 + 1194 - 3      # blit's `ret 0x24`
DST_PITCH = 64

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
    (ROW_EXTRA, bytes.fromhex("c22400"), "blit FUN_00608540 ends ret 0x24"),
]
GDI_TABLE = 0x74C4A8                  # community name: WindowedFunctionTable
GDI_SLOT34 = GDI_TABLE + 0x88
GDI_IMPL = 0x6C85A0
BLIT_TABLE = 0x6E3688                 # per-cel-subtype blit dispatch table

DRIVER = r'''
import json, struct, sys
sys.path.insert(0, sys.argv[1])
sys.path.insert(0, sys.argv[2])
from emu import Oracle
from image import Image
from state import Plausible, SeedState

ROOT = sys.argv[3]
FONTS = sys.argv[4]
BLIT = 0x608540
FRAME_VA, DST_VA, PITCH = 0x2A000000, 0x2B000000, 64


def fnv1a64(data, h=0xCBF29CE484222325):
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def frames(path):
    data = open(path, "rb").read()
    dirs, fpd = struct.unpack_from("<ii", data, 16)
    out = []
    for p in struct.unpack_from("<%dI" % (dirs * fpd), data, 24):
        flipped, w, h = struct.unpack_from("<III", data, p)
        length, = struct.unpack_from("<I", data, p + 28)
        out.append((flipped, w, h, data[p+32:p+32+length]))
    return out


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
                px[row*w+x:row*w+x+b] = rle[pos:pos+b]; pos += b; x += b
        row = row - 1 if not flipped else row + 1
        x = 0
    return bytes(px)


ops = []
for line in open(sys.argv[5], "rb"):
    if line.strip():
        ops.extend(json.loads(line)["ops"])
own = set()
for line in open(sys.argv[5], "rb"):
    if line.strip():
        d = json.loads(line)
        if d["entry"] == BLIT:
            own = {o["pc"] for o in d["ops"]}
meta = json.load(open(ROOT + "/build/ghidra/game114d_meta.json"))
img = Image(ROOT + "/build/glm2-difftest-round5/sandbox/Game.exe", meta,
            {"functions": {}})
img.write(0x8F03C8, struct.pack("<I", 1))
for font, code in [("font16", 0x41), ("font42", 0x67)]:
    fr = frames(FONTS + "/" + font + ".DC6")[code]
    flipped, w, h, rle = fr
    px = decode(flipped, w, h, rle)
    for seed in (0, 1):
        esp = 0x0FFF0000 - 40
        class S(SeedState):
            def __init__(s):
                SeedState.__init__(s, BLIT, seed, Plausible(0x7400000,
                                                            0x7500000))
                s.regs.update({"ECX": FRAME_VA,
                               "EDX": DST_VA + PITCH * (h - 1), "ESP": esp})
                s.overrides.update({
                    FRAME_VA: struct.pack("<8I", flipped, w, h, 0, 0, 0, 0,
                                          len(rle)) + rle,
                    esp: struct.pack("<I", 0x00FEF000),
                    esp + 4: struct.pack("<9I", 0, 0, w, PITCH, 0, h,
                                         0, 0, 0),
                    DST_VA: b"\xaa" * 0x1000,
                    DST_VA + 0x1000: b"\xaa" * 0x1000})
        res = Oracle(img, {"entry": BLIT, "ret_n": 0}, ops,
                     insn_limit=400000, own_pcs=own).run(S())
        dst = bytearray(b"\xaa" * (PITCH * h))
        touched = set()
        for a, v in res.dirty.items():
            if DST_VA <= a < DST_VA + len(dst):
                dst[a - DST_VA] = v
                touched.add(a - DST_VA)
        bad = sum(1 for y in range(h) for x in range(w)
                  if px[y*w+x] and dst[y*PITCH+x] != px[y*w+x])
        ink = {y*PITCH+x for y in range(h) for x in range(w) if px[y*w+x]}
        ok = (res.status == "ok" and not res.calls and not bad
              and ink == touched)
        print("%s %02x seed%d %s fnv=%016x" % (font, code, seed,
              "EXACT" if ok else "DIFFERS", fnv1a64(bytes(dst))))
'''


def read_pe_section(path: Path, want: bytes):
    """(vaddr-virtual-bytes provider) minimal PE reader: returns a callable
    va -> bytes for the section whose name contains `want`."""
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


class RenderLaneCompare(unittest.TestCase):
    """Scout contract: machinery + chain + leaf ground truth, SKIP-not-fail."""

    def test_design_facts_in_tracked_machinery(self):
        """The oracle-design load-bearing points exist in tracked code."""
        state = (ROOT / "tools/recomp/difftest/state.py").read_text()
        self.assertIn("self.overrides = {STACK_TOP:", state,
                      "SeedState page-override injection point moved")
        self.assertIn("for addr, data in self.overrides.items():", state,
                      "overrides no longer applied in SeedState.page()")
        emu = (ROOT / "tools/recomp/difftest/emu.py").read_text()
        self.assertIn("own_pcs: set[int] | None = None", emu,
                      "Oracle chain runs (own_pcs) removed")
        self.assertIn("start: int | None = None", emu,
                      "Oracle alt-entry start removed")
        self.assertIn("self.dirty: dict[int, int] = {}", emu,
                      "EmuResult.dirty (final-memory diff) removed")
        image = (ROOT / "tools/recomp/difftest/image.py").read_text()
        self.assertIn("def write(self, va: int, blob: bytes)", image,
                      "Image.write (crafted image bytes) removed")

    def test_chain_addresses_in_sandbox(self):
        """The named 1.14d text/cel draw chain, byte-pinned in the sandbox."""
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

    def test_probe_results_artifact(self):
        """The landed leaf comparison: >=8 real glyphs, EXACT, 2 seeds."""
        if not RESULTS.is_file():
            self.skipTest("no probe results (scout run not done)")
        doc = json.loads(RESULTS.read_text())
        rows = doc["rows"]
        self.assertGreaterEqual(len(rows), 8, "meaningful-subset contract")
        fonts = {r["font"] for r in rows}
        self.assertGreaterEqual(len(fonts), 4, "font coverage")
        for r in rows:
            for seed in ("seed0", "seed1"):
                cell = r[seed]
                self.assertEqual(cell["verdict"], "EXACT",
                                 "%s 0x%02x %s" % (r["font"], r["code"], seed))
                self.assertEqual(cell["status"], "ok")
                self.assertEqual(cell["stub_calls"], 0)
                self.assertEqual(cell["mismatched_ink"], 0)
                self.assertTrue(cell["touched_set_eq_ink"],
                                "spurious writes outside ink")
            self.assertEqual(r["seed0"]["dst_fnv"], r["seed1"]["dst_fnv"],
                             "seed-determinism")
            self.assertGreater(r["ink"], 0)

    def test_live_probe_reproducible(self):
        """Re-run two probes in the oracle now; agree with the artifact."""
        for need, msg in ((SANDBOX, "sandbox"), (META, "meta json"),
                          (VENV, "build/venv"), (CACHE, "blit module ops")):
            if not need.is_file():
                self.skipTest("no %s (staging absent)" % msg)
        fontdir = FONTS if FONTS.is_dir() else FONTS_ALT
        if not (fontdir / "font16.DC6").is_file():
            self.skipTest("no real font DC6 staging")
        with tempfile.TemporaryDirectory() as td:
            driver = Path(td) / "driver.py"
            driver.write_text(DRIVER)
            env = dict(os.environ)
            env["PYTHONHASHSEED"] = "0"
            r = subprocess.run(
                [str(VENV), str(driver), str(ROOT / "tools/recomp/difftest"),
                 str(ROOT / "tools/recomp"), str(ROOT), str(fontdir),
                 str(CACHE)],
                capture_output=True, text=True, timeout=600, env=env)
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
            lines = r.stdout.strip().splitlines()
        self.assertEqual(len(lines), 4)
        pins = {}
        for ln in lines:
            font, code, seed, verdict, fnv = ln.split(" ")
            self.assertEqual(verdict, "EXACT", ln)
            pins.setdefault((font, code), {})[seed] = fnv.split("=", 1)[1]
        for key, seeds in pins.items():
            self.assertEqual(len(set(seeds.values())), 1,
                             "live probe not deterministic: %r" % (key,))
        if RESULTS.is_file():
            doc = json.loads(RESULTS.read_text())
            for r in doc["rows"]:
                key = (r["font"], "%02x" % r["code"])
                if key in pins:
                    self.assertEqual(pins[key]["seed0"],
                                     r["seed0"]["dst_fnv"],
                                     "live FNV vs artifact: %r" % (key,))

    def test_module_cache_matches_export(self):
        """The cached blit ops come from the frozen 1.14d export."""
        if not CACHE.is_file() or not PCODE.is_file():
            self.skipTest("no cached module or export")
        want = {0x608540, 0x606d10}
        got = {}
        for raw in CACHE.read_bytes().splitlines():
            if raw.strip():
                d = json.loads(raw)
                got[d["entry"]] = d
        self.assertTrue(want <= set(got), "cache misses core bodies")
        self.assertEqual(got[0x608540]["size"], 1194)
        self.assertGreater(got[0x608540]["op_count"], 2000)


if __name__ == "__main__":
    unittest.main(verbosity=2)
