#include "apple_controls.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

typedef struct fixture {
    int x, y, keyboard, reject, calls; uint32_t buttons; int keys[256];
    /* the game's target: what was asked for, how often, and whether the
     * pointer has moved or clicked since (order matters) */
    uint32_t word0, word1; int targets, reject_target, pointer_after_target;
} fixture;
static int pointer(void *user, int x, int y, uint32_t buttons) {
    fixture *f = user; if (f->reject) return 0;
    f->x = x; f->y = y; f->buttons = buttons; ++f->calls; ++f->pointer_after_target; return 1;
}
static int target(void *user, uint32_t word0, uint32_t word1) {
    fixture *f = user; if (f->reject || f->reject_target) return 0;
    f->word0 = word0; f->word1 = word1; ++f->targets; f->pointer_after_target = 0; return 1;
}
static int key(void *user, uint32_t vk, int down) {
    fixture *f = user; if (f->reject) return 0;
    assert(vk < 256); f->keys[vk] = down; return 1;
}
static void keyboard(void *user, int visible) { ((fixture *)user)->keyboard = visible; }
/* What a touch means. One finger is the left hand; a second finger, a held
 * Cast or the Aim latch change what that finger does. Window (300,220) is
 * game (100,100) in this view, (500,420) is (200,200). */
