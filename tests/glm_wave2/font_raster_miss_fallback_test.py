#!/usr/bin/env python3
"""FONT_RASTER_MISS_FALLBACK — font_raster's MISS_FALLBACK policy vs the
original renderer's miss semantics (wave 44 bench #52; oracle =
glm2-render-sweep-264).

The sweep proved at instruction level that the real 1.14d text chain has
NO skip/stop policy: on a glyph miss the getter (0x501690) adds 0x1B2
(= 31*14) to the record base and the worker draws fallback record 31
(code 0x1F in every stock Latin table) with ITS advance width byte and
CONTINUES -- dst(skip) == dst(stop) per (font, L), and every one of the
96 miss rows' dst equals the record-31 fallback compose pixel-exactly.

This suite renders those same (font, string, L) inputs through the C
d2r_font_raster_text with miss_policy = MISS_FALLBACK and requires
byte-equality (FNV-1a-64 of the whole surface) with the sweep's oracle:

  - all 96 miss rows (48 skip + 48 stop; 4 fonts x 12 real ENG strings
    with U+0100 injected mid-string): dst FNV == fallback_fnv
  - the dst(skip) == dst(stop) invariant, per (font, L), in the artifact
    AND in fresh renders
  - all 168 miss-free rows (120 probes + 48 asis) re-rendered under the
    DEFAULT policy: dst FNV == dst_fnv (the additive change must leave
    the plain path byte-identical on real data)

Rows are rebuilt from tracked logic (font_real_render_test universe) and
cross-checked 1:1 against the sweep artifact; renders go through a small
stdlib-only C harness compiled at run time (gcc AND clang, -Wall -Wextra
-Werror) against runtime/src/font_raster.c + font_tbl.c + dc6.c +
raster.c.

Staging (all optional, SKIP-not-fail when absent; read-only):
  build/glm2-render-sweep-264/render_sweep_264_results.json  the oracle
  build/glm2-fonts-latin-widen/run-001/font/data/local/font/latin (fonts)
  build/glm2-tbl-real-verify/run-001/tbl/...string.tbl      (universe)

Run:  python3 tests/glm_wave2/font_raster_miss_fallback_test.py [-v]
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
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))
import font_real_render_test as frr          # the tracked pin universe

FONTS = ROOT / ("build/glm2-fonts-latin-widen/run-001/font/data"
                "/local/font/latin")
STRING_TBL = ROOT / ("build/glm2-tbl-real-verify/run-001/tbl/"
                     "d2data__data__local__lng__eng__string.tbl")
ARTIFACT = ROOT / ("build/glm2-render-sweep-264/"
                   "render_sweep_264_results.json")

FONTS4 = ("font16", "font24", "font30", "font42")
PITCH, BG = 640, 0xAA
MISS_CODE = 0x100                            # U+0100: absent from stock
N_ROWS, N_EXACT, N_MISS = 264, 168, 96
FALLBACK_RECORD, FALLBACK_CODE = 31, 0x1F

# stdlib-only C harness: render one string, print "<fnv> <width> <cells>
# <misses>"; any font_raster error exits nonzero.
HARNESS = r"""
#include "d2r/font_raster.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long fnv1a64(const unsigned char *p, size_t n) {
    unsigned long long h = 0xCBF29CE484222325ULL;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001B3ULL;
    }
    return h;
}

static unsigned char *slurp(const char *path, long *sz) {
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (*sz <= 0) { fclose(f); return NULL; }
    buf = malloc((size_t)*sz);
    if (!buf || fread(buf, 1, (size_t)*sz, f) != (size_t)*sz) {
        fclose(f);
        free(buf);
        return NULL;
    }
    fclose(f);
    return buf;
}

