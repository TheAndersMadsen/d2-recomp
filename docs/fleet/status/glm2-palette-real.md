# status — glm2-palette-real (wave 44)

Lane: real-asset verification tier for the palette stack
(runtime/src/d2pal.c + runtime/src/palette.c). Evidence-only; decoders
read-only; no boot; no git writes.

DONE:

- C harness (embedded in tests/glm_wave2/palette_real_test.py, gcc+clang
  `-std=c11 -O2 -Wall -Wextra -Werror`, unique run dirs under
  build/glm2-palette-real/run-*) drives the shipped decoders over all 36
  real palettes from build/glm2-asset-sweep/files (19 DAT + 17 PL2,
  READ-ONLY): 36/36 loaded, both compilers agreeing.
- Structural invariants per real file: exact size classes (DAT 768;
  PL2 443,175 x16 / 442,916 classic x1), palette-count/table walk via
  the bounds-checked API (1202 LoD / 1201 classic tables, all clean),
  no all-zero palettes, sane ends, distinct-color floors.
- DAT-vs-PL2 cross-check documented, not forced: different structures
  (B,G,R triples vs R,G,B,00 base); decoded RGB is color-identical in
  17/17 families — byte-order conventions mutually corroborated.
- Roundtrip determinism: d2r_palette_apply over an authored 65,536-index
  pattern — one FNV per palette across 2 reruns x 2 compilers (36/36).
- Negative: 767-B DAT / 442,915-B PL2 prefixes rejected cleanly
  (TRUNCATED, no borrowed pointers, NULL LUTs), memory + file loaders;
  harness ASan/UBSan-clean over real files (one use-after-free found
  and fixed in my own harness during development).
- Suite: 10 unittest cases; real tier SKIPs with a message when the
  extraction is absent (PALETTE_REAL_SWEEP_DIR override).
- Evidence: docs/fleet/PALETTE_REAL.md (70-line evidence tier) +
  per-run facts.json/crosscheck.json (hashes/counts only, build/).

Verify:

    python3 tests/glm_wave2/palette_real_test.py -v   # 10/10 OK
    make poc test runtime                             # exit 0, 27 PASS
    python3 tools/repo_guard.py tree                  # clean

NEXT: pixel-tier palette verification belongs to dt1-pixel-tier /
celview; d2pal.h still lacks an exposed classic-size constant / text
color count (owner proposal, see outbox).
