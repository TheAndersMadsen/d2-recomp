/* The control layer (apple_play.h) against a made-up game and a recording
 * sink. The "game" is a snapshot these checks edit by hand, plus one item in
 * an open panel that answers clicks the way the game's items do. Time moves
 * in 10 ms steps with a look at the game every 40, as on a device. Everything
 * the layer does is judged by what reaches the sink: the cursor, the two
 * mouse buttons, keys, the keyboard and the game's target, in their order
 * and with their times. */
#include "apple_play.h"
#include "apple_script.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LB D2R_MK_LBUTTON
#define RB D2R_MK_RBUTTON
#define BIT(name) D2R_GAME_UI_BIT(D2R_GAME_UI_##name)
#define HUD(name) D2R_APPLE_HUD_##name
#define PAD(name) D2R_APPLE_PAD_##name
#define MODE(name) D2R_APPLE_PLAY_##name

enum { EVENTS = 32768 };
typedef struct event { uint64_t at; char kind; int a, b; uint32_t c, d; } event;
static event events[EVENTS];
static int event_count;
static unsigned long total_events;
static d2r_apple_controls controls;
static d2r_apple_play play;
static uint64_t now_ms;
static d2r_game_snapshot game;
static int cur_x, cur_y, keyboard_shown, key_state[256];
static int labels_lost; /* the game dropped Alt by itself and shows no labels */
static int labels_up;   /* the labels are up whatever the keys say */
static uint32_t cur_buttons, cur_word0, cur_word1;
/* One item in an open panel: a left click lifts it or puts it down, a right
 * click uses it, and the game says when the cursor is on it. */
static struct { int on, x, y, w, h, carried, used, lifts, drops; } thing;

static void record(char kind, int a, int b, uint32_t c, uint32_t d) {
    assert(event_count < EVENTS);
    events[event_count++] = (event){now_ms, kind, a, b, c, d};
    ++total_events;
}
static int thing_under(int x, int y) {
    return thing.on && !thing.carried && x >= thing.x && x < thing.x + thing.w &&
           y >= thing.y && y < thing.y + thing.h;
}
static int sink_pointer(void *user, int x, int y, uint32_t buttons) {
    (void)user;
    record('P', x, y, buttons, cur_buttons);
    if ((buttons & LB) && !(cur_buttons & LB) && thing.on) {
        if (thing.carried) {
            thing.carried = 0; thing.x = x - thing.w / 2; thing.y = y - thing.h / 2;
            ++thing.drops;
        } else if (thing_under(x, y)) { thing.carried = 1; ++thing.lifts; }
    }
    if ((buttons & RB) && !(cur_buttons & RB) && thing_under(x, y)) ++thing.used;
    cur_x = x; cur_y = y; cur_buttons = buttons;
    return 1;
}
static int sink_key(void *user, uint32_t vk, int down) {
    (void)user;
    assert(vk < 256 && key_state[vk] != down); /* only changes are sent */
    record('K', (int)vk, down, 0, 0);
    key_state[vk] = down;
    if (vk == D2R_VK_MENU && down) labels_lost = 0; /* a new press shows them again */
    return 1;
}
static void sink_keyboard(void *user, int visible) {
    (void)user;
    record('B', visible, 0, 0, 0);
    keyboard_shown = visible;
    d2r_apple_play_keyboard(&play, visible); /* as the app's hook does */
}
static int sink_target(void *user, uint32_t word0, uint32_t word1) {
    (void)user;
    record('T', 0, 0, word0, word1);
    cur_word0 = word0; cur_word1 = word1;
    return 1;
}

/* ---- what happened ---------------------------------------------------------- */

static int mark(void) { return event_count; }
static int find_press(int from, uint32_t mask) {
    for (int i = from; i >= 0 && i < event_count; ++i)
        if (events[i].kind == 'P' && (events[i].c & mask) && !(events[i].d & mask)) return i;
    return -1;
}
static int find_release(int from, uint32_t mask) {
    for (int i = from; i >= 0 && i < event_count; ++i)
        if (events[i].kind == 'P' && !(events[i].c & mask) && (events[i].d & mask)) return i;
    return -1;
}
static int count_presses(int from, uint32_t mask) {
    int n = 0;
    for (int i = find_press(from, mask); i >= 0; i = find_press(i + 1, mask)) ++n;
    return n;
}
static int find_key(int from, uint32_t vk, int down) {
    for (int i = from; i >= 0 && i < event_count; ++i)
        if (events[i].kind == 'K' && events[i].a == (int)vk && events[i].b == down) return i;
    return -1;
}
static int find_target(int from, d2r_game_target_mode mode, unsigned type, uint32_t id) {
    uint32_t word0, word1;
    d2r_game_target_pack(mode, type, id, &word0, &word1);
    for (int i = from; i >= 0 && i < event_count; ++i)
        if (events[i].kind == 'T' && events[i].c == word0 && events[i].d == word1) return i;
    return -1;
}
static int target_is(d2r_game_target_mode mode, unsigned type, uint32_t id) {
    uint32_t word0, word1;
    d2r_game_target_pack(mode, type, id, &word0, &word1);
    return cur_word0 == word0 && cur_word1 == word1;
}
static int by_cursor(void) { return target_is(D2R_GAME_TARGET_CURSOR, 0, 0); }
static int near(int a, int b, int slack) { return abs(a - b) <= slack; }
static uint64_t gap(int earlier, int later) {
    assert(earlier >= 0 && later > earlier);
    return events[later].at - events[earlier].at;
}
/* A key went down and came back up after at least `ms`. */
static int key_tapped(int from, uint32_t vk, unsigned ms) {
    int down = find_key(from, vk, 1), up = find_key(down, vk, 0);
    return down >= 0 && up > down && events[up].at - events[down].at >= ms;
}

/* ---- the made-up game ------------------------------------------------------- */

static void start(int win_w, int win_h, d2r_apple_rect safe, int game_w, int game_h) {
    memset(&game, 0, sizeof game);
    memset(&thing, 0, sizeof thing);
    memset(key_state, 0, sizeof key_state);
    cur_x = cur_y = keyboard_shown = 0;
    cur_buttons = cur_word0 = cur_word1 = 0;
    now_ms = 1000;
    event_count = 0; /* marks never reach across a restart */
    d2r_apple_control_sink sink = {NULL, sink_pointer, sink_key, sink_keyboard, sink_target};
    d2r_apple_controls_init(&controls, &sink);
    d2r_host_view view = {0, 0, game_w, game_h, game_w, game_h};
    d2r_apple_controls_view(&controls, &view);
    d2r_apple_play_init(&play, &controls);
    d2r_apple_play_touch_ui(&play, 1);
    d2r_apple_play_window(&play, win_w, win_h, safe);
    d2r_apple_play_frame(&play, game_w, game_h);
    d2r_apple_play_attached(&play, 1);
}
/* An upright phone and the same phone on its side, the game at 640x480; and a
 * screen shaped nearly like the game's picture (a foldable opened out, on its
 * side), where the picture has all of it but a rail. */
static void phone(void) { start(390, 844, (d2r_apple_rect){0, 47, 390, 763}, 640, 480); }
static void phone_wide(void) { start(844, 390, (d2r_apple_rect){47, 0, 750, 369}, 640, 480); }
static void opened_out(void) { start(890, 626, (d2r_apple_rect){0, 0, 890, 626}, 640, 480); }
/* A hero in the middle of an empty world. */
static void world(void) {
    memset(&game, 0, sizeof game);
    game.in_game = 1;
    game.screen_w = 640; game.screen_h = 480;
    game.ui = BIT(GAME) | BIT(MINI_PANEL);
    game.hero.type = D2R_GAME_UNIT_PLAYER; game.hero.id = 1;
    game.hero.sx = 320; game.hero.sy = 240;
    game.hero.mode = 2; /* walking: neither standing idle nor in a swing; both rules have their own checks */
}
static d2r_game_unit *unit(unsigned type, d2r_game_role role, uint32_t id, int sx, int sy, int dist) {
    assert(game.unit_count < D2R_GAME_MAX_UNITS);
    d2r_game_unit *u = &game.units[game.unit_count++];
    memset(u, 0, sizeof *u);
    u->type = (uint8_t)type; u->role = (uint8_t)role; u->id = id;
    u->sx = (int16_t)sx; u->sy = (int16_t)sy; u->dist = (uint16_t)dist;
    return u;
}
/* The game shows a frame, with its cursor where the host put it, and the
 * host looks at it. */
static void look(void) {
    game.serial++;
    game.mouse_x = cur_x; game.mouse_y = cur_y;
    /* Item labels are up for as long as the game has Alt down. */
    if ((key_state[D2R_VK_MENU] && !labels_lost) || labels_up) game.ui |= BIT(ALT);
    else game.ui &= ~BIT(ALT);
    game.cursor_item = (uint8_t)thing.carried;
    game.hover_item = (uint8_t)thing_under(cur_x, cur_y);
    d2r_apple_play_snapshot(&play, &game);
}
static void run(unsigned ms) {
    for (unsigned i = 0; i < ms; i += 10) {
        now_ms += 10;
        if (now_ms % 40 == 0) look();
        d2r_apple_play_tick(&play, now_ms);
    }
}

/* ---- fingers ---------------------------------------------------------------- */

static const d2r_apple_hud_item *item(int id) {
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    for (int i = 0; i < hud->count; ++i)
        if (hud->items[i].id == id) return &hud->items[i];
    return NULL;
}
static void finger(int id, int phase, int x, int y) {
    d2r_apple_play_touch(&play, id, phase, x, y, now_ms);
}
/* A finger at a game pixel of the picture. */
static void finger_at(int id, int phase, int game_x, int game_y) {
    int x = 0, y = 0;
    assert(d2r_apple_play_to_window(&play, game_x, game_y, &x, &y));
    finger(id, phase, x, y);
}
static void press(int hud_id, int finger_id) {
    const d2r_apple_hud_item *it = item(hud_id);
    assert(it);
    finger(finger_id, 1, it->rect.x + it->rect.w / 2, it->rect.y + it->rect.h / 2);
    assert(item(hud_id) == NULL || item(hud_id)->pressed || hud_id == HUD(MORE) || hud_id == HUD(BIND));
}
static void lift(int finger_id) { finger(finger_id, -1, 0, 0); }
/* A finger that came down at the top or bottom edge of the screen is held
 * back for a moment (a swipe there is the system's): let that moment pass.
 * Returns whether it was. */
static int edge_wait(int finger_id) {
    for (int i = 0; i < D2R_APPLE_PLAY_TOUCHES; ++i)
        if (play.touches[i].active && play.touches[i].id == finger_id && play.touches[i].waits) {
            now_ms += 60;
            d2r_apple_play_tick(&play, now_ms);
            assert(!play.touches[i].waits);
            return 1;
        }
    return 0;
}
static void tap_key(int hud_id) { press(hud_id, 7); lift(7); }
static void tap_at(int game_x, int game_y) {
    finger_at(8, 1, game_x, game_y);
    run(30);
    finger_at(8, -1, game_x, game_y);
}

/* ---- the front end ---------------------------------------------------------- */

static void front_end(void) {
    start(390, 844, (d2r_apple_rect){0, 47, 390, 763}, 800, 600);
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    assert(hud->shown && hud->mode == MODE(FRONT) && hud->layout.mode == D2R_APPLE_LAYOUT_DECK);
    assert(hud->layout.game.x == 0 && hud->layout.game.y == 47 && hud->layout.game.w == 390);
    assert(item(HUD(BACK)) && item(HUD(SELECT)) && item(HUD(KEYS)) && hud->count == 3);
    assert(!strcmp(item(HUD(SELECT))->label, "Enter"));

    /* A touch is the cursor with the left button down. */
    int from = mark();
    finger(1, 1, 195, 193);
    run(10);
    assert(cur_x == 400 && cur_y == 300 && cur_buttons == LB);
    finger(1, 0, 293, 120);
    run(10);
    assert(cur_x == 601 && cur_y == 150 && cur_buttons == LB);
    finger(1, -1, 293, 120);
    run(200);
    assert(!cur_buttons && count_presses(from, LB) == 1 && by_cursor());

    /* The quickest tap is still a click the game sees: down for three of its
     * frames, at the place the finger left. */
    from = mark();
    finger(1, 1, 100, 100);
    finger(1, -1, 100, 100);
    run(300);
    int down = find_press(from, LB), up = find_release(down, LB);
    assert(events[down].a == 205 && events[down].b == 108 && gap(down, up) >= 120);
    assert(count_presses(from, LB) == 1 && !cur_buttons);

    /* A touch the system took back clicks nothing. */
    from = mark();
    finger(1, 1, 100, 100);
    finger(1, -2, 0, 0);
    run(300);
    assert(find_press(from, LB) < 0);

    /* A second finger is the right button where the first one points; the
     * game gets a pause between the two buttons. */
    from = mark();
    finger(1, 1, 195, 193);
    run(200);
    finger(2, 1, 300, 250);
    run(400);
    assert(cur_buttons == RB && cur_x == 400 && cur_y == 300);
    assert(gap(find_release(from, LB), find_press(from, RB)) >= 90);
    finger(2, -1, 300, 250);
    run(400);
    assert(cur_buttons == LB);
    finger(1, -1, 195, 193);
    run(300);
    assert(!cur_buttons);

    /* Beside the picture and off every key: nothing. */
    from = mark();
    finger(1, 1, 380, 800);
    run(100);
    finger(1, -1, 380, 800);
    run(200);
    assert(find_press(from, LB) < 0 && find_press(from, RB) < 0);

    /* The keys under the picture. */
    from = mark();
    tap_key(HUD(SELECT));
    run(200);
    assert(key_tapped(from, D2R_VK_RETURN, 80));
    from = mark();
    tap_key(HUD(BACK));
    run(200);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80));
    tap_key(HUD(KEYS));
    assert(keyboard_shown == 1 && item(HUD(KEYS))->lit);
    assert(d2r_apple_play_hud(&play)->keyboard == 1); /* what the native Done key goes by */
    tap_key(HUD(KEYS));
    assert(keyboard_shown == 0 && !item(HUD(KEYS))->lit);
    assert(d2r_apple_play_hud(&play)->keyboard == 0);

    /* Without a session nothing is shown and nothing is interpreted. */
    d2r_apple_play_attached(&play, 0);
    assert(!d2r_apple_play_hud(&play)->shown && !d2r_apple_play_hud(&play)->count);
    from = mark();
    finger(1, 1, 195, 193);
    run(100);
    finger(1, -1, 195, 193);
    run(200);
    assert(find_press(from, LB) < 0);
    /* Nor are controls shown on a host without a touch screen. */
    d2r_apple_play_attached(&play, 1);
    d2r_apple_play_touch_ui(&play, 0);
    hud = d2r_apple_play_hud(&play);
    assert(!hud->shown && !hud->count && hud->layout.mode == D2R_APPLE_LAYOUT_PLAIN);
}

/* ---- the world -------------------------------------------------------------- */

static void walking(void) {
    phone();
    world();
    look();
    assert(play.mode == MODE(WORLD));
    const d2r_apple_hud_item *ring = item(HUD(STICK));
    assert(ring && ring->shape == D2R_APPLE_SHAPE_RING && ring->rect.w == ring->rect.h);
    int cx = ring->rect.x + ring->rect.w / 2, cy = ring->rect.y + ring->rect.h / 2;
    int far = ring->rect.w / 2 * 55 / 100 + 8;
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    assert(hud->knob_x == cx && hud->knob_y == cy && hud->knob_r > 0);

    /* A thumb at rest on the ring does nothing. */
    int from = mark();
    finger(1, 1, cx, cy);
    run(60);
    assert(find_press(from, LB) < 0);
    /* Pushed right: the ground a little way off is clicked and held, and the
     * game is first told that the click is for the ground, not for whatever
     * stands there. */
    finger(1, 0, cx + far, cy);
    run(20);
    int ground = find_target(from, D2R_GAME_TARGET_NOTHING, 0, 0), down = find_press(from, LB);
    assert(ground >= 0 && down > ground && cur_buttons == LB);
    assert(cur_x == 320 + 96 && cur_y == 240);
    assert(d2r_apple_play_hud(&play)->knob_x > cx);
    /* Turning keeps the button down and moves the aim. */
    finger(1, 0, cx, cy + far);
    run(20);
    assert(cur_x == 320 && cur_y == 240 + 96 && cur_buttons == LB);
    finger(1, 0, cx - far, cy - far);
    run(20);
    assert(cur_x < 320 - 60 && cur_y < 240 - 60 && cur_buttons == LB);
    assert(count_presses(from, LB) == 1 && find_release(from, LB) < 0);
    /* Let go: the button comes up and the cursor chooses again. */
    lift(1);
    run(200);
    assert(!cur_buttons && by_cursor());
    assert(d2r_apple_play_hud(&play)->knob_x == cx);

    /* The thumb may land anywhere in the stick's corner, even at the very
     * edge of the screen. The ring stays where it is -- one that jumped to
     * the thumb read as the control moving away -- and only its knob moves,
     * by as much as the thumb has; nothing happens until it does. */
    from = mark();
    finger(1, 1, 6, cy + 40);
    ring = item(HUD(STICK));
    assert(ring->rect.x + ring->rect.w / 2 == cx && ring->rect.y + ring->rect.h / 2 == cy);
    run(100);
    assert(find_press(from, LB) < 0 && d2r_apple_play_hud(&play)->knob_x == cx);
    finger(1, 0, 6 + far, cy + 40);
    run(20);
    assert(cur_buttons == LB && cur_x == 320 + 96 && cur_y == 240);
    ring = item(HUD(STICK));
    assert(ring->rect.x + ring->rect.w / 2 == cx && ring->rect.y + ring->rect.h / 2 == cy);
    assert(d2r_apple_play_hud(&play)->knob_x > cx + 20 && d2r_apple_play_hud(&play)->knob_y == cy);
    assert(d2r_apple_play_hud(&play)->knob_x + d2r_apple_play_hud(&play)->knob_r <= ring->rect.x + ring->rect.w);
    lift(1);
    run(200);
    assert(!cur_buttons && item(HUD(STICK))->rect.x + item(HUD(STICK))->rect.w / 2 == cx);
    assert(d2r_apple_play_hud(&play)->knob_x == cx);

    /* Near the edge of the playfield the aim stays on it, off the game's bar. */
    game.hero.sx = 630; game.hero.sy = 420;
    look();
    finger(1, 1, cx, cy);
    finger(1, 0, cx + far, cy + far);
    run(20);
    assert(cur_buttons == LB && cur_x <= 635 && cur_y <= 480 - 48 - 8);
    lift(1);
    run(200);
    assert(!cur_buttons);
}

static void attacking(void) {
    phone();
    world();
    d2r_game_unit *foe = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    look();
    /* The quickest tap: the game is told which monster, then the button goes
     * down on it and stays down long enough to be seen. */
    int from = mark();
    press(HUD(ATTACK), 1);
    lift(1);
    run(20);
    int told = find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77);
    int down = find_press(from, LB);
    assert(told >= 0 && down > told && events[down].a == 400 && events[down].b == 170);
    assert(!key_state[D2R_VK_SHIFT]);
    run(300);
    assert(gap(down, find_release(down, LB)) >= 120 && !cur_buttons && by_cursor());

    /* Held: the aim follows the monster and the button stays down. */
    from = mark();
    press(HUD(ATTACK), 1);
    assert(item(HUD(ATTACK))->lit);
    run(200);
    foe->sx = 420; foe->sy = 230;
    run(80);
    assert(cur_buttons == LB && cur_x == 420 && cur_y == 200 && count_presses(from, LB) == 1);
    /* It dies and another stands further off: the game does not move a held
     * click to a new target, so release, pause, press on the next one. */
    foe->role = D2R_GAME_ROLE_NONE;
    d2r_game_unit *next = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 78, 250, 260, 14);
    int killed = mark();
    run(400);
    int up = find_release(killed, LB);
    told = find_target(killed, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 78);
    down = find_press(killed, LB);
    assert(up >= 0 && told > up && down > told && gap(up, down) >= 90);
    assert(cur_buttons == LB && cur_x == 250 && cur_y == 230);
    /* Nothing left: the hero swings where it faces without walking off
     * (Shift), and the click is for the ground. */
    next->role = D2R_GAME_ROLE_NONE;
    int none = mark();
    run(400);
    int shift = find_key(none, D2R_VK_SHIFT, 1);
    int ground = find_target(none, D2R_GAME_TARGET_NOTHING, 0, 0);
    down = find_press(none, LB);
    assert(shift >= 0 && ground > shift && down > ground && cur_buttons == LB);
    assert(cur_x == 320 && cur_y == 240 + 96); /* facing down, as at the start */
    lift(1);
    run(300);
    assert(!cur_buttons && !key_state[D2R_VK_SHIFT] && by_cursor() && !item(HUD(ATTACK))->lit);

    /* Monsters out of reach or off the playfield are not chosen. */
    phone();
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 80, 600, 100, 31);
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 81, 700, 240, 20);
    look();
    from = mark();
    press(HUD(ATTACK), 1);
    run(200);
    assert(target_is(D2R_GAME_TARGET_NOTHING, 0, 0) && key_state[D2R_VK_SHIFT] && cur_buttons == LB);
    lift(1);
    run(300);
    /* Of two in reach the nearer one; the stick leans the choice. */
    phone();
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 90, 420, 240, 10);
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 91, 200, 240, 12);
    look();
    press(HUD(ATTACK), 1);
    run(100);
    assert(target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 90));
    lift(1);
    run(300);
    const d2r_apple_hud_item *ring = item(HUD(STICK));
    int cx = ring->rect.x + ring->rect.w / 2, cy = ring->rect.y + ring->rect.h / 2;
    finger(2, 1, cx, cy);
    finger(2, 0, cx - ring->rect.w / 2, cy);
    press(HUD(ATTACK), 1);
    run(300);
    assert(target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 91) && cur_buttons == LB);
    lift(1);
    lift(2);
    run(300);

    /* The game drops a held click when its path was blocked or after a kill:
     * a hero standing idle with Attack held gets the click again. */
    phone();
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    game.hero.mode = 1;
    look();
    from = mark();
    press(HUD(ATTACK), 1);
    run(3000);
    assert(count_presses(from, LB) >= 4 && count_presses(from, LB) <= 6);
    game.hero.mode = 7;
    run(200);
    int busy = mark();
    run(3000);
    assert(count_presses(busy, LB) <= 1 && cur_buttons == LB);
    lift(1);
    run(300);
}

