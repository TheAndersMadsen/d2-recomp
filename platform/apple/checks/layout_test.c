/* Where the picture goes and what room that leaves beside it
 * (apple_layout.h): pure geometry, checked on the screens the app meets and
 * on a sweep of every window in between. */
#include "apple_layout.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static int within(d2r_apple_rect in, d2r_apple_rect out) {
    return in.x >= out.x && in.y >= out.y && in.x + in.w <= out.x + out.w &&
           in.y + in.h <= out.y + out.h;
}
static int empty(d2r_apple_rect r) { return !r.x && !r.y && !r.w && !r.h; }
/* The picture keeps the game's shape to within the pixel that rounding costs. */
static int shaped(d2r_apple_rect r, int game_w, int game_h) {
    long long d = (long long)r.w * game_h - (long long)r.h * game_w;
    if (d < 0) d = -d;
    return r.w > 0 && r.h > 0 && d <= (game_w > game_h ? game_w : game_h);
}
static d2r_apple_layout compute_shape(int w, int h, int l, int t, int r, int b, int pads,
                                      int game_w, int game_h, int deck_min) {
    d2r_apple_layout_input in = {w, h, {l, t, w - l - r, h - t - b}, game_w, game_h, pads, deck_min};
    d2r_apple_layout out;
    assert(d2r_apple_layout_compute(&in, &out));
    const int deck_least = deck_min > 0 ? deck_min : D2R_APPLE_DECK_MIN;
    d2r_apple_rect safe = {l, t, w - l - r, h - t - b}, window = {0, 0, w, h};
    assert(out.safe.x == safe.x && out.safe.y == safe.y && out.safe.w == safe.w && out.safe.h == safe.h);
    assert(within(out.game, window) && shaped(out.game, game_w, game_h));
    switch (out.mode) {
    case D2R_APPLE_LAYOUT_PLAIN:
        assert(!pads && empty(out.deck) && empty(out.left) && empty(out.right));
        /* As large as the safe area allows: it touches two opposite edges. */
        assert(within(out.game, safe));
        assert(out.game.w == safe.w || out.game.h == safe.h);
        break;
    case D2R_APPLE_LAYOUT_DECK:
        assert(pads && empty(out.left) && empty(out.right) && within(out.game, safe));
        /* The picture hugs the top; the deck is everything under it. */
        assert(out.game.y == safe.y);
        assert(out.deck.x == safe.x && out.deck.w == safe.w);
        assert(out.deck.y == out.game.y + out.game.h);
        assert(out.deck.y + out.deck.h == safe.y + safe.h && out.deck.h >= deck_least);
        break;
    default: {
        assert(out.mode == D2R_APPLE_LAYOUT_OVER && pads && empty(out.deck));
        const int edge = safe.w / 4 < D2R_APPLE_EDGE ? safe.w / 4 : D2R_APPLE_EDGE;
        const int right_edge = safe.x + safe.w, bottom = safe.y + safe.h;
        /* As large as the window takes it. */
        assert(out.game.w == w || out.game.h == h);
        /* Inside the safe area along an axis where it fits there: at the
         * left, or in the middle with room worth having on both sides ... */
        if (out.game.w <= safe.w)
            assert(out.game.x == safe.x ||
                   (out.game.x - safe.x >= D2R_APPLE_MARGIN &&
                    right_edge - (out.game.x + out.game.w) >= D2R_APPLE_MARGIN));
        /* ... else against the side of the window that has less of it
         * beyond the safe area, or flush with the safe area on the other. */
        else if (l <= r) assert(out.game.x == l || out.game.x + out.game.w == w);
        else assert(out.game.x + out.game.w == right_edge || out.game.x == 0);
        if (out.game.h <= safe.h) assert(out.game.y == safe.y);
        else if (t <= b) assert(out.game.y == t || out.game.y + out.game.h == h);
        else assert(out.game.y + out.game.h == bottom || out.game.y == 0);
        /* The band of small keys: down the safe area at its right edge, the
         * room beside the picture where that is enough, else on the picture. */
        assert(out.right.x + out.right.w == right_edge && out.right.y == safe.y && out.right.h == safe.h);
        if (right_edge - (out.game.x + out.game.w) >= edge) assert(out.right.x == out.game.x + out.game.w);
        else assert(out.right.w == edge);
        /* The left thumb's part of the screen. */
        assert(out.left.x == safe.x && out.left.y == safe.y && out.left.h == safe.h);
        assert(out.left.w == safe.w * 45 / 100 && out.left.w * 2 <= safe.w);
        break;
    }
    }
    return out;
}
static d2r_apple_layout compute(int w, int h, int l, int t, int r, int b, int pads) {
    return compute_shape(w, h, l, t, r, b, pads, 800, 600, 0);
}

