# outbox — glm2-pl2-ds1-variants (wave 44)

FILES:
- runtime/src/d2pal.c (classic PL2 variant: size-gated 12/13 text-color
  map; bounds-checked d2r_pl2_lut)
- runtime/src/ds1.c (v12 4-dword tag groups, v13+ 5-dword; per-dword
  zero-fill on short group tails; NPC-count dword defaults to 0 at EOF)
- runtime/src/d2pal_test.c (classic fixture + real-file regression,
  SKIP-when-absent; floor probe moved to 442,915)
- runtime/src/ds1_test.c (v12 fixture to 4-dword; new v13, trees-shape,
  xtransition-shape fixtures + truncation sweeps)
- docs/fleet/PAL_DS1_VARIANTS.md (analysis, evidence, before/after)
- docs/fleet/status/glm2-pl2-ds1-variants.md (lane status)
- docs/fleet/outbox/glm2-pl2-ds1-variants.md (this file)

VERIFY (repo root; real output in the final report):
- make poc test runtime -> exit 0; "PASS runtime/d2pal", "PASS runtime/ds1"
  among 27 runtime PASS lines; both suites gcc+clang -Wall -Wextra
  -Werror clean; ASan/UBSan clean on both.
- Census harness on the three files: loading\Pal.PL2 OK (442,916 B);
  trees.ds1 OK (v12 37x9); xtransition.ds1 OK (v18 12x20).
- Full-corpus re-decode after the change: ds1 2,350+99 instances and
  pl2 17 -> 0 FAIL. python3 tools/repo_guard.py tree -> clean.

NOTES:
- All three sweep failures were decoder-side, none is damaged source:
  trees.ds1's short tail is documented verbatim in OpenD2 DS1.cpp
  ("There can be less groups than expected, such as in
  data\global\tiles\act1\outdoors\trees.ds1").
- Tolerance is scoped: only group dwords and the npc-count dword
  zero-fill at EOF; path records, counts, header and stream reads keep
  the strict error contract, so existing truncation/fuzz sweeps stay
  green unchanged.

PROPOSALS (files I do not own):
1. runtime/include/d2r/d2pal.h: document the classic variant (442,916 B,
   12 text colors, shifts at 0x6B624) and optionally expose the text
   color count or a D2R_PL2_CLASSIC_SIZE constant.
2. runtime/include/d2r/ds1.h: correct the group layout note — "per group
   5x i32" -> "v12: 4x i32 (x,y,w,h); v13+: +unknown"; and note the
   engine tolerance (short group tails, absent npc-count dword).

NEXT: DT1 v4.1 classic tilesets (last open decoder gap: 6/6 fail with
garbage header counts); pixel-verified spot checks on the newly-decoded
files (celview) would close the loop on rendering.
