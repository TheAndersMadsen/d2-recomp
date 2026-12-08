# glm2-text-over-map — status (wave 44)

DONE. The text vertical and the map vertical are composited: REAL TBL
strings rendered through tbl → font_tbl → dc6 → font_raster (and the
guest DrawTextA body) DRAWN ONTO the real composed act-1 town render,
with per-pixel verification at known pen positions and FNV pins.

- Test: tests/glm_wave2/text_over_map_test.c (direct-build lane test;
  authored tier 44 checks always runs; REAL tier 8,780 checks, SKIPs
  honestly without staging).
- Evidence: build/glm2-text-over-map/run-001/ (gcc + clang + ASan
  trees; 18 PPMs incl. town_text_act1.ppm showcase; logs identical
  across compilers and reruns; reflink sandbox under sandbox/).
- Doc: docs/fleet/TEXT_OVER_MAP.md (pipeline, contracts, pin table,
  honesty, reproduction).
- Gates at close: make poc 0, make test 0, make runtime 0 (54 PASS /
  0 FAIL), repo_guard tree clean. No shared file touched.
