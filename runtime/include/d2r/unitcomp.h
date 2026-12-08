/* d2r/unitcomp.h — D2 composite unit animation: path resolution + layer
 * compositing.
 *
 * The game draws every unit (player class or monster) by stacking up to 16
 * component sprites (HD head, TR torso, ... S1..S8 specials) for one
 * animation. COF + animdata.d2 + per-component DCCs make up the whole
 * picture; this module is the glue:
 *
 *   1. Path resolution. The COF for token BA, mode WL, weapon class HTH
 *      lives at  data\global\chars\BA\COF\BAWLHTH.cof. Each component DCC
 *      is named  <token><component><item-code><mode><weapon-class>.dcc
 *      (e.g. BAHDLITNUHTH.dcc = BA + HD + LIT + NU + HTH) and lives in the
 *      component's directory. The item code is the equipped item's graphic
 *      code ("LIT"/"MED"/"HVY" armor levels, helm/shield/weapon codes; ""
 *      when the layer has no equipped item — the game then simply does not
 *      draw the layer). The weapon-class segment comes from the COF layer
 *      record, not the COF name (that is how axe-wielding variants pick
 *      FARHAXENUHTH.dcc while the COF stays FANUHTH).
 *
 *   2. Compositing. For one (direction, frame), the COF priority table
 *      lists the component ids in draw order — slot 0 first (bottom), last
 *      slot on top — and the order changes per frame (the weapon arm
 *      renders behind the torso in some frames/directions). d2r_uc_compose
 *      blits each present layer's DCC frame onto a shared canvas in that
 *      order. Layer frames are positioned by their DCC direction-relative
 *      frame boxes, so the boxes of all layers union into the full-unit
 *      canvas. Pixels equal to 0 are transparent. A layer whose COF record
 *      sets override_trans_lvl blends through the corresponding .pl2 blend
 *      table (stock layers carry 0/0 and draw opaque).
 *
 * Paths are built exactly as the game looks them up in the MPQs:
 * backslash separators, canonical uppercase (MPQ name lookup is
 * case-insensitive; stock names are mixed case).
 */
#ifndef D2R_UNITCOMP_H
#define D2R_UNITCOMP_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/cof.h"
#include "d2r/dcc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Which subtree under data\global the unit's files live in. */
typedef enum d2r_uc_class {
    D2R_UC_CHARS = 0,    /* data\global\chars\<tok>\...    (players)     */
    D2R_UC_MONSTERS,     /* data\global\monsters\<tok>\... (monsters)    */
} d2r_uc_class;

typedef enum d2r_uc_err {
    D2R_UC_OK = 0,
    D2R_UC_ERR_ARG,      /* NULL buffer / bad token / bad mode ...       */
    D2R_UC_ERR_RANGE,    /* dir/frame/component out of range             */
    D2R_UC_ERR_TOO_BIG,  /* composite canvas beyond the sane cap         */
    D2R_UC_ERR_NOMEM,
} d2r_uc_err;

const char *d2r_uc_errstr(int err);

/* ------------------------------------------------------------------ *
 * Path resolution (pure string work, no I/O)
 * ------------------------------------------------------------------ */

/* data\global\<chars|monsters>\<tok>\COF\<tok><mode><wclass>.cof
 * Returns D2R_UC_OK, or D2R_UC_ERR_ARG when a field is malformed
 * (token 1..8 alnum, mode exactly 2 alnum, wclass 1..4 alnum) or `buf` is
 * too small. */
int d2r_uc_cof_path(char *buf, size_t cap, d2r_uc_class cls,
                    const char *token, const char *mode,
                    const char *wclass);

/* data\global\<cls>\<tok>\<COMP>\<tok><COMP><code><mode><wc>.<ext>
 * `component` is a D2R_COF_* id; `comp_dir` receives the 2-letter
 * directory name ("HD".."S8"). `item_code` may be "" (bare layer) and is
 * uppercased into the name. `ext` is "dcc" or "dc6". Same error rules. */
int d2r_uc_layer_path(char *buf, size_t cap, d2r_uc_class cls,
                      const char *token, unsigned component,
                      const char *item_code, const char *mode,
                      const char *layer_weapon_class, const char *ext);

/* MPQ-style path -> host filesystem path ('\\' -> '/'). Pure string work
 * for tools that extracted the archive to a directory tree. */
int d2r_uc_fs_path(char *buf, size_t cap, const char *mpq_path);

/* ------------------------------------------------------------------ *
 * Compositing
 * ------------------------------------------------------------------ */

/* One unit component for a compose call. `dir` is the decoded DCC
 * direction for the same direction index being composited (may be freed
 * only after the compose output is freed — pixels are copied, but the
 * frame boxes are read during compose). */
typedef struct d2r_uc_layer {
    int                present;  /* 0 = skip (unequipped / missing dcc)  */
    const d2r_dcc_dir *dir;
    uint8_t            override_trans_lvl; /* from the COF layer record  */
    uint8_t            draw_effect;
} d2r_uc_layer;

/* Composited full-unit frame: pixels are width x height, row-major,
 * origin at (min_x, min_y) in the same direction-relative coordinates the
 * DCC frames use. 0 = transparent. Owns `pixels`. */
typedef struct d2r_uc_frame {
    int32_t  min_x, min_y;
    uint32_t width, height;
    uint8_t *pixels;
} d2r_uc_frame;

/* Composite one frame. `layers` must have D2R_COF_COMPONENT_COUNT entries
 * indexed by component id (entries for components the COF never mentions
 * may be zeroed => absent). `blend` holds up to 5 blend tables of 256x256
 * bytes indexed [src * 256 + dst] (the .pl2 blend25/50/75/screen/multiply
 * groups, in D2R_COF_EFFECT_* order); entries may be NULL, in which case
 * an override asking for that effect falls back to opaque. On success
 * `out` owns one allocation (d2r_uc_frame_free); on failure it owns
 * nothing. */
int d2r_uc_compose(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                   const d2r_uc_layer *layers /* [16] */,
                   const uint8_t *blend[D2R_COF_EFFECT_COUNT],
                   d2r_uc_frame *out);

void d2r_uc_frame_free(d2r_uc_frame *f);

#ifdef __cplusplus
}
#endif
#endif /* D2R_UNITCOMP_H */