static void casting(void) {
    phone();
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    look();
    run(40);
    /* The key's skill is chosen first (its F key), then the right button
     * goes down on the monster. */
    int from = mark();
    press(HUD(CAST1), 1);
    assert(key_state[D2R_VK_F1]);
    run(100);
    int f_down = find_key(from, D2R_VK_F1, 1), f_up = find_key(from, D2R_VK_F1, 0);
    int told = find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77);
    int down = find_press(from, RB);
    assert(f_down >= 0 && f_up > f_down && told > f_up && down > told);
    assert(gap(f_down, down) >= 30 && events[down].a == 400 && events[down].b == 170);
    assert(cur_buttons == RB && find_press(from, LB) < 0 && item(HUD(CAST1))->lit);
    lift(1);
    run(300);
    assert(!cur_buttons && by_cursor() && !item(HUD(CAST1))->lit);
    /* A tap casts once. */
    from = mark();
    press(HUD(CAST4), 1);
    lift(1);
    run(400);
    assert(key_tapped(from, D2R_VK_F1 + 3, 30) && count_presses(from, RB) == 1 && !cur_buttons);
    assert(gap(find_press(from, RB), find_release(from, RB)) >= 120);
    /* The second row. */
    from = mark();
    press(HUD(CAST7), 1);
    lift(1);
    run(400);
    assert(key_tapped(from, D2R_VK_F1 + 6, 30) && count_presses(from, RB) == 1);

    /* The thumb slides off the key: it now points where the cast goes, and
     * the cursor does the choosing again. */
    from = mark();
    const d2r_apple_hud_item *key = item(HUD(CAST2));
    int kx = key->rect.x + key->rect.w / 2, ky = key->rect.y + key->rect.h / 2;
    finger(1, 1, kx, ky);
    run(60);
    assert(cur_buttons == RB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77));
    finger(1, 0, kx - 80, ky);
    run(400);
    assert(cur_buttons == RB && by_cursor() && cur_x == 320 - 268 && cur_y == 240);
    finger(1, 0, kx, ky - 80);
    run(40);
    assert(cur_buttons == RB && cur_x == 320 && cur_y < 240 - 150);
    assert(count_presses(from, RB) == 2 && key_tapped(from, D2R_VK_F1 + 1, 30));
    lift(1);
    run(300);
    assert(!cur_buttons);

    /* Nobody there: the cast goes where the hero faces, at the ground. */
    phone();
    world();
    look();
    from = mark();
    press(HUD(CAST3), 1);
    run(200);
    assert(cur_buttons == RB && target_is(D2R_GAME_TARGET_NOTHING, 0, 0));
    assert(cur_x == 320 && cur_y == 240 + 96 && !key_state[D2R_VK_SHIFT]);
    lift(1);
    run(300);
    assert(!cur_buttons && by_cursor());
}

static void at_hand(void) {
    phone();
    world();
    d2r_game_unit *npc = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 9, 300, 200, 5);
    look();
    /* Nobody to fight and a townsman next to the hero: the main button talks
     * to him, and says so. */
    const d2r_apple_hud_item *key = item(HUD(ATTACK));
    assert(key && !strcmp(key->label, "Talk") && key->glyph == D2R_APPLE_GLYPH_HAND && !key->lit);
    /* Hands off, the game's own cursor rests on him, so the game lights him
     * up and names him as it does under a mouse. */
    int from = mark();
    run(100);
    assert(cur_x == 300 && cur_y == 170 && !cur_buttons && by_cursor());
    assert(find_press(from, LB) < 0);
    from = mark();
    tap_key(HUD(ATTACK));
    run(300);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 9) >= 0);
    assert(count_presses(from, LB) == 1 && !cur_buttons && find_key(from, D2R_VK_SHIFT, 1) < 0);
    /* The pick-up key with nothing to take: dim, and it does nothing. */
    key = item(HUD(PICKUP));
    assert(key && key->dim && !key->lit && key->shape == D2R_APPLE_SHAPE_WIDE && !strcmp(key->label, "Pick up"));
    from = mark();
    tap_key(HUD(PICKUP));
    run(300);
    assert(find_press(from, LB) < 0 && find_press(from, RB) < 0);
    /* Loot: the key wakes and takes the nearest piece. The main button keeps
     * its own business, and the cursor rests on the loot now. */
    d2r_game_unit *loot = unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 6);
    d2r_game_unit *further = unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 501, 380, 280, 20);
    look();
    assert(!item(HUD(PICKUP))->dim && !strcmp(item(HUD(ATTACK))->label, "Talk"));
    run(100);
    assert(cur_x == 350 && cur_y == 250 && !cur_buttons);
    from = mark();
    press(HUD(PICKUP), 1);
    run(20);
    int told = find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 500);
    int down = find_press(from, LB);
    assert(told >= 0 && down > told && events[down].a == 350 && events[down].b == 250);
    /* Held on: that piece is taken, so the next one, with a press of its own
     * (the game does not move a held click to a new target). */
    loot->role = D2R_GAME_ROLE_NONE;
    int taken = mark();
    run(400);
    int up = find_release(taken, LB);
    told = find_target(taken, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 501);
    down = find_press(taken, LB);
    assert(up >= 0 && told > up && down > told && gap(up, down) >= 90);
    assert(cur_buttons == LB && cur_x == 380 && cur_y == 280);
    /* Nothing left: the click ends though the thumb is still down. */
    further->role = D2R_GAME_ROLE_NONE;
    run(300);
    assert(!cur_buttons && item(HUD(PICKUP))->dim);
    lift(1);
    run(300);
    assert(by_cursor() && cur_x == 300 && cur_y == 170); /* resting on the townsman again */
    /* A tap takes one piece and stops there. */
    loot->role = D2R_GAME_ROLE_ITEM;
    further->role = D2R_GAME_ROLE_ITEM;
    look();
    from = mark();
    tap_key(HUD(PICKUP));
    run(100);
    loot->role = D2R_GAME_ROLE_NONE;
    run(500);
    assert(count_presses(from, LB) == 1 && !cur_buttons);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 501) < 0);
    further->role = D2R_GAME_ROLE_NONE;
    /* An enemy in reach: the main button is for fighting. */
    d2r_game_unit *foe = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 25);
    look();
    key = item(HUD(ATTACK));
    assert(!strcmp(key->label, "Attack") && key->glyph == D2R_APPLE_GLYPH_ATTACK);
    from = mark();
    tap_key(HUD(ATTACK));
    run(300);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) >= 0);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 9) < 0);
    /* One too far off to be attacked does not count. */
    foe->dist = 31;
    look();
    assert(!strcmp(item(HUD(ATTACK))->label, "Talk"));
    foe->role = D2R_GAME_ROLE_NONE;
    /* Things to operate come after people, and only from close by. */
    npc->dist = 40;
    d2r_game_unit *chest = unit(D2R_GAME_UNIT_OBJECT, D2R_GAME_ROLE_OBJECT, 40, 360, 300, 10);
    look();
    assert(!strcmp(item(HUD(ATTACK))->label, "Use"));
    run(100);
    assert(cur_x == 360 && cur_y == 290 && !cur_buttons);
    from = mark();
    press(HUD(ATTACK), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_OBJECT, 40));
    assert(item(HUD(ATTACK))->lit);
    /* A press keeps what it took: an enemy walking up does not turn the
     * thumb on the chest into an attack. */
    foe->role = D2R_GAME_ROLE_ENEMY;
    foe->dist = 8;
    look();
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_OBJECT, 40));
    assert(!strcmp(item(HUD(ATTACK))->label, "Use") && count_presses(from, LB) == 1);
    lift(1);
    run(300);
    assert(!cur_buttons && !strcmp(item(HUD(ATTACK))->label, "Attack") && !item(HUD(ATTACK))->lit);
    /* Nothing near: Attack swings where the hero stands. */
    foe->role = D2R_GAME_ROLE_NONE;
    chest->dist = 13;
    look();
    assert(!strcmp(item(HUD(ATTACK))->label, "Attack"));
    from = mark();
    press(HUD(ATTACK), 1);
    run(200);
    assert(cur_buttons == LB && key_state[D2R_VK_SHIFT] && target_is(D2R_GAME_TARGET_NOTHING, 0, 0));
    lift(1);
    run(300);
    assert(!cur_buttons && !key_state[D2R_VK_SHIFT]);
}

static void touching_the_world(void) {
    phone();
    world();
    unit(D2R_GAME_UNIT_OBJECT, D2R_GAME_ROLE_OBJECT, 40, 500, 300, 20); /* a chest, aimed at (500,290) */
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 200, 200, 25);
    look();
    /* A fingertip beside the chest is a click on the chest: the game is told
     * which thing, and no time is spent waiting for it to notice the cursor. */
    int from = mark();
    finger_at(1, 1, 530, 290);
    run(10);
    int told = find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_OBJECT, 40);
    int down = find_press(from, LB);
    assert(told >= 0 && down > told && near(cur_x, 530, 2) && near(cur_y, 290, 2));
    finger_at(1, -1, 530, 290);
    run(300);
    assert(!cur_buttons && by_cursor());
    /* On a monster's body, and a little beside it. */
    from = mark();
    finger_at(1, 1, 205, 160);
    finger_at(1, -1, 205, 160);
    run(300);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) >= 0);
    from = mark();
    finger_at(1, 1, 236, 180);
    finger_at(1, -1, 236, 180);
    run(300);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) >= 0);
    assert(count_presses(from, LB) == 1);
    /* Open ground: the cursor goes there at once and the click follows when
     * the game has had two frames to see what is under it. */
    from = mark();
    uint64_t began = now_ms;
    finger_at(1, 1, 100, 380);
    run(10);
    assert(near(cur_x, 100, 2) && near(cur_y, 380, 2) && !cur_buttons && by_cursor());
    run(200);
    down = find_press(from, LB);
    assert(down >= 0 && events[down].at - began >= 90 && cur_buttons == LB);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_OBJECT, 40) < 0);
    /* Held, it is a mouse button held: the cursor follows the finger. */
    finger_at(1, 0, 140, 300);
    run(20);
    assert(cur_buttons == LB && near(cur_x, 140, 2) && near(cur_y, 300, 2));
    /* A second finger makes it the right button there. */
    finger(2, 1, 195, 100);
    run(400);
    assert(cur_buttons == RB && near(cur_x, 140, 2));
    lift(2);
    lift(1);
    run(400);
    assert(!cur_buttons);
    /* Between two small things the nearer one gets it. */
    phone();
    world();
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 501, 300, 300, 30);
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 502, 345, 300, 30);
    look();
    from = mark();
    finger_at(1, 1, 326, 300);
    finger_at(1, -1, 326, 300);
    run(300);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 502) >= 0);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 501) < 0);
    /* Things the player has no business with are never chosen. */
    phone();
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NONE, 600, 300, 300, 4);
    unit(D2R_GAME_UNIT_PLAYER, D2R_GAME_ROLE_PLAYER, 601, 340, 300, 4);
    look();
    from = mark();
    finger_at(1, 1, 310, 280);
    finger_at(1, -1, 310, 280);
    run(300);
    assert(count_presses(from, LB) == 1 && by_cursor());
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 600) < 0);
    assert(!strcmp(item(HUD(ATTACK))->label, "Attack") && item(HUD(PICKUP))->dim);

    /* The game's own bar under a fingertip. The belt keys show what each
     * would drink, by what the game says is in the belt. */
    phone();
    world();
    look();
    assert(item(HUD(POTION1))->tone == D2R_APPLE_TONE_RUBY && !item(HUD(POTION4))->dim); /* not known */
    game.belt_known = 1;
    game.belt[0] = D2R_GAME_BELT_MANA; game.belt[1] = D2R_GAME_BELT_LIFE; game.belt[2] = D2R_GAME_BELT_BOTH;
    look();
    assert(item(HUD(POTION1))->tone == D2R_APPLE_TONE_SAPPHIRE && item(HUD(POTION2))->tone == D2R_APPLE_TONE_RUBY);
    assert(item(HUD(POTION3))->tone == D2R_APPLE_TONE_GOLD && !item(HUD(POTION3))->dim);
    assert(item(HUD(POTION4))->dim);
    /* A tap on a slot of the game's belt drinks from that column: its key,
     * and no click (a click would lift the potion out of the belt). */
    from = mark();
    tap_at(320 + 22 + 2 * 31 + 15, 480 - 24);
    run(300);
    assert(key_tapped(from, '3', 80) && find_press(from, LB) < 0 && find_press(from, RB) < 0);
    /* A tap on the life globe: the first potion that heals. The mana globe:
     * the first that fills that. */
    from = mark();
    tap_at(70, 434);
    run(300);
    assert(key_tapped(from, '2', 80) && find_press(from, LB) < 0);
    from = mark();
    tap_at(570, 440);
    run(300);
    assert(key_tapped(from, '1', 80) && find_press(from, LB) < 0);
    /* None of that kind: one that does both. */
    game.belt[1] = D2R_GAME_BELT_EMPTY;
    look();
    from = mark();
    tap_at(70, 434);
    run(300);
    assert(key_tapped(from, '3', 80) && find_key(from, '2', 1) < 0);
    /* None at all, or a touch just off the globe: a click like any other. */
    game.belt[2] = D2R_GAME_BELT_EMPTY;
    look();
    from = mark();
    tap_at(70, 434);
    run(300);
    assert(count_presses(from, LB) == 1 && find_key(from, '3', 1) < 0);
    game.belt[2] = D2R_GAME_BELT_BOTH;
    look();
    from = mark();
    tap_at(70 + 44, 434);
    run(300);
    assert(count_presses(from, LB) == 1 && find_key(from, '3', 1) < 0);
    /* With something on the cursor a tap on the belt is a click: that is
     * how it is put there. */
    thing.on = 1; thing.carried = 1;
    look();
    from = mark();
    tap_at(320 + 22 + 15, 480 - 24);
    run(300);
    assert(count_presses(from, LB) == 1 && find_key(from, '1', 1) < 0);
}

static void loot_and_keys(void) {
    phone();
    world();
    d2r_game_unit *loot = unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 20);
    run(10);
    look();
    /* Loot lies near: the labels show by themselves (Alt held). */
    run(100);
    assert(key_state[D2R_VK_MENU]);
    /* A key tapped meanwhile is not sent under Alt (Windows would make it a
     * system key): Alt steps aside and comes back. */
    int from = mark();
    tap_key(HUD(POTION1));
    run(200);
    int alt_up = find_key(from, D2R_VK_MENU, 0), one = find_key(from, '1', 1);
    int one_up = find_key(from, '1', 0), alt_back = find_key(from, D2R_VK_MENU, 1);
    assert(alt_up >= 0 && one > alt_up && one_up > one && alt_back > one_up && gap(one, one_up) >= 80);
    assert(key_state[D2R_VK_MENU]);
    from = mark();
    tap_key(HUD(POTION4));
    run(200);
    assert(key_tapped(from, '4', 80));
    /* Held and shown: Alt is left alone, however long. */
    from = mark();
    run(3000);
    assert(key_state[D2R_VK_MENU] && find_key(from, D2R_VK_MENU, 0) < 0);
    /* The game let go of the key by itself (its window lost the keyboard
     * for a moment): the labels are seen to be gone, and Alt is pressed
     * again as a keyboard's repeat would have. */
    labels_lost = 1;
    from = mark();
    run(700);
    alt_up = find_key(from, D2R_VK_MENU, 0);
    alt_back = find_key(from, D2R_VK_MENU, 1);
    assert(alt_up >= 0 && alt_back > alt_up && key_state[D2R_VK_MENU] && !labels_lost);
    from = mark();
    run(1000);
    assert(find_key(from, D2R_VK_MENU, 0) < 0); /* and that was that */
    /* The loot is gone: the labels stay a moment, then go. */
    loot->role = D2R_GAME_ROLE_NONE;
    run(1300);
    assert(key_state[D2R_VK_MENU]);
    run(400);
    assert(!key_state[D2R_VK_MENU]);

    /* The strip of keys, first page. */
    static const struct { int id; uint32_t vk; } first[] = {
        {HUD(MENU), D2R_VK_ESCAPE}, {HUD(ITEMS), 'I'}, {HUD(HERO), 'C'}, {HUD(SKILLS), 'T'},
        {HUD(QUESTS), 'Q'}, {HUD(MAP), D2R_VK_TAB}};
    for (unsigned i = 0; i < sizeof first / sizeof first[0]; ++i) {
        from = mark();
        tap_key(first[i].id);
        run(200);
        assert(key_tapped(from, first[i].vk, 80) && !key_state[first[i].vk]);
    }
    /* More turns the page. */
    assert(!item(HUD(LOOT)) && !item(HUD(MORE))->lit);
    tap_key(HUD(MORE));
    assert(item(HUD(LOOT)) && item(HUD(SWAP)) && !item(HUD(ITEMS)) && item(HUD(MORE))->lit);
    from = mark();
    tap_key(HUD(SWAP));
    run(200);
    assert(key_tapped(from, 'W', 80));
    from = mark();
    tap_key(HUD(RUN));
    run(200);
    assert(key_tapped(from, 'R', 80));
    /* Latches: labels on, stand still. */
    tap_key(HUD(LOOT));
    run(50);
    assert(key_state[D2R_VK_MENU] && item(HUD(LOOT))->lit);
    tap_key(HUD(LOOT));
    run(50);
    assert(!key_state[D2R_VK_MENU] && !item(HUD(LOOT))->lit);
    tap_key(HUD(STAND));
    run(50);
    assert(key_state[D2R_VK_SHIFT] && item(HUD(STAND))->lit);
    tap_key(HUD(STAND));
    run(50);
    assert(!key_state[D2R_VK_SHIFT]);
    /* Bind opens the game's skill fly-out: a click on its right-hand skill
     * icon, and the strip turns back. */
    from = mark();
    tap_key(HUD(BIND));
    run(400);
    int down = find_press(from, LB);
    assert(down >= 0 && events[down].a == 320 + 179 && events[down].b == 480 - 24);
    assert(count_presses(from, LB) == 1 && !cur_buttons && item(HUD(ITEMS)));
    /* The keyboard key. */
    tap_key(HUD(MORE));
    tap_key(HUD(KEYS));
    assert(keyboard_shown == 1 && item(HUD(KEYS))->lit);
    tap_key(HUD(KEYS));
    assert(keyboard_shown == 0);
}

/* ---- panels ----------------------------------------------------------------- */

static void panels(void) {
    phone();
    world();
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    thing.on = 1; thing.x = 500; thing.y = 300; thing.w = 28; thing.h = 56;
    look();
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    /* The whole picture stays, as the game shows it with a panel open: what
     * goes on beside the panel is in sight. An upright phone, where that
     * makes the panel small, offers to fill the picture with the open half. */
    assert(hud->mode == MODE(PANEL) && hud->layout.mode == D2R_APPLE_LAYOUT_DECK);
    assert(!hud->crop.w && hud->layout.game.w == 390 && hud->layout.game.h == 292);
    assert(item(HUD(ZOOM)) && !item(HUD(ZOOM))->lit);
    int world_side = mark();
    tap_at(120, 200);
    run(400);
    assert(count_presses(world_side, LB) == 1 && near(events[find_press(world_side, LB)].a, 120, 2));
    tap_key(HUD(ZOOM));
    hud = d2r_apple_play_hud(&play);
    assert(hud->crop.x == 320 && hud->crop.y == 0 && hud->crop.w == 320 && hud->crop.h == 480);
    assert(hud->layout.game.w == 390 && hud->layout.game.h == 585 && hud->layout.game.y == 47);
    assert(item(HUD(CLOSE)) && item(HUD(ZOOM)) && item(HUD(ZOOM))->lit && item(HUD(SHIFT)));
    assert(item(HUD(ITEMS)) && item(HUD(HERO)) && !item(HUD(STICK)) && !item(HUD(ATTACK)));

    /* A tap on empty panel space is a click there. */
    int from = mark();
    tap_at(400, 100);
    run(400);
    int down = find_press(from, LB);
    assert(count_presses(from, LB) == 1 && events[down].a == 400 && events[down].b == 100);
    assert(!cur_buttons && !thing.lifts && gap(down, find_release(down, LB)) >= 120);
    /* A tap on an item only puts the cursor on it: the game shows what it
     * is, and nothing is picked up by accident. */
    from = mark();
    tap_at(514, 328);
    run(700);
    assert(find_press(from, LB) < 0 && find_press(from, RB) < 0 && !thing.lifts);
    assert(cur_x == 514 && cur_y == 328);
    /* A tap somewhere else and the cursor no longer rests on it: the next
     * tap on it reads again. */
    tap_at(400, 100);
    run(400);
    from = mark();
    tap_at(514, 328);
    run(700);
    assert(find_press(from, LB) < 0 && !thing.lifts);
    /* A tap on the item the cursor rests on lifts it, however long after
     * the first and without having to hit the same pixel. */
    run(3000);
    from = mark();
    tap_at(518, 334);
    run(400);
    assert(thing.lifts == 1 && thing.carried && count_presses(from, LB) == 1 && !cur_buttons);
    /* With it in hand a tap puts it down. */
    from = mark();
    tap_at(400, 200);
    run(400);
    assert(thing.drops == 1 && !thing.carried && thing.x == 386 && thing.y == 172);
    assert(count_presses(from, LB) == 1);
    /* It lies under the cursor now and the game shows what it is, as after
     * a tap that read it: the next tap on it lifts it at once. */
    look();
    from = mark();
    tap_at(404, 206);
    run(400);
    assert(thing.lifts == 2 && thing.carried && count_presses(from, LB) == 1);
    tap_at(400, 200);
    run(400);
    assert(thing.drops == 2 && !thing.carried && thing.x == 386 && thing.y == 172);
    /* Dragging an item moves it: lifted where the finger went down, put down
     * where it left. */
    from = mark();
    finger_at(1, 1, 400, 200);
    run(100);
    assert(find_press(from, LB) < 0);
    finger_at(1, 0, 450, 260);
    run(300);
    down = find_press(from, LB);
    assert(thing.lifts == 3 && thing.carried && events[down].a == 400 && events[down].b == 200);
    finger_at(1, 0, 560, 400);
    run(50);
    assert(cur_x == 560 && cur_y == 400 && !cur_buttons && thing.carried);
    finger_at(1, -1, 560, 400);
    run(400);
    assert(thing.drops == 3 && !thing.carried && thing.x == 546 && thing.y == 372);
    assert(count_presses(from, LB) == 2 && find_press(from, RB) < 0 && !cur_buttons);
    /* The same after a drag: one tap where it was put down lifts it, and one puts it back. */
    look();
    from = mark();
    tap_at(556, 396);
    run(400);
    assert(thing.lifts == 4 && thing.carried && count_presses(from, LB) == 1);
    tap_at(560, 400);
    run(400);
    assert(thing.drops == 4 && !thing.carried && thing.x == 546 && thing.y == 372);
    /* A long press uses it (the right button), and lifting then does nothing. */
    from = mark();
    finger_at(1, 1, 560, 400);
    run(400);
    assert(!thing.used);
    run(300);
    assert(thing.used == 1);
    finger_at(1, -1, 560, 400);
    run(500);
    assert(thing.used == 1 && count_presses(from, RB) == 1 && find_press(from, LB) < 0);
    assert(!thing.carried && !cur_buttons);
    /* A slide that starts on empty space only moves the cursor. */
    from = mark();
    finger_at(1, 1, 340, 60);
    run(60);
    finger_at(1, 0, 560, 400);
    run(200);
    assert(cur_x == 560 && cur_y == 400 && !cur_buttons);
    finger_at(1, -1, 560, 400);
    run(400);
    assert(find_press(from, LB) < 0 && find_press(from, RB) < 0 && thing.lifts == 4);
    /* A long press on empty space is nothing. */
    from = mark();
    finger_at(1, 1, 340, 60);
    run(800);
    assert(find_press(from, LB) < 0 && find_press(from, RB) < 0);
    finger_at(1, -1, 340, 60);
    run(400);
    assert(find_press(from, RB) < 0);

    /* Zoom shows the whole picture and back. */
    tap_key(HUD(ZOOM));
    hud = d2r_apple_play_hud(&play);
    assert(!hud->crop.w && hud->layout.game.w == 390 && hud->layout.game.h == 292);
    assert(!item(HUD(ZOOM))->lit);
    from = mark();
    tap_at(120, 200); /* the playfield half is on screen again */
    run(400);
    down = find_press(from, LB);
    assert(down >= 0 && near(events[down].a, 120, 2) && near(events[down].b, 200, 2));
    tap_key(HUD(ZOOM));
    assert(d2r_apple_play_hud(&play)->crop.x == 320 && item(HUD(ZOOM))->lit);
    /* Shift is a latch here too (move a stack, buy many). */
    tap_key(HUD(SHIFT));
    run(50);
    assert(key_state[D2R_VK_SHIFT] && item(HUD(SHIFT))->lit);
    tap_key(HUD(SHIFT));
    run(50);
    assert(!key_state[D2R_VK_SHIFT]);
    /* Close is Escape; the game closes the panel and the world is back. */
    from = mark();
    tap_key(HUD(CLOSE));
    run(200);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80));
    game.ui &= ~BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_NONE;
    thing.on = 0;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(WORLD) && !hud->crop.w && hud->layout.game.h == 292 && item(HUD(STICK)));

    /* A panel on the left half: zoom is a choice that stays. */
    game.ui |= BIT(CHARACTER);
    game.panel_side = D2R_GAME_SIDE_LEFT;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PANEL) && hud->crop.x == 0 && hud->crop.w == 320);
    /* Both halves (the stash): the whole picture, until the player picks a
     * half; Zoom goes left, right, whole. */
    game.ui = BIT(GAME) | BIT(MINI_PANEL) | BIT(STASH) | BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_BOTH;
    thing.on = 1; thing.x = 100; thing.y = 200; thing.carried = 0;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PANEL) && !hud->crop.w && !item(HUD(ZOOM))->lit);
    tap_key(HUD(ZOOM));
    assert(d2r_apple_play_hud(&play)->crop.w == 320 && d2r_apple_play_hud(&play)->crop.x == 0);
    tap_key(HUD(ZOOM));
    assert(d2r_apple_play_hud(&play)->crop.w == 320 && d2r_apple_play_hud(&play)->crop.x == 320);
    tap_key(HUD(ZOOM));
    assert(!d2r_apple_play_hud(&play)->crop.w);
    tap_key(HUD(ZOOM));
    assert(d2r_apple_play_hud(&play)->crop.w == 320 && d2r_apple_play_hud(&play)->crop.x == 0);
    /* Something in hand may have to cross to the other half: the whole
     * picture comes back -- but never under a finger that is on it. */
    finger_at(1, 1, 114, 228);
    run(100);
    finger_at(1, 0, 200, 300);
    run(300);
    assert(thing.carried && d2r_apple_play_hud(&play)->crop.w == 320);
    finger_at(1, 0, 250, 300);
    run(100);
    assert(d2r_apple_play_hud(&play)->crop.w == 320 && cur_x == 250);
    finger_at(1, -1, 250, 300);
    assert(!d2r_apple_play_hud(&play)->crop.w); /* carried, both halves, finger gone */
    run(400);
    assert(!thing.carried && thing.drops == 5);
    assert(d2r_apple_play_hud(&play)->crop.w == 320);
    /* Another panel: the choice of half was for the one that is gone. */
    game.ui = BIT(GAME) | BIT(MINI_PANEL) | BIT(SHOP) | BIT(NPC_MENU);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(PANEL) && !d2r_apple_play_hud(&play)->crop.w);

    /* On its side the phone gains nothing from zooming: no crop, no Zoom key. */
    phone_wide();
    world();
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PANEL) && hud->layout.mode == D2R_APPLE_LAYOUT_OVER);
    assert(!hud->crop.w && !item(HUD(ZOOM)) && item(HUD(CLOSE)) && item(HUD(SHIFT)));
    /* Without a session the choice is forgotten. */
    phone();
    world();
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    tap_key(HUD(ZOOM));
    assert(d2r_apple_play_hud(&play)->crop.w == 320);
    d2r_apple_play_attached(&play, 0);
    d2r_apple_play_attached(&play, 1);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(PANEL) && !d2r_apple_play_hud(&play)->crop.w);
    /* A panel bit this layer does not know, with no half covered, is not a
     * panel: the world's controls stay. */
    phone();
    world();
    game.ui |= D2R_GAME_UI_BIT(0x1f) | BIT(AUTOMAP) | BIT(QUEST_BUTTON);
    labels_up = 1;
    look();
    assert((game.ui & BIT(ALT)) && d2r_apple_play_hud(&play)->mode == MODE(WORLD));
    labels_up = 0;
}

