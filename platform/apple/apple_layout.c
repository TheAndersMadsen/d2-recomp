#include "apple_layout.h"
#include <string.h>

d2r_apple_rect d2r_apple_layout_fit(d2r_apple_rect area, int game_w, int game_h) {
    d2r_apple_rect r = {area.x, area.y, 0, 0};
    if (area.w <= 0 || area.h <= 0 || game_w <= 0 || game_h <= 0) return r;
    long long w = area.w, h = (long long)area.w * game_h / game_w;
    if (h > area.h) { h = area.h; w = (long long)area.h * game_w / game_h; }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    r.w = (int)w; r.h = (int)h;
    r.x = area.x + (area.w - r.w) / 2;
    r.y = area.y + (area.h - r.h) / 2;
    return r;
}
/* Where `len` points go along a window `win` long of which `size` from `lo`
 * are safe: inside the safe part where they fit (at its start, or in its
 * middle with `spare` to both sides); else against the end that has less of
 * the window beyond the safe part, so that less of them lies there. */
static int place(int lo, int size, int win, int len, int spare) {
    if (len <= size) return size - len >= 2 * spare ? lo + (size - len) / 2 : lo;
    if (lo <= win - (lo + size)) return lo < win - len ? lo : win - len;
    return lo + size - len > 0 ? lo + size - len : 0;
}
int d2r_apple_layout_compute(const d2r_apple_layout_input *in, d2r_apple_layout *out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (!in || in->win_w <= 0 || in->win_h <= 0 || in->game_w <= 0 || in->game_h <= 0 ||
        in->win_w > 32768 || in->win_h > 32768 || in->game_w > 16384 || in->game_h > 16384)
        return 0;
    /* Clamp the safe area into the window; an unusable one means "all of it". */
    d2r_apple_rect safe = in->safe;
    if (safe.x < 0) { safe.w += safe.x; safe.x = 0; }
    if (safe.y < 0) { safe.h += safe.y; safe.y = 0; }
    if (safe.x + safe.w > in->win_w) safe.w = in->win_w - safe.x;
    if (safe.y + safe.h > in->win_h) safe.h = in->win_h - safe.y;
    if (safe.w <= 0 || safe.h <= 0) safe = (d2r_apple_rect){0, 0, in->win_w, in->win_h};
    out->safe = safe;
    if (!in->pads) {
        out->mode = D2R_APPLE_LAYOUT_PLAIN;
        out->game = d2r_apple_layout_fit(safe, in->game_w, in->game_h);
        return 1;
    }
    int right_edge = safe.x + safe.w, bottom = safe.y + safe.h;
    /* A deck below the picture, which hugs the top: only where a picture as
     * wide as the window leaves that much under it. */
    int deck_min = in->deck_min > 0 ? in->deck_min : D2R_APPLE_DECK_MIN;
    if (safe.h - deck_min >= 120 && safe.w >= 240) {
        d2r_apple_rect top = {safe.x, safe.y, safe.w, safe.h - deck_min};
        d2r_apple_rect game = d2r_apple_layout_fit(top, in->game_w, in->game_h);
        if (game.w == safe.w) {
            game.y = safe.y;
            out->mode = D2R_APPLE_LAYOUT_DECK;
            out->game = game;
            out->deck = (d2r_apple_rect){safe.x, game.y + game.h, safe.w, bottom - (game.y + game.h)};
            return 1;
        }
    }
    /* The picture as large as the window takes it; the controls float over
     * it, in the safe area. */
    d2r_apple_rect window = {0, 0, in->win_w, in->win_h};
    d2r_apple_rect game = d2r_apple_layout_fit(window, in->game_w, in->game_h);
    game.x = place(safe.x, safe.w, in->win_w, game.w, D2R_APPLE_MARGIN);
    game.y = place(safe.y, safe.h, in->win_h, game.h, 32768);
    int edge = safe.w / 4 < D2R_APPLE_EDGE ? safe.w / 4 : D2R_APPLE_EDGE;
    int beside = right_edge - (game.x + game.w);
    out->mode = D2R_APPLE_LAYOUT_OVER;
    out->game = game;
    out->left = (d2r_apple_rect){safe.x, safe.y, safe.w * 45 / 100, safe.h};
    out->right = beside >= edge ? (d2r_apple_rect){game.x + game.w, safe.y, beside, safe.h}
                                : (d2r_apple_rect){right_edge - edge, safe.y, edge, safe.h};
    return 1;
}
