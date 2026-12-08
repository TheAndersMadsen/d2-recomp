#!/usr/bin/env python3
"""RENDER_SWEEP_264 — the full 264-render pin set through the proven
string-oracle driver (wave 44 glm2-render-sweep-264, bench #42).

Predecessor (RENDER_STRING_ORACLE) proved the string tier: the REAL 1.14d
DrawUnicodeText chain (0x502320 -> worker 0x501a80 -> D2Gfx 0x4f64b0 ->
GDI 0x6c85a0 -> dispatcher 0x6014c0 -> blit 0x608540) renders byte-exact
with the landed compose. This lane is the DATA sweep: every row of the
glm2-font-real-render 264-render pin universe (4 real fonts x [30
single-glyph probes + 12 real ENG strings x asis/skip/stop]) through the
identical staging, plus NEW-COVERAGE rows for the 0x0A newline and 0xFF
escape paths (honestly labeled; not part of the pin set).

Results (build/glm2-render-sweep-264/render_sweep_264_results.json):
  264/264 swept x 2 seeds, seed-identical: 168 EXACT (all 120 probes +
  all 48 asis), 96 DIFFERS (all 48 skip + 48 stop) -- every DIFFERS
  pixel-explained: the real getter miss path adds 0x1B2 to the record
  base (record 31, code 0x1F, advance 12/17/22/29), i.e. the game draws
  a fallback glyph and continues; our MISS_SKIP/MISS_STOP policies are
  render-path conventions the original chain does not have. All 168
  EXACT rows are ink-identical (bbox-aligned) with the pinned PPMs.
  Extra rows: newline 4/4 EXACT (y -= tbl[10]*16/10, x = x0), 0xFF
  escape arms 12/12 EXACT, color index 3 fault 4/4 at 0x6c864e.

Staging (all optional, SKIP-not-fail when absent):
  build/glm2-difftest-round5/sandbox/Game.exe     reflink sandbox (sha)
  build/ghidra/game114d_meta.json                 PE imports for image.py
  build/glm2-render-string-oracle/scout/chain_v2.jsonl   extracted ops
  build/glm2-render-sweep-264/render_sweep_264_results.json  the sweep
  build/glm2-fonts-latin-widen/run-001/font/data/local/font/latin (RO)
  build/glm2-tbl-real-verify/run-001/tbl/...string.tbl            (RO)
  build/venv with unicorn                         the difftest oracle
Run:  python3 tests/glm_wave2/render_sweep_264_test.py [-v]
"""
import json
import os
import random
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))
import font_real_render_test as frr          # the tracked pin universe

SANDBOX = ROOT / "build/glm2-difftest-round5/sandbox/Game.exe"
META = ROOT / "build/ghidra/game114d_meta.json"
FONTS = ROOT / ("build/glm2-fonts-latin-widen/run-001/font/data"
                "/local/font/latin")
STRING_TBL = ROOT / ("build/glm2-tbl-real-verify/run-001/tbl/"
                     "d2data__data__local__lng__eng__string.tbl")
ARTIFACT = ROOT / ("build/glm2-render-sweep-264/"
                   "render_sweep_264_results.json")
CACHE = ROOT / "build/glm2-render-string-oracle/scout/chain_v2.jsonl"
VENV = ROOT / "build/venv/bin/python"
SANDBOX_SHA256 = ("631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a799"
                  "82589adaaf")

FONTS4 = ("font16", "font24", "font30", "font42")
N_EXACT, N_DIFFERS = 168, 96
FALLBACK_RECORD = 31
FALLBACK_CODE = 0x1F

# ---- chain + escape/newline facts, byte-pinned against the sandbox ----
CHAIN = [
    (0x501d4e, bytes.fromhex("6683f90a"),
     "worker newline check cmp cx, 0xA"),
    (0x501da3, bytes.fromhex("a1fcdf7200"),
     "newline advance reads font id global [0x72dffc]"),
    (0x501da8, bytes.fromhex("8d1480"),
     "slot stride x20 (lea edx,[eax+eax*4])"),
    (0x501db2, bytes.fromhex("0fb6480a"),
     "newline advance = TBL header height byte [slot+8 tbl@+0xA]"),
    (0x501db6, bytes.fromhex("f7d9"),
     "advance negated, then *16/10 (shl 4 + 0x66666667 magic)"),
    (0x501cda, bytes.fromhex("e861480200"),
     "0xFF escape calls name compare 0x526540 (n=1)"),
    (0x501d64, bytes.fromhex("53"),
     "color index ebx pushed as the 6th draw arg"),
    (0x6c864e, bytes.fromhex("8bbc8ad0000000"),
     "ebx!=0 color path: mov edi,[edx+ecx*4+0xD0] (table base)"),
]
GDI_SLOT34 = 0x74C4A8 + 0x88
BLIT_TABLE = 0x6E3688
ESCAPE_NAME_VA = 0x8426E0         # BSS: no file backing in any section

