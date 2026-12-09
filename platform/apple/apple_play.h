#ifndef D2R_APPLE_PLAY_H
#define D2R_APPLE_PLAY_H
/* The control layer: what a touch or a controller button means.
 *
 * The game was made for a mouse: left click to walk, attack, talk and pick
 * up, right click for the second skill, the cursor resting on things to read
 * them. This layer turns thumbs into that. It reads what the game shows
 * (game_control.h snapshots: which screens are open, where the hero, the
 * enemies, the loot and the townspeople are) and drives the cursor, the two
 * mouse buttons, a few keys and the game's choice of target through
 * d2r_apple_controls. What it does depends on what is on screen:
 *
 *   FRONT    no hero yet (title, character screens): a touch is the cursor
 *            with the left button down, as before.
 *   WORLD    a stick walks (left button held away from the hero, clicking
 *            the ground and nothing else). The main button holds the left
 *            button on the nearest enemy; with nobody to fight it talks to
 *            or opens whatever stands next to the hero instead, and says
 *            so. A cast key selects its skill and holds the right button on
 *            that enemy (drag off the key to aim by hand). While loot lies
 *            near, its labels show by themselves and a pick-up key takes
 *            the nearest piece, and the next for as long as it is held. The
 *            belt keys show what each would drink; a tap on a slot of the
 *            game's own belt drinks from it, and one on its life or mana
 *            globe drinks the first potion of that kind. A touch on the
 *            picture still clicks there, and one that lands beside
 *            something small is given to it; where the stick's part of the
 *            screen lies over the picture, a tap is such a click and
 *            anything longer the stick.
 *   PANEL    inventory, stash, shop, skill tree and the like, with the
 *            whole picture in sight as the game shows it: a touch moves
 *            the cursor so the game shows what is under it. A tap clicks,
 *            except on an item, where it only reads; tap the item again
 *            to lift it, drag it to move it, press long to use it (right
 *            click). On an upright phone Zoom fills the picture with the
 *            open half.
 *   MENU     the game's own lists (pause menu, talking to someone): Up,
 *            Down, Select and Back keys; taps still click.
 *   PICKER   the skill fly-out: slide to read, lift to choose, or tap an F
 *            key to bind the skill under the cursor to it.
 *   TEXT     the chat line: the keyboard comes up.
 *
 * It also decides where its controls are (the HUD below) so that one piece
 * of code knows both where a key is drawn and where it is touched. Renderers
 * (UIKit in apple_platform.m, SDL in apple_ui.c) only draw the HUD.
 *
 * Where the controls go follows the window (apple_layout.h). Upright, they
 * fill the deck under the picture. Otherwise the picture is as large as the
 * window takes it and the controls are few and lie on it, see-through: under
 * the right thumb the main button with four cast keys on an arc around it
 * and a pick-up key that is only there while loot is; up the right edge the
 * belt, and over it menu, inventory, map and a fly-out with the rest; under
 * the left thumb a stick that comes to wherever the thumb lands. Where the
 * game's own globes can be reached, the stick's ring rests around the life
 * globe and the main button is the mana globe -- both drawn hollow, so that
 * the globes still show what they show. With a panel open its keys keep off
 * it: Close and Shift on the two globes, the rest down the side the world
 * is still seen on. On a window wider than the picture all of that stands
 * beside the picture instead. Only what a finger must reach keeps inside the
 * safe area; the picture need not.
 *
 * Pure C, no SDL: main thread only, fed with time in milliseconds.
 */
#include "apple_controls.h"
#include "apple_layout.h"
#include "game_control.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum d2r_apple_play_mode {
    D2R_APPLE_PLAY_FRONT = 0,
    D2R_APPLE_PLAY_WORLD,
    D2R_APPLE_PLAY_PANEL,
    D2R_APPLE_PLAY_MENU,
    D2R_APPLE_PLAY_PICKER,
    D2R_APPLE_PLAY_TEXT,
    D2R_APPLE_PLAY_MODE_COUNT
} d2r_apple_play_mode;

/* Pictures a key can carry: the cells of the PadGlyphs sheet, in sheet order
 * (GLYPHS in tools/apple_assets/make_icon.py). */