/* ---- the game's own lists, the skill fly-out, the chat line ------------------ */

static void menus(void) {
    phone();
    world();
    game.ui = BIT(GAME) | BIT(ESC_MENU);
    look();
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(MENU) && hud->count == 4 && !item(HUD(STICK)));
    assert(!strcmp(item(HUD(SELECT))->label, "Select"));
    static const struct { int id; uint32_t vk; } keys[] = {
        {HUD(UP), D2R_VK_UP}, {HUD(DOWN), D2R_VK_DOWN}, {HUD(SELECT), D2R_VK_RETURN},
        {HUD(BACK), D2R_VK_ESCAPE}};
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        int from = mark();
        tap_key(keys[i].id);
        run(200);
        assert(key_tapped(from, keys[i].vk, 80) && find_press(from, LB) < 0);
    }
    /* A key held stays down. */
    press(HUD(DOWN), 1);
    run(500);
    assert(key_state[D2R_VK_DOWN]);
    lift(1);
    run(100);
    assert(!key_state[D2R_VK_DOWN]);
    /* A tap on the picture still clicks. */
    int from = mark();
    finger_at(1, 1, 320, 200);
    run(10);
    assert(cur_buttons == LB && near(cur_x, 320, 2) && near(cur_y, 200, 2));
    finger_at(1, -1, 320, 200);
    run(300);
    assert(count_presses(from, LB) == 1 && !cur_buttons);
    /* Talking to someone is the same kind of list; a shop over it is a panel. */
    game.ui = BIT(GAME) | BIT(MINI_PANEL) | BIT(NPC_MENU);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(MENU));
    game.ui |= BIT(SHOP);
    game.panel_side = D2R_GAME_SIDE_BOTH;
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(PANEL));
    /* The pause menu wins over everything under it. */
    game.ui |= BIT(ESC_MENU);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(MENU));
}

/* The game's menu opens on Return to Game and takes the entry the cursor
 * lies on. So Esc in the world waits: the cursor that rests on a townsperson
 * goes to a corner of the picture first, the key goes down once it has rested
 * there, and there it stays, while the look still shows the world and for as
 * long as the menu is up. */
static int find_move(int from, int x, int y) {
    for (int i = from; i >= 0 && i < event_count; ++i)
        if (events[i].kind == 'P' && events[i].a == x && events[i].b == y) return i;
    return -1;
}
static int count_keys(int from, uint32_t vk, int down) {
    int n = 0;
    for (int i = find_key(from, vk, down); i >= 0; i = find_key(i + 1, vk, down)) ++n;
    return n;
}
static void menu_opens_still(void) {
    opened_out();
    world();
    d2r_game_unit *npc = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 9, 300, 200, 5);
    look();
    run(100);
    assert(cur_x == 300 && cur_y == 170 && by_cursor());
    npc->sx = 310;
    look();
    run(100);
    assert(cur_x == 310 && cur_y == 170); /* hands off, it follows him */
    int from = mark();
    press(HUD(MENU), 1);
    run(20);
    assert(cur_x == 2 && cur_y == 2 && !cur_buttons);  /* out of the way at once, */
    assert(find_key(from, D2R_VK_ESCAPE, 1) < 0);       /* and the key waits for that */
    run(100);
    int clear = find_move(from, 2, 2), esc = find_key(from, D2R_VK_ESCAPE, 1);
    assert(clear >= 0 && esc > clear && gap(clear, esc) >= 90);
    npc->sx = 330;
    npc->sy = 230;
    look();
    run(60);
    assert(cur_x == 2 && cur_y == 2); /* the world still shows; he walked on, the cursor did not follow */
    lift(1);
    game.ui = BIT(GAME) | BIT(ESC_MENU);
    look();
    run(900);
    assert(play.mode == MODE(MENU) && cur_x == 2 && cur_y == 2 && !cur_buttons);
    assert(find_press(from, LB) < 0 && find_press(from, RB) < 0);
    assert(count_keys(from, D2R_VK_ESCAPE, 1) == 1 && key_tapped(from, D2R_VK_ESCAPE, 80));
    /* In the menu the key does not wait. Back in the world it is hands off
     * again, a moment after the Esc that closed the menu. */
    from = mark();
    tap_key(HUD(BACK));
    assert(find_key(from, D2R_VK_ESCAPE, 1) >= 0);
    game.ui = BIT(GAME);
    look();
    run(200);
    assert(play.mode == MODE(WORLD) && cur_x == 2 && cur_y == 2);
    run(500);
    assert(cur_x == 330 && cur_y == 200 && by_cursor());
    /* A controller's Start is the same key. */
    npc->sx = 350;
    look();
    run(100);
    assert(cur_x == 350);
    from = mark();
    d2r_apple_play_pad_button(&play, D2R_APPLE_PAD_START, 1, now_ms);
    run(20);
    assert(cur_x == 2 && cur_y == 2 && find_key(from, D2R_VK_ESCAPE, 1) < 0);
    npc->sx = 370;
    look();
    run(100);
    d2r_apple_play_pad_button(&play, D2R_APPLE_PAD_START, 0, now_ms);
    assert(cur_x == 2 && cur_y == 2 && find_key(from, D2R_VK_ESCAPE, 1) >= 0);
}
/* What else that wait has to get right. */
static void menu_waits_for_the_cursor(void) {
    /* The quickest tap on the key is still a whole press of it, after the wait. */
    opened_out();
    world();
    unit(D2R_GAME_UNIT_OBJECT, D2R_GAME_ROLE_OBJECT, 17, 272, 212, 4); /* a chest, where the menu has an entry */
    look();
    run(100);
    assert(cur_x == 272 && !cur_buttons);
    int from = mark();
    tap_key(HUD(MENU));
    run(60);
    assert(find_key(from, D2R_VK_ESCAPE, 1) < 0 && cur_x == 2 && cur_y == 2);
    run(200);
    assert(count_keys(from, D2R_VK_ESCAPE, 1) == 1 && key_tapped(from, D2R_VK_ESCAPE, 80));
    assert(gap(find_move(from, 2, 2), find_key(from, D2R_VK_ESCAPE, 1)) >= 90);
    game.ui = BIT(GAME) | BIT(ESC_MENU);
    look();
    run(600);
    assert(play.mode == MODE(MENU) && cur_x == 2 && cur_y == 2);

    /* With the thumb on the stick the hero is walking, the button down
     * somewhere ahead of him: it comes up, then the cursor goes, then the key. */
    opened_out();
    world();
    look();
    const d2r_apple_hud_item *ring = item(HUD(STICK));
    int cx = ring->rect.x + ring->rect.w / 2, cy = ring->rect.y + ring->rect.h / 2;
    finger(1, 1, cx, cy);
    run(40);
    finger(1, 0, cx + ring->rect.w / 2, cy);
    run(200);
    assert(cur_buttons == LB && cur_x > 320);
    from = mark();
    press(HUD(MENU), 2);
    run(300);
    int up = find_release(from, LB), clear = find_move(from, 2, 2), esc = find_key(from, D2R_VK_ESCAPE, 1);
    assert(up >= 0 && clear >= up && esc > clear && gap(clear, esc) >= 90);
    assert(find_press(from, LB) < 0 && !cur_buttons && cur_x == 2 && cur_y == 2);
    /* No menu came of it (the game had something else to close): the stick,
     * which the thumb never left, has the hero walking again. */
    lift(2);
    run(400);
    assert(play.mode == MODE(WORLD) && cur_buttons == LB && cur_x > 320);
    assert(count_keys(from, D2R_VK_ESCAPE, 1) == 1);
    finger(1, -1, cx, cy);
    run(200);
    assert(!cur_buttons);

    /* The button is down at that very corner (a finger has just come down
     * on the picture there): it comes up before the key goes. */
    start(640, 960, (d2r_apple_rect){0, 0, 640, 960}, 640, 480); /* a point of the screen is a pixel of the game */
    world();
    look();
    run(100);
    from = mark();
    finger_at(1, 1, 2, 2);
    for (int i = 0; i < 40 && !cur_buttons; ++i) run(10);
    assert(cur_buttons == LB && cur_x == 2 && cur_y == 2);
    press(HUD(MENU), 2);
    run(300);
    up = find_release(from, LB);
    esc = find_key(from, D2R_VK_ESCAPE, 1);
    assert(up >= 0 && esc > up && !cur_buttons);
    lift(1);
    lift(2);

    /* The screen changes while the key still waits: it was meant for the
     * screen that is gone, and is not sent to the one that came. */
    opened_out();
    world();
    look();
    run(100);
    from = mark();
    press(HUD(MENU), 1);
    run(20);
    assert(find_key(from, D2R_VK_ESCAPE, 1) < 0);
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    run(600);
    lift(1);
    run(300);
    assert(play.mode == MODE(PANEL) && find_key(from, D2R_VK_ESCAPE, 1) < 0);
    /* There, Close is Esc at once, and the cursor is left where it is. */
    int x = cur_x, y = cur_y;
    from = mark();
    tap_key(HUD(CLOSE));
    assert(find_key(from, D2R_VK_ESCAPE, 1) >= 0 && cur_x == x && cur_y == y);
    run(200);
    assert(find_move(from, 2, 2) < 0);
}

static void picker(void) {
    phone();
    world();
    game.ui |= BIT(SKILL_PICKER);
    look();
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PICKER) && hud->count == 9 && item(HUD(CLOSE)));
    for (int id = HUD(CAST1); id <= HUD(CAST8); ++id)
        assert(item(id) && item(id)->shape == D2R_APPLE_SHAPE_KEY);
    /* Slide to read the skills, lift to choose the one under the finger. */
    int from = mark();
    finger_at(1, 1, 400, 300);
    run(100);
    finger_at(1, 0, 450, 350);
    run(100);
    assert(!cur_buttons && near(cur_x, 450, 2) && near(cur_y, 350, 2) && find_press(from, LB) < 0);
    finger_at(1, -1, 452, 352);
    run(400);
    int down = find_press(from, LB);
    assert(count_presses(from, LB) == 1 && near(events[down].a, 452, 2) && near(events[down].b, 352, 2));
    assert(!cur_buttons);
    /* An F key binds the skill under the cursor: the key alone, no click. */
    from = mark();
    tap_key(HUD(CAST3));
    run(200);
    assert(key_tapped(from, D2R_VK_F1 + 2, 80) && find_press(from, RB) < 0 && find_press(from, LB) < 0);
    from = mark();
    tap_key(HUD(CAST8));
    run(200);
    assert(key_tapped(from, D2R_VK_F1 + 7, 80) && find_press(from, RB) < 0);
    from = mark();
    tap_key(HUD(CLOSE));
    run(200);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80));
}

static void text_entry(void) {
    phone();
    world();
    look();
    assert(!keyboard_shown);
    /* The chat line opens: the keyboard comes up by itself, and goes with it. */
    game.ui |= BIT(CHAT);
    look();
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(TEXT) && keyboard_shown == 1 && item(HUD(KEYS))->lit);
    assert(hud->keyboard == 1);
    assert(item(HUD(BACK)) && item(HUD(SELECT)) && !strcmp(item(HUD(SELECT))->label, "Enter"));
    int from = mark();
    tap_key(HUD(SELECT));
    run(200);
    assert(key_tapped(from, D2R_VK_RETURN, 80));
    game.ui &= ~BIT(CHAT);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(WORLD) && keyboard_shown == 0);
    /* A keyboard the system hid is noticed. */
    game.ui |= BIT(CHAT);
    look();
    assert(keyboard_shown == 1);
    d2r_apple_controls_keyboard(&controls, 0);
    assert(!keyboard_shown && !item(HUD(KEYS))->lit);
    assert(!d2r_apple_play_hud(&play)->keyboard);
    tap_key(HUD(KEYS));
    assert(keyboard_shown == 1);
    game.ui &= ~BIT(CHAT);
    look();
    /* One the player brought up goes with its screen as well: the chat line
     * it was for is gone. */
    assert(keyboard_shown == 0 && !d2r_apple_play_hud(&play)->keyboard);
    /* A new hero's name is typed on a keyboard opened by hand, in the front
     * end. Left up, it would cover the lower part of the game that follows
     * and keep the picture pushed up above it. */
    phone();
    assert(d2r_apple_play_hud(&play)->mode == MODE(FRONT));
    tap_key(HUD(KEYS));
    assert(keyboard_shown == 1 && d2r_apple_play_hud(&play)->keyboard);
    world();
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(WORLD));
    assert(keyboard_shown == 0 && !d2r_apple_play_hud(&play)->keyboard);
    /* Within one screen it stays until it is sent away. */
    tap_key(HUD(MORE));
    tap_key(HUD(KEYS));
    assert(keyboard_shown == 1);
    run(500);
    assert(keyboard_shown == 1 && d2r_apple_play_hud(&play)->mode == MODE(WORLD));
    game.ui |= BIT(INVENTORY);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(PANEL) && keyboard_shown == 0);
}

/* ---- screens change, input is taken away ------------------------------------- */

static void changes(void) {
    phone();
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    look();
    const d2r_apple_hud_item *ring = item(HUD(STICK));
    int cx = ring->rect.x + ring->rect.w / 2, cy = ring->rect.y + ring->rect.h / 2;
    finger(1, 1, cx, cy);
    finger(1, 0, cx + ring->rect.w / 2, cy);
    press(HUD(CAST1), 2);
    run(200);
    assert(cur_buttons == RB);
    /* A panel opens under the thumbs: what they were doing belonged to the
     * world, so the buttons come up, the target goes back to the cursor, and
     * the fingers still down do nothing more. */
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    int opened = mark();
    run(300);
    assert(!cur_buttons && by_cursor() && !key_state[D2R_VK_F1]);
    finger(1, 0, cx, cy + 30);
    lift(1);
    lift(2);
    run(300);
    assert(find_press(opened, LB) < 0 && find_press(opened, RB) < 0);
    /* Back in the world a new touch works as ever. */
    game.ui &= ~BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_NONE;
    look();
    press(HUD(ATTACK), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77));

    /* The app loses focus: the layer underneath lets go of everything, and
     * this layer follows instead of pressing again for a finger it no longer
     * has. */
    d2r_apple_controls_cancel(&controls);
    assert(!cur_buttons && by_cursor());
    int cancelled = mark();
    run(500);
    lift(1);
    run(300);
    assert(find_press(cancelled, LB) < 0 && find_press(cancelled, RB) < 0);
    for (int vk = 0; vk < 256; ++vk) assert(!key_state[vk]);
    press(HUD(ATTACK), 1);
    run(100);
    assert(cur_buttons == LB);
    /* Its own cancel does the same from above. */
    d2r_apple_play_cancel(&play);
    assert(!cur_buttons && by_cursor());
    cancelled = mark();
    run(500);
    assert(find_press(cancelled, LB) < 0);
    /* The session ends with things held. */
    press(HUD(ATTACK), 1);
    tap_key(HUD(MORE));
    tap_key(HUD(STAND));
    run(100);
    assert(cur_buttons == LB && key_state[D2R_VK_SHIFT]);
    d2r_apple_play_attached(&play, 0);
    assert(!cur_buttons && !key_state[D2R_VK_SHIFT] && by_cursor());
    assert(!d2r_apple_play_hud(&play)->shown);
    /* No look at the game means no game: the front end's grammar. */
    d2r_apple_play_attached(&play, 1);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(WORLD));
    d2r_apple_play_snapshot(&play, NULL);
    assert(d2r_apple_play_hud(&play)->mode == MODE(FRONT));
}

/* ---- a controller ------------------------------------------------------------ */

static void pad(d2r_apple_pad_button b, int down) { d2r_apple_play_pad_button(&play, b, down, now_ms); }
static void sticks(float lx, float ly, float rx, float ry) {
    d2r_apple_play_pad_sticks(&play, lx, ly, rx, ry, 0.016f);
}
static void controller(void) {
    phone();
    world();
    d2r_game_unit *foe = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    look();
    /* The left stick walks. */
    int from = mark();
    sticks(1, 0, 0, 0);
    run(20);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_NOTHING, 0, 0));
    assert(cur_x == 320 + 96 && cur_y == 240);
    sticks(0, 0, 0, 0);
    run(200);
    assert(!cur_buttons && count_presses(from, LB) == 1);
    /* South: attack what is close enough to bite. */
    pad(PAD(SOUTH), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77));
    pad(PAD(SOUTH), 0);
    run(300);
    assert(!cur_buttons);
    /* Otherwise whatever is at hand; East always. */
    foe->dist = 20;
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 9, 300, 200, 5);
    look();
    pad(PAD(SOUTH), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 9));
    pad(PAD(SOUTH), 0);
    run(300);
    foe->dist = 8;
    look();
    pad(PAD(EAST), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 9));
    pad(PAD(EAST), 0);
    run(300);
    assert(!cur_buttons);
    /* Five casts. */
    static const struct { d2r_apple_pad_button b; uint32_t vk; } casts[] = {
        {PAD(WEST), D2R_VK_F1}, {PAD(NORTH), D2R_VK_F1 + 1}, {PAD(R1), D2R_VK_F1 + 2},
        {PAD(R2), D2R_VK_F1 + 3}, {PAD(L1), D2R_VK_F1 + 4}};
    for (unsigned i = 0; i < sizeof casts / sizeof casts[0]; ++i) {
        from = mark();
        pad(casts[i].b, 1);
        run(100);
        assert(cur_buttons == RB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77));
        assert(find_key(from, casts[i].vk, 1) >= 0 && find_press(from, RB) > find_key(from, casts[i].vk, 1));
        pad(casts[i].b, 0);
        run(300);
        assert(!cur_buttons && count_presses(from, RB) == 1 && !key_state[casts[i].vk]);
    }
    /* The belt, the menu, the map, the pack. */
    static const struct { d2r_apple_pad_button b; uint32_t vk; } taps[] = {
        {PAD(LEFT), '1'}, {PAD(UP), '2'}, {PAD(RIGHT), '3'}, {PAD(DOWN), '4'},
        {PAD(START), D2R_VK_ESCAPE}, {PAD(BACK), D2R_VK_TAB}, {PAD(R3), 'I'}};
    for (unsigned i = 0; i < sizeof taps / sizeof taps[0]; ++i) {
        from = mark();
        pad(taps[i].b, 1);
        pad(taps[i].b, 0);
        run(200);
        assert(key_tapped(from, taps[i].vk, 80));
    }
    /* L2 is Shift while held; L3 latches the labels. */
    pad(PAD(L2), 1);
    run(30);
    assert(key_state[D2R_VK_SHIFT]);
    pad(PAD(L2), 0);
    run(30);
    assert(!key_state[D2R_VK_SHIFT]);
    pad(PAD(L3), 1);
    pad(PAD(L3), 0);
    run(30);
    assert(key_state[D2R_VK_MENU]);
    pad(PAD(L3), 1);
    pad(PAD(L3), 0);
    run(30);
    assert(!key_state[D2R_VK_MENU]);
    /* The right stick moves the cursor; for a while after, the cursor is the
     * player's: it is not put back on the monster South would hit, and a cast
     * goes where it points with the game choosing by cursor. */
    run(100);
    assert(cur_x == 400 && cur_y == 170); /* resting on the monster, which is close enough to bite */
    for (int i = 0; i < 10; ++i) { sticks(0, 0, 1, 0); run(10); }
    int aimed_x = cur_x;
    assert(aimed_x > 400 + 60 && cur_y == 170);
    run(500);
    assert(cur_x == aimed_x);
    from = mark();
    pad(PAD(WEST), 1);
    run(100);
    assert(cur_buttons == RB && by_cursor() && cur_x == aimed_x);
    pad(PAD(WEST), 0);
    run(300);
    run(2600);
    assert(cur_x == 400 && cur_y == 170); /* left alone long enough: back to resting */
    /* With the monster further off, South is for the townsman, and so is the rest. */
    foe->dist = 20;
    look();
    run(100);
    assert(cur_x == 300 && cur_y == 170);
    foe->dist = 8;
    look();
    run(100);

    /* A button still down from the world does not click on the panel that
     * opened under it. */
    pad(PAD(SOUTH), 1);
    run(100);
    assert(cur_buttons == LB);
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    int opened = mark();
    run(400);
    assert(!cur_buttons && find_press(opened, LB) < 0);
    pad(PAD(SOUTH), 0);
    run(100);
    /* In a panel the sticks move the cursor, South and West are the mouse
     * buttons where it is, North latches Shift and East closes. */
    int x0 = cur_x, y0 = cur_y;
    for (int i = 0; i < 5; ++i) { sticks(0, 1, 0, 0); run(10); }
    assert(cur_y > y0 + 30 && cur_x == x0);
    for (int i = 0; i < 5; ++i) { sticks(0, 0, -1, 0); run(10); }
    assert(cur_x < x0 - 30);
    x0 = cur_x; y0 = cur_y;
    from = mark();
    pad(PAD(SOUTH), 1);
    run(50);
    assert(cur_buttons == LB && cur_x == x0 && cur_y == y0 && by_cursor());
    pad(PAD(SOUTH), 0);
    run(200);
    assert(!cur_buttons && count_presses(from, LB) == 1);
    pad(PAD(WEST), 1);
    run(50);
    assert(cur_buttons == RB);
    pad(PAD(WEST), 0);
    run(200);
    assert(!cur_buttons);
    pad(PAD(NORTH), 1);
    pad(PAD(NORTH), 0);
    run(30);
    assert(key_state[D2R_VK_SHIFT]);
    pad(PAD(NORTH), 1);
    pad(PAD(NORTH), 0);
    run(30);
    assert(!key_state[D2R_VK_SHIFT]);
    from = mark();
    pad(PAD(EAST), 1);
    pad(PAD(EAST), 0);
    run(200);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80));
    /* The game's lists: the pad's own up, down and choose. */
    game.ui = BIT(GAME) | BIT(ESC_MENU);
    game.panel_side = D2R_GAME_SIDE_NONE;
    look();
    static const struct { d2r_apple_pad_button b; uint32_t vk; } list[] = {
        {PAD(UP), D2R_VK_UP}, {PAD(DOWN), D2R_VK_DOWN}, {PAD(SOUTH), D2R_VK_RETURN},
        {PAD(EAST), D2R_VK_ESCAPE}, {PAD(START), D2R_VK_ESCAPE}};
    for (unsigned i = 0; i < sizeof list / sizeof list[0]; ++i) {
        from = mark();
        pad(list[i].b, 1);
        pad(list[i].b, 0);
        run(200);
        assert(key_tapped(from, list[i].vk, 80) && find_press(from, LB) < 0);
    }
    /* The front end (no hero): Start is Enter, South clicks where the cursor is. */
    memset(&game, 0, sizeof game);
    look();
    assert(d2r_apple_play_hud(&play)->mode == MODE(FRONT));
    from = mark();
    pad(PAD(START), 1);
    pad(PAD(START), 0);
    run(200);
    assert(key_tapped(from, D2R_VK_RETURN, 80));
    from = mark();
    pad(PAD(SOUTH), 1);
    run(50);
    assert(cur_buttons == LB);
    pad(PAD(SOUTH), 0);
    run(200);
    assert(!cur_buttons && count_presses(from, LB) == 1);
    /* A controller works without the touch controls on screen. */
    start(1280, 720, (d2r_apple_rect){0, 0, 1280, 720}, 640, 480);
    d2r_apple_play_touch_ui(&play, 0);
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    look();
    assert(!d2r_apple_play_hud(&play)->shown && d2r_apple_play_hud(&play)->mode == MODE(WORLD));
    pad(PAD(SOUTH), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77));
    pad(PAD(SOUTH), 0);
    run(300);
    assert(!cur_buttons);
}

