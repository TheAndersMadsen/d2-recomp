# status — glm2-font-raster-miss-fallback (wave 44, bench #52)

Lane: ROOT-ROUTED owner fix for font_raster miss semantics (owner lane
glm2-font-raster terminal; oracle = glm2-render-sweep-264).

Status: LANDED (pending root gate).

Deliverables:
- runtime/src/font_raster.c — additive MISS_FALLBACK policy (record 31
  by record order, its advance byte, continue; SKIP-like degrade when
  record 31 unresolvable); SKIP/STOP byte-identical.
- runtime/include/d2r/font_raster.h — additive enum value + record
  macro + contract doc (minimal header touch, disclosed in outbox).
- tests/glm_wave2/font_raster_test.c — additive §10 (324 checks;
  1305 -> 1629).
- tests/glm_wave2/font_raster_miss_fallback_test.py — 96-row oracle
  cross-check + 168-row plain-path regression, SKIP-not-fail.
- docs/fleet/FONT_RASTER_MISS_FALLBACK.md, this file, outbox.

Acceptance: 96/96 sweep fallback rows byte-equal (x2 compilers; bar was
>=16), dst(skip)==dst(stop) 48/48, 168/168 miss-free rows byte-equal
under the default policy, rerun stable x2, sanitizers clean, sibling
font_raster linkers all PASS unchanged.

Gates at close: make poc test exit 0; make runtime exit 0;
python3 tools/repo_guard.py tree -> clean.