typedef enum d2r_apple_glyph {
    D2R_APPLE_GLYPH_MENU, D2R_APPLE_GLYPH_KEYS, D2R_APPLE_GLYPH_ITEMS, D2R_APPLE_GLYPH_HERO,
    D2R_APPLE_GLYPH_SKILLS, D2R_APPLE_GLYPH_MAP, D2R_APPLE_GLYPH_QUESTS, D2R_APPLE_GLYPH_ENTER,
    D2R_APPLE_GLYPH_SWAP, D2R_APPLE_GLYPH_RUN, D2R_APPLE_GLYPH_POTION, D2R_APPLE_GLYPH_RUNE,
    D2R_APPLE_GLYPH_CAST, D2R_APPLE_GLYPH_STAND, D2R_APPLE_GLYPH_LOOT, D2R_APPLE_GLYPH_AIM,
    D2R_APPLE_GLYPH_ATTACK, D2R_APPLE_GLYPH_CLOSE, D2R_APPLE_GLYPH_UP, D2R_APPLE_GLYPH_DOWN,
    D2R_APPLE_GLYPH_ZOOM, D2R_APPLE_GLYPH_MORE, D2R_APPLE_GLYPH_HAND, D2R_APPLE_GLYPH_BACK,
    D2R_APPLE_GLYPH_COUNT,
    D2R_APPLE_GLYPH_NONE = 255
} d2r_apple_glyph;

/* Every control the layer can show. A renderer keeps one view per id. */
typedef enum d2r_apple_hud_id {
    D2R_APPLE_HUD_NONE = 0,
    D2R_APPLE_HUD_STICK,
    D2R_APPLE_HUD_ATTACK,
    D2R_APPLE_HUD_CAST1, D2R_APPLE_HUD_CAST2, D2R_APPLE_HUD_CAST3, D2R_APPLE_HUD_CAST4,
    D2R_APPLE_HUD_CAST5, D2R_APPLE_HUD_CAST6, D2R_APPLE_HUD_CAST7, D2R_APPLE_HUD_CAST8,
    D2R_APPLE_HUD_PICKUP,
    D2R_APPLE_HUD_POTION1, D2R_APPLE_HUD_POTION2, D2R_APPLE_HUD_POTION3, D2R_APPLE_HUD_POTION4,
    D2R_APPLE_HUD_MENU, D2R_APPLE_HUD_ITEMS, D2R_APPLE_HUD_HERO, D2R_APPLE_HUD_SKILLS,
    D2R_APPLE_HUD_QUESTS, D2R_APPLE_HUD_MAP, D2R_APPLE_HUD_MORE,
    D2R_APPLE_HUD_KEYS, D2R_APPLE_HUD_SWAP, D2R_APPLE_HUD_RUN, D2R_APPLE_HUD_LOOT,
    D2R_APPLE_HUD_STAND, D2R_APPLE_HUD_BIND,
    D2R_APPLE_HUD_CLOSE, D2R_APPLE_HUD_ZOOM, D2R_APPLE_HUD_SHIFT,
    D2R_APPLE_HUD_UP, D2R_APPLE_HUD_DOWN, D2R_APPLE_HUD_SELECT, D2R_APPLE_HUD_BACK,
    D2R_APPLE_HUD_CASTS,
    D2R_APPLE_HUD_COUNT
} d2r_apple_hud_id;

enum { D2R_APPLE_SHAPE_KEY = 0,   /* a square plate: picture above a caption    */
       D2R_APPLE_SHAPE_ROUND = 1, /* a round button                            */
       D2R_APPLE_SHAPE_WIDE = 2,  /* a slab that is mostly its caption          */
       D2R_APPLE_SHAPE_RING = 3 };/* the stick's ring                          */
enum { D2R_APPLE_TONE_GOLD = 0, D2R_APPLE_TONE_RUBY = 1, D2R_APPLE_TONE_SAPPHIRE = 2 };