int main(int argc, char **argv) {
    /* argv: tbl dc6 w h bg x y policy codes(hex,comma) */
    unsigned char *tbl, *dc6, *mem, *scratch;
    long tsz, dsz, bytes;
    d2r_surface s;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    d2r_font_raster_metrics mm;
    uint16_t *codes;
    size_t n = 0, cap = 16, need;
    char *tok, *end;
    unsigned w, h, bg;
    long x, y;
    if (argc != 10) return 2;
    tbl = slurp(argv[1], &tsz);
    if (!tbl || d2r_font_tbl_open(&font, tbl, (size_t)tsz)
        != D2R_FONT_TBL_OK)
        return 3;
    dc6 = slurp(argv[2], &dsz);
    if (!dc6 || d2r_dc6_parse(&sheet, dc6, (size_t)dsz) != D2R_DC6_OK)
        return 3;
    w = (unsigned)strtoul(argv[3], NULL, 10);
    h = (unsigned)strtoul(argv[4], NULL, 10);
    bg = (unsigned)strtoul(argv[5], NULL, 10);
    x = strtol(argv[6], NULL, 10);
    y = strtol(argv[7], NULL, 10);
    if (w == 0 || h == 0 || w > 65536 || h > 65536) return 2;
    bytes = (long)w * (long)h;
    mem = malloc((size_t)bytes);
    if (!mem) return 2;
    memset(mem, (int)bg, (size_t)bytes);
    s.w = w; s.h = h; s.pitch = w; s.indices = mem;

    codes = malloc(cap * sizeof *codes);
    if (!codes) return 2;
    for (tok = strtok(argv[9], ","); tok;
         tok = strtok(NULL, ",")) {
        if (n == cap) {
            uint16_t *bigger;
            cap *= 2;
            bigger = realloc(codes, cap * sizeof *codes);
            if (!bigger) return 2;
            codes = bigger;
        }
        codes[n] = (uint16_t)strtoul(tok, &end, 16);
        if (*end) return 2;
        n++;
    }
    d2r_font_raster_opts_init(&opts, NULL, 0);
    if (strcmp(argv[8], "fallback") == 0)
        opts.miss_policy = D2R_FONT_RASTER_MISS_FALLBACK;
    else if (strcmp(argv[8], "stop") == 0)
        opts.miss_policy = D2R_FONT_RASTER_MISS_STOP;
    else if (strcmp(argv[8], "skip") != 0)
        return 2;

    if (d2r_font_raster_measure(&font, &sheet, codes, n, &opts,
                                &mm) != D2R_FONT_RASTER_OK) return 4;
    need = mm.scratch_bytes;
    scratch = malloc(need ? need : 1);
    if (!scratch) return 2;
    opts.scratch = scratch;
    opts.scratch_len = need;
    if (d2r_font_raster_text(&s, (size_t)bytes, &font, &sheet, codes, n,
                             (int32_t)x, (int32_t)y, &opts,
                             &mm) != D2R_FONT_RASTER_OK) return 4;
    printf("%016llx %ld %ld %ld\n", fnv1a64(mem, (size_t)bytes),
           mm.width, mm.cells, mm.misses);
    free(scratch); free(codes); free(mem); free(tbl); free(dc6);
    return 0;
}
"""


def fnv1a64(data, h=0xCBF29CE484222325):
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def dc6_frames(path):
    """(flipped, w, h, rle) per frame — the proven scout reader."""
    data = Path(path).read_bytes()
    dirs, fpd = struct.unpack_from("<ii", data, 16)
    offs = struct.unpack_from("<%dI" % (dirs * fpd), data, 24)
    out = []
    for p in offs:
        flipped, w, h = struct.unpack_from("<III", data, p)
        length, = struct.unpack_from("<I", data, p + 28)
        out.append((flipped, w, h, data[p + 32:p + 32 + length]))
    return out


def font_cell_height(font):
    """The fixed cell height: the first non-empty DC6 frame's height."""
    return next(f[2] for f in dc6_frames(FONTS / (font + ".DC6")) if f[2])


