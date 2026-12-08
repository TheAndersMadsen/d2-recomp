/* d2r/ds1.h — Diablo II DS1 level-preset parser (versions 1..18).
 *
 * A DS1 "stamp" is a grid of tile references: wall/floor/shadow/substitution
 * layers of 32-bit words plus one orientation word per wall layer, then
 * objects and NPC paths. Layout (docs/reversing/MAP_ASSETS.md; facts from
 * the GPL reference trees — OpenDiablo2, OpenD2, Diablerie — no code copied):
 *
 *   i32 version (3..18 observed); i32 width_minus_1; i32 height_minus_1;
 *   v8+  : i32 act
 *   v10+ : i32 substitution_type (1|2 -> one substitution layer exists)
 *   v3+  : i32 file_count, then file_count NUL-terminated names (vestigial;
 *          they reference DT1s "that don't exist anymore" but still name the
 *          tileset a preset was built with)
 *   v9-13: 8 unknown bytes
 *   v4+  : i32 wall_count (cap 4); v16+ : i32 floor_count (cap 2)
 *   one shadow layer always; substitution layer when type is 1|2 (v10+);
 *   versions < 4 use a fixed 5-stream schema instead:
 *     Wall1, Floor1, Orientation1, Substitution, Shadow
 *   v4+ streams, in file order:
 *     (Wall_i, Orientation_i) per wall layer, then Floor_i per floor layer,
 *     then Shadow, then Substitution — each stream is the whole grid
 *     row-major, ONE u32 PER LAYER (layer-major, not tile-major!)
 *
 * Wall/floor/shadow words unpack as:
 *   prop1 [0:8)  sequence [8:14)  unknown1 [14:20)  style [20:26)
 *   unknown2 [26:31)  hidden [31]
 * Orientation words: type = low byte, bits [8:32) opaque "zero".
 * Versions < 7 map orientation bytes through a 25-entry lookup.
 *
 * After the layer streams:
 *   v3+ : i32 object_count; per object 5x i32 (type, id, x, y, flags)
 *   v12+ && substitution_type 1|2:
 *         v18+ : u32 unknown2
 *         i32 group_count; per group 5x i32 (x, y, w, h, unknown)
 *   v15+ (">v14"): i32 npc_count; per npc i32 path_count, i32 x, i32 y —
 *         the npc binds to the object with the same (x, y); then per path
 *         i32 x, i32 y (+ i32 action when v16+ / ">v15"). When no object
 *         matches, the path records are still present and are skipped with
 *         the same stride.
 *
 * Stored widths are N-1 — the parser adds 1. Truncated or hostile input
 * returns an error code, never crashes.
 */
#ifndef D2R_DS1_H
#define D2R_DS1_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sanity caps — the real game limits are lower (4 walls / 2 floors), these
 * just stop absurd malloc sizes from crafted headers. */
#define D2R_DS1_MAX_WALL_LAYERS  4u
#define D2R_DS1_MAX_FLOOR_LAYERS 2u
#define D2R_DS1_MAX_DIM          4096u
#define D2R_DS1_MAX_CELLS        (1u << 20) /* width*height                 */
#define D2R_DS1_MAX_FILES        1024u
#define D2R_DS1_MAX_STRING       256u
#define D2R_DS1_MAX_OBJECTS      65536u
#define D2R_DS1_MAX_SUBGROUPS    65536u
#define D2R_DS1_MAX_NPCS         4096u
#define D2R_DS1_MAX_PATHS        256u
#define D2R_DS1_MAX_VERSION      18

typedef enum d2r_ds1_err {
    D2R_DS1_OK = 0,
    D2R_DS1_ERR_ARG,
    D2R_DS1_ERR_TRUNCATED,
    D2R_DS1_ERR_BAD_VERSION,
    D2R_DS1_ERR_BAD_COUNT,
    D2R_DS1_ERR_BAD_SIZE,   /* grid size zero or beyond caps                */
    D2R_DS1_ERR_STRING,     /* unterminated file-list string                */
    D2R_DS1_ERR_NOMEM,
} d2r_ds1_err;

