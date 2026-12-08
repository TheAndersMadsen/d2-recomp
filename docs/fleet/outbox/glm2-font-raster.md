# glm2-font-raster — outbox (wave 44)

## FILES

- `runtime/src/font_raster.c` — new; text raster composing font_tbl
  glyph records + dc6 frames + raster blit onto palette-indexed
  surfaces. Kerning-free pen, top-aligned whole-frame draws (frame =
  pixel truth, record width = advance), MISS_SKIP/STOP fallback,
  DC6 transparency (tested before remap), optional 256-entry remap +
  shift_remap helper, measure() mirroring render exactly, caller-owned
  scratch (module allocates nothing), house error enums, no globals.
- `runtime/include/d2r/font_raster.h` — new; API + rendering contract
  documentation.
- `tests/glm_wave2/font_raster_test.c` — new; 1305 authored-fixture
  checks: exact hand-derived render bytes, every-edge clipping,
  transparency + remap contracts, measure/render agreement, empty
  string, ascii wrapper, unknown-glyph fallback, dim mismatch,
  ERR_SCRATCH/ERR_BOUNDS paths, NULL args, determinism, per-byte
  truncation + garble fuzz-lite of both fixtures.
- `docs/fleet/FONT_RASTER.md` — new; API, composition diagram, test
  matrix, remains (70 lines).
- `docs/fleet/status/glm2-font-raster.md` — new; lane status.
- `docs/fleet/outbox/glm2-font-raster.md` — this file.

Read-only inputs, unchanged: font_tbl.c/.h, dc6.c/.h, raster.c/.h,
tbl.c/.h, palette.c, Makefile.

## VERIFY

`build/glm2-font-raster/run-final`, GCC 16.1.1 + Clang 22.1.8 (aarch64);
`-std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include`, link =
test + `runtime/src/font_raster.c` + `runtime/src/font_tbl.c` +
`runtime/src/dc6.c` + `runtime/src/raster.c`:

```text
gcc compile exit 0 / clang compile exit 0
runtime font_raster: PASS (1305 checks)   [identical both compilers]
```

Sanitizers (`build/glm2-font-raster/run-san`, both compilers, `-O1
-fsanitize=address,undefined -fno-sanitize-recover=all`,
`ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1`): PASS
(1305 checks) each.

Aggregates at close: `make poc` exit 0; `make test` exit 0 (24 tests
OK); `make runtime` exit 0 (all modules PASS, incl. siblings raster
25600-case, tbl 612-check, font_tbl); `python3 tools/repo_guard.py
tree` -> `repo_guard: clean — no Blizzard binaries/assets tracked
(0 violations)`.

Note: the generic `make runtime` rule builds only `runtime/src/*_test.c`
per module (`X.c` + address_space.c + DEPS_X), so this lane's test lives
at `tests/glm_wave2/font_raster_test.c` and is compiled directly with
the full four-module link set — same convention as the other wave-44
lane tests (save-variant-matrix, ordinal-bindings, ...). `make runtime`
is therefore unaffected by this lane and green.

## STATUS

done — deterministic, tested text-blitting layer over the landed
font_tbl/dc6/raster stack; all owned files delivered; no production
file touched.

## PROPOSALS

1. Makefile (root-owned): if this test should ever move into the
   `make runtime` aggregate as `runtime/src/font_raster_test.c`, add
   `DEPS_font_raster := runtime/src/font_tbl.c runtime/src/dc6.c
   runtime/src/raster.c` beside DEPS_unitcomp. Not required for the
   lane as landed (tests/glm_wave2 direct-build convention).
2. Makefile (root-owned, optional): a `test-glm-wave2` aggregate that
   compiles+runs the tests/glm_wave2 C lane tests with their documented
   per-lane link sets would let `make runtime`-style gates see them
   without changing the generic rule.
3. user32 text adapter lane (future): route TextOutA/
   GetTextExtentPoint32-family guest calls through
   d2r_tbl_lookup (string) -> d2r_font_raster_measure (extent) ->
   d2r_font_raster_text_ascii (draw) onto the game surface — the three
   pieces now exist and are tested end-to-end at the unit level.

## NEXT

Real-asset goldens: extract `data\local\font\latin\font16.TBL` + its
paired DC6 from d2data.mpq (mpq.py, gitignored build/ only), render
sample strings through the composed path, and diff against an
independent Python decoder — the asset-sweep successor's first pixel
task.