typedef struct d2r_apple_hud_item {
    uint8_t id;          /* d2r_apple_hud_id */
    uint8_t shape;       /* D2R_APPLE_SHAPE_* */
    uint8_t glyph;       /* d2r_apple_glyph, or NONE */
    uint8_t tone;        /* D2R_APPLE_TONE_* */
    uint8_t pressed;     /* a finger is on it */
    uint8_t lit;         /* a latch that is on */
    uint8_t dim;         /* nothing for it to do right now */
    uint8_t faint;       /* it lies on the picture: draw it see-through */
    uint8_t hollow;      /* it lies on one of the game's globes: its rim and
                            a pale picture only, the globe shows through */
    uint8_t icon;        /* small: its picture alone, where there is one */
    d2r_apple_rect rect; /* window points; a ROUND or RING item fills its square */
    char label[12];
} d2r_apple_hud_item;

#define D2R_APPLE_HUD_MAX 32

typedef struct d2r_apple_hud {
    uint32_t serial;         /* changes whenever anything below did */
    int shown;               /* controls are on screen (touch host, game running) */
    int mode;                /* d2r_apple_play_mode */
    d2r_apple_layout layout; /* where the picture is */
    d2r_apple_rect crop;     /* part of the game image shown, game pixels; w == 0: all */
    int count;
    d2r_apple_hud_item items[D2R_APPLE_HUD_MAX];
    int knob_x, knob_y;      /* stick knob centre, window points (ring centre at rest) */
    int knob_r;
    int keyboard;            /* the on-screen keyboard is up */
} d2r_apple_hud;

/* Controller buttons by position (the SDL names: SOUTH is A on an Xbox pad). */
typedef enum d2r_apple_pad_button {
    D2R_APPLE_PAD_SOUTH, D2R_APPLE_PAD_EAST, D2R_APPLE_PAD_WEST, D2R_APPLE_PAD_NORTH,
    D2R_APPLE_PAD_L1, D2R_APPLE_PAD_R1, D2R_APPLE_PAD_L2, D2R_APPLE_PAD_R2,
    D2R_APPLE_PAD_UP, D2R_APPLE_PAD_DOWN, D2R_APPLE_PAD_LEFT, D2R_APPLE_PAD_RIGHT,
    D2R_APPLE_PAD_START, D2R_APPLE_PAD_BACK, D2R_APPLE_PAD_L3, D2R_APPLE_PAD_R3,
    D2R_APPLE_PAD_COUNT
} d2r_apple_pad_button;

enum { D2R_APPLE_PLAY_TOUCHES = 6, D2R_APPLE_PLAY_CLICKS = 6 };

typedef struct d2r_apple_play_finger {
    int64_t id;
    uint8_t active, role, item, moved;
    uint8_t came;        /* the role it came down with; `role` may be taken from it later */
    uint8_t edge;        /* it came down at the bottom (1) or the top (2) edge of the window */
    uint8_t waits;       /* and is held back until it is known not to be a swipe for the system */
    int x0, y0, x, y;
    int reach2;          /* the furthest it has been from where it came down, squared */
    uint64_t t0;
} d2r_apple_play_finger;

/* One of the three held actions (Attack, the context key, a cast). */
typedef struct d2r_apple_play_hold {
    uint8_t held;        /* bit 0: a finger is on it; bit 1: a controller button */
    uint8_t owed;        /* its press has not reached the game yet */
    uint8_t type;        /* the unit it was given (context key) */
    uint8_t more;        /* loot: when that piece is gone, on to the next */
    uint32_t id;
} d2r_apple_play_hold;

typedef struct d2r_apple_play_click {
    int16_t x, y;        /* game pixels */
    uint8_t right;
    uint32_t seq;
} d2r_apple_play_click;

