/* asset_view.c — d2r_view: Diablo II assets through OUR native pipeline.
 *
 * Integration viewer for the recomp project: MPQ (or directory) ->
 * DC6/DCC decoder -> 8-bit indexed surface -> d2r_palette LUT ->
 * d2r_video_backend (SDL3 fallback backend; the Metal backend replaces the
 * same five hooks). See asset_view.h for usage and ASSET_VIEW.md for the
 * tiling / anchor / palette rules this encodes.
 *
 * Threading: unlike d2r_host there is no game thread here — the window AND
 * renderer live on the main thread (the renderer must be created on the
 * thread that draws; GL contexts are thread-affine, HOST.md §3).
 */
#include "asset_view.h"
#include "host_video.h"
#include "d2r/video_driver.h"
#include "d2r/d2pal.h"
#include "d2r/dc6.h"
#include "d2r/dcc.h"
#include "d2r/raster.h"

#include <SDL3/SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* MPQ support is the default build. -DD2R_VIEW_NO_MPQ drops the runtime
 * mpq dependency (--from-dir still works) — escape hatch for when
 * runtime/src/mpq.c is mid-edit by its owner; asset_view then refuses
 * --mpq-dir with a clear error instead of failing to link. */
#ifndef D2R_VIEW_NO_MPQ
#define D2R_VIEW_HAVE_MPQ 1
#include "d2r/mpq.h"
#else
#define D2R_VIEW_HAVE_MPQ 0
typedef struct d2r_mpq_stack d2r_mpq_stack;
enum { D2R_MPQ_OK = 0, D2R_MPQ_ERR_ARG = 1, D2R_MPQ_ERR_NOT_FOUND = 7 };
/* Stubs, so one build compiles with or without runtime/src/mpq.c. The
 * create stub always fails, which steers asset_src_init into the normal
 * error path with the message below. */
static int d2r_mpq_stack_create(d2r_mpq_stack **out) {
    (void)out;
    return D2R_MPQ_ERR_ARG;
}
static int d2r_mpq_stack_read(const d2r_mpq_stack *s, const char *name,
                              uint8_t **data_out, uint64_t *size_out) {
    (void)s;
    (void)name;
    (void)data_out;
    (void)size_out;
    return D2R_MPQ_ERR_ARG;
}
static void d2r_mpq_stack_destroy(d2r_mpq_stack *s) { (void)s; }
static const char *d2r_mpq_errstr(int e) {
    (void)e;
    return "MPQ support not built (rebuilt with -DD2R_VIEW_NO_MPQ); "
           "use --from-dir";
}
#endif

/* ------------------------------------------------------------------ *
 * Asset source: native MPQ stack, or a pre-extracted directory tree.
 * Lookups take game-style names ("data\global\ui\...") with case,
 * separator ('/' vs '\') and data\global-prefix tolerance.
 * ------------------------------------------------------------------ */

#define ASSET_MAX_CANDIDATES 5
#define ASSET_NAME_MAX 544 /* 511-byte name + "data/global/" + NUL */

typedef struct asset_src {
    int is_mpq;
    int patch_first;               /* MPQ mode: patch_d2 outranks the base */
    int trace;                     /* log name/size/crc32 of each read    */
    int read_failed;               /* last read: 1 archive error, 2 name
                                      too long; 0 = absent */
    d2r_mpq_stack *stack;          /* MPQ mode                            */
    char root[512];                /* dir mode                            */
    char **keys;                   /* dir mode: lowercase rel paths, '/'  */
    char **paths;                  /* dir mode: absolute paths            */
    size_t nkeys, keycap;
} asset_src;

static void str_lower_slash(char *s) {
    for (; *s; s++) {
        if (*s == '\\') *s = '/';
        else *s = (char)tolower((unsigned char)*s);
    }
}

static void asset_src_close(asset_src *s) {
    if (s->stack) d2r_mpq_stack_destroy(s->stack);
    for (size_t i = 0; i < s->nkeys; i++) {
        free(s->keys[i]);
        free(s->paths[i]);
    }
    free(s->keys);
    free(s->paths);
    memset(s, 0, sizeof *s);
}

/* ---- dir mode ---- */

static int dir_push(asset_src *s, const char *abs, const char *rel) {
    if (s->nkeys == s->keycap) {
        size_t cap = s->keycap ? s->keycap * 2 : 256;
        char **k = realloc(s->keys, cap * sizeof *k);
        if (!k) return 0;
        s->keys = k;
        char **p = realloc(s->paths, cap * sizeof *p);
        if (!p) return 0;
        s->paths = p;
        s->keycap = cap;
    }
    char *k = malloc(strlen(rel) + 1);
    char *a = malloc(strlen(abs) + 1);
    if (!k || !a) { free(k); free(a); return 0; }
    strcpy(k, rel);
    strcpy(a, abs);
    str_lower_slash(k);
    s->keys[s->nkeys] = k;
    s->paths[s->nkeys] = a;
    s->nkeys++;
    return 1;
}