# live sample: deterministic random draw, fixed seed, >= 6 rows by contract
SAMPLE_SEED = 42
SAMPLE_N = 8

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
ROWS = json.load(open(sys.argv[6]))["rows"]
ENTRY = 0x502320
TEXT_VA, TBL_VA, DC6_VA = 0x2A000000, 0x2A001000, 0x2A002000
CEL_VA, DST_VA, PITCH = 0x2A030000, 0x2B000000, 640
PAGE = 0x1000
BG = 0xAA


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

cache = {}
for row in ROWS:
    font = row["font"]
    if font not in cache:
        tbl = open("%s/%s.tbl" % (FONTS, font), "rb").read()
        dc6, foffs, frames = dc6_frames("%s/%s.DC6" % (FONTS, font))
        recs = {}
        for i in range(struct.unpack_from("<H", tbl, 8)[0]):
            off = 0xC + i * 14
            recs[struct.unpack_from("<H", tbl, off)[0]] = (
                tbl[off + 3], struct.unpack_from("<H", tbl, off + 8)[0])
        cache[font] = (tbl, dc6, foffs, frames, recs,
                       next(f[2] for f in frames if f[2]))
    tbl, dc6, foffs, frames, recs, fh = cache[font]

    exp = bytearray(bytes([BG]) * (PITCH * row["height"]))
    ink = set()
    for base_y, codes in row["lines"]:
        pen = 0
        for c in codes:
            adv, fidx = recs[c]
            top = base_y - fh + 1
            flipped, w, h, rle = frames[fidx]
            if w and h:
                px = decode(flipped, w, h, rle)
                for r in range(h):
                    for gx in range(w):
                        v = px[r * w + gx]
                        if v:
                            off = (top + r) * PITCH + pen + gx
                            exp[off] = v
                            ink.add(off)
            pen += adv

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

    esp = 0x0FF00000
    pages = (len(exp) + PAGE - 1) // PAGE

    class S(SeedState):
        def __init__(s):
            SeedState.__init__(s, ENTRY, 0, Plausible(0x7400000, 0x7500000))
            s.regs.update({"EAX": 0, "ECX": TEXT_VA, "EDX": 0, "EBX": 0,
                           "EBP": 0, "ESI": 0, "EDI": 0, "ESP": esp})
            s.overrides.update({
                esp: struct.pack("<I", 0x00FEF000),
                esp + 4: struct.pack("<I", row["y0"]),
                esp + 8: struct.pack("<I", 0),
                esp + 12: struct.pack("<I", 0),
                esp + 16: struct.pack("<I", 0),
                TEXT_VA: b"".join(struct.pack("<H", c)
                                  for c in row["codes"]) + b"\0\0",
                TBL_VA: tbl,
                CEL_VA: cel,
            })
            for p in range(pages):
                s.overrides[DST_VA + p * PAGE] = bytes([BG]) * PAGE
            for i in range(0, len(dc6), PAGE):
                s.overrides[DC6_VA + i] = dc6[i:i + PAGE]
    res = Oracle(img, {"entry": ENTRY, "ret_n": 0}, ops,
                 insn_limit=40_000_000, own_pcs=own).run(S())
    dst = bytearray(bytes([BG]) * len(exp))
    touched = set()
    for a, v in res.dirty.items():
        if DST_VA <= a < DST_VA + len(dst):
            dst[a - DST_VA] = v
            touched.add(a - DST_VA)
    bad = sum(1 for i in range(len(exp)) if dst[i] != exp[i])
    exact = (res.status == "ok" and not res.calls and not bad
             and touched == ink)
    print("%s %s calls=%d badpx=%d fnv=%016x"
          % (row["id"], "EXACT" if exact else "DIFFERS",
             len(res.calls), bad, fnv1a64(bytes(dst))))