typedef struct d2r_apple_play {
    d2r_apple_controls *controls;
    uint32_t seen_cancels;           /* controls->cancels this layer has followed */
    int touch_ui, attached;
    uint64_t now;
    int win_w, win_h;
    d2r_apple_rect safe;
    int frame_w, frame_h;            /* size of the image the game presents */
    d2r_game_snapshot snap;
    uint32_t snaps;                  /* snapshots taken in so far */
    int mode;
    d2r_apple_hud hud;
    d2r_apple_rect stick_zone;       /* a touch that starts here is the stick */
    int stick_cx, stick_cy;          /* where the ring rests, */
    int stick_rest_r;                /* how large it is drawn there, */
    int stick_r;                     /* and how large under a thumb */
    int stick_globe;                 /* it rests around the game's life globe */
    int page;                        /* second page of the key strip (More) */
    int cast_page;                   /* the cast keys are F5 to F8 */
    int zoom;                        /* the player's choice: 0 whole, 1 the open half, 2 left, 3 right */
    uint64_t panel_ui;               /* panels the zoom choice was made for */
    int keyboard, keyboard_auto;
    int latch_shift, latch_loot;
    uint64_t loot_seen;              /* last time loot lay near; 0: never */
    int alt_down;
    uint64_t alt_at;                 /* when Alt last went down or up */
    uint32_t alt_snaps;              /* and how many snapshots had come by then */
    d2r_apple_play_finger touches[D2R_APPLE_PLAY_TOUCHES];
    /* the stick: a finger, or a controller's left stick */
    int stick_held, stick_bx, stick_by;
    int stick_moved;                 /* the thumb on it has left its spot */
    int stick_tap;                   /* it lies on the picture: lifted without
                                        having moved, it was a tap there */
    float stick_x, stick_y;          /* -1..1, zero inside the dead zone */
    float pad_x, pad_y;
    float face_x, face_y;            /* last direction walked */
    /* held actions */
    d2r_apple_play_hold attack, context, cast;
    uint32_t attack_seq, cast_seq;
    int cast_slot;                   /* 0..7 while a cast is in progress, else -1 */
    int cast_aim;                    /* aiming by hand: the finger left the key */
    int cast_ready;                  /* its skill key has gone to the game */
    int cast_cx, cast_cy, cast_cr;   /* the key the finger started on */
    float cast_dx, cast_dy;
    uint64_t cast_key_at;            /* when its F key went down; 0 once it is up */
    uint32_t attack_id;              /* the enemy Attack is on */
    uint64_t idle_since;             /* hero standing still while Attack is held */
    uint8_t ctx_type, ctx_role;      /* the nearest thing to act on: loot, then
                                        people, then things to operate */
    uint32_t ctx_id;
    uint8_t loot_type;               /* what the pick-up key would take; id 0: nothing */
    uint32_t loot_id;
    uint8_t act_type, act_role;      /* whom the main button talks to or what it
                                        opens when there is nobody to fight */
    uint32_t act_id;
    uint8_t main_role;               /* what the main button would do: 0 attack,
                                        else the role of whom it talks to */
    uint8_t main_took;               /* and what the press on it now does */
    /* the touch on the picture */
    int gesture;
    int pic_x, pic_y;                /* game pixels: where it is (or was lifted) */
    int pic_ox, pic_oy;              /* where it started */
    int pic_owed, pic_long, pic_right, pic_decide;
    uint8_t pic_unit, pic_type;      /* the touch was given to a unit */
    uint32_t pic_id, pic_seq;
    uint64_t pic_at;
    int tap_wait;                    /* a lifted tap waiting for a fresh look */
    int tap_x, tap_y;
    uint64_t tap_wait_at;
    uint64_t read_at;                /* the last tap only read an item, which the
                                        cursor still rests on; 0: no */
    int read_x, read_y;
    /* clicks the layer makes by itself, oldest first */
    d2r_apple_play_click clicks[D2R_APPLE_PLAY_CLICKS];
    int click_count;
    uint32_t click_seq;
    /* keys tapped through a control stay down for a moment */
    uint64_t key_at[D2R_APPLE_ACTION_COUNT];
    uint64_t esc_at;                 /* when Esc last went down: a cursor at rest keeps still for the menu it opens */
    uint64_t esc_asked;              /* Esc is owed since then: it waits for the cursor to lie clear of that menu */
    uint64_t esc_sent;               /* when one that waited went down */
    uint8_t key_held[D2R_APPLE_ACTION_COUNT];
    /* what the game has been told */
    struct {
        uint8_t left, right, shift, owner, placed;
        int x, y;
        uint32_t word0, word1, seq, moved_snaps;
        uint64_t pressed_at, released_at, moved_at;
        uint64_t waited_since;   /* a press has been kept back since then (the hero was busy) */
    } out;
    /* controller */
    uint8_t pad[D2R_APPLE_PAD_COUNT];
    uint16_t seen_level;             /* the area the hero was last seen in, and where he came into it: */
    uint8_t just_came;               /* until he has left that spot, its doorway is not offered */
    int32_t came_x, came_y;
    uint8_t by_pad;                  /* a controller was used last: the touch controls step aside */
    uint8_t pad_more;                /* its Back is held: the buttons reach what the More list holds */
    uint8_t pad_chord;               /* and one of them has been pressed since */
    uint8_t pad_click;               /* bit 0 left, bit 1 right: a mouse button the
                                        controller holds on the screen that is up */
    uint64_t aim_at;                 /* last time the right stick moved the cursor */
} d2r_apple_play;