static int dir_scan(asset_src *s, const char *root, const char *rel) {
    char abs[1024];
    if (snprintf(abs, sizeof abs, "%s/%s", root, rel) >= (int)sizeof abs)
        return 1; /* path too long: skip, not fatal */
    DIR *d = opendir(abs);
    if (!d) return 0;
    struct dirent *e;
    int ok = 1;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char childrel[1024], childabs[1024];
        if (snprintf(childrel, sizeof childrel, "%s%s%s", rel,
                     rel[0] ? "/" : "", e->d_name) >= (int)sizeof childrel)
            continue;
        if (snprintf(childabs, sizeof childabs, "%s/%s", abs, e->d_name) >=
            (int)sizeof childabs)
            continue;
        struct stat st;
        if (stat(childabs, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!dir_scan(s, root, childrel)) ok = 0;
        } else if (!dir_push(s, childabs, childrel)) {
            ok = 0;
        }
    }
    closedir(d);
    return ok;
}

/* ---- MPQ mode ---- */

#if D2R_VIEW_HAVE_MPQ
static int ascii_lower(int c) {
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

/* Locale-independent ASCII case-insensitive substring test. Compares in
 * place (no fixed-size lowered copy), so a long name cannot be truncated
 * into matching a different rule. `needle` must be lowercase. */
static int ascii_contains_ci(const char *hay, const char *needle) {
    for (; *hay; hay++) {
        size_t i = 0;
        while (needle[i] &&
               ascii_lower((unsigned char)hay[i]) == (unsigned char)needle[i])
            i++;
        if (!needle[i]) return 1;
    }
    return 0;
}

static int mpq_rank(const char *path, int patch_first) {
    /* Viewer priority: patch_d2 > d2exp > d2char > d2data; the stack is
     * pushed in ascending rank (later push wins lookups). patch_first=0
     * mounts the patch below every base archive (comparison/diagnostics).
     * Case-insensitive: retail installs ship Patch_D2.mpq, D2Exp.mpq, ... */
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    if (ascii_contains_ci(base, "patch")) return patch_first ? 40 : 5;
    if (ascii_contains_ci(base, "exp"))   return 30;
    if (ascii_contains_ci(base, "char"))  return 20;
    if (ascii_contains_ci(base, "data"))  return 10;
    return 15;
}

static int mpq_open_dir(asset_src *s, const char *dir, char *err, size_t errlen) {
    DIR *d = opendir(dir);
    if (!d) {
        snprintf(err, errlen, "opendir %s: %s", dir, strerror(errno));
        return 0;
    }
    char *names[64];
    int ranks[64];
    int n = 0;
    struct dirent *e;
    while (n < 64 && (e = readdir(d)) != NULL) {
        size_t len = strlen(e->d_name);
        if (len < 4 || strcasecmp(e->d_name + len - 4, ".mpq") != 0) continue;
        names[n] = malloc(len + 1);
        if (!names[n]) continue;
        strcpy(names[n], e->d_name);
        ranks[n] = mpq_rank(e->d_name, s->patch_first);
        n++;
    }
    closedir(d);
    /* insertion sort by rank (stable, tiny n) */
    for (int i = 1; i < n; i++) {
        char *nm = names[i];
        int rk = ranks[i];
        int j = i - 1;
        while (j >= 0 && ranks[j] > rk) {
            names[j + 1] = names[j];
            ranks[j + 1] = ranks[j];
            j--;
        }
        names[j + 1] = nm;
        ranks[j + 1] = rk;
    }
    int opened = 0;
    for (int i = 0; i < n; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        int prc = d2r_mpq_stack_push(s->stack, path);
        if (prc == D2R_MPQ_OK) {
            fprintf(stderr, "d2r_view: mounted %s (rank %d)\n", path, ranks[i]);
            opened++;
        } else {
            fprintf(stderr, "d2r_view: WARNING could not mount %s: %s\n",
                    path, d2r_mpq_errstr(prc));
        }
        free(names[i]);
    }
    if (!opened) {
        snprintf(err, errlen, "no readable .mpq in %s", dir);
        return 0;
    }
    return 1;
}
#endif /* D2R_VIEW_HAVE_MPQ */

static int asset_src_init(asset_src *s, int use_mpq, const char *dir,
                          int patch_first, int trace, char *err,
                          size_t errlen) {
    memset(s, 0, sizeof *s);
    s->is_mpq = use_mpq;
    s->patch_first = patch_first;
    s->trace = trace;
    if (use_mpq) {
        int crc = d2r_mpq_stack_create(&s->stack);
        if (crc != D2R_MPQ_OK) {
            snprintf(err, errlen, "%s", d2r_mpq_errstr(crc));
            return 0;
        }
#if D2R_VIEW_HAVE_MPQ
        if (!mpq_open_dir(s, dir, err, errlen)) {
            d2r_mpq_stack_destroy(s->stack);
            s->stack = NULL;
            return 0;
        }
#endif
    } else {
        snprintf(s->root, sizeof s->root, "%s", dir);
        if (!dir_scan(s, dir, "")) {
            snprintf(err, errlen, "failed to index %s", dir);
            asset_src_close(s);
            return 0;
        }
        fprintf(stderr, "d2r_view: indexed %zu files under %s\n",
                s->nkeys, dir);
    }
    return 1;
}

/* --trace-assets: one line per successful read so an archive run can be
 * compared byte-for-byte (size + CRC-32) against an independent extraction. */
static uint32_t crc32_ieee(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static void asset_trace(const asset_src *s, const char *name,
                        const uint8_t *data, size_t len) {
    if (s->trace)
        fprintf(stderr, "d2r_view: asset %s size=%zu crc32=%08" PRIx32 "\n",
                name, len, crc32_ieee(data, len));
}

/* Why the last asset_src_read returned NULL (the archive error itself was
 * already printed with the asset name). */
static const char *asset_src_why(const asset_src *s) {
    if (s->read_failed == 2) return "rejected: name too long (max 511 bytes)";
    return s->read_failed ? "unreadable (archive error above)" : "not found";
}

/* Generate separator/case-normalized candidate names and try them. */
static uint8_t *asset_src_read(asset_src *s, const char *name, size_t *len_out) {
    char canon[512];
    s->read_failed = 0;
    /* A truncated name could resolve to a different file: reject instead. */
    if (strlen(name) >= sizeof canon) {
        s->read_failed = 2;
        return NULL;
    }
    memcpy(canon, name, strlen(name) + 1);
    str_lower_slash(canon); /* canonical: lowercase, '/' separators */
    const char *strip_prefix[] = { "", "data/global/", "data/" };
    char cands[ASSET_MAX_CANDIDATES][ASSET_NAME_MAX];
    int ncand = 0;
    for (int i = 0; i < 3; i++) {
        size_t pl = strlen(strip_prefix[i]);
        if (pl && strncmp(canon, strip_prefix[i], pl) != 0) continue;
        const char *rest = canon + pl;
        for (int pfx = 0; pfx < 2; pfx++) {
            static const char *add_prefix[2] = { "", "data/global/" };
            if (pl && pfx == 1) continue; /* stripped + re-added is the same */
            snprintf(cands[ncand], sizeof cands[0], "%s%s", add_prefix[pfx],
                     rest); /* canon < 512 + 12-byte prefix always fits */
            ncand++;
        }
    }
    for (int i = 0; i < ncand; i++) {
        const char *q = cands[i];
        if (s->is_mpq) {
            char back[ASSET_NAME_MAX];
            size_t ql = strlen(q);
            if (ql >= sizeof back) continue;
            memcpy(back, q, ql + 1);
            for (char *p = back; *p; p++)
                if (*p == '/') *p = '\\';
            uint8_t *data = NULL;
            uint64_t sz = 0;
            int rc = d2r_mpq_stack_read(s->stack, back, &data, &sz);
            if (rc == D2R_MPQ_OK) {
                if (sz > SIZE_MAX) { /* cannot be addressed on this host */
                    free(data);
                    s->read_failed = 1;
                    return NULL;
                }
                *len_out = (size_t)sz;
                asset_trace(s, back, data, (size_t)sz);
                return data;
            }
            /* Only NOT_FOUND may fall through to another spelling. A codec,
             * truncation or unsupported-patch error is the answer: report
             * it here rather than let the caller call the file absent. */
            if (rc != D2R_MPQ_ERR_NOT_FOUND) {
                fprintf(stderr, "d2r_view: %s: %s\n", back,
                        d2r_mpq_errstr(rc));
                s->read_failed = 1;
                return NULL;
            }
        } else {
            for (size_t k = 0; k < s->nkeys; k++) {
                if (!strcmp(s->keys[k], q)) {
                    FILE *f = fopen(s->paths[k], "rb");
                    long sz = -1;
                    if (f && fseek(f, 0, SEEK_END) == 0) sz = ftell(f);
                    uint8_t *data = NULL;
                    if (sz >= 0 && fseek(f, 0, SEEK_SET) == 0)
                        data = malloc((size_t)sz + 1);
                    if (!data || fread(data, 1, (size_t)sz, f) != (size_t)sz) {
                        fprintf(stderr, "d2r_view: cannot read %s\n",
                                s->paths[k]);
                        s->read_failed = 1;
                        free(data);
                        if (f) fclose(f);
                        return NULL;
                    }
                    data[sz] = 0; /* binary-safe terminator, like mpq.h */
                    fclose(f);
                    *len_out = (size_t)sz;
                    asset_trace(s, q, data, (size_t)sz);
                    return data;
                }
            }
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ *
 * Drawing: 8-bit index blits into the surface. Index 0 = transparent.
 * ------------------------------------------------------------------ */

static int pixel_bytes(uint32_t w, uint32_t h, size_t *bytes) {
    uint64_t area = (uint64_t)w * h;
    if (!area || area > SIZE_MAX || area > PTRDIFF_MAX) {
        fprintf(stderr, "d2r_view: unrepresentable pixel buffer %ux%u\n", w, h);
        return 0;
    }
    *bytes = (size_t)area;
    return 1;
}

static int placement_i32(int64_t x, int64_t y, int32_t *dx, int32_t *dy) {
    if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX) {
        fprintf(stderr, "d2r_view: placement outside int32 range\n");
        return 0;
    }
    *dx = (int32_t)x;
    *dy = (int32_t)y;
    return 1;
}

static int blit_indices(d2r_surface *dst, size_t dst_bytes,
                         const uint8_t *px, size_t src_bytes,
                         uint32_t w, uint32_t h, int64_t x, int64_t y) {
    int32_t dx, dy;
    if (!placement_i32(x, y, &dx, &dy)) return 0;
    d2r_surface src = { w, h, w, (uint8_t *)px };
    d2r_raster_rect rect = { 0, 0, w, h };
    d2r_raster_blit_options options = { NULL, 1, 0 };
    int rc = d2r_raster_blit(dst, dst_bytes, dx, dy, &src, src_bytes,
                             &rect, &options);
    if (rc != D2R_RASTER_OK)
        fprintf(stderr, "d2r_view: raster blit failed (error %d)\n", rc);
    return rc == D2R_RASTER_OK;
}

static int draw_dc6_at(d2r_surface *dst, size_t dst_bytes, const d2r_dc6 *d,
                       uint32_t f, int64_t x, int64_t y) {
    const d2r_dc6_frame *fr = &d->frames[f];
    size_t bytes;
    if (!pixel_bytes(fr->width, fr->height, &bytes) || bytes > LONG_MAX)
        return 0;
    uint8_t *px = malloc(bytes);
    if (!px) {
        fprintf(stderr, "d2r_view: frame %u: out of memory\n", f);
        return 0;
    }
    long rc = d2r_dc6_decode_frame(d, f, px, bytes);
    int ok = rc >= 0;
    if (!ok)
        fprintf(stderr, "d2r_view: frame %u decode failed: %s\n", f,
                d2r_dc6_errstr((int)rc));
    else
        ok = blit_indices(dst, dst_bytes, px, bytes, fr->width, fr->height,
                           x, y);
    free(px);
    return ok;
}

/* Compose DC6 frames as a tile sheet, row-major, wrapping at the right
 * edge. This is how D2 stores 800x600 UI screens: 12 tiles of 256x256 /
 * 32x256 / 256x88 in pointer order (rows: 4x256, 4x256, 4x88). */
static int draw_dc6_sheet(d2r_surface *dst, size_t dst_bytes,
                          const d2r_dc6 *d) {
    int64_t x = 0, y = 0, rowh = 0;
    for (uint32_t f = 0; f < d->frame_count; f++) {
        const d2r_dc6_frame *fr = &d->frames[f];
        int64_t w = fr->width, h = fr->height;
        if (f > 0 && x + w > dst->w) {
            x = 0;
            y += rowh;
            rowh = 0;
        }
        if (!draw_dc6_at(dst, dst_bytes, d, f, x, y)) return 0;
        /* Parser caps bound the whole cursor walk well within int64. */
        x += w;
        if (h > rowh) rowh = h;
    }
    return 1;
}

static int draw_dc6_frame(d2r_surface *dst, size_t dst_bytes,
                          const d2r_dc6 *d, uint32_t f) {
    const d2r_dc6_frame *fr = &d->frames[f];
    return draw_dc6_at(dst, dst_bytes, d, f,
                        ((int64_t)dst->w - fr->width) / 2,
                        ((int64_t)dst->h - fr->height) / 2);
}

/* DCC: draw frame `f` of an already-decoded direction, centered. The
 * frame bitmap is direction-box-relative (min_x/min_y); screen placement
 * is game-context, so a viewer centers the box. */
static int draw_dcc_frame(d2r_surface *dst, size_t dst_bytes,
                          const d2r_dcc_dir *dir, uint32_t f) {
    const d2r_dcc_frame *fr = &dir->frames[f];
    size_t bytes;
    if (!pixel_bytes(fr->box_w, fr->box_h, &bytes)) return 0;
    return blit_indices(dst, dst_bytes, fr->pixels, bytes,
                         fr->box_w, fr->box_h,
                         ((int64_t)dst->w - fr->box_w) / 2,
                         ((int64_t)dst->h - fr->box_h) / 2);
}

/* ------------------------------------------------------------------ *
 * The composed LoD backdrop/logo scene (extracted assets visually checked;
 * original runtime draw calls unverified — see docs/platform/ASSET_VIEW.md).
 * ------------------------------------------------------------------ */

#define MENU_BG      "data/global/ui/FrontEnd/gameselectscreenEXP.dc6"
#define MENU_BLACK_L "data/global/ui/FrontEnd/D2logoBlackLeft.DC6"
#define MENU_BLACK_R "data/global/ui/FrontEnd/D2logoBlackRight.DC6"
#define MENU_FIRE_L  "data/global/ui/FrontEnd/D2logoFireLeft.DC6"
#define MENU_FIRE_R  "data/global/ui/FrontEnd/D2logoFireRight.DC6"
#define MENU_LOGO_AX 400   /* logo anchor: bottom = ay + oy, left half    */
#define MENU_LOGO_AY 118   /* starts at ax-169, right half ends ax+168    */

/* DC6 offsets: (ox,oy) anchor the image's BOTTOM at draw position + oy.
 * top-left = (ax + ox, ay + oy - h + 1). */
static int dc6_anchor_top_left(const d2r_dc6_frame *fr, int32_t ax,
                               int32_t ay, int32_t *dx, int32_t *dy) {
    return placement_i32((int64_t)ax + fr->offset_x,
                          (int64_t)ay + fr->offset_y - fr->height + 1,
                          dx, dy);
}

static int draw_menu_bg(d2r_surface *dst, size_t dst_bytes, asset_src *src) {
    size_t len = 0;
    uint8_t *bytes = asset_src_read(src, MENU_BG, &len);
    if (!bytes) {
        fprintf(stderr, "d2r_view: menu background %s %s\n", MENU_BG,
                asset_src_why(src));
        return 0;
    }
    d2r_dc6 d = {0};
    int rc = d2r_dc6_parse(&d, bytes, len);
    int ok = rc == D2R_DC6_OK;
    if (!ok)
        fprintf(stderr, "d2r_view: %s: %s\n", MENU_BG, d2r_dc6_errstr(rc));
    else
        ok = draw_dc6_sheet(dst, dst_bytes, &d);
    d2r_dc6_free(&d);
    free(bytes);
    return ok;
}

static int draw_logo_half(d2r_surface *dst, size_t dst_bytes, asset_src *src,
                          const char *path, int32_t ax, int32_t ay,
                          uint64_t frame) {
    size_t len = 0;
    uint8_t *bytes = asset_src_read(src, path, &len);
    if (!bytes) {
        fprintf(stderr, "d2r_view: required logo %s %s\n", path,
                asset_src_why(src));
        return 0;
    }
    d2r_dc6 d = {0};
    int rc = d2r_dc6_parse(&d, bytes, len);
    int ok = rc == D2R_DC6_OK;
    if (!ok) {
        fprintf(stderr, "d2r_view: %s: %s\n", path, d2r_dc6_errstr(rc));
    } else {
        uint32_t f = (uint32_t)(frame % d.frame_count);
        int32_t dx, dy;
        ok = dc6_anchor_top_left(&d.frames[f], ax, ay, &dx, &dy);
        if (ok) ok = draw_dc6_at(dst, dst_bytes, &d, f, dx, dy);
    }
    d2r_dc6_free(&d);
    free(bytes);
    return ok;
}

static int draw_menu_scene(d2r_surface *dst, size_t dst_bytes,
                           asset_src *src, uint64_t tick) {
    /* All five assets are required for a complete composition. Fail before
     * upload/present/screenshot if any read, parse, decode or blit fails.
     * Draw the black silhouette first, then the fire animation over it. */
    return draw_menu_bg(dst, dst_bytes, src) &&
        draw_logo_half(dst, dst_bytes, src, MENU_BLACK_L,
                        MENU_LOGO_AX, MENU_LOGO_AY, 0) &&
        draw_logo_half(dst, dst_bytes, src, MENU_BLACK_R,
                        MENU_LOGO_AX, MENU_LOGO_AY, 0) &&
        draw_logo_half(dst, dst_bytes, src, MENU_FIRE_L,
                        MENU_LOGO_AX, MENU_LOGO_AY, tick) &&
        draw_logo_half(dst, dst_bytes, src, MENU_FIRE_R,
                        MENU_LOGO_AX, MENU_LOGO_AY, tick);
}

/* ------------------------------------------------------------------ *
 * main
 * ------------------------------------------------------------------ */

typedef struct view_cfg {
    int         use_mpq;
    const char *dir;
    enum { SCENE_MENU, SCENE_DC6, SCENE_DCC } scene;
    const char *asset;             /* dc6/dcc path                       */
    int         have_frame;
    uint32_t    frame;
    int         have_dirnum;
    uint32_t    dirnum;
    int         anim;
    const char *palette;           /* NULL = act1 default                */
    int         game_w, game_h;
    int         win_w, win_h;
    int         fps;
    int         vsync;
    uint64_t    frame_limit;       /* 0 = interactive, no frame limit     */
    const char *shot;
    int         patch_first;       /* --mpq-priority patch (default)      */
    int         trace_assets;      /* --trace-assets                      */
} view_cfg;

static void usage(FILE *out, const char *argv0) {
    fprintf(out,
        "usage: %s (--mpq-dir DIR | --from-dir DIR)\n"
        "          (--menu | (--dc6 PATH [--frame N]) |\n"
        "           (--dcc PATH --dir D [--anim]))\n"
        "          [--palette NAME|FILE.dat] [--mode WxH]\n"
        "          [--frames N] [--screenshot FILE.ppm]\n"
        "          [--window WxH] [--fps N] [--novsync]\n"
        "          [--mpq-priority patch|base] [--trace-assets]\n",
        argv0);
}

/* SDL backend surface dimensions are capped at 16384. Use the same bound
 * for the window, keeping allocation/pitch arithmetic representable. */
#define VIEW_MAX_DIM 16384u

static int parse_number(const char *s, uintmax_t max, uintmax_t *out,
                         char **end) {
    const char *digits = *s == '+' ? s + 1 : s;
    if (*digits < '0' || *digits > '9') return 0;
    errno = 0;
    uintmax_t n = strtoumax(s, end, 10);
    if (errno == ERANGE || n > max) return 0;
    *out = n;
    return 1;
}

static int parse_uint(const char *s, uintmax_t max, uintmax_t *out) {
    char *end;
    return parse_number(s, max, out, &end) && *end == '\0';
}

static int parse_dimensions(const char *s, int *w, int *h) {
    char *end;
    uintmax_t x, y;
    if (!parse_number(s, VIEW_MAX_DIM, &x, &end) || !x || *end != 'x' ||
        !parse_uint(end + 1, VIEW_MAX_DIM, &y) || !y) return 0;
    *w = (int)x;
    *h = (int)y;
    return 1;
}

static int invalid_value(const char *argv0, const char *option,
                          const char *value) {
    fprintf(stderr, "d2r_view: invalid %s value: %s\n", option, value);
    usage(stderr, argv0);
    return 2;
}

static int parse_args(int argc, char **argv, view_cfg *c) {
    memset(c, 0, sizeof *c);
    c->fps = 30; /* menu fire / DCC cadence */
    c->vsync = 1;
    c->patch_first = 1;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        uintmax_t number;
        if (!strcmp(a, "--mpq-dir") || !strcmp(a, "--from-dir")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            c->use_mpq = !strcmp(a, "--mpq-dir");
            c->dir = argv[i];
        } else if (!strcmp(a, "--menu")) {
            c->scene = SCENE_MENU;
        } else if (!strcmp(a, "--dc6") || !strcmp(a, "--dcc")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            c->scene = !strcmp(a, "--dc6") ? SCENE_DC6 : SCENE_DCC;
            c->asset = argv[i];
        } else if (!strcmp(a, "--frame")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!parse_uint(argv[i], UINT32_MAX, &number))
                return invalid_value(argv[0], a, argv[i]);
            c->have_frame = 1;
            c->frame = (uint32_t)number;
        } else if (!strcmp(a, "--dir")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!parse_uint(argv[i], UINT32_MAX, &number))
                return invalid_value(argv[0], a, argv[i]);
            c->have_dirnum = 1;
            c->dirnum = (uint32_t)number;
        } else if (!strcmp(a, "--anim")) {
            c->anim = 1;
        } else if (!strcmp(a, "--palette")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            c->palette = argv[i];
        } else if (!strcmp(a, "--mode")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!parse_dimensions(argv[i], &c->game_w, &c->game_h))
                return invalid_value(argv[0], a, argv[i]);
        } else if (!strcmp(a, "--window")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!parse_dimensions(argv[i], &c->win_w, &c->win_h))
                return invalid_value(argv[0], a, argv[i]);
        } else if (!strcmp(a, "--frames")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!parse_uint(argv[i], UINT64_MAX, &number))
                return invalid_value(argv[0], a, argv[i]);
            c->frame_limit = (uint64_t)number;
        } else if (!strcmp(a, "--screenshot")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            c->shot = argv[i];
        } else if (!strcmp(a, "--fps")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!parse_uint(argv[i], INT_MAX, &number))
                return invalid_value(argv[0], a, argv[i]);
            c->fps = (int)number;
        } else if (!strcmp(a, "--novsync")) {
            c->vsync = 0;
        } else if (!strcmp(a, "--mpq-priority")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!strcmp(argv[i], "patch")) c->patch_first = 1;
            else if (!strcmp(argv[i], "base")) c->patch_first = 0;
            else return invalid_value(argv[0], a, argv[i]);
        } else if (!strcmp(a, "--trace-assets")) {
            c->trace_assets = 1;
        } else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            usage(stdout, argv[0]);
            exit(0);
        } else {
            fprintf(stderr, "d2r_view: unknown option: %s\n", a);
            usage(stderr, argv[0]);
            return 2;
        }
    }
    if (!c->dir) {
        fprintf(stderr, "d2r_view: one of --mpq-dir/--from-dir is required\n");
        usage(stderr, argv[0]);
        return 2;
    }
    if (c->scene == SCENE_MENU && (c->have_frame || c->anim ||
                                   c->have_dirnum)) {
        fprintf(stderr, "d2r_view: --frame/--dir/--anim do not apply to --menu\n");
        return 2;
    }
    if (c->scene == SCENE_DCC && !c->have_dirnum) {
        fprintf(stderr, "d2r_view: --dcc requires --dir D\n");
        return 2;
    }
    if (c->game_w <= 0) { c->game_w = 800; }
    if (c->game_h <= 0) { c->game_h = 600; }
    if (c->win_w <= 0)  { c->win_w = c->game_w; }  /* 1x: screenshots are */
    if (c->win_h <= 0)  { c->win_h = c->game_h; }  /* exactly mode-sized  */
    return 0;
}

