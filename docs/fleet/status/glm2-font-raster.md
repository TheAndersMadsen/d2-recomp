# glm2-font-raster — lane status (wave 44)

Owner: glm2-font-raster (flash, delegated). Text-blitting composition
lane; `font_tbl.c` / `dc6.c` / `raster.c` / `tbl.c` / `palette.c` and all
other production sources read-only; no git writes, no boot, no Blizzard
bytes in tracked files (authored fixtures only).

## Delivered

`runtime/src/font_raster.c` + `runtime/include/d2r/font_raster.h` — the
text raster: string -> d2r_font_tbl glyph records -> d2r_dc6 frames ->
d2r_raster_blit onto a palette-indexed d2r_surface. Kerning-free pen
model (top-aligned whole-frame draws, record width = advance), MISS_SKIP
/ MISS_STOP unknown-glyph fallback (record miss, present==0, frame out of
range), DC6 transparency on by default (index 0, tested before any remap),
optional 256-entry palette remap with a shift_remap helper for the
classic D2 palette-shift coloring, measure() mirroring the render
resolution exactly (advance sum, max frame height, scratch bound).
Per-glyph decode canvas is caller-provided (opts.scratch) — the module
itself allocates nothing. House error enums, no globals, reentrant,
deterministic; truncated/garbled inputs degrade to error codes or
misses, never UB.

`tests/glm_wave2/font_raster_test.c` — 1305 checks, fixtures built
in-test by bit-exact font-.tbl and DC6 encoders. Hand-derived exact
render bytes ("AB" at (2,1) on a 10x6/pitch-12 surface), every-edge
clipping, transparency preservation (plus punch-through when disabled
and the opaque->transparent_index remap contract), shift + custom
remaps, measure-vs-render agreement across 9 strings (including pixel
extent scans), empty string, ascii wrapper, unknown-glyph fallback
(SKIP/STOP), record/frame dim mismatch (frame is the truth; ERR_SCRATCH
when the canvas is short), surface validation (pitch<w, short
surface_bytes), NULL args, errstr stability, determinism (double render
+ idempotence), and fuzz-lite: per-byte truncation and garble of BOTH
fixtures with defined outcomes only.

`docs/fleet/FONT_RASTER.md` — API, composition diagram, test matrix,
remains (<=70 lines).

## Verification (2026-10-08, build/glm2-font-raster/run-*)

GCC 16.1.1 + Clang 22.1.8 (aarch64), `-std=c11 -O0 -g -Wall -Wextra
-Werror -Iruntime/include`, link set = font_raster.c + font_tbl.c +
dc6.c + raster.c:

```text
runtime font_raster: PASS (1305 checks)          [both compilers]
run-final + sanitizer reruns: identical PASS line
```

Also green: both compilers at `-O1` ASan+UBSan with `detect_leaks=1`
(`run-san`). Aggregates at close: `make poc` exit 0, `make test` exit 0,
`make runtime` exit 0 (all modules PASS — this lane's test lives in
tests/glm_wave2/ per the wave-44 lane-test convention, so it compiles
directly with the full link set instead of the per-module runtime rule),
`python3 tools/repo_guard.py tree` -> clean (0 violations).

## Findings

- The composed path needed no changes to any neighbor: font_tbl's
  decoupling contract (record never opens the sheet) + dc6's
  pointer-table decode + raster's clip/transparency/remap semantics
  compose as documented. One raster contract worth restating for text
  callers: transparency is tested on the ORIGINAL source index, so a
  remap can neither punch holes in a glyph nor hide a background; and
  final-row padding need not be present in surface_bytes.
- Record width (advance) and frame dims are independent data; real
  shipped tables happen to agree, but the module deliberately trusts the
  frame for pixels and the record for advance, so half-written sheets
  render deterministically.

## Status

done — tested text-blitting layer over the landed font_tbl/dc6/raster
stack. Authored-fixture evidence only; on-menu text needs the user32
text adapter (proposals) and real TBL/DC6 goldens (asset-sweep
successor).