/* A player who holds nothing but a controller: Back, held, reaches what the
 * More list holds for a thumb; the thumbs' keys step aside while it plays;
 * and the way into a cave is at hand like a chest. */
static void controller_alone(void) {
    opened_out();
    world();
    look();
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    assert(hud->count > 10 && item(HUD(STICK)) && item(HUD(ATTACK)));
    d2r_apple_rect picture = hud->layout.game, attack = item(HUD(ATTACK))->rect;
    /* The first push of a stick takes the keys off the picture, which stays where it is. */
    sticks(1, 0, 0, 0);
    run(20);
    sticks(0, 0, 0, 0);
    run(200);
    hud = d2r_apple_play_hud(&play);
    assert(hud->shown && hud->count == 0 && hud->knob_r == 0 && !cur_buttons);
    assert(!memcmp(&hud->layout.game, &picture, sizeof picture));

    /* Back held: what it reaches, laid out as the controller is, and nothing else. */
    pad(PAD(BACK), 1);
    run(20);
    hud = d2r_apple_play_hud(&play);
    static const struct { int id; const char *label; } sheet[] = {
        {HUD(ITEMS), "Items"}, {HUD(QUESTS), "Quests"}, {HUD(SKILLS), "Skills"}, {HUD(HERO), "Hero"},
        {HUD(SWAP), "L1 Swap"}, {HUD(RUN), "R1 Run"}, {HUD(KEYS), "L2 Keys"}, {HUD(BIND), "R2 Bind"}};
    assert(hud->count == (int)(sizeof sheet / sizeof sheet[0]) && hud->knob_r == 0);
    for (unsigned i = 0; i < sizeof sheet / sizeof sheet[0]; ++i) {
        const d2r_apple_hud_item *key = item(sheet[i].id);
        assert(key && !strcmp(key->label, sheet[i].label) && !key->pressed && !key->faint && !key->icon);
        assert(key->rect.x >= 0 && key->rect.y >= 0 && key->rect.x + key->rect.w <= 890 &&
               key->rect.y + key->rect.h <= 626);
        for (unsigned j = 0; j < i; ++j) {
            d2r_apple_rect a = key->rect, b = item(sheet[j].id)->rect;
            assert(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y);
        }
    }
    {
        /* The face buttons are their diamond: North over South, West left of
         * East, each as far from the middle as the others, and round. */
        d2r_apple_rect n = item(HUD(HERO))->rect, so = item(HUD(ITEMS))->rect;
        d2r_apple_rect w = item(HUD(SKILLS))->rect, e = item(HUD(QUESTS))->rect;
        int mx = n.x + n.w / 2, my = w.y + w.h / 2;
        assert(so.x + so.w / 2 == mx && e.y + e.h / 2 == my);
        assert(n.y + n.h / 2 < my && my < so.y + so.h / 2 && w.x + w.w / 2 < mx && mx < e.x + e.w / 2);
        assert(my - (n.y + n.h / 2) == (so.y + so.h / 2) - my && mx - (w.x + w.w / 2) == (e.x + e.w / 2) - mx);
        assert(my - (n.y + n.h / 2) == mx - (w.x + w.w / 2));
        assert(item(HUD(HERO))->shape == D2R_APPLE_SHAPE_ROUND && item(HUD(ITEMS))->shape == D2R_APPLE_SHAPE_ROUND &&
               item(HUD(SKILLS))->shape == D2R_APPLE_SHAPE_ROUND && item(HUD(QUESTS))->shape == D2R_APPLE_SHAPE_ROUND);
        assert(mx > 890 / 2); /* at the right, where they are in the hand */
        /* The shoulders in the upper corners, the triggers above the bumpers. */
        d2r_apple_rect l2 = item(HUD(KEYS))->rect, l1 = item(HUD(SWAP))->rect;
        d2r_apple_rect r2 = item(HUD(BIND))->rect, r1 = item(HUD(RUN))->rect;
        assert(l2.x == l1.x && r2.x == r1.x && l2.y == r2.y && l1.y == r1.y && l2.y < l1.y);
        assert(l2.x + l2.w < 890 / 2 && r2.x > 890 / 2 && l1.y + l1.h < n.y);
        assert(item(HUD(KEYS))->shape != D2R_APPLE_SHAPE_ROUND && item(HUD(RUN))->shape != D2R_APPLE_SHAPE_ROUND);
    }
    /* Each of them is its key: no cast, no attack, nothing taken from the ground. */
    static const struct { d2r_apple_pad_button b; uint32_t vk; } chords[] = {
        {PAD(SOUTH), 'I'}, {PAD(EAST), 'Q'}, {PAD(WEST), 'T'}, {PAD(NORTH), 'C'}, {PAD(L1), 'W'}, {PAD(R1), 'R'}};
    for (unsigned i = 0; i < sizeof chords / sizeof chords[0]; ++i) {
        int from = mark();
        pad(chords[i].b, 1);
        run(20);
        pad(chords[i].b, 0);
        run(200);
        assert(key_tapped(from, chords[i].vk, 80) && count_keys(from, chords[i].vk, 1) == 1);
        assert(find_press(from, LB) < 0 && find_press(from, RB) < 0);
        for (uint32_t vk = D2R_VK_F1; vk < D2R_VK_F1 + 8; ++vk) assert(find_key(from, vk, 1) < 0);
    }
    /* Let go after that, Back is not the map as well. */
    int from = mark();
    pad(PAD(BACK), 0);
    run(200);
    assert(find_key(from, D2R_VK_TAB, 1) < 0 && d2r_apple_play_hud(&play)->count == 0);
    /* By itself it is the map, when it comes up. */
    from = mark();
    pad(PAD(BACK), 1);
    run(100);
    assert(find_key(from, D2R_VK_TAB, 1) < 0);
    pad(PAD(BACK), 0);
    run(200);
    assert(key_tapped(from, D2R_VK_TAB, 80) && count_keys(from, D2R_VK_TAB, 1) == 1);
    /* A button still down when Back comes up lets go of its key. */
    from = mark();
    pad(PAD(BACK), 1);
    pad(PAD(NORTH), 1);
    run(100);
    assert(key_state['C']);
    pad(PAD(BACK), 0);
    run(200);
    assert(!key_state['C'] && find_key(from, D2R_VK_TAB, 1) < 0);
    pad(PAD(NORTH), 0);
    run(200);
    assert(find_key(from, D2R_VK_F1 + 1, 1) < 0 && !cur_buttons);
    /* With Back, L2 is the keyboard and not Shift. */
    pad(PAD(BACK), 1);
    pad(PAD(L2), 1);
    run(30);
    assert(keyboard_shown && !key_state[D2R_VK_SHIFT]);
    pad(PAD(L2), 0);
    pad(PAD(L2), 1);
    run(30);
    assert(!keyboard_shown && !key_state[D2R_VK_SHIFT]);
    pad(PAD(L2), 0);
    pad(PAD(BACK), 0);
    run(200);
    /* With Back, R2 opens the skill list: a click on the game's right-hand skill icon. */
    from = mark();
    pad(PAD(BACK), 1);
    pad(PAD(R2), 1);
    run(300);
    int icon = find_press(from, LB);
    assert(icon >= 0 && events[icon].a == 320 + 179 && events[icon].b == 480 - 24);
    assert(find_key(from, D2R_VK_F1 + 3, 1) < 0 && find_press(from, RB) < 0);
    pad(PAD(R2), 0);
    pad(PAD(BACK), 0);
    run(300);
    assert(!cur_buttons && find_key(from, D2R_VK_TAB, 1) < 0);
    /* In that list a cast button is its F key, which binds the skill under the cursor. */
    game.ui |= BIT(SKILL_PICKER);
    look();
    assert(play.mode == MODE(PICKER));
    from = mark();
    pad(PAD(NORTH), 1);
    run(20);
    pad(PAD(NORTH), 0);
    run(200);
    assert(key_tapped(from, D2R_VK_F1 + 1, 80) && find_press(from, LB) < 0 && find_press(from, RB) < 0);
    game.ui &= ~BIT(SKILL_PICKER);
    look();
    run(100);

    /* A finger brings the thumbs' keys back, and that touch is for none of them. */
    assert(d2r_apple_play_hud(&play)->count == 0);
    from = mark();
    finger(1, 1, attack.x + attack.w / 2, attack.y + attack.h / 2);
    run(100);
    assert(d2r_apple_play_hud(&play)->count > 10 && !item(HUD(ATTACK))->pressed);
    lift(1);
    run(200);
    assert(find_press(from, LB) < 0 && find_press(from, RB) < 0);
    press(HUD(ATTACK), 1);
    run(100);
    assert(cur_buttons == LB);
    lift(1);
    run(300);

    /* A button takes the keys off as a stick does. */
    opened_out();
    world();
    look();
    assert(d2r_apple_play_hud(&play)->count > 10);
    pad(PAD(L3), 1);
    pad(PAD(L3), 0);
    run(30);
    assert(d2r_apple_play_hud(&play)->count == 0);
    {
        /* With nobody to fight, the bottom of the diamond says what its button
         * would do with what is at hand, see-through on the picture. */
        pad(PAD(BACK), 1);
        run(20);
        d2r_apple_rect south = item(HUD(ITEMS))->rect;
        pad(PAD(BACK), 0);
        run(300); /* the map this was, and off again */
        pad(PAD(BACK), 1);
        pad(PAD(BACK), 0);
        run(300);
        d2r_game_unit *who = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 9, 300, 200, 5);
        look();
        run(100);
        const d2r_apple_hud *shown = d2r_apple_play_hud(&play);
        const d2r_apple_hud_item *says = item(HUD(ATTACK));
        assert(shown->count == 1 && says && !strcmp(says->label, "Talk") && says->faint && !says->icon &&
               says->shape == D2R_APPLE_SHAPE_ROUND && says->glyph == D2R_APPLE_GLYPH_HAND);
        assert(!memcmp(&says->rect, &south, sizeof south));
        static const struct { unsigned type; d2r_game_role role; const char *label; } hands[] = {
            {D2R_GAME_UNIT_OBJECT, D2R_GAME_ROLE_OBJECT, "Use"},
            {D2R_GAME_UNIT_TILE, D2R_GAME_ROLE_EXIT, "Enter"},
            {D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, "Pick up"}};
        for (unsigned i = 0; i < sizeof hands / sizeof hands[0]; ++i) {
            who->type = (uint8_t)hands[i].type;
            who->role = (uint8_t)hands[i].role;
            look();
            run(40);
            assert(d2r_apple_play_hud(&play)->count == 1 && !strcmp(item(HUD(ATTACK))->label, hands[i].label));
        }
        /* It is what South then does. */
        int before = mark();
        pad(PAD(SOUTH), 1);
        run(200);
        assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 9) && find_press(before, LB) >= 0);
        pad(PAD(SOUTH), 0);
        run(300);
        /* Something close enough to bite: South fights, and says nothing. */
        d2r_game_unit *biter = unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
        look();
        run(40);
        assert(d2r_apple_play_hud(&play)->count == 0);
        biter->dist = 20;
        look();
        run(40);
        assert(d2r_apple_play_hud(&play)->count == 1);
        /* A panel open: four of the six keys stay what they were, Bind has no
         * list to open; the game's menu: the keyboard and no more. */
        game.ui |= BIT(INVENTORY);
        game.panel_side = D2R_GAME_SIDE_RIGHT;
        look();
        run(40);
        assert(play.mode == MODE(PANEL) && d2r_apple_play_hud(&play)->count == 0);
        pad(PAD(BACK), 1);
        run(20);
        assert(d2r_apple_play_hud(&play)->count == 7 && !item(HUD(BIND)) && item(HUD(KEYS)) && item(HUD(SWAP)) &&
               item(HUD(RUN)) && item(HUD(HERO)) && item(HUD(ITEMS)) && item(HUD(SKILLS)) && item(HUD(QUESTS)));
        pad(PAD(NORTH), 1); /* so that Back is not the map when it comes up */
        pad(PAD(NORTH), 0);
        pad(PAD(BACK), 0);
        run(300);
        game.ui = BIT(GAME) | BIT(ESC_MENU);
        game.panel_side = 0;
        look();
        run(40);
        assert(play.mode == MODE(MENU) && d2r_apple_play_hud(&play)->count == 0);
        pad(PAD(BACK), 1);
        run(20);
        assert(d2r_apple_play_hud(&play)->count == 1 && !strcmp(item(HUD(KEYS))->label, "L2 Keys"));
        pad(PAD(BACK), 0);
        run(300);
    }
    {
        /* The prompt and the sheet keep off a button of the game's and off
         * what the game writes over it. */
        static const d2r_apple_rect game_button[2] = {{569, 342, 32, 32}, {567, 287, 32, 32}};
        static const uint64_t game_bit[2] = {BIT(NEW_SKILL), BIT(HELP_BUTTON)};
        d2r_apple_rect usual = {0, 0, 0, 0};
        for (int showing = 0; showing < 4; ++showing) {
            start(951, 669, (d2r_apple_rect){0, 0, 951, 635}, 640, 480);
            world();
            for (int b = 0; b < 2; ++b)
                if (showing & (1 << b)) game.ui |= game_bit[b];
            unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 9, 300, 200, 5);
            look();
            sticks(0, 0, 1, 0);
            run(20);
            sticks(0, 0, 0, 0);
            run(60);
            const d2r_apple_hud *shown = d2r_apple_play_hud(&play);
            assert(shown->count == 1 && item(HUD(ATTACK)) && !strcmp(item(HUD(ATTACK))->label, "Talk"));
            d2r_apple_rect says = item(HUD(ATTACK))->rect;
            if (!showing) usual = says;
            pad(PAD(BACK), 1);
            run(20);
            shown = d2r_apple_play_hud(&play);
            assert(shown->count == 8 && !memcmp(&item(HUD(ITEMS))->rect, &says, sizeof says));
            for (int b = 0; b < 2; ++b) {
                if (!(showing & (1 << b))) continue;
                int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                assert(d2r_apple_play_to_window(&play, game_button[b].x, game_button[b].y, &x0, &y0));
                assert(d2r_apple_play_to_window(&play, game_button[b].x + game_button[b].w - 1,
                                                game_button[b].y + game_button[b].h - 1, &x1, &y1));
                y0 -= 20; /* its caption */
                for (int i = 0; i < shown->count; ++i) {
                    d2r_apple_rect r = shown->items[i].rect;
                    assert(r.x + r.w <= x0 || x1 < r.x || r.y + r.h <= y0 || y1 < r.y);
                }
            }
            /* With none of them showing it is where it always is; with Help up it had to move. */
            if (showing & 2) assert(memcmp(&says, &usual, sizeof says));
            pad(PAD(NORTH), 1);
            pad(PAD(NORTH), 0);
            pad(PAD(BACK), 0);
            run(300);
        }
    }
    {
        /* Come into an area, the hero stands in its doorway, and the way back
         * is at hand at once. It is not offered until he has left the spot. */
        opened_out();
        world();
        game.level = 8;
        game.hero.wx = 7517 * 65536; game.hero.wy = 5020 * 65536;
        unit(D2R_GAME_UNIT_TILE, D2R_GAME_ROLE_EXIT, 7, 330, 230, 3);
        look();
        run(100);
        assert(!strcmp(item(HUD(ATTACK))->label, "Attack"));
        press(HUD(ATTACK), 1);
        run(200);
        assert(cur_buttons == LB && !target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_TILE, 7));
        lift(1);
        run(300);
        pad(PAD(SOUTH), 1);
        run(200);
        assert(d2r_apple_play_hud(&play)->count == 0 && !target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_TILE, 7));
        pad(PAD(SOUTH), 0);
        pad(PAD(EAST), 1);
        run(200);
        assert(!cur_buttons);
        pad(PAD(EAST), 0);
        run(300);
        finger(1, 1, 400, 300); /* the keys again */
        lift(1);
        run(100);
        game.hero.wy = 5023 * 65536; /* three tiles off: not yet */
        look();
        run(100);
        assert(!strcmp(item(HUD(ATTACK))->label, "Attack"));
        game.hero.wy = 5024 * 65536;
        look();
        run(100);
        assert(!strcmp(item(HUD(ATTACK))->label, "Enter"));
        game.hero.wy = 5020 * 65536; /* and it stays offered where he came in: he has been away */
        look();
        run(100);
        assert(!strcmp(item(HUD(ATTACK))->label, "Enter"));
        game.level = 2; /* through it: the same on the other side */
        game.hero.wx = 4455 * 65536; game.hero.wy = 5260 * 65536;
        look();
        run(100);
        assert(!strcmp(item(HUD(ATTACK))->label, "Attack"));
        game.hero.wx = 4460 * 65536;
        look();
        run(100);
        assert(!strcmp(item(HUD(ATTACK))->label, "Enter"));
    }
    {
        /* A window lower than a phone's: the sheet is still all on it. */
        start(568, 320, (d2r_apple_rect){0, 0, 568, 299}, 640, 480);
        world();
        look();
        pad(PAD(BACK), 1);
        run(20);
        const d2r_apple_hud *low = d2r_apple_play_hud(&play);
        assert(low->count == 8);
        for (int i = 0; i < low->count; ++i) {
            d2r_apple_rect r = low->items[i].rect;
            assert(r.x >= 0 && r.y >= 0 && r.x + r.w <= 568 && r.y + r.h <= 299);
            for (int j = 0; j < i; ++j) { /* and no key on another */
                d2r_apple_rect o = low->items[j].rect;
                assert(r.x + r.w <= o.x || o.x + o.w <= r.x || r.y + r.h <= o.y || o.y + o.h <= r.y);
            }
        }
        pad(PAD(NORTH), 1);
        pad(PAD(NORTH), 0);
        pad(PAD(BACK), 0);
        run(300);
        /* Lower still, the diamond keeps to the screen before it keeps clear of the shoulders. */
        start(480, 240, (d2r_apple_rect){0, 0, 480, 240}, 640, 480);
        world();
        look();
        pad(PAD(BACK), 1);
        run(20);
        low = d2r_apple_play_hud(&play);
        assert(low->count == 8);
        for (int i = 0; i < low->count; ++i) {
            d2r_apple_rect r = low->items[i].rect;
            assert(r.x >= 0 && r.y >= 0 && r.x + r.w <= 480 && r.y + r.h <= 240);
        }
        pad(PAD(NORTH), 1);
        pad(PAD(NORTH), 0);
        pad(PAD(BACK), 0);
        run(300);
    }

    /* The way into a cave, nine steps off: the cursor rests on it, the main
     * button says Enter and names it to the game. */
    opened_out();
    world();
    d2r_game_unit *cave = unit(D2R_GAME_UNIT_TILE, D2R_GAME_ROLE_EXIT, 31, 380, 200, 9);
    look();
    run(100);
    assert(!strcmp(item(HUD(ATTACK))->label, "Enter") && cur_x == 380 && cur_y == 190 && !cur_buttons);
    press(HUD(ATTACK), 1);
    run(200);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_TILE, 31));
    lift(1);
    run(300);
    assert(!cur_buttons);
    /* A controller's East, and its South. */
    pad(PAD(EAST), 1);
    run(200);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_TILE, 31));
    pad(PAD(EAST), 0);
    run(300);
    pad(PAD(SOUTH), 1);
    run(200);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_TILE, 31));
    pad(PAD(SOUTH), 0);
    run(300);
    finger(1, 1, 400, 300); /* the keys again */
    lift(1);
    run(100);
    /* Too far to be meant, it is not offered. */
    cave->dist = 20;
    look();
    run(100);
    assert(!strcmp(item(HUD(ATTACK))->label, "Attack"));
    /* A chest nearer by comes first; with a monster in sight the main button fights. */
    cave->dist = 9;
    unit(D2R_GAME_UNIT_OBJECT, D2R_GAME_ROLE_OBJECT, 17, 300, 220, 4);
    look();
    run(100);
    assert(!strcmp(item(HUD(ATTACK))->label, "Use") && cur_x == 300 && cur_y == 210);
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 420, 260, 12);
    look();
    run(100);
    assert(!strcmp(item(HUD(ATTACK))->label, "Attack"));
    /* And there the cursor rests on that monster, so the game names it before the press. */
    assert(cur_x == 420 && cur_y == 230 && !cur_buttons && by_cursor());
}

