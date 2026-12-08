/* d2r/cof.h — Diablo II COF (component object file) parser.
 *
 * A COF describes one composite unit animation: <token><mode><wclass>.cof
 * (7 name characters, e.g. BAWLHTH.cof = BA + WL + HTH). Layout (verified
 * against real 1.14d files, see docs/reversing/UNIT_ASSETS.md; facts studied
 * from the GPL reference trees, no code copied):
 *
 *   header (28 bytes):
 *     0  u8  layer count          (<= 16 in stock data)
 *     1  u8  frames per direction
 *     2  u8  direction count
 *     3  u8  version              (20 in 1.14d; opaque)
 *     4  u32 unknown
 *     8  i32 x_min                unit bounding box (screen px)
 *    12  i32 x_max
 *    16  i32 y_min
 *    20  i32 y_max
 *    24  u16 anim_rate            same scale as the animdata.d2 "speed"
 *    26  u16 zero
 *
 *   per layer (9 bytes, layer_count records):
 *     0  u8  component            0=HD 1=TR 2=LG 3=RA 4=LA 5=RH 6=LH 7=SH
 *                                    8..15 = S1..S8
 *     1  u8  shadow
 *     2  u8  selectable
 *     3  u8  override_trans_lvl   when nonzero, draw_effect selects a blend
 *     4  u8  draw_effect          blend table index (see D2R_COF_EFFECT_*)
 *     5  4B  weapon class         NUL-padded, e.g. "HTH"; names the DCC
 *
 *   keyframes: frames_per_dir bytes; nonzero = trigger id (attack/missile/
 *              sound/skill) firing on that frame
 *   priority:  directions x frames_per_dir x layer_count bytes; for each
 *              (direction, frame) the layer_count bytes list component ids
 *              in DRAW ORDER — slot 0 draws first (bottom), the last slot
 *              on top. This per-frame order is the classic D2 layering
 *              rule (e.g. the weapon arm flips behind the torso in the
 *              back-view directions).
 *
 * Stock COFs record all layers with override_trans_lvl = 0, so layers draw
 * opaque; the blend selection only engages when the override byte is set.
 *
 * The parser is hardened: every read is bounds-checked, counts are range
 * limited before allocation, and malformed input returns an error code,
 * never UB (cof_test.c truncates/garbles a fixture at every byte offset).
 */
#ifndef D2R_COF_H
#define D2R_COF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_COF_MAX_LAYERS      16u
#define D2R_COF_MAX_DIRECTIONS  64u  /* stock: 8 or 16                    */
#define D2R_COF_MAX_FRAMES      256u /* stock: <= 40ish                   */
#define D2R_COF_COMPONENT_COUNT 16u

/* Component ids (HD..S8), used in layer records and the priority table. */
enum {
    D2R_COF_HD = 0, D2R_COF_TR, D2R_COF_LG, D2R_COF_RA, D2R_COF_LA,
    D2R_COF_RH, D2R_COF_LH, D2R_COF_SH, D2R_COF_S1, D2R_COF_S2,
    D2R_COF_S3, D2R_COF_S4, D2R_COF_S5, D2R_COF_S6, D2R_COF_S7,
    D2R_COF_S8,
};

/* Draw-effect values for the layer record's byte 4, only consulted when
 * byte 3 (override_trans_lvl) is nonzero. The mapping follows the .pl2
 * transform group order (Necrolis's draw-effect table); note that
 * OpenDiablo2 anchors 25%/75% the other way round — stock COFs never set
 * the override byte, so the choice is cosmetic for real data. Values >= 5
 * are stored verbatim; composition falls back to opaque for them. */
enum {
    D2R_COF_EFFECT_BLEND_25 = 0,
    D2R_COF_EFFECT_BLEND_50 = 1,
    D2R_COF_EFFECT_BLEND_75 = 2,
    D2R_COF_EFFECT_SCREEN   = 3,  /* additive                             */
    D2R_COF_EFFECT_MULTIPLY = 4,  /* "burn"                               */
    D2R_COF_EFFECT_COUNT    = 5,  /* blends we can name; 5..255 verbatim  */
};

typedef enum d2r_cof_err {
    D2R_COF_OK = 0,
    D2R_COF_ERR_ARG,        /* NULL out-pointer or similar                */
    D2R_COF_ERR_IO,         /* fopen/fread failure on the file variant    */
    D2R_COF_ERR_TRUNCATED,  /* file shorter than the layout requires      */
    D2R_COF_ERR_BAD_COUNT,  /* layers/dirs/frames outside the sane range  */
    D2R_COF_ERR_BAD_ORDER,  /* priority byte is not a component id        */
    D2R_COF_ERR_NOMEM,
} d2r_cof_err;

const char *d2r_cof_errstr(int err);

/* One 9-byte layer record. draw_effect is only consulted when
 * override_trans_lvl != 0 (stock layers carry 0/0 and draw opaque). */
typedef struct d2r_cof_layer {
    uint8_t component;         /* 0..15 = HD..S8                           */
    uint8_t shadow;
    uint8_t selectable;
    uint8_t override_trans_lvl;
    uint8_t draw_effect;
    char    weapon_class[5];   /* 4 file bytes + NUL, trimmed              */
} d2r_cof_layer;

typedef struct d2r_cof {
    /* Header echo. */
    uint32_t layer_count;        /* <= D2R_COF_MAX_LAYERS                   */
    uint32_t frames_per_dir;     /* <= D2R_COF_MAX_FRAMES                   */
    uint32_t direction_count;    /* <= D2R_COF_MAX_DIRECTIONS               */
    uint32_t version;
    uint32_t unknown1;
    int32_t  x_min, x_max, y_min, y_max;
    uint32_t anim_rate;          /* u16 verbatim; animdata.d2 "speed" scale */

    d2r_cof_layer layer[D2R_COF_MAX_LAYERS];

    /* Owned arrays (see d2r_cof_free). keyframes holds frames_per_dir
     * bytes; priority holds direction_count * frames_per_dir *
     * layer_count bytes, component id per draw slot:
     * priority[(dir * frames_per_dir + frame) * layer_count + slot]. */
    uint8_t *keyframes;
    uint8_t *priority;
    uint32_t priority_len;
    /* Internal validity tag (D2R_COF_INIT_MAGIC): set by d2r_cof_parse on
     * the built struct so d2r_cof_free can distinguish a live parse from a
     * fresh/garbage struct. Callers may zero-initialize or not; reuse and
     * double-free are both safe. */
    uint32_t _init_tag;
} d2r_cof;

/* Parse a COF image. Borrows nothing: all parsed fields are copied or
 * separately allocated, so the input buffer may be freed right after.
 * Free an earlier parse before reusing `out`. */
int d2r_cof_parse(d2r_cof *out, const uint8_t *data, size_t len);

/* File convenience wrapper. On success *out_bytes holds the whole file
 * (free() when done — the parse does not borrow it, but callers often want
 * the bytes anyway). */
int d2r_cof_from_file(d2r_cof *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len);

void d2r_cof_free(d2r_cof *cof);

/* Component id for draw slot `slot` of (dir, frame); -1 when any argument
 * is out of range. Draw slot 0 is drawn first (bottom of the stack). */
int d2r_cof_priority(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                     uint32_t slot);

/* "HD".."S8" for ids 0..15, "?" otherwise; and the inverse (exact 2-letter
 * match, -1 when unknown). */
const char *d2r_cof_component_name(unsigned component);
int d2r_cof_component_index(const char *name);

#ifdef __cplusplus
}
#endif
#endif /* D2R_COF_H */
