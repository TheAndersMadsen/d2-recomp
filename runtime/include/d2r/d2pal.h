/* d2r/d2pal.h — Diablo II palette (.dat) and palette-transform (.pl2) loaders.
 *
 * Feeds d2r_palette (see d2r/video_driver.h) from the game's own color data.
 *
 * File layouts (docs/research/formats.md §5, docs/reversing/GFX_FORMATS.md):
 *
 *   .dat  — 768 bytes, 256 entries x (B,G,R). NOTE the byte order: blue
 *           first. Index 0 is the "transparent" slot for indexed sprites
 *           (alpha is a draw-time decision, so we store a=255 here).
 *           Paths: data/global/palette/{act1..endgame,menu0-4,...}/pal.dat
 *
 *   .pl2  — 1024-byte base palette (256 x R,G,B,00 — RGB order here, unlike
 *           .dat!) followed by palette transforms: fixed-count groups of
 *           256-byte LUTs at fixed offsets (no header). A transform maps
 *           source index -> output index at draw time: out = lut[src].
 *           The blend/screen/multiplicative groups are 256x256: one 256-byte
 *           row per source index, indexed by the background pixel.
 *           Total size is 442,916 (classic) or 443,175 (modern) bytes.
 *
 * All decode functions are bounds-checked; malformed input returns an error,
 * never UB.
 */
#ifndef D2R_D2PAL_H
#define D2R_D2PAL_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ *
 * Error codes (shared by the .dat and .pl2 loaders)
 * ------------------------------------------------------------------ */
typedef enum d2r_pal_err {
    D2R_PAL_OK = 0,
    D2R_PAL_ERR_ARG,       /* NULL out-pointer or similar                  */
    D2R_PAL_ERR_IO,        /* fopen/fread failure on the file variants     */
    D2R_PAL_ERR_TRUNCATED, /* file shorter than the format requires        */
    D2R_PAL_ERR_SIZE,      /* noncanonical size for the selected layout    */
} d2r_pal_err;

const char *d2r_pal_errstr(int err);

/* ------------------------------------------------------------------ *
 * .dat raw palettes
 * ------------------------------------------------------------------ */

/* Convert 768 bytes of BGR palette data into a packed d2r_palette.
 * Extra trailing bytes in `len` are ignored; fewer is an error. */
int d2r_pal_from_dat(d2r_palette *out, const uint8_t *dat, size_t len);

/* File convenience wrapper (whole file read into a stack/heap buffer by
 * d2r_pal_read_file below, so callers can also reuse the bytes). */
int d2r_pal_from_dat_file(d2r_palette *out, const char *path);

/* Read an entire file into a malloc'd buffer (caller frees). Used by the
 * loader helpers and the render tools; kept here so tests stay stdio-only
 * on one side. *out_bytes must be freed() when D2R_PAL_OK is returned. */
int d2r_pal_read_file(const char *path, uint8_t **out_bytes, size_t *out_len);

/* ------------------------------------------------------------------ *
 * .pl2 palette transforms
 *
 * Byte offsets from the start of the file (all LUTs are 256 bytes;
 * "Nx256" means N consecutive LUTs):
 *
 *   0x00000  base palette, 256 x (R,G,B,00)
 *   0x00400  light-level variations   32 x 256   (per light radius step)
 *   0x02400  inv-color variations     16 x 256
 *   0x03400  selected-unit shift       1 x 256
 *   0x03500  alpha blend 25%        256 x 256   (row = source index)
 *   0x13500  alpha blend 50%        256 x 256
 *   0x23500  alpha blend 75%        256 x 256
 *   0x33500  screen / additive      256 x 256
 *   0x43500  multiplicative         256 x 256
 *   0x53500  hue variations        111 x 256
 *   0x5A400  red tone                 1 x 256
 *   0x5A500  green tone               1 x 256
 *   0x5A600  blue tone                1 x 256
 *   0x5A700  unknown/unused         14 x 256
 *   0x5B500  max-component blend   256 x 256
 *   0x6B500  darken                  1 x 256
 *   0x6B600  text colors           13 x 3 (R,G,B)
 *   0x6B627  text color shifts     13 x 256     (ends at 0x6C327)
 *
 * The hue+tones+unknown block is the same 128-LUT span OpenD2 groups as
 * "pStates"; the count 111 (not 128) is what OpenDiablo2's reader uses for
 * the hue subgroup. See docs/reversing/GFX_FORMATS.md §PL2.
 * ------------------------------------------------------------------ */