/* ---- where the controls are --------------------------------------------------- */

static int inside(d2r_apple_rect in, d2r_apple_rect out) {
    return in.x >= out.x && in.y >= out.y && in.x + in.w <= out.x + out.w &&
           in.y + in.h <= out.y + out.h;
}
static int overlap(const d2r_apple_hud_item *a, const d2r_apple_hud_item *b) {
    d2r_apple_rect p = a->rect, q = b->rect;
    if (a->shape == D2R_APPLE_SHAPE_ROUND && b->shape == D2R_APPLE_SHAPE_ROUND) {
        long long dx = (p.x + p.w / 2) - (q.x + q.w / 2), dy = (p.y + p.h / 2) - (q.y + q.h / 2);
        long long reach = p.w / 2 + q.w / 2;
        return dx * dx + dy * dy < reach * reach;
    }
    return p.x < q.x + q.w && q.x < p.x + p.w && p.y < q.y + q.h && q.y < p.y + p.h;
}
static int meet(d2r_apple_rect a, d2r_apple_rect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
static const int k_fly_out[9] = {HUD(HERO), HUD(SKILLS), HUD(QUESTS), HUD(SWAP), HUD(RUN), HUD(STAND),
                                 HUD(LOOT), HUD(KEYS), HUD(BIND)};
static int in_fly_out(int id) {
    for (int i = 0; i < 9; ++i)
        if (k_fly_out[i] == id) return 1;
    return 0;
}
typedef struct screen { int w, h, l, t, r, b; } screen;
static int scene_mode, scene_page, scene_buttons;
static screen scene_screen;
static void scene(void) {
    const screen *s = &scene_screen;
    start(s->w, s->h, (d2r_apple_rect){s->l, s->t, s->w - s->l - s->r, s->h - s->t - s->b}, 640, 480);
    if (scene_mode == MODE(FRONT)) return;
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 9, 300, 200, 5);
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 6); /* so that the pick-up key is there */
    if (scene_buttons) game.ui |= BIT(NEW_STATS) | BIT(NEW_SKILL) | BIT(HELP_BUTTON); /* the game's own, over its globes */
    if (scene_mode == MODE(PANEL)) { game.ui |= BIT(INVENTORY); game.panel_side = D2R_GAME_SIDE_RIGHT; }
    if (scene_mode == MODE(MENU)) game.ui = BIT(GAME) | BIT(ESC_MENU);
    if (scene_mode == MODE(PICKER)) game.ui |= BIT(SKILL_PICKER);
    if (scene_mode == MODE(TEXT)) game.ui |= BIT(CHAT);
    look();
    if (scene_page) tap_key(HUD(MORE));
    assert(d2r_apple_play_hud(&play)->mode == scene_mode);
}
static unsigned screens_checked;
static unsigned long hud_geometry(void) {
    /* Phones and tablets, upright and on their sides, a tablet sharing its
     * screen, a foldable's two screens both ways, and the simulator window
     * this app was first tuned in. */
    static const screen screens[] = {
        {320, 568, 0, 20, 0, 0}, {568, 320, 0, 0, 0, 0}, {375, 667, 0, 20, 0, 0},
        {667, 375, 0, 0, 0, 0}, {375, 812, 0, 44, 0, 34}, {812, 375, 44, 0, 44, 21},
        {390, 844, 0, 47, 0, 34}, {844, 390, 47, 0, 47, 21}, {393, 852, 0, 59, 0, 34},
        {852, 393, 59, 0, 59, 21}, {430, 932, 0, 59, 0, 34}, {932, 430, 59, 0, 59, 21},
        {744, 1133, 0, 24, 0, 20}, {1133, 744, 0, 24, 0, 20}, {820, 1180, 0, 24, 0, 20},
        {1180, 820, 0, 24, 0, 20}, {1024, 1366, 0, 24, 0, 20}, {1366, 1024, 0, 24, 0, 20},
        {320, 1180, 0, 24, 0, 20}, {590, 820, 0, 24, 0, 20}, {466, 678, 42, 17, 42, 17},
        {890, 626, 0, 0, 0, 0}, {890, 626, 0, 0, 0, 21}, {626, 890, 0, 0, 0, 0},
        {951, 669, 0, 0, 0, 0}, {678, 466, 0, 0, 0, 0}, {678, 466, 42, 17, 42, 17},
        {678, 466, 0, 0, 84, 34}, {466, 678, 0, 0, 84, 34}, {890, 626, 0, 0, 84, 34},
        {1024, 768, 0, 20, 0, 0}, {640, 480, 0, 0, 0, 0}};
    unsigned long checked = 0;
    screens_checked = sizeof screens / sizeof screens[0];
    for (unsigned n = 0; n < sizeof screens / sizeof screens[0]; ++n) {
        for (int mode = 0; mode < D2R_APPLE_PLAY_MODE_COUNT; ++mode) {
            for (int kind = 0; kind < (mode == MODE(WORLD) ? 4 : 1); ++kind) {
                int page = kind & 1;
                scene_screen = screens[n]; scene_mode = mode; scene_page = page; scene_buttons = kind >> 1;
                scene();
                d2r_apple_hud hud = *d2r_apple_play_hud(&play);
                const d2r_apple_layout *l = &hud.layout;
                assert(hud.shown && hud.count > 0 && hud.count <= D2R_APPLE_HUD_MAX);
                assert(l->mode == D2R_APPLE_LAYOUT_DECK || l->mode == D2R_APPLE_LAYOUT_OVER);
                int over = l->mode == D2R_APPLE_LAYOUT_OVER;
                const d2r_apple_rect window = {0, 0, screens[n].w, screens[n].h};
                const d2r_apple_rect reach = {l->safe.x - 4, l->safe.y - 4, l->safe.w + 8, l->safe.h + 8};
                assert(inside(l->game, over ? window : l->safe));
                for (int i = 0; i < hud.count; ++i) {
                    const d2r_apple_hud_item *a = &hud.items[i];
                    assert(a->id > 0 && a->id < D2R_APPLE_HUD_COUNT && a->rect.w >= 24 && a->rect.h >= 24);
                    assert(strcmp(d2r_apple_hud_name(a->id), "none"));
                    /* On screen and off the notch: all of it, but for a
                     * control that is one of the game's globes, which lies
                     * where the globe does and has its middle in reach. */
                    if (!a->hollow) assert(inside(a->rect, over ? reach : l->safe));
                    else assert(inside(a->rect, l->game) &&
                                inside((d2r_apple_rect){a->rect.x + a->rect.w / 2, a->rect.y + a->rect.h / 2, 1, 1}, l->safe));
                    if (!over) {
                        /* A deck: off the picture, and nothing see-through. */
                        assert(inside(a->rect, l->deck) && !a->faint && !a->hollow && !a->icon);
                    } else {
                        /* What lies on the picture lets it show through;
                         * the fly-out, there for a moment, does not. */
                        int on = meet(a->rect, l->game);
                        if (a->id != HUD(STICK))
                            assert(a->faint == (on && !(mode == MODE(WORLD) && in_fly_out(a->id))));
                        /* Only what is one of the game's globes is hollow:
                         * the stick and the main button in the world, Shift
                         * and Close while a panel is open, Back and Select
                         * in a menu. */
                        assert(!a->hollow || (mode == MODE(WORLD) && (a->id == HUD(STICK) || a->id == HUD(ATTACK))) ||
                               (mode == MODE(PANEL) && (a->id == HUD(SHIFT) || a->id == HUD(CLOSE))) ||
                               (mode == MODE(MENU) && (a->id == HUD(BACK) || a->id == HUD(SELECT))));
                        assert(!a->icon || (a->shape == D2R_APPLE_SHAPE_ROUND && a->rect.w >= 28));
                        /* No key lies on the open panel (the inventory, on
                         * the right half of the picture). */
                        if (mode == MODE(PANEL) && !a->hollow)
                            assert(!meet(a->rect, (d2r_apple_rect){l->game.x + l->game.w / 2, l->game.y,
                                                                    l->game.w - l->game.w / 2, l->game.h}));
                    }
                    if (a->shape == D2R_APPLE_SHAPE_ROUND || a->shape == D2R_APPLE_SHAPE_RING)
                        assert(a->rect.w == a->rect.h);
                    if (a->id != HUD(STICK) && a->glyph == D2R_APPLE_GLYPH_NONE) assert(a->label[0]);
                    assert(a->glyph == D2R_APPLE_GLYPH_NONE || a->glyph < D2R_APPLE_GLYPH_COUNT);
                    for (int j = i + 1; j < hud.count; ++j) {
                        assert(hud.items[j].id != a->id);
                        assert(!overlap(a, &hud.items[j]));
                    }
                }
                /* What every screen must offer. */
                if (mode == MODE(WORLD)) {
                    assert(item(HUD(STICK)) && item(HUD(ATTACK)) && item(HUD(PICKUP)) && item(HUD(MORE)));
                    for (int id = HUD(CAST1); id <= HUD(CAST4); ++id) assert(item(id));
                    for (int id = HUD(POTION1); id <= HUD(POTION4); ++id) assert(item(id));
                    assert(item(HUD(ATTACK))->rect.w >= 44 && item(HUD(CAST1))->rect.w >= 32);
                    assert(play.stick_zone.w >= item(HUD(STICK))->rect.w / 2);
                    assert(inside(play.stick_zone, over ? window : l->safe));
                    if (over) {
                        assert(item(HUD(CASTS)) && !item(HUD(CAST5)));
                        for (int i = 0; i < 9; ++i) assert(!item(k_fly_out[i]) == !page);
                        if (!page) assert(item(HUD(MENU)) && item(HUD(ITEMS)) && item(HUD(MAP)));
                    }
                    for (int i = 0; i < hud.count && !over; ++i)
                        if (hud.items[i].id != HUD(STICK)) {
                            /* A thumb on a key is never taken for the stick. */
                            d2r_apple_rect r = hud.items[i].rect, z = play.stick_zone;
                            int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
                            assert(!(cx >= z.x && cx < z.x + z.w && cy >= z.y && cy < z.y + z.h));
                        }
                } else if (mode == MODE(PANEL)) {
                    assert(item(HUD(CLOSE)) && item(HUD(SHIFT)) && !item(HUD(STICK)));
                } else if (mode == MODE(MENU)) {
                    assert(item(HUD(UP)) && item(HUD(DOWN)) && item(HUD(SELECT)) && item(HUD(BACK)));
                } else if (mode == MODE(PICKER)) {
                    for (int id = HUD(CAST1); id <= HUD(CAST8); ++id) assert(item(id));
                    assert(item(HUD(CLOSE)));
                }
                /* A finger on the middle of each control reaches that control. */
                for (int i = 0; i < hud.count; ++i) {
                    int id = hud.items[i].id;
                    d2r_apple_rect r = hud.items[i].rect;
                    if (id == HUD(STICK)) continue;
                    scene();
                    finger(3, 1, r.x + r.w / 2, r.y + r.h / 2);
                    edge_wait(3); /* a few lie at the very top of a small screen */
                    int held = 0;
                    for (int t = 0; t < D2R_APPLE_PLAY_TOUCHES; ++t)
                        if (play.touches[t].active && play.touches[t].item == id) held = 1;
                    assert(held);
                    ++checked;
                }
            }
        }
    }
    scene_buttons = 0;
    /* Windows no device has: whatever is placed stays on screen. */
    for (int w = 240; w <= 1400; w += 29)
        for (int h = 160; h <= 1100; h += 31)
            for (int mode = 0; mode < D2R_APPLE_PLAY_MODE_COUNT; ++mode) {
                scene_screen = (screen){w, h, w % 3 * 10, h % 2 * 20, w % 3 * 10, h % 4 * 7};
                scene_mode = mode; scene_page = mode == MODE(WORLD) && (w & 1);
                scene_buttons = mode == MODE(WORLD) && (h & 1);
                scene();
                const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
                const d2r_apple_rect safe = hud->layout.safe, reach = {safe.x - 4, safe.y - 4, safe.w + 8, safe.h + 8};
                for (int i = 0; i < hud->count; ++i)
                    assert(inside(hud->items[i].rect, hud->items[i].hollow ? hud->layout.game : reach));
            }
    scene_buttons = 0;
    /* Every control has a name of its own. */
    for (int a = 1; a < D2R_APPLE_HUD_COUNT; ++a) {
        assert(d2r_apple_hud_name(a)[0] && strcmp(d2r_apple_hud_name(a), "none"));
        for (int b = a + 1; b < D2R_APPLE_HUD_COUNT; ++b)
            assert(strcmp(d2r_apple_hud_name(a), d2r_apple_hud_name(b)));
    }
    assert(!strcmp(d2r_apple_hud_name(HUD(PICKUP)), "pickup") && !strcmp(d2r_apple_hud_name(HUD(CASTS)), "casts"));
    assert(!strcmp(d2r_apple_hud_name(-1), "none") && !strcmp(d2r_apple_hud_name(999), "none"));
    assert(!strcmp(d2r_apple_play_mode_name(MODE(PICKER)), "picker"));
    assert(!strcmp(d2r_apple_play_mode_name(99), "?"));
    return checked;
}

/* ---- the picture has the screen ------------------------------------------------ */

static int centre_x(int id) { return item(id)->rect.x + item(id)->rect.w / 2; }
static int centre_y(int id) { return item(id)->rect.y + item(id)->rect.h / 2; }
static void over_the_picture(void) {
    opened_out();
    world();
    unit(D2R_GAME_UNIT_OBJECT, D2R_GAME_ROLE_OBJECT, 40, 150, 300, 20); /* a chest, aimed at (150,290) */
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    look();
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    const d2r_apple_layout *l = &hud->layout;
    assert(hud->mode == MODE(WORLD) && l->mode == D2R_APPLE_LAYOUT_OVER);
    assert(l->game.x == 0 && l->game.y == 0 && l->game.w == 834 && l->right.x == 834 && l->right.w == 56);

    /* The two controls the thumbs rest on lie on the game's own globes, and
     * are no more than a rim there: the stick's ring around the life globe,
     * with the globe for its knob, and the main button around the mana globe. */
    int wx = 0, wy = 0;
    assert(d2r_apple_play_to_window(&play, 70, 434, &wx, &wy));
    assert(item(HUD(STICK))->hollow && item(HUD(STICK))->faint && hud->knob_r == 0);
    assert(near(centre_x(HUD(STICK)), wx, 2) && near(centre_y(HUD(STICK)), wy, 2));
    assert(d2r_apple_play_to_window(&play, 570, 434, &wx, &wy));
    assert(item(HUD(ATTACK))->hollow && item(HUD(ATTACK))->rect.w >= 100);
    assert(near(centre_x(HUD(ATTACK)), wx, 2) && near(centre_y(HUD(ATTACK)), wy, 2));
    /* Down the rail beside the picture, solid: four small keys from the top,
     * then the belt with its first key lowest, then the key for the other
     * four skills. */
    static const int railed[] = {HUD(MENU), HUD(ITEMS), HUD(MAP), HUD(MORE), HUD(POTION4), HUD(POTION3),
                                 HUD(POTION2), HUD(POTION1), HUD(CASTS)};
    for (unsigned i = 0; i < sizeof railed / sizeof railed[0]; ++i) {
        const d2r_apple_hud_item *key = item(railed[i]);
        assert(key && inside(key->rect, l->right) && !key->faint && !key->hollow);
        assert(!i || key->rect.y >= item(railed[i - 1])->rect.y + item(railed[i - 1])->rect.h);
        assert(key->icon == (i < 8) && key->rect.w >= 36);
    }
    assert(item(HUD(CASTS))->rect.y + item(HUD(CASTS))->rect.h <= 626);
    /* The cast keys: a crown over the main button, on the picture and
     * see-through, none of them on the game's bar. No pick-up key: there is
     * nothing to pick up. */
    for (int id = HUD(CAST1); id <= HUD(CAST4); ++id) {
        const d2r_apple_hud_item *key = item(id);
        assert(key && key->faint && key->shape == D2R_APPLE_SHAPE_ROUND && centre_y(id) < centre_y(HUD(ATTACK)));
        assert(key->rect.y + key->rect.h <= 626 - 48 * 625 / 480 + 12);
    }
    assert(!item(HUD(CAST5)) && !item(HUD(PICKUP)) && !item(HUD(HERO)));

    /* A thumb comes down on the left part of the picture: nothing yet, for
     * it may be a tap on what is there. */
    int from = mark(), tx = 0, ty = 0;
    assert(d2r_apple_play_to_window(&play, 100, 200, &tx, &ty));
    finger(1, 1, tx, ty);
    run(100);
    assert(find_press(from, LB) < 0 && item(HUD(STICK))->hollow);
    /* It moves: that was the stick. Its ring stays around the life globe,
     * the same rim, now lit, and a small knob in it shows which way and how
     * far -- small, so that the globe can still be read. */
    d2r_apple_rect rest = item(HUD(STICK))->rect;
    finger(1, 0, tx + 60, ty);
    run(20);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_NOTHING, 0, 0) && cur_x == 320 + 96 && cur_y == 240);
    assert(item(HUD(STICK))->hollow && item(HUD(STICK))->lit);
    assert(!memcmp(&item(HUD(STICK))->rect, &rest, sizeof rest));
    hud = d2r_apple_play_hud(&play);
    assert(hud->knob_r > 0 && hud->knob_r <= rest.w / 2 * 30 / 100 && hud->knob_y == centre_y(HUD(STICK)));
    assert(hud->knob_x > centre_x(HUD(STICK)) + 20 && hud->knob_x + hud->knob_r <= rest.x + rest.w);
    lift(1);
    run(200);
    assert(!cur_buttons && count_presses(from, LB) == 1 && item(HUD(STICK))->hollow && !item(HUD(STICK))->lit);
    assert(d2r_apple_play_hud(&play)->knob_r == 0);
    /* It lifts without having moved: a tap on the ground there. */
    from = mark();
    finger_at(1, 1, 100, 380);
    run(30);
    assert(find_press(from, LB) < 0);
    finger_at(1, -1, 100, 380);
    run(300);
    int down = find_press(from, LB);
    assert(count_presses(from, LB) == 1 && near(events[down].a, 100, 2) && near(events[down].b, 380, 2));
    assert(!cur_buttons && by_cursor() && gap(down, find_release(down, LB)) >= 120);
    /* Beside the chest: a tap on the chest. */
    from = mark();
    finger_at(1, 1, 170, 292);
    finger_at(1, -1, 170, 292);
    run(300);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_OBJECT, 40) >= 0 && count_presses(from, LB) == 1);
    /* A thumb that rests there long and never moves is not a tap. */
    from = mark();
    finger_at(1, 1, 100, 380);
    run(600);
    finger_at(1, -1, 100, 380);
    run(300);
    assert(find_press(from, LB) < 0);
    /* Nor is a touch the system took back. */
    finger_at(1, 1, 100, 380);
    finger(1, -2, 0, 0);
    run(300);
    assert(find_press(from, LB) < 0);
    /* A tap inside the resting ring is a tap on the life globe: a potion. */
    game.belt_known = 1;
    game.belt[0] = D2R_GAME_BELT_LIFE; game.belt[1] = D2R_GAME_BELT_MANA;
    look();
    assert(item(HUD(POTION1))->tone == D2R_APPLE_TONE_RUBY && item(HUD(POTION2))->tone == D2R_APPLE_TONE_SAPPHIRE);
    assert(item(HUD(POTION3))->dim);
    from = mark();
    finger_at(1, 1, 70, 434);
    finger_at(1, -1, 70, 434);
    run(300);
    assert(key_tapped(from, '1', 80) && find_press(from, LB) < 0);
    /* A thumb that starts there and moves is the stick all the same. */
    from = mark();
    assert(d2r_apple_play_to_window(&play, 70, 434, &tx, &ty));
    finger(1, 1, tx, ty);
    finger(1, 0, tx + 60, ty - 4);
    run(20);
    assert(cur_buttons == LB && find_key(from, '1', 1) < 0 && near(centre_x(HUD(STICK)), tx, 2));
    assert(d2r_apple_play_hud(&play)->knob_x > tx + 2);
    lift(1);
    run(200);
    /* The right part of the picture is the picture: a touch there is the
     * mouse button held, at once. */
    from = mark();
    finger_at(1, 1, 400, 380);
    run(200);
    assert(cur_buttons == LB && near(cur_x, 400, 2) && near(cur_y, 380, 2));
    finger_at(1, -1, 400, 380);
    run(300);
    assert(!cur_buttons && count_presses(from, LB) == 1);
    /* The main button fights; on the mana globe it is not a drink. */
    from = mark();
    press(HUD(ATTACK), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77));
    assert(item(HUD(ATTACK))->lit && find_key(from, '2', 1) < 0);
    lift(1);
    run(300);

    /* The other four skills take the crown's places, and give them back. */
    d2r_apple_rect first = item(HUD(CAST1))->rect;
    assert(!strcmp(item(HUD(CASTS))->label, "5-8") && !item(HUD(CASTS))->lit);
    tap_key(HUD(CASTS));
    assert(!item(HUD(CAST1)) && item(HUD(CAST5)) && item(HUD(CAST8)));
    assert(item(HUD(CAST5))->rect.x == first.x && item(HUD(CAST5))->rect.y == first.y);
    assert(item(HUD(CAST5))->shape == D2R_APPLE_SHAPE_ROUND);
    assert(!strcmp(item(HUD(CASTS))->label, "1-4") && item(HUD(CASTS))->lit);
    from = mark();
    press(HUD(CAST6), 1);
    run(100);
    assert(cur_buttons == RB && find_key(from, D2R_VK_F1 + 5, 1) >= 0 && item(HUD(CAST6))->lit);
    lift(1);
    run(300);
    assert(!cur_buttons);
    tap_key(HUD(CASTS));
    assert(item(HUD(CAST1)) && !item(HUD(CAST5)));

    /* More lays the other keys out beside the rail, solid; choosing one
     * folds them away again. */
    assert(!item(HUD(MORE))->lit);
    tap_key(HUD(MORE));
    for (int i = 0; i < 9; ++i) {
        const d2r_apple_hud_item *key = item(k_fly_out[i]);
        assert(key && !key->faint && key->shape == D2R_APPLE_SHAPE_KEY && key->rect.w >= 44 && key->rect.h >= 40);
    }
    assert(item(HUD(MORE))->lit);
    from = mark();
    tap_key(HUD(SWAP));
    run(200);
    assert(key_tapped(from, 'W', 80) && !item(HUD(SWAP)) && !item(HUD(MORE))->lit);
    /* A latch set there shows on More while it is on. */
    tap_key(HUD(MORE));
    tap_key(HUD(STAND));
    run(50);
    assert(key_state[D2R_VK_SHIFT] && !item(HUD(STAND)) && item(HUD(MORE))->lit);
    tap_key(HUD(MORE));
    assert(item(HUD(STAND))->lit);
    tap_key(HUD(STAND));
    run(50);
    assert(!key_state[D2R_VK_SHIFT] && !item(HUD(MORE))->lit);
    /* More again folds them away, and so does a touch anywhere else, which
     * does what it would have done. */
    tap_key(HUD(MORE));
    assert(item(HUD(HERO)));
    tap_key(HUD(MORE));
    assert(!item(HUD(HERO)));
    tap_key(HUD(MORE));
    from = mark();
    finger_at(1, 1, 400, 380);
    assert(!item(HUD(HERO)));
    run(200);
    assert(cur_buttons == LB);
    finger_at(1, -1, 400, 380);
    run(300);
    assert(!cur_buttons);

    /* Loot comes into reach: the pick-up key appears beyond the crown, lit.
     * It stays under a thumb that is on it, and for a moment after the last
     * piece is gone: a thumb still tapping must not land on the ground behind
     * a key that went away under it. Dim, it does nothing; then it goes. */
    d2r_game_unit *loot = unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 20);
    look();
    const d2r_apple_hud_item *pick = item(HUD(PICKUP));
    assert(pick && pick->shape == D2R_APPLE_SHAPE_ROUND && pick->lit && !pick->dim);
    assert(centre_y(HUD(PICKUP)) < centre_y(HUD(CAST4)) && inside(pick->rect, l->game));
    from = mark();
    press(HUD(PICKUP), 1);
    run(20);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 500) >= 0 && cur_buttons == LB);
    loot->role = D2R_GAME_ROLE_NONE;
    run(300);
    assert(!cur_buttons && item(HUD(PICKUP)) && item(HUD(PICKUP))->dim && item(HUD(PICKUP))->pressed);
    lift(1);
    run(50);
    assert(item(HUD(PICKUP)) && item(HUD(PICKUP))->dim && !item(HUD(PICKUP))->pressed);
    from = mark();
    press(HUD(PICKUP), 1);
    run(60);
    lift(1);
    run(200);
    assert(count_presses(from, LB) == 0 && !cur_buttons);
    run(900);
    assert(!item(HUD(PICKUP)));

    /* A panel: the whole picture stays as the game shows it, so what goes on
     * beside the panel is in sight. Close and Shift are the two globes, under
     * the thumbs as on any screen; the keys for the other panels go down the
     * strip beside the picture, solid. */
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    thing.on = 1; thing.x = 500; thing.y = 300; thing.w = 28; thing.h = 56;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PANEL) && !hud->crop.w && hud->layout.game.w == 834 && hud->layout.game.x == 0);
    assert(!item(HUD(ZOOM)) && !item(HUD(STICK)) && hud->count == 6);
    int gx, gy;
    assert(d2r_apple_play_to_window(&play, 570, 434, &gx, &gy));
    assert(item(HUD(CLOSE))->hollow && near(centre_x(HUD(CLOSE)), gx, 2) && near(centre_y(HUD(CLOSE)), gy, 2));
    assert(d2r_apple_play_to_window(&play, 70, 434, &gx, &gy));
    assert(item(HUD(SHIFT))->hollow && near(centre_x(HUD(SHIFT)), gx, 2) && near(centre_y(HUD(SHIFT)), gy, 2));
    static const int panel_keys[] = {HUD(ITEMS), HUD(HERO), HUD(SKILLS), HUD(QUESTS)};
    for (unsigned i = 0; i < sizeof panel_keys / sizeof panel_keys[0]; ++i) {
        const d2r_apple_hud_item *key = item(panel_keys[i]);
        assert(key && inside(key->rect, hud->layout.right) && !key->faint && !key->hollow && key->rect.h >= 40);
    }
    /* Both panels open: the strip is nobody's panel, so those four stay. */
    game.ui |= BIT(CHARACTER);
    game.panel_side = D2R_GAME_SIDE_BOTH;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->count == 6 && item(HUD(CLOSE))->hollow && item(HUD(SHIFT))->hollow && item(HUD(QUESTS)));
    game.ui &= ~BIT(CHARACTER);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    /* The world's half of the picture takes a tap as ever, and so does the
     * panel's: a tap on an item reads it, another lifts it. */
    from = mark();
    tap_at(120, 200);
    run(400);
    down = find_press(from, LB);
    assert(count_presses(from, LB) == 1 && events[down].a == 120 && events[down].b == 200);
    from = mark();
    tap_at(514, 328);
    run(700);
    assert(find_press(from, LB) < 0 && cur_x == 514 && cur_y == 328 && !thing.lifts);
    tap_at(516, 330);
    run(400);
    assert(thing.lifts == 1 && thing.carried);
    tap_at(400, 200);
    run(400);
    assert(thing.drops == 1 && !thing.carried);
    /* The game's lists and its skill fly-out: their keys down the rail too,
     * a list's at the bottom where the thumb is. */
    thing.on = 0;
    game.ui = BIT(GAME) | BIT(ESC_MENU);
    game.panel_side = D2R_GAME_SIDE_NONE;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(MENU) && hud->count == 4 && hud->layout.game.w == 834);
    /* Select is the mana globe, where the main button was, and Back the life
     * globe: a thumb that rests on a globe no longer clicks the list away.
     * Up and Down are at the bottom of the rail, solid. */
    assert(d2r_apple_play_to_window(&play, 570, 434, &wx, &wy));
    assert(item(HUD(SELECT))->hollow && item(HUD(SELECT))->faint && item(HUD(SELECT))->rect.w >= 100);
    assert(near(centre_x(HUD(SELECT)), wx, 2) && near(centre_y(HUD(SELECT)), wy, 2));
    assert(d2r_apple_play_to_window(&play, 70, 434, &wx, &wy));
    assert(item(HUD(BACK))->hollow && item(HUD(BACK))->faint);
    assert(near(centre_x(HUD(BACK)), wx, 2) && near(centre_y(HUD(BACK)), wy, 2));
    for (int id = HUD(UP); id <= HUD(DOWN); ++id)
        assert(item(id) && inside(item(id)->rect, hud->layout.right) && !item(id)->faint && !item(id)->hollow);
    assert(item(HUD(DOWN))->rect.y + item(HUD(DOWN))->rect.h >= 626 - 8 && item(HUD(UP))->rect.y > 313);
    from = mark();
    tap_key(HUD(SELECT));
    run(200);
    assert(key_tapped(from, D2R_VK_RETURN, 80) && find_press(from, LB) < 0);
    from = mark();
    tap_key(HUD(BACK));
    run(200);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80) && find_press(from, LB) < 0);
    /* A line of the list still takes a tap. */
    from = mark();
    tap_at(320, 200);
    run(300);
    down = find_press(from, LB);
    assert(count_presses(from, LB) == 1 && near(events[down].a, 320, 2) && near(events[down].b, 200, 2));
    game.ui = BIT(GAME) | BIT(MINI_PANEL) | BIT(SKILL_PICKER);
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PICKER) && hud->count == 9);
    for (int i = 0; i < hud->count; ++i)
        assert(inside(hud->items[i].rect, hud->layout.right) &&
               hud->items[i].shape == (hud->items[i].id == HUD(CLOSE) ? D2R_APPLE_SHAPE_ROUND : D2R_APPLE_SHAPE_KEY));

    /* A phone on its side: the picture stands in the middle and the controls
     * beside it where they can, whole and solid there -- the main button and
     * the stick's ring in the bottom corners, the belt in a row, the small
     * keys two abreast in the top corner. */
    phone_wide();
    world();
    look();
    hud = d2r_apple_play_hud(&play);
    l = &hud->layout;
    assert(l->mode == D2R_APPLE_LAYOUT_OVER && l->game.x == 162 && l->game.w == 520 && l->right.w == 115);
    assert(!item(HUD(ATTACK))->hollow && !item(HUD(ATTACK))->faint && inside(item(HUD(ATTACK))->rect, l->right));
    assert(!item(HUD(STICK))->hollow && hud->knob_r > 0 && !meet(item(HUD(STICK))->rect, l->game));
    assert(item(HUD(POTION1))->rect.y == item(HUD(POTION4))->rect.y);
    assert(item(HUD(POTION1))->rect.x < item(HUD(POTION4))->rect.x);
    assert(item(HUD(MENU))->rect.y == item(HUD(ITEMS))->rect.y && item(HUD(MAP))->rect.y > item(HUD(MENU))->rect.y);
    assert(inside(item(HUD(MENU))->rect, l->right) && inside(item(HUD(MORE))->rect, l->right));
    /* The belt does not move when the pick-up key comes. */
    d2r_apple_rect belt = item(HUD(POTION1))->rect;
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 20);
    look();
    assert(item(HUD(PICKUP)) && item(HUD(POTION1))->rect.y == belt.y && item(HUD(POTION1))->rect.x == belt.x);
    /* A tap in the margin, off the picture, is nothing; a tap on a globe is
     * a drink here on either side, for no control lies on them. */
    from = mark();
    finger(1, 1, 60, 200);
    run(30);
    finger(1, -1, 60, 200);
    run(300);
    assert(find_press(from, LB) < 0);
    game.belt_known = 1;
    game.belt[0] = D2R_GAME_BELT_LIFE; game.belt[1] = D2R_GAME_BELT_MANA;
    look();
    from = mark();
    finger_at(1, 1, 70, 434);
    finger_at(1, -1, 70, 434);
    finger_at(2, 1, 570, 434);
    finger_at(2, -1, 570, 434);
    run(300);
    assert(key_tapped(from, '1', 80) && key_tapped(from, '2', 80) && find_press(from, LB) < 0);
}

