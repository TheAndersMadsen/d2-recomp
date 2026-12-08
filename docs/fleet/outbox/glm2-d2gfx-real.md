# outbox — glm2-d2gfx-real (wave 44)

FILES:
- tests/glm_wave2/d2gfx_real_test.c (new: real-asset tier for the d2gfx_driver; authored + real palettes/DC6s through the 54-slot composition, 389 checks, 14 FNV pins, SKIP-with-message without staging)
- docs/fleet/D2GFX_REAL.md (new: method, input sha256 table, pin table, honesty notes, reproduce)
- docs/fleet/status/glm2-d2gfx-real.md (new)
- docs/fleet/outbox/glm2-d2gfx-real.md (this file)

VERIFY:
- gcc + clang, both `-Wall -Wextra -Werror` clean, identical output:
  `d2gfx_real_test: 389/389 checks passed` (rc=0); ASan/UBSan clean.
- SKIP path: `SKIP(d2gfx-real): no sweep staging at … — real tiers skipped`
  `d2gfx_real_test: 106/106 checks passed (SKIP: real tiers — no sweep staging)` rc=0.
- make runtime rc=0; 29/29 `PASS runtime/*` incl. `d2gfx_driver_test: 365/365`.
- python3 tools/repo_guard.py tree -> clean (0 violations).

STATUS: done. Real tier active: ACT1/Menu0 pal.dat + ACT1 Pal.PL2
(base ≡ pal.dat, real cross-format identity) via d2pal; PL2 blend25/50
through slot 29 + DrawBox/DrawBoxAlpha; 3 real item DC6s (17 frames each,
all re-decode; frame FNVs == dc6_test idxhash) composed with the real
ACT1 palette; present output pixel-exact vs direct d2r_palette_apply;
transparency census exact; dirty-rect batch (weld+flush) equals full
apply; determinism byte-exact; reruns/compilers pin-stable.

PROPOSALS:
1. Brief/roster mismatch: the roster lists `tests/glm_wave2/d2gfx_real_test.py`
   while the brief says `.c`; I shipped the brief's C test. It is NOT in the
   `runtime/src/*_test.c` wildcard (tests/glm_wave2 has no Makefile rule), so
   "auto-builds via the runtime wildcard" cannot apply from that path. If
   auto-build is wanted: add `DEPS_d2gfx_real := runtime/src/d2gfx_driver.c
   runtime/src/palette.c runtime/src/raster.c runtime/src/dc6.c
   runtime/src/d2pal.c` to the Makefile and move the test to
   `runtime/src/d2gfx_real_test.c` (dispatch/cpu/pe_image need the
   d2gfx_driver_test.c include-style or explicit LDLIBS) — orchestrator call.
2. Successor lane: render-lane pixel comparison vs the original renderer
   (this tier's pins are the regression fence for it).

NEXT: nothing blocking; rerun pins if the sweep staging is ever re-extracted
(sha256 table in D2GFX_REAL.md detects drift), extend to lifted-D2CMP cel
composition when that lane lands.
