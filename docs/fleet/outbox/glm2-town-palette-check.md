# glm2-town-palette-check — outbox (wave 44)

## FILES

- `tests/glm_wave2/town_palette_check_test.c` — new; 1,753 checks:
  authored 2x2 town (map_compose_test fixture encoders) →
  d2r_map_compose → authored palette → d2r_palette_apply, FNV-pinned
  index+RGB (zero and 0x2A backgrounds); pure-LUT contract incl.
  index 0; apply path independence (row/chunk/rect, padded pitch,
  clamping); compose-then-apply == per-tile-apply-then-compose
  byte-exact over 16 draws; determinism. Opt-in REAL smoke over the
  build/glm2-asset-sweep staging (READ-ONLY): compose pinned to
  map-compose's a700482d, real ACT1 pal.dat + Pal.PL2 applied,
  viewable P6 PPMs + FNVs under build/glm2-town-palette/<run>/,
  honest SKIP when staging is absent.
- `docs/fleet/TOWN_PALETTE_CHECK.md` — new; pipeline diagram,
  contracts, pin table, real-smoke facts, honesty notes,
  reproduction commands.
- `docs/fleet/status/glm2-town-palette-check.md` — new; lane status.
- `docs/fleet/outbox/glm2-town-palette-check.md` — this file.

Read-only inputs, unchanged: map_compose.c/.h, ds1.c/.h, dt1.c/.h,
tile_blit.c/.h, raster.c/.h, palette.c, video_driver.h, d2pal.c/.h,
Makefile. Evidence tree: build/glm2-town-palette/ (gitignored).

## VERIFY

`build/glm2-town-palette/` run-001 (gcc 16.1.1) + run-002 (clang
22.1.8), aarch64; `-std=c11 -O0 -g -Wall -Wextra -Werror
-Iruntime/include`, link = test + map_compose.c + ds1.c + dt1.c +
tile_blit.c + raster.c + palette.c + d2pal.c:

```text
town_palette_check: PASS (1753 checks)      [identical both compilers]
smoke compose: 1616x968 at view (-672,-64): 1342110 px written,
  drawn=132 miss=9187 hidden=29
smoke index fnv1a=a700482d (matches map-compose pin a700482d)
smoke ppm run-00X/townE1_act1_pal.ppm: rgb fnv1a=db0743e9 file fnv1a=fd31c706
smoke pl2 base tier: .../ACT1/Pal.PL2 fnv1a=db0743e9
town_palette_check smoke: OK
```

run-001 == run-002 PPMs byte-identical (cmp). Sanitizers (run-san,
both compilers, `-O1 -fsanitize=address,undefined
-fno-sanitize-recover=all`, detect_leaks=1): PASS (1753 checks); REAL
smoke under sanitizers: OK.

Aggregates at close: `make poc` exit 0; `make test` exit 0; `make
runtime` exit 0 (30 PASS rows, 0 FAIL); `python3 tools/repo_guard.py
tree` → `repo_guard: clean — no Blizzard binaries/assets tracked
(0 violations)`.

Note: per the wave-44 lane-test convention the test lives at
tests/glm_wave2/town_palette_check_test.c and compiles directly with
the seven-module link set; `make runtime` builds only
runtime/src/*_test.c per module and is unaffected.

## STATUS

done — the first true town render evidence: real act-1 town bytes
composed to an indexed surface, real ACT1 palettes applied through the
landed palette stack, viewable PPM + FNV evidence under build/, all
pipeline contracts pinned in the tracked test. All owned files
delivered; no production file touched.

## PROPOSALS

1. Makefile (root-owned, optional): to join the `make runtime`
   aggregate this test would need a DEPS-style rule (it links seven
   production modules); as landed it follows the wave-44
   tests/glm_wave2 direct-build convention — no change required.
2. Video-driver owner (MAP_COMPOSE.md PROPOSALS 1 follow-up): the
   composed 1616x968 index surface + `d2r_palette_apply` output proven
   here is frame-ready; point `d2r_surface.indices` at the driver's
   8-bit buffer and feed the existing apply/upload chain.
3. d2pal/asset successor: the pal.dat ↔ PL2-base entry-for-entry
   agreement (ACT1) is pinned for one act only; sweeping all 17
   palette folders would confirm whether every .dat equals its PL2
   base (palette-real lane's staging already has the files).
4. Asset-sweep successor (MAP_COMPOSE.md PROPOSALS 4, unchanged):
   stage one town preset's full levels.txt DT1 closure so drawn/miss
   approaches 100% and the PPM shows the complete town.

## NEXT

View the PPM (build/glm2-town-palette/run-002/townE1_act1_pal.ppm) to
eyeball the town; then either the DT1-closure staging (PROPOSALS 4)
for a full-town frame, or hand the composed surface + applied RGB path
to the video-driver lane to put the real town on screen.
