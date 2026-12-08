# PL2_SHADE_PROMOTION — the shade/blend blits become a runtime module
Owner: glm2-shade-blit-promotion (wave 44 bench #25). Promotes the
test-proven PL2 shade/blend blits of the landed glm2-pl2-shade-blit
lane into `runtime/src/pl2_shade.c` + `runtime/include/d2r/pl2_shade.h`
(NEW files; no landed lane's tests or other shared files touched).

## What was promoted

The four whole-buffer blits + the palette fold, exact contracts:

    d2r_shade_blit_normal       dst[i] = lut[src[i]]            (every i)
    d2r_shade_blit_transparent  dst[i] = lut[src[i]], src != 0   (skip 0)
    d2r_blend_blit_total        dst[i] = table[src*256 + dst]   (every i)
    d2r_blend_blit_skip0        dst[i] = table[src*256 + dst], src != 0
    d2r_shade_palette           out.c[j] = base.c[lut[j]]

NORMAL = total LUT (the d2r_palette_apply contract, index 0 included,
no transparency); TRANSPARENT/SKIP0 = sprite-draw policy (src==0 keeps
the destination byte); blends index the PL2 256x256 tables row=source,
column=background (the documented d2pal.h layout; the original
engine's operand order stays a binary-side question, GFX_FORMATS.md).
Runtime-module additions, documented in pl2_shade.h and tested: NULL
args → -D2R_PL2_SHADE_ERR_ARG; n==0 → 0 (no writes); n > LONG_MAX →
-D2R_PL2_SHADE_ERR_RANGE without dereference; in-place dst==src
supported by all four (the postcard lane's whole-frame light pass —
for the blends that is a self-blend, the identity under the real
tables' diagonal-identity property); `d2r_shade_palette` returns an
error code and `out` must not alias `base`.

## Parity evidence (runtime/src/pl2_shade_test.c, `make runtime` row)

The suite rebuilds the landed lane's authored tier byte-for-byte —
same verbatim DT1/DS1 town encoders, same authored 443,175-byte PL2
fixture, same closed-form blend formulas — drives the RUNTIME module
through the landed check sequence, and enforces the landed FNV pins
(authored L00/L15/L31 rgb fce32dc5/b2840d7e/d6449ca1, transparent L15
aeb09ec0, blend50 c54a8a33, town a7cf1189): PASS (127487 checks),
identical gcc/clang. Identity level 31 asserted: authored LUT 31 is
the identity and the blitted frame == the town bytes. Determinism:
double-run memcmp + cross-compiler.

REAL tier (opt-in, honest SKIP; sandbox reflink-copied to
build/glm2-shade-blit-promotion/sandbox, READ-ONLY): real townE1
compose (a700482d, 1342110/132/9187/29) + real ACT1 Pal.PL2, 8 levels
x 3,128,576 probes = 25,028,608, all == direct lookup; every landed
real pin reproduced through the module (L00 734fe184/3a04e605/a004c1fa,
L03/L07/L12/L19/L26/L30 index+rgb pins, L31 db0743e9/fd31c706 ==
town_palette, transparent L12 c41a5a54, blends da91b788/af3b3b70/
e2826729). All 11 PPMs byte-identical across gcc/clang/ASan runs AND
== the landed lane's own sealed run-003 artifacts (cmp, 11/11).

## Build registration

`DEPS_pl2_shade` in the Makefile (generic per-module rule):
pl2_shade.c (auto) + address_space.c (auto) + palette.c d2pal.c dt1.c
tile_blit.c ds1.c map_compose.c. `make runtime` picks the suite up
with no further changes (33 PASS rows, 0 FAIL at close).

## Honesty notes

The blits are OUR implementations of the real tables, proven
byte-exact against direct lookups on real composed town bytes;
pixel-truth vs the original renderer's lighting is NOT claimed (same
boundary as PL2_SHADE_BLIT.md). Region/clipping forms, SIMD, and
compose-stat nonzero counts remain successor work (see the landed
lane's PROPOSALS 1-3 — 1 is now landed by this lane).

Evidence: build/glm2-shade-blit-promotion/{run-gcc,run-clang,run-san}
(11 PPMs each, gitignored). No Blizzard bytes tracked; repo_guard
clean.
