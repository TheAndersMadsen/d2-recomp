/* d2r/map_compose.c — DS1 preset + DT1 tile sets -> indexed surface.
 *
 * Composition of the landed modules (all read-only neighbors): ds1.c's
 * decoded layer grids, dt1.c's (orientation, style, sequence) lookup and
 * tile_blit.c's d2r_tile_blit_tile blits onto raster.c/video_driver.h
 * surfaces. Geometry, resolution rules, draw order and the view/clip
 * contract are documented in d2r/map_compose.h; nothing here allocates,
 * keeps state or reads the destination.
 */
#include "d2r/map_compose.h"

#include <stdint.h>

void d2r_map_compose_opts_init(d2r_map_compose_opts *o) {
    if (!o) return;
    o->classes = 0;      /* 0 = all four classes                        */
    o->floor_mask = 0;   /* 0 = all streams                             */
    o->wall_mask = 0;
    o->miss = D2R_MAP_MISS_SKIP;
    o->fill_index = 0;
    o->flip = 0;
    o->draw_hidden = 0;
    o->view_x = 0;
    o->view_y = 0;
    o->floor_y_offset = 0;
    o->shadow_y_offset = 0;
    o->wall_y_offset = 0;
    o->roof_y_offset = 0;
}

const char *d2r_map_compose_errstr(int err) {
    if (err == -D2R_TILE_BLIT_ERR_FORMAT) return "malformed tile graphics data";
    switch (err) {
    case D2R_MAP_COMPOSE_OK:            return "ok";
    case D2R_MAP_COMPOSE_ERR_ARG:       return "bad argument";
    case D2R_MAP_COMPOSE_ERR_PITCH:     return "surface pitch below width";
    case D2R_MAP_COMPOSE_ERR_OVERFLOW:  return "surface span overflow";
    case D2R_MAP_COMPOSE_ERR_BOUNDS:    return "surface bytes too short";
    default:                            return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Per-composition context (one on the stack, never global)
 * ------------------------------------------------------------------ */

typedef struct mc_ctx {
    const d2r_ds1 *map;
    const d2r_dt1 *const *sets;
    uint32_t nsets;
    d2r_surface *dst;
    size_t dst_bytes;
    uint32_t classes;
    uint32_t floor_mask, wall_mask;
    d2r_map_miss miss;
    uint8_t fill_index, flip, draw_hidden;
    int64_t vx, vy;          /* view origin                              */
    int32_t off_min, off_max; /* widest y-offset range over the classes  */
    d2r_map_compose_stats *st;
    long total;
    int err;                 /* sticky first blit error                  */
} mc_ctx;

/* Deterministic variant pick: candidate[prop1 % candidates] over the
 * concatenated per-set candidate lists, sets and tiles in order. */
static const d2r_dt1_tile *mc_pick(const mc_ctx *c, int32_t orient,
                                   int32_t style, int32_t sequence,
                                   uint32_t prop1) {
    uint32_t total = 0;
    for (uint32_t s = 0; s < c->nsets; s++) {
        long n = d2r_dt1_tile_find(c->sets[s], orient, style, sequence,
                                   NULL, 0);
        if (n > 0) total += (uint32_t)n;
    }
    if (total == 0) return NULL;
    uint32_t target = prop1 % total;
    for (uint32_t s = 0; s < c->nsets; s++) {
        long n = d2r_dt1_tile_find(c->sets[s], orient, style, sequence,
                                   NULL, 0);
        if (n <= 0) continue;
        if (target < (uint32_t)n) {
            const d2r_dt1 *set = c->sets[s];
            uint32_t seen = 0;
            for (uint32_t i = 0; i < set->tile_count; i++) {
                const d2r_dt1_tile *t = &set->tiles[i];
                if (t->orientation == orient && t->style == style &&
                    t->sequence == sequence) {
                    if (seen == target) return t;
                    seen++;
                }
            }
            return NULL; /* unreachable: find's count is authoritative */
        }
        target -= (uint32_t)n;
    }
    return NULL;
}

/* MISS_FILL: the 32x32 cell rect, clipped, skipping index 0. */
static void mc_fill(mc_ctx *c, int64_t x0, int64_t y0) {
    if (c->fill_index == 0) return;
    d2r_surface *dst = c->dst;
    int64_t xe = x0 + D2R_DT1_BLOCK_W, ye = y0 + D2R_DT1_BLOCK_W;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (xe > (int64_t)dst->w) xe = dst->w;
    if (ye > (int64_t)dst->h) ye = dst->h;
    for (int64_t y = y0; y < ye; y++)
        for (int64_t x = x0; x < xe; x++)
            dst->indices[(size_t)y * dst->pitch + (size_t)x] = c->fill_index;
    c->total += (long)((xe - x0) * (ye - y0));
}

/* One layer stream pass: whole-grid walk with class gating. orient_grid
 * supplies the per-cell orientation when fixed_orient < 0. */
static int mc_layer(mc_ctx *c, const uint32_t *grid,
                    const uint32_t *orient_grid, int32_t fixed_orient,
                    uint32_t class_bit, uint32_t class_mask,
                    int32_t y_offset) {
    if (!grid) return 0; /* hostile/hand-built struct: absent stream skips */
    if (!(c->classes & class_bit)) return 0;
    const uint32_t w = c->map->width, h = c->map->height;
    for (uint32_t i = 0; i < h; i++) {
        for (uint32_t j = 0; j < w; j++) {
            /* Cull cells whose whole paint range misses the view. */
            int64_t px = ((int64_t)j - (int64_t)i) * 16;
            int64_t py = ((int64_t)i + (int64_t)j) * 8;
            if (px + D2R_MAP_COMPOSE_CULL_PX < c->vx ||
                px - D2R_MAP_COMPOSE_CULL_PX >= c->vx + (int64_t)c->dst->w ||
                py + (int64_t)c->off_max + D2R_MAP_COMPOSE_CULL_PX < c->vy ||
                py + (int64_t)c->off_min - D2R_MAP_COMPOSE_CULL_PX >=
                    c->vy + (int64_t)c->dst->h)
                continue;
            if (c->st) c->st->cells_considered++;

            size_t idx = (size_t)i * w + j;
            uint32_t word = grid[idx];
            int32_t orient = fixed_orient >= 0
                                 ? fixed_orient
                                 : (int32_t)d2r_ds1_orientation(
                                       orient_grid ? orient_grid[idx] : 0);
            if (class_mask == D2R_MAP_CLASS_ROOF && orient != 15) continue;
            if (class_mask == D2R_MAP_CLASS_WALL && orient == 15) continue;

            if (!c->draw_hidden && d2r_ds1_hidden(word)) {
                if (c->st) c->st->hidden_skipped++;
                continue;
            }

            const d2r_dt1_tile *tile = mc_pick(c, orient,
                                               d2r_ds1_style(word),
                                               d2r_ds1_sequence(word),
                                               d2r_ds1_prop1(word));
            int64_t dx = px - c->vx;
            int64_t dy = py + y_offset - c->vy;
            if (!tile || tile->orientation < D2R_DT1_ORIENT_FLOOR ||
                tile->orientation > D2R_DT1_ORIENT_LOWER_S_CORNER) {
                if (c->st) c->st->misses++;
                if (c->miss == D2R_MAP_MISS_FILL) {
                    mc_fill(c, dx, dy);
                    if (c->st) c->st->fills++;
                }
                continue;
            }
            long r = d2r_tile_blit_tile(c->dst, c->dst_bytes,
                                        (int32_t)dx, (int32_t)dy, tile,
                                        c->flip);
            if (r < 0) { c->err = (int)r; return 1; }
            c->total += r;
            if (c->st) c->st->tiles_drawn++;
        }
    }
    return 0;
}

long d2r_map_compose_multi(const d2r_ds1 *map,
                           const d2r_dt1 *const *tilesets,
                           uint32_t tileset_count,
                           d2r_surface *dst, size_t dst_bytes,
                           const d2r_map_compose_opts *opts,
                           d2r_map_compose_stats *stats) {
    if (!map || !dst) return -D2R_MAP_COMPOSE_ERR_ARG;
    if (tileset_count && !tilesets) return -D2R_MAP_COMPOSE_ERR_ARG;
    if (dst->pitch < dst->w) return -D2R_MAP_COMPOSE_ERR_PITCH;
    if (dst->w == 0 || dst->h == 0) return D2R_MAP_COMPOSE_OK;
    if (!dst->indices) return -D2R_MAP_COMPOSE_ERR_ARG;
    uint64_t span = ((uint64_t)dst->h - 1u) * dst->pitch + dst->w;
    if (span > (uint64_t)SIZE_MAX || span > (uint64_t)PTRDIFF_MAX)
        return -D2R_MAP_COMPOSE_ERR_OVERFLOW;
    if (span > (uint64_t)dst_bytes) return -D2R_MAP_COMPOSE_ERR_BOUNDS;

    d2r_map_compose_opts def;
    d2r_map_compose_opts_init(&def);
    const d2r_map_compose_opts *o = opts ? opts : &def;

    mc_ctx c;
    c.map = map;
    c.sets = tilesets;
    c.nsets = tileset_count;
    c.dst = dst;
    c.dst_bytes = dst_bytes;
    c.classes = o->classes ? o->classes : D2R_MAP_CLASSES_ALL;
    c.floor_mask = o->floor_mask ? o->floor_mask : D2R_MAP_STREAMS_ALL;
    c.wall_mask = o->wall_mask ? o->wall_mask : D2R_MAP_STREAMS_ALL;
    c.miss = o->miss;
    c.fill_index = o->fill_index;
    c.flip = o->flip;
    c.draw_hidden = o->draw_hidden;
    c.vx = o->view_x;
    c.vy = o->view_y;
    c.off_min = 0;
    c.off_max = 0;
    const int32_t offs[4] = { o->floor_y_offset, o->shadow_y_offset,
                              o->wall_y_offset, o->roof_y_offset };
    for (int k = 0; k < 4; k++) {
        if (offs[k] < c.off_min) c.off_min = offs[k];
        if (offs[k] > c.off_max) c.off_max = offs[k];
    }
    c.st = stats;
    c.total = 0;
    c.err = 0;
    if (c.st) {
        c.st->cells_considered = 0;
        c.st->tiles_drawn = 0;
        c.st->misses = 0;
        c.st->fills = 0;
        c.st->hidden_skipped = 0;
    }

    /* Class order FLOOR -> SHADOW -> WALL -> ROOF; streams in index
     * order inside a class; cells row-major (i, then j). */
    for (uint32_t s = 0; s < map->floor_count && s < D2R_DS1_MAX_FLOOR_LAYERS;
         s++) {
        if (!(c.floor_mask & (1u << s))) continue;
        if (mc_layer(&c, map->floor_words[s], NULL, D2R_DT1_ORIENT_FLOOR,
                     D2R_MAP_CLASS_FLOOR, 0, o->floor_y_offset))
            return c.err;
    }
    if (map->shadow_words &&
        mc_layer(&c, map->shadow_words, NULL, D2R_DT1_ORIENT_SHADOW,
                 D2R_MAP_CLASS_SHADOW, 0, o->shadow_y_offset))
        return c.err;
    for (uint32_t s = 0; s < map->wall_count && s < D2R_DS1_MAX_WALL_LAYERS;
         s++) {
        if (!(c.wall_mask & (1u << s))) continue;
        if (mc_layer(&c, map->wall_words[s], map->orient_words[s], -1,
                     D2R_MAP_CLASS_WALL, D2R_MAP_CLASS_WALL,
                     o->wall_y_offset))
            return c.err;
    }
    for (uint32_t s = 0; s < map->wall_count && s < D2R_DS1_MAX_WALL_LAYERS;
         s++) {
        if (!(c.wall_mask & (1u << s))) continue;
        if (mc_layer(&c, map->wall_words[s], map->orient_words[s], -1,
                     D2R_MAP_CLASS_ROOF, D2R_MAP_CLASS_ROOF,
                     o->roof_y_offset))
            return c.err;
    }
    return c.total;
}

long d2r_map_compose(const d2r_ds1 *map, const d2r_dt1 *tileset,
                     d2r_surface *dst, size_t dst_bytes,
                     const d2r_map_compose_opts *opts,
                     d2r_map_compose_stats *stats) {
    return d2r_map_compose_multi(map, &tileset, 1, dst, dst_bytes, opts,
                                 stats);
}