#define D2R_PL2_SIZE 443175u /* exact modern on-disk size */
#define D2R_PL2_CLASSIC_SIZE 442916u

typedef enum d2r_pl2_variant {
    D2R_PL2_VARIANT_AUTO = 0, /* infer only from either exact size */
    D2R_PL2_VARIANT_CLASSIC,
    D2R_PL2_VARIANT_MODERN
} d2r_pl2_variant;

typedef struct d2r_pl2 {
    const uint8_t *data; /* borrowed; caller keeps the buffer alive */
    size_t         len;

    const uint8_t *base_rgb0;     /* 256 x 4                           */
    const uint8_t *light_level;   /* 32 x 256                          */
    const uint8_t *inv_color;     /* 16 x 256                          */
    const uint8_t *selected_unit; /* 256                               */
    const uint8_t *blend25;       /* 256 x 256                         */
    const uint8_t *blend50;       /* 256 x 256                         */
    const uint8_t *blend75;       /* 256 x 256                         */
    const uint8_t *screen;        /* 256 x 256                         */
    const uint8_t *multiplicative;/* 256 x 256                         */
    const uint8_t *hue;           /* 111 x 256                         */
    const uint8_t *tone_r;        /* 256                               */
    const uint8_t *tone_g;        /* 256                               */
    const uint8_t *tone_b;        /* 256                               */
    const uint8_t *unknown;       /* 14 x 256                          */
    const uint8_t *max_component; /* 256 x 256                         */
    const uint8_t *darken;        /* 256                               */
    const uint8_t *text_colors;   /* 12 or 13 x 3                      */
    const uint8_t *text_shifts;   /* 12 or 13 x 256                    */
} d2r_pl2;

/* Validate length and fill the pointer fields. `data` must remain valid as
 * long as the d2r_pl2 is used (the struct borrows it). On failure, out
 * contains no borrowed pointers. Accepts only the two exact sizes above;
 * trailing data and intermediate sizes return D2R_PAL_ERR_SIZE. This is
 * size inference, not format authentication: modern data truncated to the
 * exact classic size is indistinguishable. Use parse_variant with a known
 * variant when provenance is available. */
int d2r_pl2_parse(d2r_pl2 *out, const uint8_t *data, size_t len);

/* Explicit variant uses its exact size, never falls back to another map.
 * Shorter input returns TRUNCATED; longer input returns SIZE. AUTO is the
 * same policy as d2r_pl2_parse. All failures clear a non-NULL out. */
int d2r_pl2_parse_variant(d2r_pl2 *out, const uint8_t *data, size_t len,
                          d2r_pl2_variant variant);

/* File convenience wrapper using AUTO; buffers are malloc'd (free() when done). */
int d2r_pl2_from_file(d2r_pl2 *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len);

/* Convert the PL2 base palette (RGB0 layout!) into a packed d2r_palette. */
int d2r_pl2_base_palette(const d2r_pl2 *p, d2r_palette *out);

/* LUT lookups. Every accessor bounds-checks and returns NULL when the
 * group/index is out of range, so callers can be sloppy safely. */
const uint8_t *d2r_pl2_lut(const d2r_pl2 *p, int group, uint32_t index);
const uint8_t *d2r_pl2_blend_row(const d2r_pl2 *p, int percent25_50_75,
                                 uint32_t src_index);

/* Group ids for d2r_pl2_lut (groups of 256-byte LUTs; the 256x256 blend
 * tables go through d2r_pl2_blend_row instead). */
enum {
    D2R_PL2_LIGHT_LEVEL = 0, /* index 0..31   */
    D2R_PL2_INV_COLOR,       /* index 0..15   */
    D2R_PL2_SELECTED_UNIT,   /* index 0       */
    D2R_PL2_HUE,             /* index 0..110  */
    D2R_PL2_TONE_R,          /* index 0       */
    D2R_PL2_TONE_G,          /* index 0       */
    D2R_PL2_TONE_B,          /* index 0       */
    D2R_PL2_MAX_COMPONENT,   /* index 0..255  */
    D2R_PL2_DARKEN,          /* index 0       */
    D2R_PL2_TEXT_SHIFT,      /* index 0..12   */
    D2R_PL2_GROUP_COUNT
};

#ifdef __cplusplus
}
#endif
#endif /* D2R_D2PAL_H */
