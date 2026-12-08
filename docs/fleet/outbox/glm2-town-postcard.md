# glm2-town-postcard — outbox (wave 44 integration gate)

## FILES

- `tests/glm_wave2/town_postcard_test.c` — new; the wave-44
  integration gate. Authored tier (369 checks, always runs): the full
  5-stage painter-order pipeline on sibling-convention fixtures
  (1x1 floor town pinned to text-over-map's 18f35459, authored PL2,
  sprite/glyphs/panels), whole-surface hand recomposition in the
  documented order, order-flip proofs (panels-before-text and
  shade-after-sprite both differ), L31-identity check, PPM
  roundtrip + 8 probe classes, determinism, hostile args. REAL tier
  (opt-in, SKIP without staging; 1158 checks, ~10 s): real townE1
  compose + ACT1 Pal.PL2 L12 whole-surface shade + real MP unit
  (TR,LA,RA, pins 0ffbc399) + 4 real string.tbl records x font16 at
  the sibling pens + L4-string occlusion placement under the
  menupanel + both real panels; per-pixel hand recomposition
  (re-decoded layers, own loops) memcmp == 0 on the whole
  1616x968 frame; 512 probes / 8 classes (all >= 16) from the
  re-opened PPM; stage pins S2..S5 + RGB + PPM + L31 pair; every
  cross-lane interlock asserted; DrawTextA == font_raster on this
  lane's baselines x5. Unique build dir build/glm2-town-postcard/.
- `docs/fleet/TOWN_POSTCARD.md` — new (69 lines); painter order +
  policy, contracts, pin table, evidence, honesty, reproduction.
- `docs/fleet/status/glm2-town-postcard.md` — new; lane status.
- `docs/fleet/outbox/glm2-town-postcard.md` — this file.

Read-only inputs, unchanged: map_compose, ds1, dt1, tile_blit,
raster, palette, d2pal, tbl, font_tbl, dc6, font_raster,
address_space, user32_text_adapters, user32shim, winshim, dispatch,
cpu, pe_image, the Makefile, and every sibling lane's staging tree
(bytes copied into build/glm2-town-postcard/sandbox/ via
cp --reflink=always; no game bytes tracked).

## VERIFY

Build (gcc 16.1.1 + clang 22.1.8, aarch64; `-std=c11 -O0 -g -Wall
-Wextra -Werror -Iruntime/include`, 18-module link set per the test
header). Both compile exit 0, zero warnings.

```text
$ tp_gcc <outdir>            # == clang output
town_postcard: authored painter-order pipeline (map->shade->
  sprite->text->panels) exact bytes, flips differ, probes OK
town_postcard: PASS (369 checks)

$ tp_gcc REAL run-001 <sandbox paths...>   (see TOWN_POSTCARD.md)
smoke map index fnv1a=a700482d (pin, cross-lane); town rgb db0743e9
smoke shade L12 index fnv1a=0f2b379a (pin, cross-lane)
smoke unit canvas: 151x227, 4672 opaque px, fnv1a=0ffbc399 (pin OK)
smoke panel menupanel f0 ... fnv1a=82c5ff85 (pin OK)
smoke panel ctrlpnl7 f0 ... fnv1a=b369fdbc (pin OK)
real font16 frames_fnv=6bf39c0a0a9010ff (pin OK); sel 3404/3345/777/713
real interlock L=1..4 fnv=103aa0d3/791b2e0d/b201a190/932b3d35
  (== text-over-map pins)
smoke stages: s2=512ae3c8 s3=4e298781 s4=bb7d78d1 s5=1833b91b
  rgb=f9b5bd55 (all enforced pins)
smoke hand recompose: whole 1616x968 memcmp == 0
smoke order flips: text/panels 175 px, shade/sprite 4296 px differ
smoke ppm town_postcard_L12.ppm: file fnv1a=9ef40a1a (read-back exact)
smoke probes: 512 px total, all 8 classes >= 16 (mission bar)
smoke L31 trick: shade(L31)==plain town (a700482d), pipeline(L31) ==
  no-shade byte-for-byte, index=a090e16e rgb=bcf8c4cd
smoke rerun: all 6 stages + rgb byte-identical (x2 in-process)
town_postcard smoke: OK (1158 checks)
```

run-001 (gcc) / run-002 (clang) / run-003 (gcc rerun): logs
identical mod paths; town_postcard_L{12,31}.ppm byte-identical
across all three runs (`cmp`). ASan/UBSan+leaks (clang -O1,
detect_leaks=1): authored PASS 369 + REAL OK 1158, zero reports,
sanitizer PPM identical to O0. Gates at close: `make poc test
runtime` exit 0 (100 PASS / 0 FAIL); `python3 tools/repo_guard.py
tree` -> clean (0 violations). No game bytes tracked: PPMs/PNGs/
logs under build/glm2-town-postcard/ (gitignored).

## STATUS

done — the wave-44 integration gate: ONE real frame containing all
five layers in a documented, per-pixel-proven painter order (map ->
shade -> sprite -> text -> panels), every stage FNV-pinned, every
cross-lane interlock green, hand-recomposition equality exact,
probes read back from disk, rerun/compiler/sanitizer stable.
Honesty labels: pixel truth is intra-pipeline + cross-lane pins
(NOT vs the original renderer); shading scope (map-only, pre-sprite),
panel placement, text pens and the occlusion pen are LANE POLICY,
documented in TOWN_POSTCARD.md.

## PROPOSALS

1. video-driver owner: the postcard index surface + ACT1 palette is
   a complete frame-ready input for the 8-bit upload path (extends
   TOWN_PALETTE_CHECK PROPOSALS 2 to the full layer stack).
2. ui-environment lane (UI_PANEL_COMPOSE NEXT): this lane's panel
   placements are policy constants; the game's real ESC-menu/bottom-
   bar layout constants would upgrade them without touching any pin
   logic (placements are single #defines here).
3. pl2 successor (D2R_PL2_LIGHT_BITS identity constant, that lane's
   PROPOSALS 2): this lane asserts LUT31 == identity from raw bytes
   at 0x400 + 31*256; a shared constant would let callers skip the
   shade stage confidently (the L31 pipeline == no-shade pipeline
   proof here is the caller-side evidence).
4. shade_blit promotion (PL2_SHADE_BLIT PROPOSALS 1): unchanged; this
   lane still carries its own whole-surface copy (test-local).

## NEXT

Natural successors: glm2-cof-sprite-animate (animate the unit over
this exact pipeline; the sprite stage is one canvas blit — swapping
the static canvas for a COF timeline changes nothing else), or the
screen-frame tier (800x600 crop + game-layout panel coordinates) as
a single lane consuming UI_PANEL_COMPOSE NEXT 2 with this frame.