/* ---- the controls lie on the picture ------------------------------------------- */

/* The screen its owner plays on: a foldable shut, on its side, with a camera
 * in the lower right corner that costs the right 84 points and a home
 * indicator that costs the bottom 34. The picture takes the whole height all
 * the same, and every control lies on it, inside the safe area. */
static void folded(void) { start(678, 466, (d2r_apple_rect){0, 0, 594, 432}, 640, 480); }
static void on_the_picture(void) {
    folded();
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
    look();
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    const d2r_apple_layout *l = &hud->layout;
    assert(hud->mode == MODE(WORLD) && l->mode == D2R_APPLE_LAYOUT_OVER);
    assert(l->game.x == 0 && l->game.y == 0 && l->game.w == 621 && l->game.h == 466);
    assert(l->right.x == 546 && l->right.w == 48);
    /* The thumbs' two controls are the game's globes, a rim each. They lie
     * where the globes do, partly under the home indicator, with their
     * middles in reach. */
    int wx = 0, wy = 0;
    assert(d2r_apple_play_to_window(&play, 70, 434, &wx, &wy));
    assert(item(HUD(STICK))->hollow && near(centre_x(HUD(STICK)), wx, 2) && near(centre_y(HUD(STICK)), wy, 2));
    assert(d2r_apple_play_to_window(&play, 570, 434, &wx, &wy));
    const d2r_apple_hud_item *main_button = item(HUD(ATTACK));
    assert(main_button->hollow && near(centre_x(HUD(ATTACK)), wx, 2) && near(centre_y(HUD(ATTACK)), wy, 2));
    assert(main_button->rect.w >= 80 && main_button->rect.y + main_button->rect.h > 432);
    assert(centre_y(HUD(ATTACK)) < 432 && inside(main_button->rect, l->game));
    /* The cast keys: a quarter circle from just over the game's bar, left of
     * the button, to straight above it. */
    for (int id = HUD(CAST1); id <= HUD(CAST4); ++id) {
        const d2r_apple_hud_item *key = item(id);
        assert(key && key->faint && !key->hollow && key->shape == D2R_APPLE_SHAPE_ROUND && key->rect.w >= 40);
        assert(centre_y(id) < centre_y(HUD(ATTACK)));
        if (id > HUD(CAST1)) assert(centre_x(id) > centre_x(id - 1) && centre_y(id) < centre_y(id - 1));
    }
    assert(centre_x(HUD(CAST1)) < main_button->rect.x && centre_x(HUD(CAST4)) > centre_x(HUD(ATTACK)));
    assert(centre_y(HUD(CAST4)) < main_button->rect.y);
    /* The key for the other four skills: beside the first of them. */
    assert(item(HUD(CASTS)) && item(HUD(CASTS))->rect.x + item(HUD(CASTS))->rect.w <= item(HUD(CAST1))->rect.x);
    assert(near(centre_y(HUD(CASTS)), centre_y(HUD(CAST1)), 2));
    /* The belt: up the right edge from the arc, the first key lowest, each a
     * round key that shows its potion. */
    for (int id = HUD(POTION1); id <= HUD(POTION4); ++id) {
        const d2r_apple_hud_item *key = item(id);
        assert(key && key->icon && key->faint && inside(key->rect, l->right) && key->rect.w >= 36);
        if (id > HUD(POTION1)) assert(key->rect.y + key->rect.h <= item(id - 1)->rect.y);
    }
    assert(item(HUD(POTION1))->rect.y + item(HUD(POTION1))->rect.h <= item(HUD(CAST4))->rect.y);
    /* The small keys: two abreast in the top corner, over the belt. */
    assert(item(HUD(MENU))->rect.y == item(HUD(ITEMS))->rect.y && item(HUD(MAP))->rect.y == item(HUD(MORE))->rect.y);
    assert(item(HUD(MENU))->rect.x < item(HUD(ITEMS))->rect.x && item(HUD(MAP))->rect.y > item(HUD(MENU))->rect.y);
    assert(item(HUD(MORE))->rect.y + item(HUD(MORE))->rect.h <= item(HUD(POTION4))->rect.y);
    assert(item(HUD(MENU))->icon && item(HUD(MENU))->faint && item(HUD(MENU))->rect.w >= 36);
    assert(!item(HUD(PICKUP)));
    /* Nothing in the strip beside the picture, where the camera is. */
    for (int i = 0; i < hud->count; ++i) assert(hud->items[i].rect.x + hud->items[i].rect.w <= 594 + 4);

    /* A thumb may rest on the game's bar, under the home indicator: that is
     * the stick's part of the screen too. */
    int from = mark();
    finger(1, 1, 60, 450);
    finger(1, 0, 100, 448);
    run(20);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_NOTHING, 0, 0));
    /* (The ring is not there: it stays around the life globe.) */
    assert(d2r_apple_play_to_window(&play, 70, 434, &wx, &wy));
    assert(item(HUD(STICK))->hollow && item(HUD(STICK))->lit && near(centre_x(HUD(STICK)), wx, 2) &&
           near(centre_y(HUD(STICK)), wy, 2) && hud->knob_x > centre_x(HUD(STICK)));
    lift(1);
    run(200);
    assert(!cur_buttons && count_presses(from, LB) == 1 && item(HUD(STICK))->hollow);
    /* The main button fights. */
    from = mark();
    press(HUD(ATTACK), 1);
    run(100);
    assert(cur_buttons == LB && target_is(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) && item(HUD(ATTACK))->lit);
    lift(1);
    run(300);
    assert(!cur_buttons);
    /* A tap on the life globe drinks. */
    game.belt_known = 1;
    game.belt[0] = D2R_GAME_BELT_LIFE;
    look();
    from = mark();
    finger_at(1, 1, 70, 434);
    finger_at(1, -1, 70, 434);
    run(300);
    assert(key_tapped(from, '1', 80) && find_press(from, LB) < 0);
    /* Loot: the pick-up key comes, out beyond the arc and clear of the rest. */
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 20);
    look();
    hud = d2r_apple_play_hud(&play);
    const d2r_apple_hud_item *pick = item(HUD(PICKUP));
    assert(pick && pick->lit && pick->faint && pick->shape == D2R_APPLE_SHAPE_ROUND && inside(pick->rect, l->safe));
    for (int i = 0; i < hud->count; ++i)
        if (hud->items[i].id != HUD(PICKUP)) assert(!overlap(pick, &hud->items[i]));
    /* More: the other keys fold out beside the small ones, solid. */
    tap_key(HUD(MORE));
    for (int i = 0; i < 9; ++i) {
        const d2r_apple_hud_item *key = item(k_fly_out[i]);
        assert(key && !key->faint && key->shape == D2R_APPLE_SHAPE_KEY && inside(key->rect, l->safe));
        assert(key->rect.w >= 44 && key->rect.h >= 40 && key->rect.x + key->rect.w <= item(HUD(MENU))->rect.x);
    }
    tap_key(HUD(MORE));
    assert(!item(HUD(HERO)));

    /* The inventory opens, on the right. The picture stays whole and no key
     * lies on the panel: Close is the mana globe and Shift the life globe,
     * and the keys for the other panels go down the left edge, over the world. */
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PANEL) && !hud->crop.w && hud->layout.game.w == 621 && hud->count == 6);
    assert(d2r_apple_play_to_window(&play, 570, 434, &wx, &wy));
    assert(item(HUD(CLOSE))->hollow && near(centre_x(HUD(CLOSE)), wx, 2) && near(centre_y(HUD(CLOSE)), wy, 2));
    assert(d2r_apple_play_to_window(&play, 70, 434, &wx, &wy));
    assert(item(HUD(SHIFT))->hollow && near(centre_x(HUD(SHIFT)), wx, 2) && near(centre_y(HUD(SHIFT)), wy, 2));
    static const int others[4] = {HUD(ITEMS), HUD(HERO), HUD(SKILLS), HUD(QUESTS)};
    for (int i = 0; i < 4; ++i) {
        const d2r_apple_hud_item *key = item(others[i]);
        assert(key && key->icon && key->faint && key->rect.x + key->rect.w <= 60 && key->rect.w >= 36);
        if (i) assert(key->rect.y >= item(others[i - 1])->rect.y + item(others[i - 1])->rect.h);
    }
    /* Shift latches, and Close is the Escape key. */
    tap_key(HUD(SHIFT));
    run(50);
    assert(key_state[D2R_VK_SHIFT] && item(HUD(SHIFT))->lit);
    tap_key(HUD(SHIFT));
    run(50);
    assert(!key_state[D2R_VK_SHIFT] && !item(HUD(SHIFT))->lit);
    from = mark();
    tap_key(HUD(CLOSE));
    run(200);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80));
    /* A panel on the left: those keys go down the right edge instead. */
    game.ui = BIT(GAME) | BIT(MINI_PANEL) | BIT(CHARACTER);
    game.panel_side = D2R_GAME_SIDE_LEFT;
    look();
    for (int i = 0; i < 4; ++i) assert(item(others[i]) && inside(item(others[i])->rect, l->right));
    assert(item(HUD(CLOSE))->hollow && item(HUD(SHIFT))->hollow);
    /* Panels on both halves: the globes are all the room there is. */
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_BOTH;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(PANEL) && hud->count == 2 && item(HUD(CLOSE)) && item(HUD(SHIFT)));
    /* The game's lists: Select and Back are the globes here too, and Up and
     * Down go up the right edge from over the mana globe. */
    game.ui = BIT(GAME) | BIT(ESC_MENU);
    game.panel_side = D2R_GAME_SIDE_NONE;
    look();
    hud = d2r_apple_play_hud(&play);
    assert(hud->mode == MODE(MENU) && hud->count == 4);
    assert(d2r_apple_play_to_window(&play, 570, 434, &wx, &wy));
    assert(item(HUD(SELECT))->hollow && near(centre_x(HUD(SELECT)), wx, 2) && near(centre_y(HUD(SELECT)), wy, 2));
    assert(d2r_apple_play_to_window(&play, 70, 434, &wx, &wy));
    assert(item(HUD(BACK))->hollow && near(centre_x(HUD(BACK)), wx, 2) && near(centre_y(HUD(BACK)), wy, 2));
    for (int id = HUD(UP); id <= HUD(DOWN); ++id)
        assert(item(id) && item(id)->icon && item(id)->faint && !item(id)->hollow && inside(item(id)->rect, l->right));
    assert(item(HUD(DOWN))->rect.y > item(HUD(UP))->rect.y && item(HUD(UP))->rect.w >= 40);
    assert(item(HUD(DOWN))->rect.y + item(HUD(DOWN))->rect.h <= item(HUD(SELECT))->rect.y);
    assert(item(HUD(DOWN))->rect.y + item(HUD(DOWN))->rect.h >= item(HUD(SELECT))->rect.y - 12);
    from = mark();
    tap_key(HUD(SELECT));
    run(200);
    assert(key_tapped(from, D2R_VK_RETURN, 80) && find_press(from, LB) < 0);
    from = mark();
    tap_key(HUD(BACK));
    run(200);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80) && find_press(from, LB) < 0);
}

/* The game's own buttons over its globes -- the two a level brings, a new
 * hero's Help, and Quest Log after a new entry in the log -- stay in sight
 * and take a tap: no key lies on them. Where they are, at 640 x 480, was
 * measured on the phone, and for Quest Log in the lab's picture. */
static void level_buttons(void) {
    enum { BUTTONS = 4 };
    static const d2r_apple_rect button[BUTTONS] = {{41, 342, 32, 32}, {569, 342, 32, 32}, {567, 287, 32, 32},
                                                   {41, 287, 32, 32}};
    static const uint64_t bit[BUTTONS] = {BIT(NEW_STATS), BIT(NEW_SKILL), BIT(HELP_BUTTON), BIT(QUEST_BUTTON)};
    static const struct { int w, h; d2r_apple_rect safe; int beside; } on[] = {
        {951, 669, {0, 0, 951, 635}, 0},   /* its owner's phone opened out, as its log gives it */
        {678, 466, {0, 0, 594, 432}, 0},   /* and shut */
        {890, 626, {0, 0, 890, 626}, 0},
        {1180, 820, {0, 24, 1180, 776}, 0},
        {844, 390, {47, 0, 750, 369}, 1},  /* the picture in the middle, the keys beside it */
        {932, 430, {59, 0, 814, 409}, 1}};
    for (unsigned n = 0; n < sizeof on / sizeof on[0]; ++n) {
        int floor_y = 0, usual = 0;
        for (int showing = 0; showing < 1 << BUTTONS; ++showing)
            for (int kind = 0; kind < 4; ++kind) {
                start(on[n].w, on[n].h, on[n].safe, 640, 480);
                world();
                for (int b = 0; b < BUTTONS; ++b)
                    if (showing & (1 << b)) game.ui |= bit[b];
                if (kind & 1) unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 6); /* the pick-up key */
                look();
                if (kind & 2) tap_key(HUD(CASTS)); /* F5-F8 */
                const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
                const d2r_apple_layout *l = &hud->layout;
                assert(hud->mode == MODE(WORLD) && l->mode == D2R_APPLE_LAYOUT_OVER);
                assert(!item(HUD(PICKUP)) == !(kind & 1));
                int first = (kind & 2) ? HUD(CAST5) : HUD(CAST1);
                if (!showing) {
                    /* The arc as it is without them. */
                    floor_y = item(first)->rect.y + item(first)->rect.h;
                    usual = item(first)->rect.w;
                    continue;
                }
                const d2r_apple_rect reach = {l->safe.x - 4, l->safe.y - 4, l->safe.w + 8, l->safe.h + 8};
                for (int b = 0; b < BUTTONS; ++b) {
                    if (!(showing & (1 << b))) continue;
                    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                    assert(d2r_apple_play_to_window(&play, button[b].x, button[b].y, &x0, &y0));
                    assert(d2r_apple_play_to_window(&play, button[b].x + button[b].w - 1, button[b].y + button[b].h - 1,
                                                    &x1, &y1));
                    const d2r_apple_rect shown = {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
                    for (int i = 0; i < hud->count; ++i) assert(!meet(hud->items[i].rect, shown));
                }
                for (int id = first; id < first + 4; ++id) {
                    /* All four are still there, large enough for a finger,
                     * on screen, and off the game's bar. */
                    const d2r_apple_hud_item *key = item(id);
                    assert(key && key->shape == D2R_APPLE_SHAPE_ROUND && inside(key->rect, reach));
                    assert(key->rect.w >= (usual < 44 ? usual : 44) && key->rect.w <= usual);
                    if (!on[n].beside) assert(key->rect.y + key->rect.h <= floor_y + 2);
                    if (id > first) assert(centre_x(id) > centre_x(id - 1));
                }
                for (int i = 0; i < hud->count; ++i)
                    for (int j = i + 1; j < hud->count; ++j) assert(!overlap(&hud->items[i], &hud->items[j]));
                /* A tap on one of them is a click on it. */
                for (int b = 0; b < BUTTONS; ++b) {
                    if (!(showing & (1 << b)) || kind) continue;
                    int from = mark(), x = button[b].x + button[b].w / 2, y = button[b].y + button[b].h / 2;
                    tap_at(x, y);
                    run(400);
                    int down = find_press(from, LB);
                    assert(count_presses(from, LB) == 1 && near(events[down].a, x, 2) && near(events[down].b, y, 2));
                    for (int vk = 0; vk < 256; ++vk) assert(find_key(from, (uint32_t)vk, 1) < 0);
                }
            }
    }
    /* With none of them showing nothing moved: the arc of the phone opened
     * out is the one checked above. */

    /* A monster standing under one of them: the game gives a click there to
     * its button, not to the world, so Attack lands beside the button and the
     * monster is still the one named. With no button showing the click is on
     * the monster as ever. */
    for (int b = 0; b < BUTTONS; ++b)
        for (int showing = 0; showing < 2; ++showing) {
            int x = button[b].x + button[b].w / 2, y = button[b].y + button[b].h / 2;
            start(951, 669, (d2r_apple_rect){0, 0, 951, 635}, 640, 480);
            world();
            if (showing) game.ui |= bit[b];
            unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 60 + (uint32_t)b, x + 3, y + 30 - 5, 9);
            look();
            int from = mark();
            press(HUD(ATTACK), 1);
            run(200);
            int told = find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 60 + (uint32_t)b);
            int down = find_press(from, LB);
            assert(told >= 0 && down > told && cur_buttons == LB && count_presses(from, LB) == 1);
            if (!showing) assert(events[down].a == x + 3 && events[down].b == y - 5);
            else {
                const d2r_apple_rect taken = {button[b].x - 4, button[b].y - 4, button[b].w + 8, button[b].h + 8};
                for (int other = 0; other < BUTTONS; ++other) /* nor on another of them */
                    assert(!(events[down].a >= button[other].x && events[down].a < button[other].x + button[other].w &&
                             events[down].b >= button[other].y && events[down].b < button[other].y + button[other].h));
                assert(events[down].a < taken.x || events[down].a >= taken.x + taken.w);
                assert(events[down].b == y - 5 && abs(events[down].a - x) <= 32);
                assert(button[b].x > 320 ? events[down].a < x : events[down].a > x); /* toward the middle */
            }
            lift(1);
            run(300);
        }
}

