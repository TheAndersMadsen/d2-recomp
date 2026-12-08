# status — glm2-pl2-ds1-variants (wave 44)

Lane: root-cause + fix the two unresolved failure classes of
`glm2-asset-sweep-full` in the owned decoders (2026-10-08).

## State: DONE

- PL2 classic variant: root-caused (12 vs 13 text colors; shifts at
  0x6B624; size-gated) and implemented in `runtime/src/d2pal.c` with a
  bounds-checked `d2r_pl2_lut`. Sweep class 16/17 -> **17/17 OK**.
- DS1 v12/v18: both were engine-tolerated shipped tails, NOT damage.
  v12 tag groups are 4 dwords (5th "unknown" is v13+); trees.ds1
  declares 20 groups but ships 13 + 1 dword (OpenD2 documents this exact
  file); xtransition.ds1 (v18, sub=0) ends without the NPC-count dword.
  Implemented in `runtime/src/ds1.c` with per-dword zero-fill tolerance
  and npc-count default 0; path records stay strict. Sweep class
  2,351/2,353 -> **2,353/2,353 OK**.
- Regression: all .ds1 (2,350 sweep + 99 census extract instances) and
  all .pl2 (17) re-decoded via the census harness — 0 FAIL.
- Tests: ds1_test.c v12 fixture updated (4-dword groups), new v13,
  trees-shape short-tail, and xtransition-shape fixtures + truncation
  sweeps; d2pal_test.c new classic fixture (hand-derived expectations) +
  real-file regression (SKIP-with-message when absent). gcc AND clang
  `-Wall -Wextra -Werror` clean; ASan/UBSan clean.
- Analysis + evidence: docs/fleet/PAL_DS1_VARIANTS.md.

## Evidence pointers

- build/glm2-asset-sweep/files/... (the three files, read-only)
- reference/OpenD2/Engine/DS1.cpp:445-510 (group tail + npc tolerance,
  names trees.ds1), reference/Diablerie .../DS1.cs:140-164 (v13 gate)
- build/glm2-pl2-ds1/ (this lane's scratch: harness + test binaries)

## Not done / next

- Header proposals (see outbox): d2pal.h text-color count + classic size
  constant; ds1.h v12/v13 group-stride note. Untouched unobservable
  gates: DS1 NPC section `> 14` vs OpenD2 `>= 14`; object flags `> 5`.
- DT1 v4.1 classic support remains open (other lane/proposal).