static int load_palette(asset_src *src, const char *spec, d2r_palette *pal) {
    char query[512];
    if (spec && strlen(spec) > 4 &&
        !strcasecmp(spec + strlen(spec) - 4, ".dat")) {
        snprintf(query, sizeof query, "%s", spec);
    } else {
        snprintf(query, sizeof query, "data/global/palette/%s/pal.dat",
                 spec ? spec : "act1");
    }
    size_t len = 0;
    uint8_t *bytes = asset_src_read(src, query, &len);
    if (!bytes) {
        fprintf(stderr, "d2r_view: palette %s %s\n", query,
                asset_src_why(src));
        return 0;
    }
    int rc = d2r_pal_from_dat(pal, bytes, len);
    if (rc != D2R_PAL_OK)
        fprintf(stderr, "d2r_view: palette %s: %s\n", query,
                d2r_pal_errstr(rc));
    free(bytes);
    return rc == D2R_PAL_OK;
}

int d2r_view_main(int argc, char **argv) {
    view_cfg cfg;
    int prc = parse_args(argc, argv, &cfg);
    if (prc) return prc;

    asset_src src = {0};
    d2r_palette pal;
    /* Initialize every owner before setup so all errors share cleanup.
     * Parsed headers borrow bytes: free owners before those buffers. */
    d2r_dc6 dc6 = {0};
    uint8_t *dc6_bytes = NULL;
    d2r_dcc dcc = {0};
    uint8_t *dcc_bytes = NULL;
    d2r_dcc_dir dcc_dir = {0};
    uint32_t scene_frames = 1;
    d2r_sdl_video *video = NULL;
    d2r_video_backend *vb = NULL;
    int handle = 0;
    uint8_t *idx = NULL;
    uint32_t *shadow = NULL;
    int result = 1;
    char err[256];
    if (!asset_src_init(&src, cfg.use_mpq, cfg.dir, cfg.patch_first,
                        cfg.trace_assets, err, sizeof err)) {
        fprintf(stderr, "d2r_view: asset source: %s\n", err);
        goto cleanup;
    }
    if (!load_palette(&src, cfg.palette, &pal)) goto cleanup;

    if (cfg.scene == SCENE_DC6) {
        size_t len = 0;
        dc6_bytes = asset_src_read(&src, cfg.asset, &len);
        if (!dc6_bytes) {
            fprintf(stderr, "d2r_view: %s %s\n", cfg.asset,
                    asset_src_why(&src));
            goto cleanup;
        }
        int rc = d2r_dc6_parse(&dc6, dc6_bytes, len);
        if (rc != D2R_DC6_OK) {
            fprintf(stderr, "d2r_view: %s: %s\n", cfg.asset,
                    d2r_dc6_errstr(rc));
            goto cleanup;
        }
        fprintf(stderr, "d2r_view: %s: %u dir(s) x %u frame(s)\n", cfg.asset,
                dc6.directions, dc6.frames_per_direction);
        if (cfg.have_frame && cfg.frame >= dc6.frame_count) {
            fprintf(stderr, "d2r_view: frame %u out of range (%u)\n",
                    cfg.frame, dc6.frame_count);
            goto cleanup;
        }
    } else if (cfg.scene == SCENE_DCC) {
        size_t len = 0;
        dcc_bytes = asset_src_read(&src, cfg.asset, &len);
        if (!dcc_bytes) {
            fprintf(stderr, "d2r_view: %s %s\n", cfg.asset,
                    asset_src_why(&src));
            goto cleanup;
        }
        int rc = d2r_dcc_parse(&dcc, dcc_bytes, len);
        if (rc != D2R_DCC_OK) {
            fprintf(stderr, "d2r_view: %s: %s\n", cfg.asset,
                    d2r_dcc_errstr(rc));
            goto cleanup;
        }
        if (cfg.dirnum >= dcc.directions) {
            fprintf(stderr, "d2r_view: direction %u out of range (%u)\n",
                    cfg.dirnum, dcc.directions);
            goto cleanup;
        }
        rc = d2r_dcc_decode_direction(&dcc, cfg.dirnum, &dcc_dir);
        if (rc != D2R_DCC_OK) {
            fprintf(stderr, "d2r_view: %s dir %u: %s\n", cfg.asset,
                    cfg.dirnum, d2r_dcc_errstr(rc));
            goto cleanup;
        }
        fprintf(stderr,
                "d2r_view: %s dir %u: %u frames, box %ux%u, streams %s\n",
                cfg.asset, cfg.dirnum, dcc_dir.frames_per_direction,
                dcc_dir.width, dcc_dir.height,
                dcc_dir.streams_exact ? "EXACT" : "inexact");
        scene_frames = dcc_dir.frames_per_direction;
    }

    video = d2r_sdl_video_create("d2r_view", cfg.game_w, cfg.game_h,
                                 cfg.win_w, cfg.win_h, err, sizeof err);
    if (!video) {
        fprintf(stderr, "d2r_view: video init failed: %s\n", err);
        goto cleanup;
    }
    if (!d2r_sdl_video_init_renderer(video, cfg.vsync, err, sizeof err)) {
        fprintf(stderr, "d2r_view: renderer init failed: %s\n", err);
        goto cleanup;
    }
    vb = d2r_sdl_video_backend(video);

    size_t idx_bytes;
    if (!pixel_bytes((uint32_t)cfg.game_w, (uint32_t)cfg.game_h, &idx_bytes) ||
        idx_bytes > SIZE_MAX / sizeof *shadow ||
        idx_bytes > PTRDIFF_MAX / sizeof *shadow) goto cleanup;
    idx = malloc(idx_bytes);
    shadow = malloc(sizeof *shadow * idx_bytes);
    if (!idx || !shadow) {
        fprintf(stderr, "d2r_view: out of memory\n");
        goto cleanup;
    }
    d2r_surface s;
    d2r_surface_init(&s, (uint32_t)cfg.game_w, (uint32_t)cfg.game_h,
                     (uint32_t)cfg.game_w, idx);

    handle = vb->create_surface(vb->ctx, s.w, s.h);
    if (!handle) {
        fprintf(stderr, "d2r_view: backend refused %ux%u\n", s.w, s.h);
        goto cleanup;
    }

    d2r_dirty_batch dirty;
    d2r_dirty_init(&dirty, 8);

    uint64_t next_tick = SDL_GetTicks();
    uint64_t frame = 0;
    result = 0;
    while (!cfg.frame_limit || frame < cfg.frame_limit) {
        /* The viewer owns SDL on this main thread; pump even finite runs. */
        SDL_Event event;
        int quit = 0;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                (event.type == SDL_EVENT_KEY_DOWN &&
                 event.key.key == SDLK_ESCAPE)) quit = 1;
        }
        if (quit) break;

        uint64_t anim_frame = cfg.fps > 0 ? frame : 0;
        memset(idx, 0, idx_bytes);
        int drawn = 0;
        switch (cfg.scene) {
        case SCENE_MENU:
            drawn = draw_menu_scene(&s, idx_bytes, &src, anim_frame);
            break;
        case SCENE_DC6:
            if (cfg.have_frame)
                drawn = draw_dc6_frame(&s, idx_bytes, &dc6, cfg.frame);
            else
                drawn = draw_dc6_sheet(&s, idx_bytes, &dc6);
            break;
        case SCENE_DCC: {
            uint32_t f = cfg.anim ? (uint32_t)(anim_frame % scene_frames) : 0;
            drawn = draw_dcc_frame(&s, idx_bytes, &dcc_dir, f);
            break;
        }
        }
        if (!drawn) {
            fprintf(stderr, "d2r_view: scene draw failed; screenshot skipped\n");
            result = 1;
            break;
        }

        vb->set_palette(vb->ctx, &pal);
        d2r_rect full = { 0, 0, s.w, s.h };
        d2r_palette_apply_rect(&pal, &s, shadow, s.w, &full);
        d2r_dirty_add(&dirty, &full);
        d2r_dirty_flush(&dirty, vb, handle, shadow, s.w);
        vb->present(vb->ctx, handle);

        if (cfg.shot && cfg.frame_limit &&
            frame == cfg.frame_limit - 1) {
            if (!d2r_sdl_video_save_screenshot(video, cfg.shot)) {
                fprintf(stderr, "d2r_view: screenshot failed\n");
                result = 1;
            }
        }
        frame++;
        if (cfg.fps > 0) {
            next_tick += 1000u / (uint32_t)cfg.fps;
            uint64_t now = SDL_GetTicks();
            if (next_tick > now) SDL_Delay((uint32_t)(next_tick - now));
            else next_tick = now;
        }
    }

cleanup:
    if (handle) vb->destroy_surface(vb->ctx, handle);
    if (video) {
        d2r_sdl_video_shutdown_renderer(video);
        d2r_sdl_video_destroy(video);
    }
    d2r_dc6_free(&dc6);
    d2r_dcc_dir_free(&dcc_dir);
    d2r_dcc_free(&dcc);
    free(dc6_bytes);
    free(dcc_bytes);
    free(idx);
    free(shadow);
    asset_src_close(&src);
    return result;
}

#ifdef D2R_VIEW_STANDALONE
int main(int argc, char **argv) {
    return d2r_view_main(argc, argv);
}
#endif
