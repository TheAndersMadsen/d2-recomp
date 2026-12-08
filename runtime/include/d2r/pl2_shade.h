/* d2r/pl2_shade.h — PL2 shade/blend blits over palette-indexed pixels.
 *
 * Runtime promotion of the test-proven blits from the landed wave-44
 * lane glm2-pl2-shade-blit (tests/glm_wave2/pl2_shade_blit_test.c:
 * 80,332-check authored tier + 25,028,608-probe real tier; test-side
 * copies in the postcard/video lanes). The functions below mirror the
 * landed contracts exactly; runtime/src/pl2_shade_test.c reproduces
 * that lane's authored oracles byte-for-byte (same fixtures, same FNV
 * pins) and cross-checks the real-asset pins through this module.
 *
 * All four blits are whole-buffer pointwise maps over palette indices:
 *
 *   d2r_shade_blit_normal      dst[i] = lut[src[i]]          (every i)
 *   d2r_shade_blit_transparent dst[i] = lut[src[i]], src!=0   (skip 0)
 *   d2r_blend_blit_total       dst[i] = table[src*256 + dst] (every i)
 *   d2r_blend_blit_skip0       dst[i] = table[src*256 + dst], src!=0
 *
 * Policies, per PL2_SHADE_BLIT.md:
 *   - NORMAL (total LUT): every source byte maps, index 0 included —
 *     the d2r_palette_apply contract. There is NO transparency.
 *   - TRANSPARENT / SKIP0 (sprite-draw policy): src==0 leaves the
 *     destination byte untouched (the tile_blit/compose "index 0 is
 *     never written" convention applied at blit time).
 *   - Blends index the PL2 256x256 tables (25/50/75% at 0x03500/
 *     0x13500/0x23500) with row = source index, column = background —
 *     the documented d2pal.h layout, verified against raw file bytes.
 *     The original engine's operand order is a binary-side question
 *     we do not claim (docs/reversing/GFX_FORMATS.md).
 *   - `lut` is a light-level LUT (d2r_pl2_lut, D2R_PL2_LIGHT_LEVEL,
 *     0..31; LUT 31 is the identity on real files) and `table` is one
 *     64 KiB blend table; both are borrowed, read-only, 256/65536
 *     readable bytes per the formula above.
 *
 * Return value: pixels written — n for the total policies, the nonzero-
 * source count for the skip-0 policies — or a negative d2r_pl2_shade_err.
 * n == 0 succeeds writing nothing. dst == src (in-place, the whole-frame
 * light pass the postcard lane runs) is supported by all four blits:
 * each iteration reads every byte it needs before writing index i.
 * Any other dst/src overlap is undefined. No allocation, no globals,
 * deterministic byte-for-byte across compilers.
 */
#ifndef D2R_PL2_SHADE_H
#define D2R_PL2_SHADE_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum d2r_pl2_shade_err {
    D2R_PL2_SHADE_OK = 0,
    D2R_PL2_SHADE_ERR_ARG,   /* NULL dst/src/lut/table/out/base          */
    D2R_PL2_SHADE_ERR_RANGE, /* n exceeds LONG_MAX (count would overflow)*/
} d2r_pl2_shade_err;

/* NORMAL shade blit — total LUT, index 0 included. */
long d2r_shade_blit_normal(uint8_t *dst, const uint8_t *src, size_t n,
                           const uint8_t *lut);

/* TRANSPARENT shade blit — src==0 keeps the destination byte. */
long d2r_shade_blit_transparent(uint8_t *dst, const uint8_t *src, size_t n,
                                const uint8_t *lut);

/* INDEXED PL2 blend, TOTAL policy — every pixel reads the raw 2D table
 * (writes over source-0 pixels too). */
long d2r_blend_blit_total(uint8_t *dst, const uint8_t *src, size_t n,
                          const uint8_t *table);

/* INDEXED PL2 blend, SKIP0 policy — source-0 pixels keep the
 * background; the rest blends (sprite_over_map convention). */
long d2r_blend_blit_skip0(uint8_t *dst, const uint8_t *src, size_t n,
                          const uint8_t *table);

/* Fold a shade LUT into a palette: out.c[j] = base.c[lut[j]] (the
 * commutation apply(pal_shaded, src) == apply(base, shade(src)); see
 * d2r_palette_apply). `out` must not alias `base` — the fold reads
 * base in LUT order and an in-place fold is order-dependent. */
int d2r_shade_palette(d2r_palette *out, const d2r_palette *base,
                      const uint8_t *lut);

#ifdef __cplusplus
}
#endif
#endif /* D2R_PL2_SHADE_H */
