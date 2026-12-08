# outbox — glm2-shade-blit-promotion (wave 44, bench #25)

FILES:
- runtime/include/d2r/pl2_shade.h — new; d2r_shade_blit_normal
  (total LUT), d2r_shade_blit_transparent (src==0 keeps dst),
  d2r_blend_blit_total / d2r_blend_blit_skip0 (table[src*256+dst]),
  d2r_shade_palette fold; -D2R_PL2_SHADE_ERR_ARG/-ERR_RANGE contracts,
  in-place dst==src documented.
- runtime/src/pl2_shade.c — new; exact promotion of the landed
  glm2-pl2-shade-blit loops + arg guards; self-contained (no sibling
  .c symbols), no allocation, deterministic.
- runtime/src/pl2_shade_test.c — new; registered in the runtime suite
  via the generic rule. Authored parity tier 127,487 checks (landed
  fixtures + closed-form oracles + landed FNV pins, exhaustive
  per-pixel, commutation, identity L31, in-place, arg guards,
  determinism); opt-in REAL tier (honest SKIP) 25,028,608 probes over
  8 real light levels, every landed real pin, 11 PPMs.
- Makefile — one owned registration line: DEPS_pl2_shade :=
  palette.c d2pal.c dt1.c tile_blit.c ds1.c map_compose.c (module +
  address_space auto). No other Makefile change.
- docs/fleet/PL2_SHADE_PROMOTION.md — new (70 lines).
- docs/fleet/status/glm2-pl2-shade-promotion.md — new; lane status.
- docs/fleet/outbox/glm2-pl2-shade-promotion.md — this file.

Read-only inputs, unchanged: tests/glm_wave2/pl2_shade_blit_test.c
and every other landed lane's files; map_compose/ds1/dt1/tile_blit/
raster/palette/d2pal sources; the landed lane's sandbox (my copies are
fresh reflink clones under build/glm2-shade-blit-promotion/sandbox/).

VERIFY (repo root; real output pasted in the lane report):
- ./build/glm2-shade-blit-promotion/pst_gcc and pst_clang (authored
  tier): `pl2_shade: PASS (127487 checks)` — identical both compilers,
  all landed authored pins enforced (a7cf1189 town, fce32dc5/b2840d7e/
  d6449ca1 L00/L15/L31 rgb, aeb09ec0 transparent, c54a8a33 blend50).
- pst_{gcc,clang} REAL <outdir> <sandbox files>: `pl2_shade smoke:
  OK`; 25,028,608 probes; every landed real pin reproduced through
  the module (a700482d town; 734fe184/3a04e605/a004c1fa L00;
  c0dd9394/93efd34d L03; c590ce74/9225e0f5 L07; 0f2b379a/0d50f749/
  a1c1199e L12; dc1e1804/6f853111 L19; 48e0bd79/e7db3b85 L26;
  3fb49f93/50fb00ed L30; db0743e9/fd31c706 L31; c41a5a54 transparent
  L12; da91b788/af3b3b70/e2826729 blends); x2-stable in-process.
- cmp run-clang/*.ppm run-gcc/*.ppm: 11/11 identical; cmp vs the
  landed lane's build/glm2-pl2-shade-blit/run-003: 11/11 identical.
- ASan+UBSan (both compilers, detect_leaks=1): authored PASS 127487,
  REAL OK; sanitizer PPMs identical to the plain runs.
- make runtime-module-pl2_shade → PASS; make poc test runtime →
  exit 0 (33 PASS rows, 0 FAIL; pl2_shade is the +1 vs the landed
  lane's 32-row close).
- python3 tools/repo_guard.py tree → clean (0 violations).

KEY FACTS:
- Parity is artifact-level: the runtime module's REAL frames are
  byte-identical to the landed lane's own sealed evidence (11/11
  PPMs), not merely pin-equal.
- In-place (dst==src) semantics proven: shade blits match the
  two-buffer form; blend in-place is a self-blend — the identity map
  under the diagonal-identity tables (fixture by construction; real
  file asserted in the smoke), a property a2-blend-unit can rely on.
- n > LONG_MAX is rejected WITHOUT dereferencing (the guard precedes
  the walk; test-verified — an earlier draft's off-by-one segfaulted
  both compilers and was fixed before landing).

NOTES:
- Honesty boundary unchanged from the landed lane: our blits are
  byte-exact implementations of the real PL2 tables over real
  composed town bytes; pixel-truth vs the original renderer's
  lighting is NOT claimed.
- The landed test (tests/glm_wave2/pl2_shade_blit_test.c) and the
  postcard/video lanes' test-local copies are untouched and remain
  the independent originals this module was cross-checked against.

PROPOSALS (files I do not own):
1. postcard/video lane owners (their files): switch their test-local
   static shade loops to d2r_shade_blit_* in a successor lane —
   removes the last duplicates of the promoted contracts.
2. map_compose successor (owner's call): report distinct nonzero
   pixels in compose stats (pl2-shade-blit PROPOSAL 3, still open) —
   transparent/blend callers need that count and recount today.
3. Successor lane: region/clipping forms of the blits (tile_blit's
   rect pattern) for partial-frame light updates.

NEXT: a2-blend-unit (bench #22) is unblocked — the blend tables are
in a landed harness; wire the unit composite's screen layers through
d2r_blend_blit_*.