def universe_rows():
    """The 264 pinned renders, rebuilt from tracked logic (data-only)."""
    sel = frr.select_strings(STRING_TBL.read_bytes())
    probes = frr.probes_for(sel)
    assert len(probes) == 30 and sorted(sel) == list(range(1, 13))
    rows = []
    for font in FONTS4:
        for k, code in enumerate(probes):
            rows.append({"id": "%s-probe%02d" % (font, k), "font": font,
                         "kind": "probe", "key": k, "codes": [code]})
        for L in sorted(sel):
            val = sel[L][1]
            k = len(val) // 2
            missy = list(val[:k]) + [MISS_CODE] + list(val[k + 1:])
            rows.append({"id": "%s-L%02d-asis" % (font, L), "font": font,
                         "kind": "asis", "key": L, "codes": list(val)})
            rows.append({"id": "%s-L%02d-skip" % (font, L), "font": font,
                         "kind": "skip", "key": L, "codes": missy})
            rows.append({"id": "%s-L%02d-stop" % (font, L), "font": font,
                         "kind": "stop", "key": L, "codes": list(missy)})
    assert len(rows) == N_ROWS
    return rows


class MissFallbackOracle(unittest.TestCase):
    """Every sweep row re-rendered through the C MISS_FALLBACK path."""

    @classmethod
    def setUpClass(cls):
        cls.harnesses = {}
        cls.missing = [str(p) for p in (ARTIFACT, STRING_TBL)
                       if not p.is_file()]
        if not cls.missing and not (FONTS / "font16.DC6").is_file():
            cls.missing.append("real font staging")
        if cls.missing:
            return
        cls.doc = json.loads(ARTIFACT.read_text())
        cls.rows = universe_rows()
        cls.harnesses = {}

    def _harness(self, cc):
        """Compile (once per run, per compiler) into a unique dir."""
        if cc in self.harnesses:
            return self.harnesses[cc]
        out = Path(tempfile.mkdtemp(prefix="frmiss-%s-" % cc,
                                    dir=str(ROOT / "build")))
        exe = out / ("harness_%s" % cc)
        src = out / "harness.c"
        src.write_text(HARNESS)
        r = subprocess.run(
            [cc, "-std=c11", "-O0", "-Wall", "-Wextra", "-Werror",
             "-Iruntime/include", "-o", str(exe), str(src),
             "runtime/src/font_raster.c", "runtime/src/font_tbl.c",
             "runtime/src/dc6.c", "runtime/src/raster.c"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=120)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.harnesses[cc] = exe
        return exe
    def _render(self, cc, font, codes, policy, w, h):
        """(fnv hex, width, cells, misses) via the C harness."""
        cmd = [str(self._harness(cc)),
               str(FONTS / (font + ".tbl")), str(FONTS / (font + ".DC6")),
               str(w), str(h), str(BG), "0", "0", policy,
               ",".join("%x" % c for c in codes)]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0,
                         "%s: %s" % (font, r.stderr))
        fnv, width, cells, misses = r.stdout.split()
        return fnv, int(width), int(cells), int(misses)

    @classmethod
    def tearDownClass(cls):
        for exe in cls.harnesses.values():
            exe.unlink(missing_ok=True)
            exe.with_name("harness.c").unlink(missing_ok=True)
            try:
                exe.parent.rmdir()
            except OSError:
                pass

    def test_universe_matches_the_sweep_artifact(self):
        """Denominator proof: rebuilt rows == artifact rows, 1:1."""
        if self.missing:
            self.skipTest("no staging (%s absent)" % self.missing[0])
        art = self.doc["rows"]
        self.assertEqual(len(art), N_ROWS)
        self.assertEqual([r["id"] for r in art],
                         [r["id"] for r in self.rows],
                         "artifact rows != the 264 pinned renders")
        for art_row, my_row in zip(art, self.rows):
            self.assertEqual(art_row["codes"], my_row["codes"],
                             "code drift: %s" % my_row["id"])
        self.assertEqual(self.doc["summary"]["verdicts"],
                         {"EXACT": N_EXACT, "DIFFERS": N_MISS})
        self.assertEqual(self.doc["meta"]["miss_fallback"]["record"],
                         FALLBACK_RECORD)
        self.assertEqual(self.doc["meta"]["miss_fallback"]["code"], "0x1F")

    def test_skip_stop_invariant_in_artifact(self):
        """dst(skip) == dst(stop) per (font, L): no miss policy at all."""
        if self.missing:
            self.skipTest("no staging (%s absent)" % self.missing[0])
        by_id = {r["id"]: r for r in self.doc["rows"]}
        for font in FONTS4:
            for L in range(1, 13):
                skip = by_id["%s-L%02d-skip" % (font, L)]
                stop = by_id["%s-L%02d-stop" % (font, L)]
                self.assertEqual(skip["fallback_fnv"], stop["fallback_fnv"],
                                 "%s L%d: skip/stop dst diverge" % (font, L))
                self.assertEqual(skip["seeds"]["seed0"]["dst_fnv"],
                                 stop["seeds"]["seed0"]["dst_fnv"])
                self.assertEqual(skip["badpx_vs_fallback"], 0)
                self.assertEqual(stop["badpx_vs_fallback"], 0)

    def test_all_96_miss_rows_byte_equal_fallback_compose(self):
        """MISS_FALLBACK renders == the game's fallback compose (FNV)."""
        if self.missing:
            self.skipTest("no staging (%s absent)" % self.missing[0])
        heights = {f: font_cell_height(f) + 2 for f in FONTS4}
        by_id = {r["id"]: r for r in self.doc["rows"]}
        checked = 0
        for cc in ("gcc", "clang"):
            for row in self.rows:
                if row["kind"] not in ("skip", "stop"):
                    continue
                art = by_id[row["id"]]
                fnv, width, cells, misses = self._render(
                    cc, row["font"], row["codes"], "fallback",
                    PITCH, heights[row["font"]])
                self.assertEqual(fnv, art["fallback_fnv"],
                                 "dst != fallback compose: %s (%s)"
                                 % (row["id"], cc))
                self.assertEqual(fnv, art["seeds"]["seed0"]["dst_fnv"],
                                 "dst != game dst: %s (%s)" % (row["id"], cc))
                self.assertEqual(misses, 1, row["id"])
                self.assertGreaterEqual(cells, 1, row["id"])
                checked += 1
        self.assertEqual(checked, 2 * N_MISS)  # x2 compilers
        self.assertGreaterEqual(checked // 2, 16)  # evidence bar: >=16 rows

    def test_all_168_plain_rows_byte_equal_under_default_policy(self):
        """Miss-free rows unchanged: default-policy FNV == game dst FNV."""
        if self.missing:
            self.skipTest("no staging (%s absent)" % self.missing[0])
        heights = {f: font_cell_height(f) + 2 for f in FONTS4}
        by_id = {r["id"]: r for r in self.doc["rows"]}
        checked = 0
        for cc in ("gcc", "clang"):
            for row in self.rows:
                if row["kind"] in ("skip", "stop"):
                    continue
                art = by_id[row["id"]]
                self.assertEqual(art["verdict"], "EXACT", row["id"])
                fnv, _w, _c, misses = self._render(
                    cc, row["font"], row["codes"], "skip",
                    PITCH, heights[row["font"]])
                self.assertEqual(misses, 0, row["id"])
                self.assertEqual(fnv, art["seeds"]["seed0"]["dst_fnv"],
                                 "plain path drift: %s (%s)"
                                 % (row["id"], cc))
                checked += 1
        self.assertEqual(checked, 2 * N_EXACT)  # x2 compilers

    def test_fallback_advance_equals_record_31_width_byte(self):
        """Per-font: fallback advance == record 31's width byte @+3."""
        if self.missing:
            self.skipTest("no staging (%s absent)" % self.missing[0])
        heights = {f: font_cell_height(f) + 2 for f in FONTS4}
        for font in FONTS4:
            tbl = (FONTS / (font + ".tbl")).read_bytes()
            adv31 = tbl[0xC + FALLBACK_RECORD * 14 + 3]
            fnv, width, _c, misses = self._render(
                "gcc", font, [MISS_CODE], "fallback",
                PITCH, heights[font])
            self.assertEqual(width, adv31, font)
            self.assertEqual(misses, 1, font)
            one = "%016x" % fnv1a64(bytes([BG]) * (PITCH * heights[font]))
            self.assertNotEqual(fnv, one, font + ": nothing drawn")


if __name__ == "__main__":
    unittest.main(verbosity=2)