/* Accepts positive parse errors and negative hash errors. */
const char *d2r_ds1_errstr(int err);

typedef struct d2r_ds1_path {
    int32_t x, y;
    int32_t action; /* versions > 15 only; 0 otherwise */
} d2r_ds1_path;

typedef struct d2r_ds1_npc {
    int32_t x, y;        /* binds to the object with the same (x, y)       */
    uint32_t path_count;
    d2r_ds1_path *paths; /* owning array                                   */
} d2r_ds1_npc;

typedef struct d2r_ds1_object {
    int32_t type, id, x, y, flags;
} d2r_ds1_object;

typedef struct d2r_ds1_subgroup {
    int32_t x, y, width, height, unknown;
} d2r_ds1_subgroup;

typedef struct d2r_ds1 {
    const uint8_t *data; /* borrowed; caller keeps the buffer alive        */
    size_t         len;

    int32_t  version;
    uint32_t width, height; /* the stored (N-1) values with 1 added back   */
    int32_t  act;              /* v8+; raw stored value                    */
    int32_t  substitution_type;/* v10+; 0 = none, 1|2 = substitution layer */

    /* Vestigial reference-file list (v3+). Own NUL-terminated strings. */
    char  **files;
    uint32_t file_count;

    /* Layer grids, w*h u32 words each, NULL when the layer is absent.
     * Cell (x,y) is words[y*width + x]. Orientation grids hold the RAW
     * stream word; use d2r_ds1_orientation() (it applies the v<7 lookup,
     * which d2r_ds1_parse has already folded into the word's low byte). */
    uint32_t wall_count, floor_count;
    uint32_t *wall_words[D2R_DS1_MAX_WALL_LAYERS];
    uint32_t *orient_words[D2R_DS1_MAX_WALL_LAYERS];
    uint32_t *floor_words[D2R_DS1_MAX_FLOOR_LAYERS];
    uint32_t *shadow_words;   /* always present (1 layer)                  */
    uint32_t *subst_words;    /* v<4, or v10+ with substitution_type 1|2   */

    d2r_ds1_object  *objects;  uint32_t object_count;
    d2r_ds1_subgroup *subgroups; uint32_t subgroup_count; /* v12+ type 1|2 */
    d2r_ds1_npc     *npcs;     uint32_t npc_count;        /* v15+          */
} d2r_ds1;

/* Wall/floor/shadow word bitfields. */
static inline uint8_t d2r_ds1_prop1(uint32_t w)    { return (uint8_t)(w & 0xFF); }
static inline uint8_t d2r_ds1_sequence(uint32_t w) { return (uint8_t)((w >> 8) & 0x3F); }
static inline uint8_t d2r_ds1_unknown1(uint32_t w) { return (uint8_t)((w >> 14) & 0x3F); }
static inline uint8_t d2r_ds1_style(uint32_t w)    { return (uint8_t)((w >> 20) & 0x3F); }
static inline uint8_t d2r_ds1_unknown2(uint32_t w) { return (uint8_t)((w >> 26) & 0x1F); }
static inline uint8_t d2r_ds1_hidden(uint32_t w)   { return (uint8_t)((w >> 31) & 1u); }

/* Orientation word: the parse has already folded the v<7 direction lookup
 * into the low byte, so this is the final tile orientation. */
static inline uint8_t d2r_ds1_orientation(uint32_t w) { return (uint8_t)(w & 0xFF); }

/* Parse a whole DS1. On failure `out` is left freeable (call d2r_ds1_free).
 * Free an earlier parse before reusing `out`. */
int d2r_ds1_parse(d2r_ds1 *out, const uint8_t *data, size_t len);

/* File convenience wrapper: reads the whole file, parses it, and hands both
 * the parsed struct and the owning buffer back (free buffer after
 * d2r_ds1_free). On error nothing is allocated. */
int d2r_ds1_from_file(d2r_ds1 *out, const char *path,
                      uint8_t **out_bytes, size_t *out_len);

void d2r_ds1_free(d2r_ds1 *d);

#ifdef __cplusplus
}
#endif
#endif /* D2R_DS1_H */