void d2r_apple_play_init(d2r_apple_play *p, d2r_apple_controls *controls);
/* Touch controls on or off (off: the HUD is empty and the picture fills the
 * safe area; controller input still works). */
void d2r_apple_play_touch_ui(d2r_apple_play *p, int enabled);
/* A game session is running. Without one nothing is shown or interpreted. */
void d2r_apple_play_attached(d2r_apple_play *p, int attached);
void d2r_apple_play_window(d2r_apple_play *p, int win_w, int win_h, d2r_apple_rect safe);
/* Size of the image the game presents right now (it changes between the
 * front end and the world). */
void d2r_apple_play_frame(d2r_apple_play *p, int game_w, int game_h);
/* The newest look at the game; NULL when there is none (not started). */
void d2r_apple_play_snapshot(d2r_apple_play *p, const d2r_game_snapshot *snapshot);
/* phase: 1 down, 0 motion, -1 up, -2 cancelled (the position is not used
 * and nothing is clicked on the way out); window points. */
void d2r_apple_play_touch(d2r_apple_play *p, int64_t finger, int phase, int x, int y,
                          uint64_t now_ms);
void d2r_apple_play_pad_button(d2r_apple_play *p, d2r_apple_pad_button button, int down,
                               uint64_t now_ms);
/* Both sticks, -1..1, and the seconds since the last call. */
void d2r_apple_play_pad_sticks(d2r_apple_play *p, float lx, float ly, float rx, float ry,
                               float dt);
/* The keyboard was shown or hidden by someone else (the system, a Done key). */
void d2r_apple_play_keyboard(d2r_apple_play *p, int visible);
/* Advance timers and send whatever is due. Call once per main-loop pass. */
void d2r_apple_play_tick(d2r_apple_play *p, uint64_t now_ms);
/* Let go of everything (focus lost, backgrounded, session over). */
void d2r_apple_play_cancel(d2r_apple_play *p);
/* A physical mouse or keyboard is driving the game directly: yield controller
 * assist and release any active touch/pad hold or target override. */
void d2r_apple_play_pc_input(d2r_apple_play *p);
const d2r_apple_hud *d2r_apple_play_hud(const d2r_apple_play *p);
/* Press or release a control as a finger would (accessibility, scripts). */
void d2r_apple_play_control(d2r_apple_play *p, d2r_apple_hud_id id, int down, uint64_t now_ms);
/* What a finger came down on, for a trace or a script that wants to know
 * where its press went: a control's name, "stick", "picture" (the game's
 * image), "second" (a second finger on the image: the right button), "belt"
 * (the game's own belt or a globe, taken as a potion key), "gap" (between
 * the keys or just off the rim of one, where a touch does nothing) or "none". It is
 * still known after the finger has gone, until another takes its place, and
 * when the screen has changed under a finger that was still down; NULL for
 * a finger that was never seen. `seen` gets the record itself. */
const char *d2r_apple_play_finger_on(const d2r_apple_play *p, int64_t finger,
                                     const d2r_apple_play_finger **seen);
/* Window point -> game pixel through the current picture and crop. Returns 1
 * when the point is on the picture. */
int d2r_apple_play_to_game(const d2r_apple_play *p, int win_x, int win_y, int *game_x, int *game_y);
/* Game pixel -> window point; 0 when that pixel is not shown. */
int d2r_apple_play_to_window(const d2r_apple_play *p, int game_x, int game_y, int *win_x, int *win_y);
const char *d2r_apple_play_mode_name(int mode);
/* A control's name in lower case ("attack", "cast1", "items"): the
 * accessibility identifier of its view and what a script calls it. */
const char *d2r_apple_hud_name(int id);
/* A controller button's name in lower case ("south", "l2", "start"): what a
 * script and the trace call it. */
const char *d2r_apple_pad_name(int button);

#ifdef __cplusplus
}
#endif
#endif