'''


def read_pe_section(path: Path, want: bytes):
    """(vaddr -> virtual bytes) minimal PE reader."""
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
        secs.append((name, base + va, vsz,
                     data[ra:ra + rsz] if rsz else b""))
        off += 40
    for name, va, _vsz, raw in secs:
        if want in name:
            return lambda a, n, va=va, raw=raw: raw[a - va:a - va + n]
    raise AssertionError("section %r not found" % want)


def universe_ids():
    """The 264 pinned-render row ids, rebuilt from tracked logic."""
    sel = frr.select_strings(STRING_TBL.read_bytes())
    probes = frr.probes_for(sel)
    ids = []
    for font in FONTS4:
        ids += ["%s-probe%02d" % (font, k) for k in range(len(probes))]
        for L in sorted(sel):
            ids += ["%s-L%02d-%s" % (font, L, v)
                    for v in ("asis", "skip", "stop")]
    return sel, probes, ids


def font_newline_advance(font):
    """The real chain's newline advance: y -= tbl[10]*16/10 (C trunc)."""
    tbl = (FONTS / (font + ".tbl")).read_bytes()
    return tbl[10] * 16 // 10


def font_cell_height(font):
    """The fixed cell height: the first non-empty DC6 frame's height."""
    dc6 = (FONTS / (font + ".DC6")).read_bytes()
    return next(f[1] for f in frr.decode_dc6(dc6) if f[1])


def truth_lines(row, sel):
    """Our compose truth for a 264-universe row: (lines, y0, height)."""
    fh = font_cell_height(row["font"])
    y0 = fh - 1
    if row["kind"] in ("probe", "asis"):
        codes = list(row["codes"])
    elif row["kind"] == "skip":
        _n, val = sel[row["key"]]
        k = len(val) // 2
        codes = list(val[:k]) + list(val[k + 1:])
    else:
        _n, val = sel[row["key"]]
        codes = list(val[:len(val) // 2])
    return [(y0, codes)], y0, fh + 2


class RenderSweep264(unittest.TestCase):
    """The full pin-set sweep: artifact-verified, live-sample re-derived."""

    @classmethod
    def setUpClass(cls):
        if ARTIFACT.is_file():
            cls.doc = json.loads(ARTIFACT.read_text())
        else:
            cls.doc = None

    def test_artifact_rows_are_the_264_pin_universe(self):
        """Denominator proof: every pinned render swept, none skipped."""
        if self.doc is None:
            self.skipTest("no sweep artifact (run not done)")
        sel, probes, ids = universe_ids()
        self.assertEqual(len(ids), 264, "universe size")
        rows = self.doc["rows"]
        self.assertEqual([r["id"] for r in rows], ids,
                         "artifact rows != the 264 pinned renders")
        self.assertEqual(self.doc["meta"]["probes"], len(probes))
        self.assertEqual(sorted(int(k) for k in
                                self.doc["meta"]["strings"]), list(range(1, 13)))
        for L in range(1, 13):
            self.assertEqual(sel[L][0],
                             self.doc["meta"]["strings"][str(L)]["record"],
                             "len %d record" % L)

    def test_verdicts_determinism_and_miss_root_cause(self):
        """168/96 split, seed-identical, every DIFFERS = record-31 miss."""
        if self.doc is None:
            self.skipTest("no sweep artifact (run not done)")
        rows = self.doc["rows"]
        self.assertEqual(len(rows), 264)
        n_exact = n_diff = 0
        for r in rows:
            for seed in ("seed0", "seed1"):
                cell = r["seeds"][seed]
                self.assertEqual(cell["status"], "ok", r["id"])
                self.assertEqual(cell["stub_calls"], 0, r["id"])
            self.assertEqual(r["seeds"]["seed0"]["dst_fnv"],
                             r["seeds"]["seed1"]["dst_fnv"],
                             "seed drift: %s" % r["id"])
            self.assertEqual(r["seeds"]["seed0"]["verdict"],
                             r["seeds"]["seed1"]["verdict"],
                             "verdict drift: %s" % r["id"])
            if r["verdict"] == "EXACT":
                n_exact += 1
                self.assertIn(r["kind"], ("probe", "asis"), r["id"])
                self.assertTrue(r["seeds"]["seed0"]["touched_eq_ink"],
                                "spurious writes: %s" % r["id"])
            else:
                n_diff += 1
                self.assertIn(r["kind"], ("skip", "stop"), r["id"])
                self.assertEqual(r["matches"], "fallback",
                                 "unexplained DIFFERS: %s" % r["id"])
                self.assertIn("record %d" % FALLBACK_RECORD,
                              r["root_cause"], r["id"])
                self.assertEqual(r["seeds"]["seed0"]["dst_fnv"],
                                 r["fallback_fnv"],
                                 "dst != fallback compose: %s" % r["id"])
                self.assertEqual(r["badpx_vs_fallback"], 0, r["id"])
                self.assertFalse(r["seeds"]["seed0"]["touched_eq_ink"],
                                 r["id"])
        self.assertEqual((n_exact, n_diff), (N_EXACT, N_DIFFERS))
        self.assertEqual(self.doc["summary"]["verdicts"],
                         {"EXACT": N_EXACT, "DIFFERS": N_DIFFERS})
        for font in FONTS4:
            self.assertEqual(self.doc["summary"]["by_font"][font],
                             {"probe_EXACT": 30, "asis_EXACT": 12,
                              "skip_DIFFERS": 12, "stop_DIFFERS": 12},
                             font)
        self.assertEqual(self.doc["summary"]["ppm_tie"],
                         {"ink-identical": N_EXACT,
                          "ink-differs": N_DIFFERS})

    def test_extra_escape_newline_rows(self):
        """New coverage: newline 4/4 EXACT; escape arms pinned; fault named."""
        if self.doc is None:
            self.skipTest("no sweep artifact (run not done)")
        extra = self.doc["extra_rows"]
        self.assertEqual(len(extra), 20)
        for r in extra:
            for seed in ("seed0", "seed1"):
                cell = r["seeds"][seed]
                self.assertEqual(cell["stub_calls"], 0, r["id"])
                self.assertEqual(cell["dst_fnv"],
                                 r["seeds"]["seed0"]["dst_fnv"], r["id"])
            if r["kind"] == "ESC3":
                for seed in ("seed0", "seed1"):
                    cell = r["seeds"][seed]
                    self.assertEqual(cell["status"], "fault", r["id"])
                    self.assertEqual(cell["status_pc"], 0x6C864E, r["id"])
                    self.assertEqual(cell["fault_addr"], 0xDC, r["id"])
                self.assertIn("faults", r["expect"] or "", r["id"])
            else:
                self.assertEqual(r["seeds"]["seed0"]["verdict"], "EXACT",
                                 r["id"])
                self.assertEqual(r["seeds"]["seed1"]["verdict"], "EXACT",
                                 r["id"])
        for font in FONTS4:
            kinds = {r["kind"] for r in extra if r["font"] == font}
            self.assertEqual(kinds, {"NL", "ESCRAY", "ESCNM", "ESC0",
                                     "ESC3"}, font)

    def test_chain_and_escape_facts_in_sandbox(self):
        """Load-bearing bytes: newline advance, escape compare, fault load."""
        if not SANDBOX.is_file():
            self.skipTest("no sandbox Game.exe (reflink staging absent)")
        import hashlib
        h = hashlib.sha256(SANDBOX.read_bytes()).hexdigest()
        self.assertEqual(h, SANDBOX_SHA256, "sandbox bytes drifted")
        text = read_pe_section(SANDBOX, b".text")
        rdata = read_pe_section(SANDBOX, b".rdata")
        for va, expect, what in CHAIN:
            self.assertEqual(text(va, len(expect)), expect, what)
        # getter miss path: the cached 0x501690 ops add 0x1B2 (=record 31)
        if CACHE.is_file():
            for raw in CACHE.read_bytes().splitlines():
                if not raw.strip():
                    continue
                d = json.loads(raw)
                if d["entry"] == 0x501690:
                    hit = any(i.get("space") == "const"
                              and i.get("offset") == 0x1B2
                              for o in d["ops"]
                              for i in o.get("inputs", []))
                    self.assertTrue(hit, "getter miss path lost the "
                                         "0x1B2 fallback offset")
                    break
            else:
                self.fail("getter 0x501690 not in ops cache")
        slot = struct.unpack("<I", rdata(BLIT_TABLE, 4))[0]
        self.assertEqual(slot, 0x608540, "blit dispatch table[0] moved")

    def test_escape_name_buffer_is_unbacked_bss(self):
        """0x8426e0 has no file backing: the sandbox reads zero there."""
        if not SANDBOX.is_file():
            self.skipTest("no sandbox Game.exe (reflink staging absent)")
        data = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        nsec = struct.unpack_from("<H", data, pe + 6)[0]
        optsz = struct.unpack_from("<H", data, pe + 20)[0]
        off = pe + 24 + optsz
        base = struct.unpack_from("<I", data, pe + 24 + 28)[0]
        backed = False
        for _ in range(nsec):
            vsz, va, rsz, ra = struct.unpack_from("<IIII", data, off + 8)
            off += 40
            if rsz and base + va <= ESCAPE_NAME_VA < base + va + rsz:
                backed = True
        self.assertFalse(backed,
                         "0x8426e0 gained file backing; re-verify the "
                         "empty-name-match arm")

    def test_live_rederivation_of_random_sample(self):
        """Re-run >= 6 sampled rows (+1 newline row) in the oracle NOW."""
        for need, msg in ((SANDBOX, "sandbox"), (META, "meta json"),
                          (VENV, "build/venv"), (CACHE, "chain ops cache"),
                          (ARTIFACT, "sweep artifact"),
                          (STRING_TBL, "string.tbl staging")):
            if not need.is_file():
                self.skipTest("no %s (staging absent)" % msg)
        if not (FONTS / "font16.DC6").is_file():
            self.skipTest("no real font staging")
        sel, _probes, _ids = universe_ids()
        by_id = {r["id"]: r for r in self.doc["rows"]}
        picks = random.Random(SAMPLE_SEED).sample(range(264), SAMPLE_N)
        live = []
        for idx in picks:
            row = self.doc["rows"][idx]
            lines, y0, height = truth_lines(row, sel)
            live.append({"id": row["id"], "font": row["font"],
                         "codes": row["codes"], "lines": lines,
                         "y0": y0, "height": height})
        nl = next(r for r in self.doc["extra_rows"] if r["id"] ==
                  "font16-NL")
        adv = font_newline_advance("font16")
        live.append({"id": nl["id"], "font": nl["font"],
                     "codes": nl["codes"],
                     "lines": [(nl["staged_y"], [0x41, 0x42]),
                               (nl["staged_y"] - adv, [0x43, 0x44])],
                     "y0": nl["staged_y"], "height": nl["height"]})
        with tempfile.TemporaryDirectory() as td:
            driver = Path(td) / "driver.py"
            driver.write_text(DRIVER)
            rows_json = Path(td) / "rows.json"
            rows_json.write_text(json.dumps({"rows": live}))
            env = dict(os.environ)
            env["PYTHONHASHSEED"] = "0"
            r = subprocess.run(
                [str(VENV), str(driver), str(ROOT / "tools/recomp/difftest"),
                 str(ROOT / "tools/recomp"), str(ROOT), str(FONTS),
                 str(CACHE), str(rows_json)],
                capture_output=True, text=True, timeout=900, env=env)
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
            lines_out = r.stdout.strip().splitlines()
        self.assertEqual(len(lines_out), len(live))
        got = {}
        for ln in lines_out:
            head, verdict, calls, badpx, fnv = ln.rsplit(None, 4)
            self.assertEqual(calls, "calls=0", ln)
            got[head] = (verdict, badpx, fnv.split("=", 1)[1])
        for row in live:
            verdict, badpx, fnv = got[row["id"]]
            if row["id"] == "font16-NL":
                self.assertEqual(verdict, "EXACT", row["id"])
                self.assertEqual(badpx, "badpx=0", row["id"])
                self.assertEqual(
                    fnv, nl["seeds"]["seed0"]["dst_fnv"],
                    "live newline FNV vs artifact")
                continue
            art = by_id[row["id"]]
            self.assertEqual(verdict, art["verdict"],
                             "verdict: %s" % row["id"])
            self.assertEqual(fnv, art["seeds"]["seed0"]["dst_fnv"],
                             "live FNV vs artifact: %s" % row["id"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
