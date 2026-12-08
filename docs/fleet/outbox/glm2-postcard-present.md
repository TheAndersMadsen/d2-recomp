# glm2-postcard-present — outbox (wave 44 bench #17, capstone)

## FILES

- `tests/glm_wave2/postcard_present_test.c` — new; the capstone.
  REAL-only tier with the SKIP convention (the mission's two
  variants are the REAL postcard's; sibling-lane convention allows
  SKIP without staging). The 5-layer postcard pipeline re-run in
  this file's own stage buffers (both landed harnesses consumed
  READ-ONLY): townE1 + 4 DT1s compose, PL2 L12 whole-surface
  shade, MP unit (TR,LA,RA) at (715,277), 4 real string.tbl texts
  + the occlusion placement via font_raster, menupanel + ctrlpnl7
  LAST. Every landed pin asserted as an interlock (stages s2..s5,
  rgb f9b5bd55, ppm 9ef40a1a, L31 a090e16e/bcf8c4cd, plus the
  town/sprite/text/panel/font upstream pins). Then the zero-copy
  driver wiring: d2r_surface alias of the guest fb (1344x700 res
  code 3), all five stages applied IN PLACE, present through the
  REAL slots 6/7/8 into a capture backend (captured32 ==
  palette_apply(fb) byte-exact), slot-10 RGB whole-buffer, Mode B
  raw-index contract (src32=NULL: full / corner-clamped / outside
  no-op) at the vtable + d2r_dirty_flush, PPM chain (full-frame
  PPM pins the landed 9ef40a1a; captured PPM == postcard PPM
  window, disk vs disk), 7 probe classes x >= 16 px with EVERY
  matching window px read back through the driver path (940,978 px
  per variant), L31-identity variant (pipeline(L31) == no-shade,
  presented; L31 captured32 != L12), in-process pass 2
  byte-identical. Unique build dir build/glm2-postcard-present/.
- `docs/fleet/POSTCARD_PRESENT.md` — new (66 lines); path diagram,
  end-to-end equalities, pin table, evidence, honesty, usage.
- `docs/fleet/status/glm2-postcard-present.md` — new; lane status.
- `docs/fleet/outbox/glm2-postcard-present.md` — this file.

Read-only inputs, unchanged: map_compose, ds1, dt1, tile_blit,
raster, palette, d2pal, tbl, font_tbl, dc6, font_raster,
address_space, dispatch, cpu, pe_image, d2gfx_driver, the
Makefile, and both landed lanes' staging trees (bytes copied into
build/glm2-postcard-present/sandbox/ via cp --reflink=always; no
game bytes tracked).

## VERIFY

Direct builds (gcc 16.1.1 + clang 22.1.8, aarch64), `-std=c11 -O0
-g -Wall -Wextra -Werror -Iruntime/include`, 16-module link set
(postcard set minus the user32 DrawTextA modules, plus
d2gfx_driver.c — text goes through font_raster directly; the
DrawTextA==font_raster interlock is the text lanes' landed proof).
Both compile exit 0, zero warnings.

```text
$ ppp_gcc REAL run-001 <sandbox paths>      # == clang, == rerun
smoke stages: s2=512ae3c8 s3=4e298781 s4=bb7d78d1 s5=1833b91b
  rgb=f9b5bd55 (all landed pins)
smoke ppm postcard_L12.ppm: file fnv1a=9ef40a1a (== landed
  postcard PPM pin, read-back exact)
smoke L31 trick: shade(L31)==plain town (a700482d),
  pipeline(L31) == no-shade byte-for-byte, index=a090e16e
  rgb=bcf8c4cd
smoke fb L12: 1344x700 zero-copy window == postcard crop,
  fnv1a=ac167a19 (fb == postcard index FNV over the window)
smoke present L12: captured32 fnv1a=f67eef59 == palette_apply(
  postcard fb), 1x full rect (Mode A asserted)
smoke slot-10 RGB L12: fnv1a=dfd09e39 == LUT(fb) whole-buffer
smoke ppm fb_L12_captured.ppm: file fnv1a=219e6902, == postcard
  PPM window (disk vs disk)
smoke probes L12: 940978 px total across 7 classes
  (map 902627 / sprite 4296 / sprite-hole 21854 / text 184 /
   text-hole 319 / panel 11520 / txt-under-panel 178 — all >= 16)
smoke mode-b raw8 L12: full frame == fb (src32=NULL contract);
  clamped rect 100x50 == fb corner; outside rect no-op
smoke fb L31: fnv1a=3ef17e45; present L31: captured32
  fnv1a=f20ecdf5 == palette_apply(L31 fb) != L12
smoke probes L31: 940978 px total across 7 classes (same counts)
smoke rerun: all 6 stages + rgb + fb + captured32 byte-identical
  (x2 in-process)
postcard_present REAL: OK (16940895 checks)
```

Rerun/compiler stability: run-001 (gcc) / run-002 (clang) / rerun
(gcc) — all 4 PPMs byte-identical across all three runs (`cmp`,
zero output). Sanitizers (gcc + clang, `-O1
-fsanitize=address,undefined -fno-sanitize-recover=all`,
detect_leaks=1): OK (16940895) each, zero reports, sanitizer PPM
== the O0 run. Gates at close: `make poc test runtime` exit 0;
`python3 tools/repo_guard.py tree` -> clean (0 violations). No
game bytes tracked: PPMs/logs under build/glm2-postcard-present/
(gitignored).

## STATUS

done — the capstone: the full 5-layer postcard frame reaches the
driver's screen path. The composed index surface is wired
zero-copy onto the 8-bit guest framebuffer, the fb IS the
postcard's window byte-for-byte, one present per variant delivers
a palette-exact captured32, the disk PPMs interlock with the
landed lane's own pins, and ~1.88M probe pixels across the two
variants read back through the driver path. Honesty labels: this
verifies the PORTABLE driver path end to end (compose -> 8-bit fb
-> present -> captured32, capture backend) — NOT the original
game's DDraw output; no on-screen claim of any kind.

## PROPOSALS

1. d2gfx_driver.c owner (video lane PROPOSALS 1, unchanged): the
   one-line Mode B branch in slot 8 so raw-index backends receive
   indices through the same hook; this lane re-proved the contract
   on the postcard fb but did not touch shared sources.
2. Boot/frame successor: the alias-wiring recipe here (5 stages in
   place on d2r_mem_host_ptr(D2R_D2GFX_FB_VA)) is directly usable
   for a live frame loop (boot lane SOVEREIGN — their call).
3. shade_blit promotion (PL2_SHADE_BLIT PROPOSALS 1, unchanged):
   this lane still carries its own whole-surface LUT loop
   (test-local), as the postcard lane did.

## NEXT

The screen-frame tier: bench #18 glm2-screen-frame-800x600 (real
view crop + game-layout panel coordinates over this frame) turns
the lane-policy placements into game-layout ones; this lane's
fb-window machinery (compose-crop == screen) is the base.
