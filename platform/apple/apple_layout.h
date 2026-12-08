#ifndef D2R_APPLE_LAYOUT_H
#define D2R_APPLE_LAYOUT_H
/* Where the game picture goes inside the window, and what room that leaves
 * for the touch controls. Pure integer geometry in window points; no SDL, no
 * UIKit. The control layer (apple_play.c) asks for it and places its keys in
 * the areas it gets back; the video backend draws the picture into `game`. */

typedef struct d2r_apple_rect { int x, y, w, h; } d2r_apple_rect;

enum {
    D2R_APPLE_LAYOUT_PLAIN = 0,   /* no controls: the picture fills the safe area */
    D2R_APPLE_LAYOUT_OVER = 1,    /* the picture as large as the window takes it;
                                     the controls float over it, and beside it
                                     where it leaves room */
    D2R_APPLE_LAYOUT_DECK = 2     /* picture on top, a deck of controls below it */
};
enum {
    D2R_APPLE_DECK_MIN = 236,     /* height a deck needs for stick, main button and two rows */
    D2R_APPLE_EDGE = 48,          /* width of the band of small keys at the right edge */
    D2R_APPLE_MARGIN = 96         /* room beside a centred picture that is worth having */
};

typedef struct d2r_apple_layout_input {
    int win_w, win_h;       /* window size */
    d2r_apple_rect safe;    /* usable area (notch, home indicator excluded) */
    int game_w, game_h;     /* shape of what is shown; only the aspect matters */
    int pads;               /* reserve room for the touch controls */
    int deck_min;           /* least deck height; 0 means D2R_APPLE_DECK_MIN */
} d2r_apple_layout_input;

typedef struct d2r_apple_layout {
    int mode;
    d2r_apple_rect safe;    /* the usable area, clamped into the window */
    d2r_apple_rect game;    /* aspect-fitted; OVER: it may run past the safe area */
    d2r_apple_rect deck;    /* DECK: everything under the picture; else empty */
    d2r_apple_rect left;    /* OVER: the part of the screen the left thumb owns, */
    d2r_apple_rect right;   /* and the band the small keys go down: the room
                               beside the picture, or its right edge where
                               there is none                                  */
} d2r_apple_layout;

/* A window that leaves room for a deck under a picture as wide as itself (an
 * upright one) gets the deck, all of it inside the safe area. Any other gets
 * the largest picture the window itself takes, edge to edge: under the home
 * indicator, and past a side inset where that is the price, on the side that
 * loses less. Along an axis where it fits inside the safe area it stays
 * there: at the top, and at the left unless there is room worth having on
 * both sides. The controls keep to the safe area. Returns 0 (and a zeroed
 * layout) for degenerate input, 1 otherwise. */
int d2r_apple_layout_compute(const d2r_apple_layout_input *in, d2r_apple_layout *out);
/* Largest game_w:game_h rectangle inside `area`, centred. */
d2r_apple_rect d2r_apple_layout_fit(d2r_apple_rect area, int game_w, int game_h);
#endif
