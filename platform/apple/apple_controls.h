#ifndef D2R_APPLE_CONTROLS_H
#define D2R_APPLE_CONTROLS_H
#include "host_input.h"

typedef enum d2r_apple_action {
    D2R_APPLE_LEFT, D2R_APPLE_RIGHT, D2R_APPLE_SHIFT,
    D2R_APPLE_POTION1, D2R_APPLE_POTION2, D2R_APPLE_POTION3, D2R_APPLE_POTION4,
    D2R_APPLE_SKILL1, D2R_APPLE_SKILL2, D2R_APPLE_SKILL3, D2R_APPLE_SKILL4,
    D2R_APPLE_ESCAPE, D2R_APPLE_ENTER, D2R_APPLE_MAP, D2R_APPLE_INVENTORY,
    /* Touch-first additions: item labels (hold), three more panels, weapon
     * swap, run/walk. HOVER sends no key: while held, touches only aim. */
    D2R_APPLE_ALT, D2R_APPLE_CHARACTER, D2R_APPLE_SKILLTREE, D2R_APPLE_QUESTS,
    D2R_APPLE_SWAP, D2R_APPLE_RUN, D2R_APPLE_HOVER,
    /* The second row of skill keys (F5-F8), the keys the game's lists answer
     * to, and Space, which closes every open panel. */
    D2R_APPLE_SKILL5, D2R_APPLE_SKILL6, D2R_APPLE_SKILL7, D2R_APPLE_SKILL8,
    D2R_APPLE_UP, D2R_APPLE_DOWN, D2R_APPLE_SPACE,
    D2R_APPLE_ACTION_COUNT
} d2r_apple_action;
/* Who holds an action. PLAY is the control layer (apple_play.h): the presses
 * it makes for the stick, Attack, a cast or a tap it has interpreted. */
enum { D2R_APPLE_SOURCE_TOUCH = 0, D2R_APPLE_SOURCE_OVERLAY = 1,
       D2R_APPLE_SOURCE_GAMEPAD = 2, D2R_APPLE_SOURCE_PLAY = 3 };
typedef struct d2r_apple_control_sink {
    void *user;
    /* Return 1 once accepted; 0 retries on next flush (queue saturation).
     * Pointer buttons use D2R_MK_LBUTTON/RBUTTON, coords are game pixels.
     * The USER32 sink owns async-key state and Win32 message packing. */
    int (*pointer)(void *user, int x, int y, uint32_t buttons);
    int (*key)(void *user, uint32_t vk, int down);
    void (*keyboard)(void *user, int visible);
    /* Optional. Which unit the game should treat as under the cursor, as the
     * two words of d2r_game_target_pack (game_control.h); zeros hand the
     * choice back to the cursor. Same contract as pointer: 1 once accepted.
     * It is delivered before any pointer change of the same flush, so a
     * click made together with it already sees it. */
    int (*target)(void *user, uint32_t word0, uint32_t word1);
} d2r_apple_control_sink;
typedef struct d2r_apple_controls {
    d2r_apple_control_sink sink;
    d2r_host_view view;
    uint32_t held[D2R_APPLE_ACTION_COUNT];
    uint8_t sent[D2R_APPLE_ACTION_COUNT];
    int x, y, sent_x, sent_y, pointer_dirty, keyboard;
    float cursor_x, cursor_y;
    uint32_t sent_buttons;
    int finger_active;
    int64_t finger;
    int finger2_active;
    int64_t finger2;
    uint32_t target[2];
    int target_dirty;
    uint32_t cancels;   /* counts d2r_apple_controls_cancel: layers above that
                           hold state of their own compare it to notice */
} d2r_apple_controls;

void d2r_apple_controls_init(d2r_apple_controls *c, const d2r_apple_control_sink *sink);
void d2r_apple_controls_view(d2r_apple_controls *c, const d2r_host_view *view);
void d2r_apple_controls_action(d2r_apple_controls *c, d2r_apple_action action,
                              unsigned source, int down);
/* phase: 1 down, 0 motion, -1 up/cancel. Bar touches cannot click the game.
 * The primary contact owns the cursor and holds the left button. A second
 * contact on the image turns that into the right button at the same spot
 * (the right-hand skill) until it lifts; it never moves the cursor. The
 * primary contact also stops pressing left while HOVER is held or another
 * source holds the right button, so a held Cast follows the finger. UIKit
 * overlay controls may be used simultaneously. */
void d2r_apple_controls_touch(d2r_apple_controls *c, int64_t finger, int phase,
                             int window_x, int window_y);
/* Put the cursor at a game pixel (clamped to the image) without touching
 * any button. The control layer aims with it. */
void d2r_apple_controls_pointer(d2r_apple_controls *c, int game_x, int game_y);
/* Ask the sink for a target (see d2r_apple_control_sink.target). Cancel and
 * destroy hand the choice back to the cursor. */
void d2r_apple_controls_target(d2r_apple_controls *c, uint32_t word0, uint32_t word1);
/* Stick inputs normalized [-1,1], 0.18 dead zone, dt capped at 50 ms. */
void d2r_apple_controls_stick(d2r_apple_controls *c, float x, float y, float dt);
void d2r_apple_controls_keyboard(d2r_apple_controls *c, int visible);
void d2r_apple_controls_release(d2r_apple_controls *c, unsigned source);
void d2r_apple_controls_cancel(d2r_apple_controls *c);
void d2r_apple_controls_flush(d2r_apple_controls *c);
#endif