/* The game drops a click that comes while the hero is in the middle of a
 * swing. A press that asks the hero for something waits for that to end. */
static void busy_hero(void) {
    /* The pick-up key, tapped during a swing: the piece is named and the
     * cursor goes to it at once, the button only when the hero stands. */
    opened_out();
    world();
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 6);
    game.hero.mode = 7;
    look();
    int from = mark();
    tap_key(HUD(PICKUP));
    run(600);
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 500) >= 0);
    assert(find_press(from, LB) < 0 && !cur_buttons && cur_x == 350 && cur_y == 250);
    game.hero.mode = 1;
    int stood = mark();
    uint64_t stood_at = now_ms;
    run(400);
    int down = find_press(stood, LB);
    assert(down >= 0 && events[down].a == 350 && events[down].b == 250 && events[down].at - stood_at <= 100);
    assert(count_presses(from, LB) == 1 && !cur_buttons && find_release(down, LB) > down);
    run(2000);
    assert(count_presses(from, LB) == 1); /* and once only */

    /* A hero that never comes free (or a mode read wrongly) does not hold a
     * press back for ever. */
    opened_out();
    world();
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 500, 350, 250, 6);
    game.hero.mode = 8;
    look();
    from = mark();
    tap_key(HUD(PICKUP));
    run(1000);
    assert(find_press(from, LB) < 0);
    run(600);
    assert(count_presses(from, LB) == 1);

    /* Attack and a skill key wait the same way; a blow taken (4) counts. */
    for (int skill = 0; skill < 2; ++skill) {
        opened_out();
        world();
        unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
        game.hero.mode = skill ? 10 : 4;
        look();
        from = mark();
        uint32_t button = skill ? RB : LB;
        tap_key(skill ? HUD(CAST1) : HUD(ATTACK));
        run(500);
        assert(find_press(from, button) < 0);
        if (skill) assert(key_tapped(from, D2R_VK_F1, 20)); /* its hotkey does not wait */
        game.hero.mode = 1;
        run(300);
        assert(count_presses(from, button) == 1 && find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) >= 0);
        run(400);
        assert(!cur_buttons);
    }

    /* A tap on a monster or on the ground waits too. One on the game's own
     * bar, or on a button of the game's, is not for the hero and does not. */
    opened_out();
    world();
    game.ui |= BIT(NEW_SKILL);
    game.hero.mode = 7;
    look();
    from = mark();
    tap_at(200, 150); /* the ground */
    run(500);
    assert(find_press(from, LB) < 0);
    game.hero.mode = 2;
    run(300);
    assert(count_presses(from, LB) == 1);
    run(300);
    game.hero.mode = 7;
    look();
    from = mark();
    tap_at(585, 358); /* New Skill */
    run(400);
    down = find_press(from, LB);
    assert(down >= 0 && near(events[down].a, 585, 2) && near(events[down].b, 358, 2));
    run(300);
    from = mark();
    tap_at(320, 462); /* the bar */
    run(400);
    assert(find_press(from, LB) >= 0);
    run(300);

    /* The stick does not wait: it holds its button, which the game takes up
     * by itself when the swing is over. */
    opened_out();
    world();
    game.hero.mode = 7;
    look();
    from = mark();
    const d2r_apple_hud_item *stick = item(HUD(STICK));
    assert(stick);
    int sx = stick->rect.x + stick->rect.w / 2, sy = stick->rect.y + stick->rect.h / 2;
    finger(1, 1, sx, sy);
    finger(1, 0, sx + 60, sy);
    run(200);
    assert(find_press(from, LB) >= 0 && cur_buttons == LB && target_is(D2R_GAME_TARGET_NOTHING, 0, 0));
    lift(1);
    run(300);
}

static void mapping(void) {
    /* The whole image on an upright phone: smaller than life. */
    phone();
    world();
    look();
    int gx = 0, gy = 0, wx = 0, wy = 0;
    assert(d2r_apple_play_to_game(&play, 0, 47, &gx, &gy) && gx == 0 && gy == 0);
    assert(d2r_apple_play_to_game(&play, 389, 47 + 291, &gx, &gy) && gx == 638 && gy == 478);
    assert(!d2r_apple_play_to_game(&play, 195, 46, &gx, &gy) && gy == 0);     /* above it */
    assert(!d2r_apple_play_to_game(&play, 195, 47 + 292, &gx, &gy) && gy == 478);
    assert(!d2r_apple_play_to_game(&play, -5, 100, &gx, &gy) && gx == 0);
    for (int y = 0; y < 480; y += 7)
        for (int x = 0; x < 640; x += 11) {
            assert(d2r_apple_play_to_window(&play, x, y, &wx, &wy));
            assert(d2r_apple_play_to_game(&play, wx, wy, &gx, &gy));
            assert(near(gx, x, 2) && near(gy, y, 2));
        }
    assert(!d2r_apple_play_to_window(&play, 640, 10, &wx, &wy));
    assert(!d2r_apple_play_to_window(&play, 10, -1, &wx, &wy));
    /* The right half, larger than life: every game pixel has its own point. */
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    tap_key(HUD(ZOOM));
    assert(d2r_apple_play_hud(&play)->crop.x == 320);
    for (int y = 0; y < 480; y += 3)
        for (int x = 320; x < 640; x += 3) {
            assert(d2r_apple_play_to_window(&play, x, y, &wx, &wy));
            assert(d2r_apple_play_to_game(&play, wx, wy, &gx, &gy) && gx == x && gy == y);
        }
    assert(!d2r_apple_play_to_window(&play, 319, 100, &wx, &wy)); /* the hidden half */
    assert(d2r_apple_play_to_game(&play, 0, 47, &gx, &gy) && gx == 320 && gy == 0);
    /* The front end's 800x600 image. */
    start(390, 844, (d2r_apple_rect){0, 47, 390, 763}, 800, 600);
    assert(d2r_apple_play_to_game(&play, 389, 47 + 291, &gx, &gy) && gx == 797 && gy == 597);
    /* The game switches to 640x480 when the world loads: same picture, new scale. */
    d2r_apple_play_frame(&play, 640, 480);
    assert(d2r_apple_play_to_game(&play, 389, 47 + 291, &gx, &gy) && gx == 638 && gy == 478);
    uint32_t serial = d2r_apple_play_hud(&play)->serial;
    d2r_apple_play_frame(&play, 640, 480);
    d2r_apple_play_frame(&play, 0, 0);
    d2r_apple_play_tick(&play, now_ms);
    assert(d2r_apple_play_hud(&play)->serial == serial); /* nothing changed: nothing redrawn */
    finger(1, 1, 195, 193);
    assert(d2r_apple_play_hud(&play)->serial == serial); /* a touch on the picture changes no control */
    tap_key(HUD(KEYS));
    assert(d2r_apple_play_hud(&play)->serial != serial);
}

/* ---- the scripted finger ------------------------------------------------------ */

static struct { char shot[64]; int keys_down, keys_up, quit, failed; } scripted_host;
static void host_screenshot(void *user, const char *path) {
    (void)user;
    snprintf(scripted_host.shot, sizeof scripted_host.shot, "%s", path);
}
static void host_key(void *user, unsigned vk, int down) {
    (void)user;
    assert(vk == 0x20);
    if (down) ++scripted_host.keys_down; else ++scripted_host.keys_up;
}
static void host_quit(void *user, int failed) {
    (void)user;
    scripted_host.quit = 1; scripted_host.failed = failed;
}
static void scripted(const char *dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/play_test.script", dir);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("# a hero stands next to a monster and a chest\n"
          "until mode world 400\n"
          "log start\n"
          "control attack tap\n"
          "wait 300\n"
          "stick 1 0\n"
          "wait 100\n"
          "stick 0 0\n"
          "wait 300\n"
          "tap 530 290   # beside the chest\n"
          "wait 300\n"
          "pad west down\n"
          "wait 100\n"
          "pad west up\n"
          "wait 300\n"
          "key 0x20 tap\n"
          "shot frame.ppm\n"
          "until looks 3\n"
          "until ctx none 100\n"
          "until mode panel 100\n"
          "no such command\n"
          "control nothing tap\n"
          "wait 100\n"
          "quit\n"
          "log never\n", f);
    fclose(f);
    phone();
    d2r_apple_script_host host = {NULL, host_screenshot, host_key, host_quit, NULL, NULL, NULL};
    assert(!d2r_apple_script_open("/nonexistent/play_test.script", &play, &host));
    d2r_apple_script *script = d2r_apple_script_open(path, &play, &host);
    assert(script);
    memset(&scripted_host, 0, sizeof scripted_host);
    int from = mark(), alive = 1, world_at = 0;
    for (int step = 0; step < 600 && alive; ++step) {
        now_ms += 10;
        if (step == 20) { /* the world loads a moment into the script */
            world();
            unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
            unit(D2R_GAME_UNIT_OBJECT, D2R_GAME_ROLE_OBJECT, 40, 500, 300, 20);
            world_at = mark();
        }
        if (now_ms % 40 == 0) look();
        alive = d2r_apple_script_tick(script, now_ms);
        d2r_apple_play_tick(&play, now_ms);
    }
    assert(!alive && scripted_host.quit && scripted_host.failed && d2r_apple_script_failed(script));
    assert(find_press(from, LB) >= world_at); /* nothing ran before the world was there */
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) >= 0);   /* attack */
    assert(find_target(from, D2R_GAME_TARGET_NOTHING, 0, 0) >= 0);                     /* stick */
    assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_OBJECT, 40) >= 0);    /* tap */
    assert(count_presses(from, LB) == 3 && count_presses(from, RB) == 1);
    assert(key_tapped(from, D2R_VK_F1, 30));
    assert(scripted_host.keys_down == 1 && scripted_host.keys_up == 1);
    assert(!strcmp(scripted_host.shot, "frame.ppm"));
    assert(!cur_buttons);
    d2r_apple_script_close(script);
    d2r_apple_script_close(NULL);
    assert(!d2r_apple_script_tick(NULL, 0) && !d2r_apple_script_failed(NULL));
    remove(path);
}
/* `try` waits like `until` but its giving up is no failure; `until window`
 * holds a script to the way of holding a device it was written for. */
static void scripted_tries(const char *dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/play_test_try.script", dir);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("until mode world 400\n"
          "until window 390 844 100\n"
          "until reads 0 100\n"
          "try mode panel 150     # never comes: go on\n"
          "try mode world 5000    # is so already: no wait\n"
          "stop-if-failed\n"
          "key 0x20 tap\n"
          "wait 100\n"
          "until window 844 390 100\n"
          "stop-if-failed\n"
          "key 0x21 tap\n"
          "quit\n", f);
    fclose(f);
    phone();
    d2r_apple_script_host host = {NULL, host_screenshot, host_key, host_quit, NULL, NULL, NULL};
    d2r_apple_script *script = d2r_apple_script_open(path, &play, &host);
    assert(script);
    memset(&scripted_host, 0, sizeof scripted_host);
    world();
    look();
    uint64_t began = now_ms, key_at = 0;
    int alive = 1;
    for (int step = 0; step < 200 && alive; ++step) {
        now_ms += 10;
        if (now_ms % 40 == 0) look();
        alive = d2r_apple_script_tick(script, now_ms);
        d2r_apple_play_tick(&play, now_ms);
        if (!key_at && scripted_host.keys_down) key_at = now_ms;
    }
    /* The try took its 150 ms and no more, the key after it was pressed, the
     * wrong window stopped the script before the second key and before quit. */
    assert(key_at && key_at - began >= 150 && key_at - began < 400);
    assert(!alive && d2r_apple_script_failed(script) && !scripted_host.quit);
    assert(scripted_host.keys_down == 1 && scripted_host.keys_up == 1);
    d2r_apple_script_close(script);
    remove(path);

    /* A walk ends long after its line was read. One begun with `maybe` that
     * never arrives is forgiven then too; one begun without is not. */
    for (int plain = 0; plain < 2; ++plain) {
        f = fopen(path, "wb");
        assert(f);
        fprintf(f, "%sgo 900 900 200\n"
                   "key 0x20 tap\n"
                   "wait 100\n"
                   "stop-if-failed\n"
                   "key 0x20 tap\n"
                   "quit\n", plain ? "" : "maybe ");
        fclose(f);
        phone();
        script = d2r_apple_script_open(path, &play, &host);
        assert(script);
        memset(&scripted_host, 0, sizeof scripted_host);
        world();
        look();
        alive = 1;
        for (int step = 0; step < 200 && alive; ++step) {
            now_ms += 10;
            if (now_ms % 40 == 0) look();
            alive = d2r_apple_script_tick(script, now_ms);
            d2r_apple_play_tick(&play, now_ms);
        }
        assert(!alive && !cur_buttons);
        if (plain) assert(d2r_apple_script_failed(script) && !scripted_host.quit && scripted_host.keys_down == 1);
        else assert(!d2r_apple_script_failed(script) && scripted_host.quit && scripted_host.keys_down == 2);
        d2r_apple_script_close(script);
        remove(path);
    }
}
/* `walk` steers the touch stick towards a tile of the world and lets go there. */
static void scripted_walk(const char *dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/play_test_walk.script", dir);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("until mode world 400\n"
          "walk 110 100 3000\n"
          "key 0x20 tap\n"
          "walk 110 130 300     # never gets there\n"
          "stop-if-failed\n"
          "key 0x21 tap\n", f);
    fclose(f);
    opened_out();
    d2r_apple_script_host host = {NULL, host_screenshot, host_key, host_quit, NULL, NULL, NULL};
    d2r_apple_script *script = d2r_apple_script_open(path, &play, &host);
    assert(script);
    memset(&scripted_host, 0, sizeof scripted_host);
    world();
    game.hero.wx = 100 << 16; game.hero.wy = 100 << 16;
    game.hero.mode = 1;
    look();
    int from = mark(), alive = 1, pushed = 0, let_go_at = -1;
    for (int step = 0; step < 300 && alive; ++step) {
        now_ms += 10;
        if (step == 60) { game.hero.wx = 110 << 16; game.hero.mode = 2; }   /* there, still walking */
        if (step == 80) game.hero.mode = 1;                                 /* and standing */
        if (now_ms % 40 == 0) look();
        alive = d2r_apple_script_tick(script, now_ms);
        d2r_apple_play_tick(&play, now_ms);
        if (step == 40) {
            /* East in the world is down and to the right on screen: the stick's
             * walking click, on the ground that way from the hero. */
            pushed = cur_buttons == LB && target_is(D2R_GAME_TARGET_NOTHING, 0, 0) &&
                     cur_x > game.hero.sx + 20 && cur_y > game.hero.sy + 10;
            assert(play.stick_held);
        }
        if (step > 80 && let_go_at < 0 && !cur_buttons) let_go_at = step;
        if (step == 100) assert(scripted_host.keys_down == 1); /* arrived: the script went on */
    }
    assert(pushed && let_go_at >= 0 && let_go_at < 100);
    assert(find_press(from, RB) < 0);
    /* The second walk had 300 ms and a hero who does not move: a failure, and the stick let go. */
    assert(!alive && d2r_apple_script_failed(script) && scripted_host.keys_down == 1 && !cur_buttons);
    assert(!play.stick_held);
    d2r_apple_script_close(script);
    remove(path);
}
/* A script's controller: pressed into the control layer when the host has
 * none, and handed to the host's own (a virtual one SDL sees) when it has. */
static struct { int downs, ups, last, stick_calls; float lx, rx; } scripted_pad;
static void host_pad(void *user, d2r_apple_pad_button button, int down) {
    (void)user;
    scripted_pad.last = (int)button;
    if (down) ++scripted_pad.downs; else ++scripted_pad.ups;
}
static void host_sticks(void *user, float lx, float ly, float rx, float ry) {
    (void)user; (void)ly; (void)ry;
    ++scripted_pad.stick_calls;
    scripted_pad.lx = lx; scripted_pad.rx = rx;
}
static void scripted_controller(const char *dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/play_test_pad.script", dir);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("until mode world 400\n"
          "pad north tap        # the second cast\n"
          "wait 400\n"
          "sticks 1 0           # the left stick walks\n"
          "wait 200\n"
          "sticks 0 0\n"
          "wait 300\n"
          "pad nothing tap\n"
          "quit\n", f);
    fclose(f);
    for (int with_host = 0; with_host < 2; ++with_host) {
        phone();
        world();
        look();
        d2r_apple_script_host host = {NULL, host_screenshot, host_key, host_quit, NULL, NULL, NULL};
        if (with_host) { host.pad = host_pad; host.sticks = host_sticks; }
        d2r_apple_script *script = d2r_apple_script_open(path, &play, &host);
        assert(script);
        memset(&scripted_host, 0, sizeof scripted_host);
        memset(&scripted_pad, 0, sizeof scripted_pad);
        int from = mark(), alive = 1, walked = 0;
        for (int step = 0; step < 300 && alive; ++step) {
            now_ms += 10;
            if (now_ms % 40 == 0) look();
            alive = d2r_apple_script_tick(script, now_ms);
            d2r_apple_play_tick(&play, now_ms);
            walked |= cur_buttons == LB && cur_x == 320 + 96 && cur_y == 240;
        }
        assert(!alive && scripted_host.quit && scripted_host.failed); /* `pad nothing` is no button */
        if (with_host) {
            /* The host's controller got it all; the control layer heard nothing. */
            assert(scripted_pad.downs == 1 && scripted_pad.ups == 1 && scripted_pad.last == (int)PAD(NORTH));
            assert(scripted_pad.stick_calls == 2 && scripted_pad.lx == 0 && scripted_pad.rx == 0);
            assert(!walked && !count_presses(from, LB) && find_key(from, D2R_VK_F1 + 1, 1) < 0);
        } else {
            assert(key_tapped(from, D2R_VK_F1 + 1, 30));
            assert(walked && count_presses(from, LB) == 1 && !cur_buttons);
            assert(!scripted_pad.downs && !scripted_pad.stick_calls);
        }
        d2r_apple_script_close(script);
    }
    remove(path);
}
/* A script's fingers: `press` puts one on the middle of a control, wherever
 * the layer has placed it, and says so when it lands somewhere else. They go
 * straight to the control layer, or by the host's touch events when it has
 * them, which hand each one over a step later -- or, here, shifted aside. */
static struct { int64_t finger; int phase, x, y; } posted[16];
static int posted_count, posted_total, posted_shift;
static void host_touch(void *user, int64_t finger, int phase, int x, int y) {
    (void)user;
    assert(posted_count < 16);
    assert((finger & ~(int64_t)0xFFFF) == D2R_APPLE_SCRIPT_FINGER);
    posted[posted_count].finger = finger; posted[posted_count].phase = phase;
    posted[posted_count].x = x + posted_shift; posted[posted_count].y = y;
    ++posted_count; ++posted_total;
}
static void deliver_posted(void) {
    for (int i = 0; i < posted_count; ++i)
        d2r_apple_play_touch(&play, posted[i].finger, posted[i].phase, posted[i].x, posted[i].y, now_ms);
    posted_count = 0;
}
static void scripted_fingers(const char *dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/play_test_press.script", dir);
    for (int round = 0; round < 3; ++round) { /* straight, by the host, by a host that misses */
        FILE *f = fopen(path, "wb");
        assert(f);
        fputs("until mode world 400\n"
              "press attack tap\n"
              "wait 300\n"
              "press items tap 120\n"
              "wait 200\n"
              "press cast2 down\n"
              "wait 200\n"
              "log held\n"
              "press cast2 up\n"
              "wait 200\n"
              "stick 1 0\n"
              "wait 100\n"
              "stick 0 0\n"
              "wait 200\n"
              /* no loot, no pick-up key: all right where the script says so */
              "maybe press pickup tap\n"
              /* a finger 8 pt above F3's rim does nothing, as the script expects */
              "miss cast3 0 -36\n"
              "wait 200\n", f);
        /* Faults, in the first round only: a control that is not on screen,
         * one there is no such thing as, the stick, which is not pressed,
         * and a miss so wide that it is a touch on the picture. */
        if (!round)
            fputs("press pickup tap\npress nothing tap\npress stick tap\nmiss attack 0 -260\nwait 200\n", f);
        fputs("quit\n", f);
        fclose(f);
        opened_out();
        world();
        unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_ENEMY, 77, 400, 200, 8);
        look();
        d2r_apple_script_host host = {NULL, host_screenshot, host_key, host_quit, NULL, NULL, NULL};
        if (round) host.touch = host_touch;
        posted_count = posted_total = 0;
        posted_shift = round == 2 ? -300 : 0; /* off every key, onto the picture */
        d2r_apple_script *script = d2r_apple_script_open(path, &play, &host);
        assert(script);
        memset(&scripted_host, 0, sizeof scripted_host);
        int from = mark(), alive = 1, cast_held = 0, walked = 0;
        const d2r_apple_play_finger *seen = NULL;
        for (int step = 0; step < 400 && alive; ++step) {
            now_ms += 10;
            deliver_posted(); /* what the script sent in the step before */
            if (now_ms % 40 == 0) look();
            alive = d2r_apple_script_tick(script, now_ms);
            d2r_apple_play_tick(&play, now_ms);
            const char *on = d2r_apple_play_finger_on(&play, D2R_APPLE_SCRIPT_FINGER + 9100 + HUD(CAST2), &seen);
            cast_held |= on && seen && seen->active && !strcmp(on, "cast2");
            walked |= cur_buttons == LB && cur_x > 320 && target_is(D2R_GAME_TARGET_NOTHING, 0, 0);
        }
        assert(!alive && scripted_host.quit);
        assert(!cur_buttons && !posted_count);
        if (round == 2) {
            /* Every press came down on the picture: the script says so, and
             * nothing was pressed that it had meant to press. */
            assert(scripted_host.failed && d2r_apple_script_failed(script));
            assert(!cast_held && find_key(from, D2R_VK_F1 + 1, 1) < 0 && find_key(from, 'I', 1) < 0);
            assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) < 0);
        } else {
            assert(scripted_host.failed == !round && d2r_apple_script_failed(script) == !round);
            assert(find_target(from, D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 77) >= 0); /* attack */
            assert(key_tapped(from, 'I', 30));                                               /* items */
            assert(cast_held && key_tapped(from, D2R_VK_F1 + 1, 30));                        /* cast2 */
            assert(find_key(from, D2R_VK_F1 + 2, 1) < 0);                                    /* the miss */
            assert(walked);                                                                  /* stick */
            assert(!!posted_total == (round == 1));
        }
        d2r_apple_script_close(script);
    }
    remove(path);
}
/* What a trace reads about a finger: what it came down on, where, for how
 * long and how far it strayed -- still there after it has gone. */