int main(void) {
    d2r_apple_layout out;
    /* Degenerate input: refused, and the result is all zeros. */
    d2r_apple_layout_input bad = {0, 600, {0, 0, 0, 600}, 800, 600, 1, 0};
    out.mode = 7; out.game.w = 9;
    assert(!d2r_apple_layout_compute(&bad, &out) && !out.game.w && !out.mode);
    assert(!d2r_apple_layout_compute(NULL, &out) && !d2r_apple_layout_compute(&bad, NULL));
    d2r_apple_layout_input huge = {40000, 600, {0, 0, 40000, 600}, 800, 600, 1, 0};
    assert(!d2r_apple_layout_compute(&huge, &out));

    /* The fit itself: largest rectangle of the game's shape, centred. */
    d2r_apple_rect fit = d2r_apple_layout_fit((d2r_apple_rect){10, 20, 400, 600}, 800, 600);
    assert(fit.x == 10 && fit.w == 400 && fit.h == 300 && fit.y == 170);
    fit = d2r_apple_layout_fit((d2r_apple_rect){0, 0, 1000, 300}, 800, 600);
    assert(fit.w == 400 && fit.h == 300 && fit.x == 300 && fit.y == 0);
    fit = d2r_apple_layout_fit((d2r_apple_rect){0, 0, 0, 300}, 800, 600);
    assert(!fit.w && !fit.h);

    /* No controls: the picture alone, as large as the safe area takes. */
    out = compute(800, 600, 0, 0, 0, 0, 0);
    assert(out.mode == D2R_APPLE_LAYOUT_PLAIN && out.game.w == 800 && out.game.h == 600);
    out = compute(844, 390, 47, 0, 47, 21, 0);
    assert(out.mode == D2R_APPLE_LAYOUT_PLAIN && out.game.h == 369 && out.game.w == 492);
    /* An unusable safe area means the whole window. */
    d2r_apple_layout_input odd = {800, 600, {900, 0, -5, 600}, 800, 600, 0, 0};
    assert(d2r_apple_layout_compute(&odd, &out) && out.game.w == 800 && out.game.h == 600);

    /* A phone held upright: full-width picture on top, the deck under it. */
    out = compute(390, 844, 0, 47, 0, 34, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_DECK);
    assert(out.game.x == 0 && out.game.y == 47 && out.game.w == 390 && out.game.h == 292);
    assert(out.deck.y == 339 && out.deck.h == 471);
    /* The simulator window this app is tuned in. */
    out = compute(466, 678, 42, 17, 42, 17, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_DECK && out.game.w == 382 && out.game.h == 286);
    assert(out.deck.h == 358);

    /* A phone on its side: the picture as high as the window, in the middle,
     * a margin on each side. */
    out = compute(844, 390, 47, 0, 47, 21, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.h == 390 && out.game.w == 520);
    assert(out.game.x == 162 && out.game.y == 0);
    assert(out.right.x == 682 && out.right.w == 115 && out.left.w == 337);
    /* A screen shaped nearly like the picture (a foldable opened out, on its
     * side): the picture has all of it but a strip, where the small keys go. */
    out = compute(890, 626, 0, 0, 0, 0, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.x == 0 && out.game.y == 0);
    assert(out.game.w == 834 && out.game.h == 626 && out.right.x == 834 && out.right.w == 56);
    /* The same folded, as its owner holds it: a camera in the lower right
     * corner costs the right 84 points, the home indicator the bottom 34. The
     * picture takes the whole height all the same, from the left edge, and
     * the keys go down its right-hand side, inside the safe area. */
    out = compute(678, 466, 0, 0, 84, 34, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.x == 0 && out.game.y == 0);
    assert(out.game.w == 621 && out.game.h == 466);
    assert(out.right.x == 546 && out.right.w == 48 && out.right.h == 432 && out.left.w == 267);
    /* With the camera on the other side the picture leans the other way. */
    out = compute(678, 466, 84, 0, 0, 34, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.x == 57 && out.game.w == 621);
    assert(out.right.x == 630 && out.right.w == 48);
    /* A tablet on its side: the picture to the left, a strip beside it. */
    out = compute(1180, 820, 0, 24, 0, 20, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.x == 0 && out.game.y == 0);
    assert(out.game.w == 1093 && out.game.h == 820 && out.right.x == 1093 && out.right.w == 87);
    assert(out.right.y == 24 && out.right.h == 776);
    /* A tablet upright: the deck again. */
    out = compute(820, 1180, 0, 24, 0, 20, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_DECK && out.game.w == 820 && out.game.h == 615);

    /* Too small for a deck: the picture has the window, the band of keys no
     * more than a quarter of it. */
    out = compute(300, 200, 0, 0, 0, 0, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.w == 266 && out.right.x == 252 && out.right.w == 48);
    out = compute(200, 150, 0, 0, 0, 0, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.w == 200 && out.right.w == 48);
    out = compute(120, 90, 0, 0, 0, 0, 1);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.w == 120 && out.right.w == 30);

    /* A zoomed panel (half the 640x480 image, 2:3) with the short key row a
     * panel needs: the picture takes nearly the whole upright phone. */
    out = compute_shape(390, 844, 0, 47, 0, 34, 1, 320, 480, 52);
    assert(out.mode == D2R_APPLE_LAYOUT_DECK && out.game.w == 390 && out.game.h == 585);
    assert(out.deck.h == 178);
    /* The same request on a phone on its side gains nothing: the height is
     * what limits it there. */
    out = compute_shape(844, 390, 47, 0, 47, 21, 1, 320, 480, 52);
    assert(out.mode == D2R_APPLE_LAYOUT_OVER && out.game.h == 390 && out.game.w == 260);

    /* Every window from a small phone to a large tablet, with insets. */
    unsigned long checked = 0, modes[4] = {0};
    for (int w = 200; w <= 1400; w += 37) {
        for (int h = 150; h <= 1400; h += 41) {
            for (int inset = 0; inset <= 60; inset += 20) {
                if (w - 2 * inset < 40 || h - inset < 40) continue;
                d2r_apple_layout a = compute(w, h, inset, inset / 2, inset, inset / 3, 1);
                d2r_apple_layout b = compute(w, h, inset, inset / 2, inset, inset / 3, 1);
                assert(a.mode == b.mode && a.game.w == b.game.w); /* no hidden state */
                ++modes[a.mode & 3];
                (void)compute(w, h, inset, inset / 2, inset, inset / 3, 0);
                (void)compute_shape(w, h, inset, inset / 2, inset, inset / 3, 1, 640, 480, 0);
                (void)compute_shape(w, h, inset, inset / 2, inset, inset / 3, 1, 320, 480, 52);
                ++checked;
            }
        }
    }
    assert(modes[D2R_APPLE_LAYOUT_DECK] && modes[D2R_APPLE_LAYOUT_OVER] && !modes[D2R_APPLE_LAYOUT_PLAIN]);
    printf("apple layout: PASS (refusals, fit, plain, deck on upright phone and tablet, the "
           "picture edge to edge on their sides, past an inset and when tiny, zoomed panel shape; %lu swept "
           "windows: %lu deck, %lu over)\n", checked, modes[D2R_APPLE_LAYOUT_DECK],
           modes[D2R_APPLE_LAYOUT_OVER]);
    return 0;
}