static void touch_grammar(void) {
    fixture f = {0}; d2r_apple_controls c;
    d2r_apple_control_sink sink = {&f, pointer, key, keyboard, target};
    d2r_apple_controls_init(&c, &sink);
    d2r_host_view view = {100, 20, 1280, 960, 640, 480};
    d2r_apple_controls_view(&c, &view);

    /* A second finger is the right button where the first one points. */
    d2r_apple_controls_touch(&c, 1, 1, 300, 220);
    assert(f.x == 100 && f.y == 100 && f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_touch(&c, 2, 1, 50, 500);        /* beside the image: no */
    d2r_apple_controls_touch(&c, 2, -1, 50, 500);
    assert(f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_touch(&c, 2, 1, 900, 700);
    assert(f.buttons == D2R_MK_RBUTTON && f.x == 100 && f.y == 100);
    d2r_apple_controls_touch(&c, 2, 0, 950, 720);       /* it never moves the cursor */
    d2r_apple_controls_touch(&c, 3, 1, 600, 500);       /* a third finger is ignored */
    d2r_apple_controls_touch(&c, 3, -1, 600, 500);
    assert(f.buttons == D2R_MK_RBUTTON && f.x == 100 && f.y == 100);
    d2r_apple_controls_touch(&c, 1, 0, 500, 420);       /* the first one still aims */
    assert(f.buttons == D2R_MK_RBUTTON && f.x == 200 && f.y == 200);
    d2r_apple_controls_touch(&c, 2, -1, 950, 720);      /* back to the left button */
    assert(f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_touch(&c, 2, 1, 900, 700);
    d2r_apple_controls_touch(&c, 1, -1, 500, 420);      /* lifting the first ends both */
    assert(!f.buttons);
    d2r_apple_controls_touch(&c, 2, -1, 900, 700);
    assert(!f.buttons);

    /* Aim: touches move the cursor and press nothing, and no key is sent. */
    d2r_apple_controls_action(&c, D2R_APPLE_HOVER, D2R_APPLE_SOURCE_OVERLAY, 1);
    for (int i = 0; i < 256; ++i) assert(!f.keys[i]);
    d2r_apple_controls_touch(&c, 4, 1, 300, 220);
    assert(f.x == 100 && f.y == 100 && !f.buttons);
    d2r_apple_controls_touch(&c, 4, 0, 320, 240);
    assert(f.x == 110 && f.y == 110 && !f.buttons);
    /* Cast then clicks right at that spot (how an item is right-clicked). */
    d2r_apple_controls_action(&c, D2R_APPLE_RIGHT, D2R_APPLE_SOURCE_OVERLAY, 1);
    assert(f.buttons == D2R_MK_RBUTTON && f.x == 110 && f.y == 110);
    d2r_apple_controls_action(&c, D2R_APPLE_RIGHT, D2R_APPLE_SOURCE_OVERLAY, 0);
    assert(!f.buttons);
    d2r_apple_controls_action(&c, D2R_APPLE_HOVER, D2R_APPLE_SOURCE_OVERLAY, 0);
    assert(f.buttons == D2R_MK_LBUTTON);                /* the finger is still down */

    /* A held Cast follows the finger: right alone, never left with it. */
    d2r_apple_controls_action(&c, D2R_APPLE_RIGHT, D2R_APPLE_SOURCE_OVERLAY, 1);
    assert(f.buttons == D2R_MK_RBUTTON);
    d2r_apple_controls_touch(&c, 4, 0, 500, 420);
    assert(f.buttons == D2R_MK_RBUTTON && f.x == 200 && f.y == 200);
    d2r_apple_controls_action(&c, D2R_APPLE_RIGHT, D2R_APPLE_SOURCE_OVERLAY, 0);
    assert(f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_release(&c, D2R_APPLE_SOURCE_TOUCH);
    assert(!f.buttons);
    d2r_apple_controls_touch(&c, 4, -1, 500, 420);      /* a late lift changes nothing */
    assert(!f.buttons && f.x == 200 && f.y == 200);

    /* Each pad key is the key the game binds to that function by default. */
    static const struct { d2r_apple_action action; uint32_t vk; } pad[] = {
        {D2R_APPLE_ESCAPE, D2R_VK_ESCAPE}, {D2R_APPLE_ENTER, D2R_VK_RETURN},
        {D2R_APPLE_MAP, D2R_VK_TAB}, {D2R_APPLE_INVENTORY, 'I'},
        {D2R_APPLE_CHARACTER, 'C'}, {D2R_APPLE_SKILLTREE, 'T'},
        {D2R_APPLE_QUESTS, 'Q'}, {D2R_APPLE_SWAP, 'W'}, {D2R_APPLE_RUN, 'R'},
        {D2R_APPLE_ALT, D2R_VK_MENU}, {D2R_APPLE_SHIFT, D2R_VK_SHIFT},
    };
    for (unsigned i = 0; i < sizeof pad / sizeof pad[0]; ++i) {
        d2r_apple_controls_action(&c, pad[i].action, D2R_APPLE_SOURCE_OVERLAY, 1);
        assert(f.keys[pad[i].vk] == 1);
        d2r_apple_controls_action(&c, pad[i].action, D2R_APPLE_SOURCE_OVERLAY, 0);
        for (int k = 0; k < 256; ++k) assert(!f.keys[k]);
    }
}
/* What the control layer above (apple_play.c) builds on: the cursor put at a
 * game pixel without a button, the game's target sent ahead of the click
 * that relies on it, a source of its own, and a count of cancels. */
static void layer_contract(void) {
    fixture f = {0}; d2r_apple_controls c;
    d2r_apple_control_sink sink = {&f, pointer, key, keyboard, target};
    d2r_apple_controls_init(&c, &sink);
    /* Nothing is placed before there is a picture. */
    d2r_apple_controls_pointer(&c, 10, 10);
    assert(!f.calls);
    d2r_host_view view = {100, 20, 1280, 960, 640, 480};
    d2r_apple_controls_view(&c, &view);

    /* The cursor goes to a game pixel, clamped to the image, pressing nothing. */
    d2r_apple_controls_pointer(&c, 123, 45);
    assert(f.x == 123 && f.y == 45 && !f.buttons);
    d2r_apple_controls_pointer(&c, -9, 4000);
    assert(f.x == 0 && f.y == 479 && !f.buttons);
    d2r_apple_controls_pointer(&c, 9000, -3);
    assert(f.x == 639 && f.y == 0 && !f.buttons);
    /* A stick carries on from there. */
    d2r_apple_controls_pointer(&c, 300, 200);
    d2r_apple_controls_stick(&c, 1, 0, 0.02f);
    assert(f.x > 300 && f.x < 320 && f.y == 200);

    /* A target goes out once, before the click made with it. */
    d2r_apple_controls_pointer(&c, 300, 200);
    d2r_apple_controls_target(&c, 0x201, 77);
    assert(f.targets == 1 && f.word0 == 0x201 && f.word1 == 77);
    d2r_apple_controls_target(&c, 0x201, 77);
    assert(f.targets == 1);
    d2r_apple_controls_action(&c, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_PLAY, 1);
    assert(f.buttons == D2R_MK_LBUTTON && f.pointer_after_target == 1);
    d2r_apple_controls_action(&c, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_PLAY, 0);
    assert(!f.buttons);
    /* While the sink cannot take a target, the pointer waits behind it:
     * a click never overtakes the target it was made for. */
    f.reject_target = 1;
    int calls = f.calls;
    d2r_apple_controls_target(&c, 0x100, 0);
    d2r_apple_controls_pointer(&c, 50, 60);
    d2r_apple_controls_action(&c, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_PLAY, 1);
    assert(f.calls == calls && f.targets == 1 && f.x == 300 && !f.buttons);
    f.reject_target = 0;
    d2r_apple_controls_flush(&c);
    assert(f.targets == 2 && f.word0 == 0x100 && f.word1 == 0);
    assert(f.x == 50 && f.y == 60 && f.buttons == D2R_MK_LBUTTON && f.pointer_after_target == 1);

    /* The layer is a source of its own: releasing it leaves the others. */
    d2r_apple_controls_action(&c, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_PLAY, 1);
    d2r_apple_controls_action(&c, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_GAMEPAD, 1);
    d2r_apple_controls_action(&c, D2R_APPLE_RIGHT, D2R_APPLE_SOURCE_OVERLAY, 1);
    d2r_apple_controls_release(&c, D2R_APPLE_SOURCE_PLAY);
    assert(f.buttons == D2R_MK_RBUTTON && f.keys[D2R_VK_SHIFT]);
    assert(f.targets == 2); /* releasing a source is not a cancel */

    /* Cancel hands the choice back to the cursor, lets go of everything and
     * is counted, so a layer holding state of its own can follow. */
    uint32_t cancels = c.cancels;
    d2r_apple_controls_cancel(&c);
    assert(c.cancels == cancels + 1 && f.targets == 3 && !f.word0 && !f.word1);
    assert(!f.buttons && !f.keys[D2R_VK_SHIFT]);
    d2r_apple_controls_cancel(&c);
    assert(c.cancels == cancels + 2 && f.targets == 3); /* already the cursor's */

    /* The keys the layer taps for the second row of skills and the game's lists. */
    static const struct { d2r_apple_action action; uint32_t vk; } more[] = {
        {D2R_APPLE_SKILL5, D2R_VK_F1 + 4}, {D2R_APPLE_SKILL6, D2R_VK_F1 + 5},
        {D2R_APPLE_SKILL7, D2R_VK_F1 + 6}, {D2R_APPLE_SKILL8, D2R_VK_F1 + 7},
        {D2R_APPLE_UP, D2R_VK_UP}, {D2R_APPLE_DOWN, D2R_VK_DOWN}, {D2R_APPLE_SPACE, D2R_VK_SPACE},
    };
    for (unsigned i = 0; i < sizeof more / sizeof more[0]; ++i) {
        d2r_apple_controls_action(&c, more[i].action, D2R_APPLE_SOURCE_PLAY, 1);
        assert(f.keys[more[i].vk] == 1);
        d2r_apple_controls_action(&c, more[i].action, D2R_APPLE_SOURCE_PLAY, 0);
        for (int k = 0; k < 256; ++k) assert(!f.keys[k]);
    }
    /* A sink without a target member (older hosts) loses nothing else. */
    fixture g = {0}; d2r_apple_controls plain;
    d2r_apple_control_sink bare = {&g, pointer, key, keyboard, NULL};
    d2r_apple_controls_init(&plain, &bare);
    d2r_apple_controls_view(&plain, &view);
    d2r_apple_controls_target(&plain, 0x201, 5);
    d2r_apple_controls_pointer(&plain, 7, 8);
    d2r_apple_controls_action(&plain, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_PLAY, 1);
    assert(g.x == 7 && g.y == 8 && g.buttons == D2R_MK_LBUTTON && !g.targets);
}
int main(void) {
    touch_grammar();
    layer_contract();
    fixture f = {0}; d2r_apple_controls c;
    d2r_apple_control_sink sink = {&f, pointer, key, keyboard, target};
    d2r_apple_controls_init(&c, &sink);
    d2r_host_view view = {100, 20, 1280, 960, 640, 480};
    d2r_apple_controls_view(&c, &view);
    d2r_apple_controls_touch(&c, 7, 1, 20, 50); assert(!f.buttons);
    d2r_apple_controls_touch(&c, 7, 1, 300, 220);
    assert(f.x == 100 && f.y == 100 && f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_touch(&c, 8, -1, 600, 500); assert(f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_action(&c, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_OVERLAY, 1);
    d2r_apple_controls_action(&c, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_GAMEPAD, 1);
    d2r_apple_controls_release(&c, D2R_APPLE_SOURCE_GAMEPAD); assert(f.keys[D2R_VK_SHIFT]);
    d2r_apple_controls_touch(&c, 7, 0, 4000, -10); assert(f.x == 639 && f.y == 0);
    d2r_apple_controls_touch(&c, 7, -1, 4000, -10); assert(!f.buttons);
    for (int i = D2R_APPLE_POTION1; i <= D2R_APPLE_SKILL4; ++i)
        d2r_apple_controls_action(&c, (d2r_apple_action)i, D2R_APPLE_SOURCE_OVERLAY, 1);
    assert(f.keys['1'] && f.keys['4'] && f.keys[D2R_VK_F1] && f.keys[D2R_VK_F1 + 3]);
    d2r_apple_controls_keyboard(&c, 1); assert(f.keyboard);
    f.reject = 1; d2r_apple_controls_cancel(&c);
    assert(f.keys[D2R_VK_SHIFT]); f.reject = 0; d2r_apple_controls_flush(&c);
    for (int i = 0; i < 256; ++i) assert(!f.keys[i]);
    assert(!f.keyboard);
    int x = f.x, y = f.y;
    d2r_apple_controls_stick(&c, NAN, 0.1f, 1); assert(f.x == x && f.y == y);
    d2r_apple_controls_stick(&c, -1, 1, 10);
    assert(f.x >= x - 28 && f.y <= y + 28);
    puts("apple controls: PASS (touch/letterbox, second finger, aim, held cast, pad keys, modifiers, "
         "belt/skills, text, source release, queue retry, stick, placed cursor, target before "
         "click, cancel count)");
    return 0;
}
