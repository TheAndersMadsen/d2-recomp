# glm2-sprite-over-map — outbox (wave 44)

## FILES

- `tests/glm_wave2/sprite_over_map_test.c` — new; composites REAL DC6
  unit sprite frames over the REAL composed town (townE1.ds1 + 4 TOWN
  DT1s + ACT1 pal.dat/PL2 + 3 real MP-token monster component DC6s,
  all under build/glm2-sprite-over-map/sandbox/ via cp --reflink=always
  from the sweep staging). Authored tier 21,555 checks (DC6 fixture
  encoder, bottom-left placement rule, clip, transparency, exact
  composite bytes, RGB LUT, authored-PL2 blend50 with fixture-buffer
  oracle, determinism, hostile args); REAL tier with 11 asserted FNV
  pins, 70 in-memory probe locations + whole-file PPM read-back.
- `docs/fleet/SPRITE_OVER_MAP.md` — new; pipeline, placement rule,
  honest mode labels, pin table, evidence map, reproduction.
- `docs/fleet/status/glm2-sprite-over-map.md` — new; lane status.
- `docs/fleet/outbox/glm2-sprite-over-map.md` — this file.

Read-only inputs, unchanged: map_compose.c/.h, ds1.c, dt1.c,
tile_blit.c, raster.c, palette.c, d2pal.c, dc6.c, video_driver.h,
Makefile. Evidence tree: build/glm2-sprite-over-map/ (gitignored;
sandbox + run-001 + rerun + run-san).

## VERIFY

Direct builds (gcc 16.1.1 + clang 22.1.8, aarch64), `-std=c11 -O0 -g
-Wall -Wextra -Werror -Iruntime/include`, link = test + map_compose.c
+ ds1.c + dt1.c + tile_blit.c + raster.c + palette.c + d2pal.c + dc6.c:

```text
$ ./sprite_over_map_test_gcc            # == clang output
sprite_over_map: authored DC6 over composed town (exact bytes, clip,
  transparency, RGB LUT)
sprite_over_map: authored blend50 vs 50% mix delta per px in [-78, 82]
  (characterization)
sprite_over_map: authored PL2 blend50 indexed composite (fixture-buffer
  oracle)
sprite_over_map: deterministic double run + hostile args
sprite_over_map: PASS (21555 checks)

$ sprite_over_map_test_gcc REAL run-001 townE1.ds1 ACT1_pal.dat \
    ACT1_Pal.PL2 {floor,fence,objects,trees}.dt1 mp/{MPLA,MPRA,MPTR}...
smoke ds1 townE1.ds1: 57691 B, v18 57x41 walls=2 floors=1
  dt1 floor/fence/objects/trees.dt1: 144+31+91+117 = 383 tiles
smoke compose: 1616x968 at view (-672,-64): 1342110 px written,
  drawn=132 miss=9187 hidden=29
smoke map index fnv1a=a700482d (pin a700482d)          [cross-lane]
  decode LA: 54x120 off (12,-18) fnv1a=620c57d4
  decode RA: 75x99 off (-85,-56) fnv1a=751e805d
  decode TR: 49x168 off (-17,3) fnv1a=e5d297ff
smoke unit canvas: 151x227, 4672 opaque px, fnv1a=0ffbc399
smoke blend50: 4672 px, mean |delta vs 50% RGB mix| = 2.27 channel
  units (characterization, not a claim)
smoke probes: 70 locations checked
smoke ppm town_mp_normal.ppm: rgb fnv1a=f8ec7a71 file fnv1a=613393f6
  (read-back 1564288/1564288 px exact)
smoke ppm crops: normal fnv1a=1a22e55b blend50 fnv1a=fef2c62f (both
  read back)
sprite_over_map smoke: OK
```

Rerun-twice stability: second gcc run — all 3 PPMs byte-identical
(`cmp`, zero output). Sanitizers (clang, -O1 -fsanitize=address,
undefined, detect_leaks=1): authored PASS + REAL OK. Visual: the
greater-mummy composite stands on the real town in
run-001/crop_normal.png; blend50 ghosted in crop_blend50.png.

Aggregates at close: `make poc` exit 0; `make test` exit 0 (24 tests
OK); `make runtime` exit 0 (98 PASS / 0 FAIL); `python3
tools/repo_guard.py tree` → clean (0 violations).

## STATUS

done — the first real unit-over-map composite: real DS1+DT1 town
through the palette path (pinned to map-compose's a700482d), real
monster DC6 frames decoded, stacked at their real offsets, blitted
(normal 256-color blit, skip 0 — labeled as such) and PL2-blend50'd
(indexed LUT, LUT-exactness claimed, 50%-mix equality explicitly NOT
claimed), per-pixel PPM read-back over 70 probe locations, 11 real
FNV pins + 4 authored pins, rerun-stable, gcc==clang, sanitizers
clean. All owned files delivered; no production file touched.

## PROPOSALS

1. unitcomp/successor lane: a full COF-priority composite needs the
   MP COF + HD/LG/LH/RH/SH layers staged (DCC side) — then the same
   harness can swap the 3-layer documented-order canvas for the real
   priority-table unit without changing any pin logic.
2. dcc-frames lane: the placement rule here (bottom-left, offsets
   verbatim) should be cross-checked against the DCC box convention
   once a DCC-over-map lane exists; dc6.h keeps offsets verbatim so
   the rule is caller-side and easy to swap.
3. video-driver owner: the composite index surface + apply output
   proven here is frame-ready for the 8-bit upload path (same as
   TOWN_PALETTE_CHECK.md PROPOSALS 2, now including sprites).

## NEXT

Stage the MP COF + remaining components (PROPOSALS 1) for a full
priority-table unit, or hand the composite path to the video-driver
lane to put a walking unit on screen over the real town.