static void fingers_described(void) {
    const d2r_apple_play_finger *seen = NULL;
    opened_out();
    world();
    game.belt_known = 1;
    game.belt[0] = D2R_GAME_BELT_LIFE;
    look();
    assert(!d2r_apple_play_finger_on(&play, 5, &seen) && !seen); /* never seen */
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    const d2r_apple_hud_item *items = NULL;
    for (int i = 0; i < hud->count; ++i)
        if (hud->items[i].id == HUD(ITEMS)) items = &hud->items[i];
    assert(items);
    int kx = items->rect.x + items->rect.w / 2, ky = items->rect.y + items->rect.h / 2;
    /* On a key, and what is known of it once it has gone. */
    d2r_apple_play_touch(&play, 5, 1, kx, ky, now_ms);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 5, &seen), "items") && seen->active);
    assert(seen->x0 == kx && seen->y0 == ky && seen->t0 == now_ms && !seen->reach2);
    now_ms += 90;
    d2r_apple_play_touch(&play, 5, 0, kx + 3, ky - 4, now_ms);
    d2r_apple_play_touch(&play, 5, -1, kx + 1, ky - 1, now_ms);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 5, &seen), "items") && !seen->active);
    assert(seen->reach2 == 25 && seen->x == kx + 1 && now_ms - seen->t0 == 90);
    /* The screen changes under a finger that is still down: the finger has
     * no say in the new one, and what it came down on is still known. */
    d2r_apple_play_touch(&play, 5, 1, kx, ky, now_ms);
    game.ui |= BIT(INVENTORY);
    look();
    assert(play.mode == D2R_APPLE_PLAY_PANEL);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 5, &seen), "items") && seen->active);
    d2r_apple_play_touch(&play, 5, -1, kx, ky, now_ms);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 5, &seen), "items") && !seen->active);
    game.ui &= ~BIT(INVENTORY);
    look();
    assert(play.mode == D2R_APPLE_PLAY_WORLD);
    for (int step = 0; step < 60; ++step) { now_ms += 10; d2r_apple_play_tick(&play, now_ms); }
    /* The picture, a second finger on it, the stick, the game's belt, and
     * the stone beside everything. */
    int px = 0, py = 0, bx = 0, by = 0;
    assert(d2r_apple_play_to_window(&play, 400, 120, &px, &py));
    d2r_apple_play_touch(&play, 6, 1, px, py, now_ms);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 6, NULL), "picture"));
    d2r_apple_play_touch(&play, 7, 1, px + 40, py, now_ms);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 7, NULL), "second"));
    d2r_apple_play_touch(&play, 7, -1, px + 40, py, now_ms);
    d2r_apple_play_touch(&play, 6, -1, px, py, now_ms);
    d2r_apple_play_touch(&play, 8, 1, play.stick_cx, play.stick_cy, now_ms);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 8, NULL), "stick"));
    d2r_apple_play_touch(&play, 8, -2, 0, 0, now_ms);
    for (int step = 0; step < 60; ++step) { now_ms += 10; d2r_apple_play_tick(&play, now_ms); }
    assert(d2r_apple_play_to_window(&play, 640 / 2 + 22 + 15, 480 - 40 + 16, &bx, &by)); /* belt slot 1 */
    int from = mark();
    d2r_apple_play_touch(&play, 9, 1, bx, by, now_ms);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 9, NULL), "belt"));
    d2r_apple_play_touch(&play, 9, -1, bx, by, now_ms);
    for (int step = 0; step < 20; ++step) { now_ms += 10; d2r_apple_play_tick(&play, now_ms); }
    assert(find_key(from, '1', 1) >= 0);
    d2r_apple_play_cancel(&play);
    assert(!cur_buttons);
}

/* ---- between the keys ------------------------------------------------------- */

/* How far (x, y) is outside every round key's reach (its rim and the 5 points
 * a touch still counts); negative inside one. The stick's ring is no key. */
static int clear_of_keys(int x, int y) {
    const d2r_apple_hud *hud = d2r_apple_play_hud(&play);
    int clear = 10000;
    for (int i = 0; i < hud->count; ++i) {
        const d2r_apple_hud_item *it = &hud->items[i];
        if (it->id == HUD(STICK) || it->shape != D2R_APPLE_SHAPE_ROUND) continue;
        int dx = x - (it->rect.x + it->rect.w / 2), dy = y - (it->rect.y + it->rect.h / 2), far = 0;
        while ((far + 1) * (far + 1) <= dx * dx + dy * dy) ++far; /* whole points from its middle */
        int c = far - (it->rect.w / 2 + 5);
        if (c < clear) clear = c;
    }
    return clear;
}
/* A phone opened out, as measured (951 x 669, the home indicator under the
 * last 34 points), with the game at either of its sizes. The hole between two
 * cast keys and the main button, and the rim around the cluster, take a touch
 * and do nothing with it; the ground further off, the game's bar and a button
 * of the game's still get theirs. */
static void between_the_keys(void) {
    static const int sizes[2][2] = {{640, 480}, {800, 600}};
    for (int n = 0; n < 2; ++n) {
        int fw = sizes[n][0], fh = sizes[n][1];
        start(951, 669, (d2r_apple_rect){0, 0, 951, 635}, fw, fh);
        world();
        game.screen_w = (uint16_t)fw; game.screen_h = (uint16_t)fh;
        game.hero.sx = (int16_t)(fw / 2); game.hero.sy = (int16_t)(fh / 2 - 16);
        look();
        const d2r_apple_hud_item *main_button = item(HUD(ATTACK)), *f2 = item(HUD(CAST2)), *f3 = item(HUD(CAST3));
        assert(main_button && f2 && f3 && main_button->hollow); /* on the mana globe */
        /* The middle of the hole: the point inside the triangle of their
         * middles that is furthest from all three. */
        int ax = f2->rect.x + f2->rect.w / 2, ay = f2->rect.y + f2->rect.h / 2;
        int bx = f3->rect.x + f3->rect.w / 2, by = f3->rect.y + f3->rect.h / 2;
        int cx = main_button->rect.x + main_button->rect.w / 2, cy = main_button->rect.y + main_button->rect.h / 2;
        int hx = 0, hy = 0, hole = -1;
        for (int y = by; y < cy; ++y)
            for (int x = ax; x < cx + main_button->rect.w / 2; ++x) {
                int s1 = (bx - ax) * (y - ay) - (by - ay) * (x - ax);
                int s2 = (cx - bx) * (y - by) - (cy - by) * (x - bx);
                int s3 = (ax - cx) * (y - cy) - (ay - cy) * (x - cx);
                if (!((s1 >= 0 && s2 >= 0 && s3 >= 0) || (s1 <= 0 && s2 <= 0 && s3 <= 0))) continue;
                int c = clear_of_keys(x, y);
                if (c > hole) { hole = c; hx = x; hy = y; }
            }
        assert(hole >= 1 && hole <= 11); /* there is one, and a touch in it reaches no key */
        int from = mark(), gx = 0, gy = 0;
        assert(d2r_apple_play_to_game(&play, hx, hy, &gx, &gy) && gy < fh - 48);
        int was_x = cur_x, was_y = cur_y;
        finger(1, 1, hx, hy);
        assert(!strcmp(d2r_apple_play_finger_on(&play, 1, NULL), "gap"));
        run(60);
        finger(1, -1, hx, hy);
        run(400);
        assert(count_presses(from, LB) == 0 && count_presses(from, RB) == 0 && !cur_buttons);
        assert(cur_x == was_x && cur_y == was_y); /* not even the cursor went there */
        assert(find_key(from, D2R_VK_F1 + 1, 1) < 0 && find_key(from, D2R_VK_F1 + 2, 1) < 0);
        /* Just off the rim of the top key, on the outside of the cluster. */
        from = mark();
        finger(1, 1, f3->rect.x + f3->rect.w / 2, f3->rect.y - 12);
        assert(!strcmp(d2r_apple_play_finger_on(&play, 1, NULL), "gap"));
        finger(1, -1, f3->rect.x + f3->rect.w / 2, f3->rect.y - 12);
        run(400);
        assert(count_presses(from, LB) == 0);
        /* The key itself, and the ground a thumb's width above it. */
        from = mark();
        finger(1, 1, f3->rect.x + f3->rect.w / 2, f3->rect.y + f3->rect.h / 2);
        assert(!strcmp(d2r_apple_play_finger_on(&play, 1, NULL), "cast3"));
        finger(1, -1, f3->rect.x + f3->rect.w / 2, f3->rect.y + f3->rect.h / 2);
        run(400);
        assert(find_key(from, D2R_VK_F1 + 2, 1) >= 0);
        from = mark();
        finger(1, 1, f3->rect.x + f3->rect.w / 2, f3->rect.y - 40);
        assert(!strcmp(d2r_apple_play_finger_on(&play, 1, NULL), "picture"));
        finger(1, -1, f3->rect.x + f3->rect.w / 2, f3->rect.y - 40);
        run(400);
        assert(count_presses(from, LB) == 1);
        /* The game's bar beside the main button: its right skill icon, which
         * the first cast key reaches down to. */
        from = mark();
        finger_at(1, 1, fw - 141, fh - 24);
        assert(!strcmp(d2r_apple_play_finger_on(&play, 1, NULL), "picture"));
        finger_at(1, -1, fw - 141, fh - 24);
        run(400);
        assert(count_presses(from, LB) == 1 && near(cur_x, fw - 141, 2) && near(cur_y, fh - 24, 2));
        /* A button of the game's over the mana globe, the keys standing around it. */
        game.ui |= BIT(NEW_SKILL);
        look();
        from = mark();
        finger_at(1, 1, fw - 70 + 15, fh - 46 - 76);
        assert(!strcmp(d2r_apple_play_finger_on(&play, 1, NULL), "picture"));
        finger_at(1, -1, fw - 70 + 15, fh - 46 - 76);
        run(400);
        assert(count_presses(from, LB) == 1 && near(cur_x, fw - 70 + 15, 2) && near(cur_y, fh - 46 - 76, 2));
        d2r_apple_play_cancel(&play);
    }
    /* Only in play: beside the key that closes a panel, a touch is still the
     * panel's (its cells reach up to the globe). */
    start(951, 669, (d2r_apple_rect){0, 0, 951, 635}, 640, 480);
    world();
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    const d2r_apple_hud_item *close = item(HUD(CLOSE));
    assert(close && d2r_apple_play_hud(&play)->mode == MODE(PANEL));
    finger(1, 1, close->rect.x - 10, close->rect.y + close->rect.h / 4);
    assert(!strcmp(d2r_apple_play_finger_on(&play, 1, NULL), "picture"));
    finger(1, -2, 0, 0);
    d2r_apple_play_cancel(&play);
}

/* The top and bottom edges of the screen are the system's: a swipe from there
 * is not for the game. On a phone, swipes up that were made to leave the app
 * drank a potion, talked to a townsperson and clicked on the ground
 * (2026-12-08); these are the places they came down on, on that screen. */
static const char *on_finger(int id) { return d2r_apple_play_finger_on(&play, id, NULL); }
/* A flick of a tenth of a second, a step every 20 ms. */
static void swipe(int id, int x, int y, int dy) {
    finger(id, 1, x, y);
    for (int i = 1; i <= 4; ++i) { run(20); finger(id, 0, x - 4 * i, y + dy * i / 5); }
    run(20);
    finger(id, -1, x - 20, y + dy);
}
static void edge_swipes(void) {
    start(951, 669, (d2r_apple_rect){0, 0, 951, 635}, 800, 600);
    world();
    game.screen_w = 800; game.screen_h = 600;
    game.hero.sx = 400; game.hero.sy = 284;
    game.belt_known = 1;
    for (int i = 0; i < 4; ++i) game.belt[i] = D2R_GAME_BELT_LIFE;
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 9, 500, 262, 5); /* at hand: the main button talks */
    look();
    run(100);
    const d2r_apple_hud_item *mb = item(HUD(ATTACK)), *menu = item(HUD(MENU)), *ring = item(HUD(STICK));
    assert(mb && menu && ring && mb->hollow);
    /* Low on the main button, 8 pt from the edge of the glass. */
    int bx = mb->rect.x + mb->rect.w / 2 + 8, by = 669 - 8;
    {
        int dx = bx - (mb->rect.x + mb->rect.w / 2), dy = by - (mb->rect.y + mb->rect.h / 2), r = mb->rect.w / 2;
        assert(dx * dx + dy * dy <= r * r);
    }
    /* Up from there, as one leaves the app: nothing happens. */
    int from = mark();
    swipe(1, bx, by, -305);
    assert(!strcmp(on_finger(1), "edge"));
    run(400);
    assert(count_presses(from, LB) == 0 && count_presses(from, RB) == 0 && !cur_buttons);
    /* One that starts slowly is still one. */
    from = mark();
    finger(1, 1, bx, by);
    run(20); finger(1, 0, bx, by - 5);
    run(20); finger(1, 0, bx - 2, by - 30);
    assert(!strcmp(on_finger(1), "edge") && !play.touches[0].waits);
    run(40); finger(1, 0, bx - 6, by - 140);
    run(20); finger(1, -1, bx - 8, by - 200);
    run(400);
    assert(count_presses(from, LB) == 0 && !item(HUD(ATTACK))->pressed);
    /* Pressed and held there, a thumb that wanders a little: after the moment
     * it was held back it is the main button. */
    from = mark();
    finger(1, 1, bx, by);
    assert(!strcmp(on_finger(1), "edge") && !item(HUD(ATTACK))->pressed);
    run(20);
    finger(1, 0, bx + 1, by - 6);
    run(20);
    assert(!item(HUD(ATTACK))->pressed && count_presses(from, LB) == 0);
    run(20);
    assert(!strcmp(on_finger(1), "attack") && item(HUD(ATTACK))->pressed);
    run(300);
    assert(count_presses(from, LB) == 1);
    finger(1, -1, bx + 1, by - 6);
    run(300);
    assert(!cur_buttons && !item(HUD(ATTACK))->pressed);
    /* A tap shorter than that moment: its press goes out all the same. */
    from = mark();
    finger(1, 1, bx, by);
    run(30);
    finger(1, -1, bx + 2, by - 3);
    assert(!strcmp(on_finger(1), "attack"));
    run(400);
    assert(count_presses(from, LB) == 1 && !cur_buttons);
    /* It had begun, and then it ran: the key is let go. */
    from = mark();
    finger(1, 1, bx, by);
    run(60);
    assert(item(HUD(ATTACK))->pressed);
    finger(1, 0, bx - 10, by - 90);
    assert(!item(HUD(ATTACK))->pressed && !strcmp(on_finger(1), "edge"));
    finger(1, -1, bx - 20, by - 300);
    run(400);
    assert(!cur_buttons);
    /* Held for a while and then slid away: that was no swipe. */
    finger(1, 1, bx, by);
    run(400);
    finger(1, 0, bx - 10, by - 90);
    assert(item(HUD(ATTACK))->pressed && !strcmp(on_finger(1), "attack"));
    finger(1, -1, bx - 10, by - 90);
    run(300);
    /* The game's belt lies in that strip as well. A swipe from a slot of it
     * drinks nothing; a tap drinks. */
    int sx = 0, sy = 0;
    assert(d2r_apple_play_to_window(&play, 400 + 22 + 3 * 31 + 15, 600 - 20, &sx, &sy) && sy >= 669 - 24);
    from = mark();
    swipe(1, sx, sy, -218);
    run(300);
    assert(find_key(from, '4', 1) < 0 && count_presses(from, LB) == 0);
    from = mark();
    finger(1, 1, sx, sy);
    run(30);
    finger(1, -1, sx, sy);
    assert(!strcmp(on_finger(1), "belt"));
    run(300);
    assert(key_tapped(from, '4', 80) && find_press(from, LB) < 0);
    /* The game's bar beside the belt: no click from a swipe, one from a tap. */
    assert(d2r_apple_play_to_window(&play, 600, 590, &sx, &sy) && sy >= 669 - 24);
    from = mark();
    swipe(1, sx, sy, -215);
    run(400);
    assert(count_presses(from, LB) == 0);
    from = mark();
    finger(1, 1, sx, sy);
    run(30);
    finger(1, -1, sx, sy);
    assert(!strcmp(on_finger(1), "picture"));
    run(400);
    int click = find_press(from, LB); /* the cursor goes back to rest on him afterwards */
    assert(count_presses(from, LB) == 1 && near(events[click].a, 600, 2) && near(events[click].b, 590, 2));
    /* Down from the top by the Menu key, as one pulls the system's panel:
     * not the game's menu. A tap on that part of the key is the key. */
    int mx = menu->rect.x + menu->rect.w / 2, my = menu->rect.y + 6;
    assert(my < 24);
    from = mark();
    swipe(1, mx, my, 200);
    run(300);
    assert(find_key(from, D2R_VK_ESCAPE, 1) < 0 && count_presses(from, LB) == 0);
    from = mark();
    finger(1, 1, mx, my);
    run(30);
    finger(1, -1, mx, my);
    assert(!strcmp(on_finger(1), "menu"));
    run(300);
    assert(key_tapped(from, D2R_VK_ESCAPE, 80));
    /* The stick is not held back: a thumb low on its ring that pushes up is
     * the stick at once, and stays it. */
    int rx = ring->rect.x + ring->rect.w / 2, ry = 669 - 6;
    from = mark();
    finger(1, 1, rx, ry);
    assert(!strcmp(on_finger(1), "stick"));
    run(20);
    finger(1, 0, rx, ry - 40);
    run(20);
    finger(1, 0, rx, ry - 90);
    run(200);
    assert((cur_buttons & LB) && cur_y < game.hero.sy && !strcmp(on_finger(1), "stick"));
    finger(1, -1, rx, ry - 90);
    run(300);
    assert(!cur_buttons);
    /* The screen changes under a finger that is being held back: it belonged
     * to the screen that is gone and never begins. */
    from = mark();
    finger(1, 1, bx, by);
    game.ui |= BIT(INVENTORY);
    game.panel_side = D2R_GAME_SIDE_RIGHT;
    look();
    run(200);
    assert(play.mode == MODE(PANEL) && count_presses(from, LB) == 0);
    assert(!strcmp(on_finger(1), "edge")); /* not the key that stands there now */
    for (int i = 0; i < d2r_apple_play_hud(&play)->count; ++i) assert(!d2r_apple_play_hud(&play)->items[i].pressed);
    finger(1, -1, bx, by);
    run(300);
    assert(count_presses(from, LB) == 0);
    d2r_apple_play_cancel(&play);
    /* Folded and upright the picture has the top of the screen: a swipe down
     * from its top edge is no click on the ground there, a tap is. */
    start(466, 678, (d2r_apple_rect){0, 0, 382, 644}, 640, 480);
    world();
    look();
    run(100);
    from = mark();
    swipe(1, 200, 6, 180);
    assert(!strcmp(on_finger(1), "edge"));
    run(400);
    assert(count_presses(from, LB) == 0);
    from = mark();
    finger(1, 1, 200, 6);
    run(30);
    finger(1, -1, 200, 6);
    assert(!strcmp(on_finger(1), "picture"));
    run(400);
    assert(count_presses(from, LB) == 1);
    d2r_apple_play_cancel(&play);
}

static void pc_mode_and_handoff(void) {
    /* On desktop / KBM hosts (touch_ui=0), touches and pointer/Alt assists
     * stay completely silent: no rest_unit cursor pull, no auto-Alt on loot,
     * no auto software keyboard in chat, and touches are ignored. */
    start(1280, 720, (d2r_apple_rect){0, 0, 1280, 720}, 800, 600);
    d2r_apple_play_touch_ui(&play, 0);
    world();
    unit(D2R_GAME_UNIT_MONSTER, D2R_GAME_ROLE_NPC, 55, 220, 180, 6);
    unit(D2R_GAME_UNIT_ITEM, D2R_GAME_ROLE_ITEM, 56, 360, 260, 8);
    look();
    int from = mark();
    finger(1, 1, 400, 300);
    run(120);
    finger(1, -1, 400, 300);
    run(1600);
    assert(event_count == from);
    assert(!key_state[D2R_VK_MENU]);
    /* Chat UI does not summon an on-screen keyboard in PC mode. */
    game.ui |= BIT(CHAT);
    look();
    assert(!keyboard_shown && play.mode == MODE(TEXT));
    /* Controller assist yields immediately when real mouse/keyboard arrives. */
    game.ui &= ~BIT(CHAT);
    look();
    pad(PAD(SOUTH), 1);
    run(100);
    assert(play.by_pad && cur_buttons == LB);
    d2r_apple_play_pc_input(&play);
    assert(!play.by_pad && !cur_buttons && by_cursor());
    d2r_apple_play_cancel(&play);
}

int main(int argc, char **argv) {
    front_end();
    walking();
    attacking();
    casting();
    at_hand();
    touching_the_world();
    loot_and_keys();
    panels();
    menus();
    menu_opens_still();
    menu_waits_for_the_cursor();
    picker();
    text_entry();
    changes();
    controller();
    controller_alone();
    unsigned long reached = hud_geometry();
    over_the_picture();
    on_the_picture();
    level_buttons();
    busy_hero();
    mapping();
    scripted(argc > 1 ? argv[1] : ".");
    scripted_tries(argc > 1 ? argv[1] : ".");
    scripted_walk(argc > 1 ? argv[1] : ".");
    scripted_controller(argc > 1 ? argv[1] : ".");
    scripted_fingers(argc > 1 ? argv[1] : ".");
    fingers_described();
    between_the_keys();
    edge_swipes();
    pc_mode_and_handoff();
    printf("apple play layer: PASS (front end, stick, attack, casts, what is at hand, touches "
           "given to what they land beside, belt and globes, loot labels and key taps, panel "
           "taps drags and long presses with zoom, lists, skill fly-out, chat keyboard, screen "
           "changes and cancels, controller, %lu controls reached on %u screens, the picture "
           "with the screen to itself, the controls on it on a screen with a camera corner, "
           "mapping, scripted input with a controller of its own or the host's, a script's "
           "fingers on the controls straight and by the host's touch events, what a trace "
           "reads about a finger, touches between the keys, swipes from the screen's edge, "
           "the cursor out of the game menu's way; %lu sink events)\n",
           reached, screens_checked, total_events);
    return 0;
}
