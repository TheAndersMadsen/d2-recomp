/* apple_script.c -- see apple_script.h. One command a line, '#' starts a
 * comment:
 *
 *   wait MS                       let that much time pass
 *   until mode NAME [MS]          front world panel menu picker text
 *   until ctx NAME [MS]           what is at hand: none talk use pickup enter
 *   until looks N [MS]            N more looks at the game (one per frame it shows)
 *   until carry 0|1 [MS]          an item is on the cursor
 *   until enemies N [MS]          at least N enemies in sight (0: none left)
 *   until near N [MS]             an enemy within N sub-tiles of the hero
 *   until level N [MS]            the hero stands in area N
 *   until outx N [MS]             the cursor is within 6 game pixels of column N
 *   until outy N [MS]             ... of row N (for steering it with a stick)
 *   until ui N 0|1 [MS]           the game's screen number N is open, or shut
 *   until herox N [MS]            the hero is on column N of the world, or next to it
 *   until heroy N [MS]            ... on row N
 *   until items N [MS]            exactly N pieces of loot in sight
 *   until hover TYPE|none [MS]    the game has a unit of that type under its cursor
 *   until stands KIND X Y [MS]    the nearest npc, enemy, item or object is on that
 *                                 tile of the world, or beside it, and not walking
 *   until reads 0|1 [MS]          the cursor rests on an item in a panel (the game
 *                                 shows what it is), or on none
 *   until window W H [MS]         the window has that size in points: for a script
 *                                 written for one way of holding a device
 *   try WHAT ... [MS]             any of those waits, but giving up is no failure:
 *                                 the script goes on either way ("walk this way
 *                                 until somebody is near, for six seconds at most")
 *   touch F down|move|up X Y      a finger, window points
 *   game F down|move|up X Y       a finger, at a game pixel
 *   tap X Y [MS]                  finger down at a game pixel, up after MS (60)
 *   control NAME down|up|tap      a control of the HUD, by name (attack, cast1,
 *                                 pickup, items, close, zoom, ...), as an
 *                                 accessibility press would: no finger, no place
 *   press NAME down|up|tap [MS]   a finger on the middle of that control, where
 *                                 it is on screen now, up after MS (80) for a
 *                                 tap; fails if the control is not there or the
 *                                 finger lands on something else
 *   miss NAME DX DY [MS]          a finger that many points off the middle of that
 *                                 control, up after MS (80): fails unless it lands
 *                                 between the keys, where a touch does nothing
 *   maybe COMMAND ...             that command, but what it fails at is no failure
 *                                 of the run ("press pickup, if there is loot")
 *   stick X Y                     hold the stick that way (-1..1); 0 0 lets go
 *   pad NAME down|up|tap          controller button: south east west north l1 r1
 *                                 l2 r2 up down left right start back l3 r3
 *   sticks LX LY [RX RY]          hold the controller's sticks there (-1..1)
 *   point KIND [MS]               steer the cursor with the controller's right
 *                                 stick onto the nearest npc, enemy, item or
 *                                 object and let go there; presses nothing
 *   go X Y [MS]                   walk the hero to within two or three tiles of that
 *                                 tile of the world with the controller's left
 *                                 stick; the next line waits
 *   go KIND DX DY [MS]            ... to that many tiles from the nearest npc, enemy,
 *                                 item or object, following it if it moves
 *   walk X Y [MS]                 the same two with the touch stick, as a thumb
 *   walk KIND DX DY [MS]          would, to within two or three tiles: a route that
 *                                 does not depend on how fast the device shows the
 *                                 game
 *   units [TEXT]                  what the game reports around the hero, a line each
 *   key VK down|up|tap            a keyboard key, by virtual-key number
 *   shot PATH                     save what is on screen (binary PPM)
 *   log [TEXT]                    one line of state to stderr
 *   hud [TEXT]                    the controls as they are placed, a line each
 *   stop-if-failed                end the script here, the app staying up, if a
 *                                 wait gave up before this line (for a script
 *                                 run on somebody's device)
 *   quit                          end the app (exit status 1 after a failure)
 *
 * `until` gives up after MS (default 30000), logs it and marks the run failed.
 */
#include "apple_script.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SCRIPT_MAX = 64 * 1024, LATER_MAX = 8, STICK_FINGER = 9001, TAP_FINGER = 9002,
       PRESS_FINGER = 9100,  /* plus the control's number */
       PRESS_WAIT_MS = 1000  /* a press that has not arrived by then never will */ };

typedef struct later { uint64_t at; int kind, a, b; } later; /* a deferred release */
enum { LATER_NONE, LATER_TOUCH_UP, LATER_CONTROL_UP, LATER_KEY_UP, LATER_PAD_UP,
       LATER_PRESS_UP, LATER_PRESS_CHECK };

struct d2r_apple_script {
    d2r_apple_play *play;
    d2r_apple_script_host host;
    char *text;
    size_t at, size;
    int line, failed, done;
    uint64_t now, due;           /* nothing runs before `due` */
    int waiting;                 /* an `until` is pending */
    int trying;                  /* ... a `try`: giving up is no failure */
    char want[5][32];
    uint64_t deadline;
    uint32_t looks_from;
    later laters[LATER_MAX];
    int stick_down, stick_bx, stick_by; /* the stick's finger, and where it came down */
    int16_t press_at[D2R_APPLE_HUD_COUNT][2]; /* where each `press` put its finger */
    uint8_t press_miss[D2R_APPLE_HUD_COUNT];  /* ... as a `miss`: it is to land beside the control */
    float pad_sticks[4];         /* held without a host controller, fed every tick */
    uint64_t pad_fed;
    int point_role;              /* `point`: the kind of thing the cursor is steered to */
    uint64_t point_deadline;
    int go_touch;                /* `walk`: with the touch stick, not a controller's */
    int going, go_x, go_y;       /* `go`: the tile of the world the hero is walked to, */
    unsigned go_type;            /* or that many tiles from this unit, wherever it goes */
    uint32_t go_id;
    uint64_t go_deadline;
    int forgiven;                /* the walk or the steering under way began with `maybe` */
};

static void say(const d2r_apple_script *s, const char *what, const char *detail) {
    fprintf(stderr, "d2r-script: [%llu] line %d: %s%s%s\n", (unsigned long long)s->now, s->line,
            what, detail && detail[0] ? " " : "", detail ? detail : "");
}
static void fail(d2r_apple_script *s, const char *what, const char *detail) {
    s->failed = 1;
    say(s, what, detail);
}
/* A walk or a steering ends some time after its line was read: what `maybe`
 * forgave when it began is forgiven when it ends. */
static void fail_later(d2r_apple_script *s, const char *what, const char *detail) {
    if (!s->forgiven) { fail(s, what, detail); return; }
    say(s, what, detail);
    say(s, "(which is all right here)", NULL);
}
static void defer(d2r_apple_script *s, uint64_t at, int kind, int a, int b) {
    for (int i = 0; i < LATER_MAX; ++i)
        if (s->laters[i].kind == LATER_NONE) { s->laters[i] = (later){at, kind, a, b}; return; }
    fail(s, "too many pending releases", NULL);
}
static int name_index(const char *name, const char *const *names, int count) {
    for (int i = 0; i < count; ++i)
        if (!strcmp(name, names[i])) return i;
    return -1;
}
static int control_id(const char *name) {
    for (int id = 1; id < D2R_APPLE_HUD_COUNT; ++id)
        if (!strcmp(name, d2r_apple_hud_name(id))) return id;
    return 0;
}
static const char *ctx_name(int role) {
    return role == D2R_GAME_ROLE_ITEM ? "pickup" : role == D2R_GAME_ROLE_NPC ? "talk" :
           role == D2R_GAME_ROLE_OBJECT ? "use" : role == D2R_GAME_ROLE_EXIT ? "enter" : "none";
}
const char *d2r_apple_script_describe(const d2r_apple_play *p, char *out, size_t size) {
    const d2r_game_snapshot *g = &p->snap;
    unsigned roles[D2R_GAME_ROLE_COUNT] = {0};
    for (unsigned i = 0; i < g->unit_count; ++i)
        if (g->units[i].role < D2R_GAME_ROLE_COUNT) ++roles[g->units[i].role];
    /* What each belt key would drink: life, mana, both, other, nothing. */
    char belt[5] = "????";
    for (int i = 0; i < 4 && g->belt_known; ++i) belt[i] = g->belt[i] < 5 ? "-LMBO"[g->belt[i]] : '?';
    /* The enemy nearest the hero: who, how far off, what it is doing. */
    const d2r_game_unit *near = NULL;
    for (unsigned i = 0; i < g->unit_count; ++i)
        if (g->units[i].role == D2R_GAME_ROLE_ENEMY && (!near || g->units[i].dist < near->dist))
            near = &g->units[i];
    snprintf(out, size,
        "mode=%s frame=%dx%d looks=%u in_game=%d screen=%ux%u ui=0x%llx side=%u "
        "hero=(%d,%d) at=(%d,%d) hero_mode=%u units=%u enemies=%u npcs=%u items=%u objects=%u "
        "ctx=%s:%u hover=%u/%u:%u hover_item=%u carry=%u mouse=(%d,%d) "
        "out=L%uR%uS%u@(%d,%d) target=%x:%x alt=%u layout=%d image=%d,%d,%dx%d crop=%d,%d,%dx%d "
        "controls=%d belt=%s main=%s level=%u near=%u@%u/%u",
        d2r_apple_play_mode_name(p->mode),
        p->frame_w, p->frame_h, p->snaps, g->in_game, g->screen_w, g->screen_h,
        (unsigned long long)g->ui, g->panel_side, g->hero.sx, g->hero.sy,
        (int)(g->hero.wx >> 16), (int)(g->hero.wy >> 16), g->hero.mode,
        g->unit_count, roles[D2R_GAME_ROLE_ENEMY], roles[D2R_GAME_ROLE_NPC],
        roles[D2R_GAME_ROLE_ITEM], roles[D2R_GAME_ROLE_OBJECT],
        ctx_name(p->ctx_role), p->ctx_id, g->hover_active, g->hover_type, g->hover_id,
        g->hover_item, g->cursor_item, (int)g->mouse_x, (int)g->mouse_y,
        p->out.left, p->out.right, p->out.shift, p->out.x, p->out.y, p->out.word0, p->out.word1,
        p->alt_down, p->hud.layout.mode, p->hud.layout.game.x, p->hud.layout.game.y, p->hud.layout.game.w,
        p->hud.layout.game.h, p->hud.crop.x, p->hud.crop.y, p->hud.crop.w, p->hud.crop.h,
        p->hud.count, belt, ctx_name(p->main_role), g->level,
        near ? near->id : 0, near ? near->dist : 0, near ? near->mode : 0);
    return out;
}
static void log_state(const d2r_apple_script *s, const char *text) {
    char line[768];
    fprintf(stderr, "d2r-script: [%llu] %s%s%s\n", (unsigned long long)s->now, text, text[0] ? " " : "",
            d2r_apple_script_describe(s->play, line, sizeof line));
}
/* The controls as they are placed: where the picture is, then a line each. */
void d2r_apple_script_hud(const d2r_apple_play *p, const char *prefix, const char *text) {
    const d2r_apple_hud *h = &p->hud;
    const d2r_apple_layout *l = &h->layout;
    fprintf(stderr, "%s: hud %s layout=%d mode=%s window=%dx%d safe=%d,%d,%dx%d image=%d,%d,%dx%d "
            "knob=%d,%d,%d shown=%d controls=%d\n", prefix, text, l->mode, d2r_apple_play_mode_name(h->mode),
            p->win_w, p->win_h, l->safe.x, l->safe.y, l->safe.w, l->safe.h, l->game.x, l->game.y, l->game.w,
            l->game.h, h->knob_x, h->knob_y, h->knob_r, h->shown, h->count);
    for (int i = 0; i < h->count; ++i) {
        const d2r_apple_hud_item *item = &h->items[i];
        fprintf(stderr, "%s: hud %s item=%s at=%d,%d,%dx%d shape=%u glyph=%u tone=%u pressed=%u lit=%u "
                "dim=%u faint=%u hollow=%u icon=%u label=%s\n", prefix, text, d2r_apple_hud_name(item->id),
                item->rect.x, item->rect.y, item->rect.w, item->rect.h, item->shape, item->glyph, item->tone,
                item->pressed, item->lit, item->dim, item->faint, item->hollow, item->icon,
                item->label[0] ? item->label : "-");
    }
}
static void log_hud(const d2r_apple_script *s, const char *text) {
    d2r_apple_script_hud(s->play, "d2r-script", text);
}
static const char *const k_roles[D2R_GAME_ROLE_COUNT] = {"none", "enemy", "npc", "item", "object", "exit", "player"};
/* Is the pending `until` satisfied? */
static int satisfied(const d2r_apple_script *s) {
    const d2r_apple_play *p = s->play;
    const char *what = s->want[1], *value = s->want[2];
    if (!strcmp(what, "mode")) return !strcmp(value, d2r_apple_play_mode_name(p->mode));
    if (!strcmp(what, "ctx")) return !strcmp(value, ctx_name(p->ctx_role));
    if (!strcmp(what, "looks")) return p->snaps - s->looks_from >= (uint32_t)strtoul(value, NULL, 0);
    if (!strcmp(what, "carry")) return (p->snap.cursor_item != 0) == (atoi(value) != 0);
    if (!strcmp(what, "reads")) return (p->snap.hover_item != 0) == (atoi(value) != 0);
    if (!strcmp(what, "window")) return p->win_w == atoi(value) && p->win_h == atoi(s->want[3]);
    if (!strcmp(what, "level")) return p->snap.level == (unsigned)atoi(value);
    if (!strcmp(what, "herox")) return abs((int)(p->snap.hero.wx >> 16) - atoi(value)) <= 1;
    if (!strcmp(what, "heroy")) return abs((int)(p->snap.hero.wy >> 16) - atoi(value)) <= 1;
    if (!strcmp(what, "items")) {
        int count = 0;
        for (unsigned i = 0; i < p->snap.unit_count; ++i) count += p->snap.units[i].role == D2R_GAME_ROLE_ITEM;
        return count == atoi(value);
    }
    if (!strcmp(what, "stands")) {
        /* stands ROLE X Y: the nearest of them is on that tile of the world, or beside it, and not walking */
        int role = name_index(value, k_roles, D2R_GAME_ROLE_COUNT);
        const d2r_game_unit *u = NULL;
        for (unsigned i = 0; i < p->snap.unit_count; ++i)
            if (p->snap.units[i].role == role && (!u || p->snap.units[i].dist < u->dist)) u = &p->snap.units[i];
        return u && u->mode != 2 && abs((int)(u->wx >> 16) - atoi(s->want[3])) <= 1 &&
               abs((int)(u->wy >> 16) - atoi(s->want[4])) <= 1;
    }
    if (!strcmp(what, "hover")) /* what the game says is under its cursor: a unit type, or none */
        return !strcmp(value, "none") ? !p->snap.hover_active
                                      : p->snap.hover_active && p->snap.hover_type == (unsigned)atoi(value);
    if (!strcmp(what, "outx")) return abs(p->out.x - atoi(value)) <= 6;
    if (!strcmp(what, "outy")) return abs(p->out.y - atoi(value)) <= 6;
    if (!strcmp(what, "ui")) {
        unsigned bit = (unsigned)atoi(value);
        return bit < 64 && ((p->snap.ui >> bit & 1) != 0) == (atoi(s->want[3]) != 0);
    }
    if (!strcmp(what, "enemies") || !strcmp(what, "near")) {
        int count = 0, close = 0, want = atoi(value);
        for (unsigned i = 0; i < p->snap.unit_count; ++i) {
            if (p->snap.units[i].role != D2R_GAME_ROLE_ENEMY) continue;
            ++count;
            close += p->snap.units[i].dist <= want;
        }
        if (what[0] == 'n') return close > 0;
        return want > 0 ? count >= want : count == 0;
    }
    return 1;
}
static int phase_of(const char *word) {
    return !strcmp(word, "down") ? 1 : !strcmp(word, "move") ? 0 : !strcmp(word, "up") ? -1 : 2;
}
/* A finger of the script's: by the host's touch events where it has them. */
static void send_touch(d2r_apple_script *s, int id, int phase, int x, int y) {
    int64_t finger = D2R_APPLE_SCRIPT_FINGER + id;
    if (s->host.touch) s->host.touch(s->host.user, finger, phase, x, y);
    else d2r_apple_play_touch(s->play, finger, phase, x, y, s->now);
}
static void finger(d2r_apple_script *s, int id, int phase, int x, int y, int in_game) {
    if (in_game) {
        int wx = 0, wy = 0;
        if (!d2r_apple_play_to_window(s->play, x, y, &wx, &wy)) {
            if (phase >= 0) { fail(s, "that game pixel is not on screen", NULL); return; }
            wx = wy = 0; /* a release goes through wherever it is */
        }
        x = wx; y = wy;
    }
    send_touch(s, id, phase, x, y);
}
static void stick(d2r_apple_script *s, float x, float y) {
    const d2r_apple_play *p = s->play;
    d2r_apple_rect zone = p->stick_zone;
    if (x == 0 && y == 0) {
        if (s->stick_down) send_touch(s, STICK_FINGER, -1, s->stick_bx, s->stick_by);
        s->stick_down = 0;
        return;
    }
    if (zone.w <= 0 || zone.h <= 0) { fail(s, "no stick on screen", NULL); return; }
    int travel = p->stick_r * 55 / 100;
    if (!s->stick_down) {
        /* The ring comes to where the finger lands, so that is its middle. */
        s->stick_bx = p->stick_cx; s->stick_by = p->stick_cy;
        send_touch(s, STICK_FINGER, 1, s->stick_bx, s->stick_by);
        s->stick_down = 1;
    }
    send_touch(s, STICK_FINGER, 0, s->stick_bx + (int)(x * (float)travel),
               s->stick_by + (int)(y * (float)travel));
}
/* `press`: a finger on the middle of a control, wherever that is just now. */
static const d2r_apple_hud_item *shown_item(const d2r_apple_script *s, int id) {
    const d2r_apple_hud *h = &s->play->hud;
    for (int i = 0; h->shown && i < h->count; ++i)
        if (h->items[i].id == id) return &h->items[i];
    return NULL;
}
static void press_down(d2r_apple_script *s, int id, int dx, int dy) {
    const d2r_apple_hud_item *item = shown_item(s, id);
    if (!item || id == D2R_APPLE_HUD_STICK) {
        fail(s, "press: no such control on screen:", d2r_apple_hud_name(id));
        return;
    }
    s->press_miss[id] = dx || dy;
    s->press_at[id][0] = (int16_t)(item->rect.x + item->rect.w / 2 + dx);
    s->press_at[id][1] = (int16_t)(item->rect.y + item->rect.h / 2 + dy);
    send_touch(s, PRESS_FINGER + id, 1, s->press_at[id][0], s->press_at[id][1]);
}
/* Has the finger of that press arrived, and on the control it was meant for?
 * 1 yes, 0 not yet (asked again a little later), -1 it went elsewhere. */
static int press_landed(d2r_apple_script *s, int id, uint64_t since) {
    const d2r_apple_play_finger *seen = NULL;
    const char *on = d2r_apple_play_finger_on(s->play, D2R_APPLE_SCRIPT_FINGER + PRESS_FINGER + id, &seen);
    if (!on || !seen || !seen->active) {
        if (s->now < since + PRESS_WAIT_MS) return 0;
        fail(s, "press: the finger never arrived on", d2r_apple_hud_name(id));
        return -1;
    }
    if (seen->waits) return 0; /* at the screen's edge, held back a moment (apple_play.c) */
    if (!strcmp(on, s->press_miss[id] ? "gap" : d2r_apple_hud_name(id))) return 1;
    char what[64];
    snprintf(what, sizeof what, "%s, it landed on %s", d2r_apple_hud_name(id), on);
    fail(s, s->press_miss[id] ? "miss: the finger did not land between the keys beside"
                              : "press: the finger did not land on", what);
    return -1;
}
static void log_units(const d2r_apple_script *s, const char *text) {
    const d2r_game_snapshot *g = &s->play->snap;
    for (unsigned i = 0; i < g->unit_count; ++i) {
        const d2r_game_unit *u = &g->units[i];
        fprintf(stderr, "d2r-script: unit %s %s type=%u id=%u class=%u mode=%u dist=%u at=(%d,%d) screen=(%d,%d)\n",
                text, u->role < D2R_GAME_ROLE_COUNT ? k_roles[u->role] : "?", u->type, u->id, u->klass, u->mode,
                u->dist, (int)(u->wx >> 16), (int)(u->wy >> 16), u->sx, u->sy);
    }
}
static void set_sticks(d2r_apple_script *s, float lx, float ly, float rx, float ry) {
    s->pad_sticks[0] = lx; s->pad_sticks[1] = ly; s->pad_sticks[2] = rx; s->pad_sticks[3] = ry;
    if (s->host.sticks) s->host.sticks(s->host.user, lx, ly, rx, ry);
}
/* `point`: one step of steering. The right stick is pushed towards the thing
 * (its body, a little above where its feet are drawn), less the closer the
 * cursor is, and let go once it is on it. Returns 0 when it is over. */
static int point_step(d2r_apple_script *s) {
    const d2r_apple_play *p = s->play;
    const d2r_game_unit *to = NULL;
    for (unsigned i = 0; i < p->snap.unit_count; ++i)
        if (p->snap.units[i].role == s->point_role && (!to || p->snap.units[i].dist < to->dist))
            to = &p->snap.units[i];
    int lift = s->point_role == D2R_GAME_ROLE_ITEM ? 0 : 28;
    float dx = to ? (float)(to->sx - p->out.x) : 0, dy = to ? (float)(to->sy - lift - p->out.y) : 0;
    if (!to || s->now >= s->point_deadline) {
        fail_later(s, to ? "the cursor did not get there" : "nothing of that kind to point at", NULL);
    } else if (dx * dx + dy * dy > 9) {
        /* A stick gives 550 pixels a second at the end of its travel and
         * nothing inside 0.18 of it: ask for a speed that takes a tenth of a
         * second to cover what is left, and never more than the stick has. */
        float v[2] = {dx, dy};
        for (int i = 0; i < 2; ++i) {
            float speed = v[i] * 10.0f / 550.0f;
            if (speed > 1) speed = 1;
            if (speed < -1) speed = -1;
            v[i] = speed > 0.004f ? 0.18f + 0.82f * speed : speed < -0.004f ? -0.18f + 0.82f * speed : 0;
        }
        set_sticks(s, 0, 0, v[0], v[1]);
        return 1;
    }
    set_sticks(s, 0, 0, 0, 0);
    s->point_role = 0;
    return 0;
}
/* `go`: one step of walking. The left stick is pushed towards the tile, as
 * the picture shows the world (a tile east is 16 pixels right and 8 down, a
 * tile south 16 left and 8 down): all the way while it is far off, and only
 * just far enough to walk at all when it is near, since the hero walks on to
 * where the stick last pointed. Let go within two or three tiles of it, and
 * over once he stands. Returns 0 when it is over. */
static void go_push(d2r_apple_script *s, float x, float y) {
    if (s->go_touch) stick(s, x, y);
    else set_sticks(s, x, y, 0, 0);
}
static int go_step(d2r_apple_script *s) {
    const d2r_game_snapshot *g = &s->play->snap;
    const d2r_game_unit *hero = &g->hero, *by = s->go_id ? d2r_game_find(g, s->go_type, s->go_id) : NULL;
    float tx = (float)s->go_x + (by ? (float)by->wx / 65536.0f : 0), ty = (float)s->go_y + (by ? (float)by->wy / 65536.0f : 0);
    float dx = tx - (float)hero->wx / 65536.0f, dy = ty - (float)hero->wy / 65536.0f;
    float sx = (dx - dy) * 16.0f, sy = (dx + dy) * 8.0f, far = sqrtf(sx * sx + sy * sy);
    /* Walking or running, in town or out of it. */
    int moving = hero->mode == 2 || hero->mode == 3 || hero->mode == 6;
    if (!g->in_game || (s->go_id && !by) || s->now >= s->go_deadline) {
        fail_later(s, s->go_id && !by ? "whom the hero was to stand by is gone" : "the hero did not get there", NULL);
    } else if (dx * dx + dy * dy > 6.25f) {
        /* (a stick's shortest step is two tiles or so, three where the
         * picture squeezes the world: near enough is nearer than that. Asked
         * for the very tile, a controller's stick stepped over it and back
         * until the time was up, in the lab, 2026-12-08) */
        float push = far > 90.0f ? 1.0f : 0.36f;
        go_push(s, sx / far * push, sy / far * push);
        return 1;
    } else if (moving) {
        go_push(s, 0, 0);
        return 1;
    }
    go_push(s, 0, 0);
    s->going = 0;
    return 0;
}
static void pad(d2r_apple_script *s, int button, int down) {
    if (s->host.pad) s->host.pad(s->host.user, (d2r_apple_pad_button)button, down);
    else d2r_apple_play_pad_button(s->play, (d2r_apple_pad_button)button, down, s->now);
}
static void run_words(d2r_apple_script *s, char **w, int n);
static void run_line(d2r_apple_script *s, char *line) {
    char *w[7] = {0};
    int n = 0;
    for (char *tok = strtok(line, " \t\r"); tok && n < 7; tok = strtok(NULL, " \t\r")) w[n++] = tok;
    if (!n) return;
    if (!strcmp(w[0], "maybe") && n >= 2) {
        /* What the command fails at is no failure of the run: here and now,
         * or when the walk or the steering it began comes to its end. */
        int before = s->failed;
        run_words(s, w + 1, n - 1);
        if (s->failed && !before) say(s, "(which is all right here)", NULL);
        s->failed = before;
        s->forgiven = s->point_role || s->going;
        return;
    }
    run_words(s, w, n > 6 ? 6 : n);
    s->forgiven = 0;
}
static void run_words(d2r_apple_script *s, char **w, int n) {
    const char *pads[D2R_APPLE_PAD_COUNT];
    for (int i = 0; i < D2R_APPLE_PAD_COUNT; ++i) pads[i] = d2r_apple_pad_name(i);
    if (!strcmp(w[0], "wait") && n >= 2) {
        s->due = s->now + strtoull(w[1], NULL, 0);
    } else if ((!strcmp(w[0], "until") || !strcmp(w[0], "try")) && n >= 3) {
        for (int i = 0; i < 5; ++i) snprintf(s->want[i], sizeof s->want[i], "%s", i < n ? w[i] : "");
        s->waiting = 1;
        s->trying = w[0][0] == 't';
        s->looks_from = s->play->snaps;
        /* `ui` and `window` take two values and `stands` three */
        int at = !strcmp(w[1], "ui") || !strcmp(w[1], "window") ? 4 : !strcmp(w[1], "stands") ? 5 : 3;
        s->deadline = s->now + (n > at ? strtoull(w[at], NULL, 0) : 30000u);
    } else if ((!strcmp(w[0], "touch") || !strcmp(w[0], "game")) && n >= 5 && phase_of(w[2]) != 2) {
        finger(s, atoi(w[1]), phase_of(w[2]), atoi(w[3]), atoi(w[4]), w[0][0] == 'g');
    } else if (!strcmp(w[0], "tap") && n >= 3) {
        finger(s, TAP_FINGER, 1, atoi(w[1]), atoi(w[2]), 1);
        defer(s, s->now + (n >= 4 ? strtoull(w[3], NULL, 0) : 60u), LATER_TOUCH_UP, atoi(w[1]), atoi(w[2]));
        s->due = s->now + (n >= 4 ? strtoull(w[3], NULL, 0) : 60u) + 1;
    } else if (!strcmp(w[0], "control") && n >= 3 && control_id(w[1])) {
        int id = control_id(w[1]), tap = !strcmp(w[2], "tap");
        if (tap || !strcmp(w[2], "down")) d2r_apple_play_control(s->play, (d2r_apple_hud_id)id, 1, s->now);
        else d2r_apple_play_control(s->play, (d2r_apple_hud_id)id, 0, s->now);
        if (tap) defer(s, s->now + 60, LATER_CONTROL_UP, id, 0);
    } else if (!strcmp(w[0], "miss") && n >= 4 && control_id(w[1]) && (atoi(w[2]) || atoi(w[3]))) {
        int id = control_id(w[1]), before = s->failed;
        press_down(s, id, atoi(w[2]), atoi(w[3]));
        if (s->failed == before) {
            uint64_t held = n >= 5 ? strtoull(w[4], NULL, 0) : 80u;
            defer(s, s->now + held, LATER_PRESS_UP, id, (int)(s->now & 0x3fffffff));
            s->due = s->now + held + 1;
        }
    } else if (!strcmp(w[0], "press") && n >= 3 && control_id(w[1])) {
        int id = control_id(w[1]), tap = !strcmp(w[2], "tap");
        if (tap || !strcmp(w[2], "down")) {
            int before = s->failed;
            press_down(s, id, 0, 0);
            /* b: the low bits of when it went down, for giving up on it */
            if (s->failed == before) {
                uint64_t held = tap ? (n >= 4 ? strtoull(w[3], NULL, 0) : 80u) : 40u;
                defer(s, s->now + held, tap ? LATER_PRESS_UP : LATER_PRESS_CHECK, id,
                      (int)(s->now & 0x3fffffff));
                if (tap) s->due = s->now + held + 1; /* the next line comes after the finger has gone */
            }
        } else send_touch(s, PRESS_FINGER + id, -1, s->press_at[id][0], s->press_at[id][1]);
    } else if (!strcmp(w[0], "stick") && n >= 3) {
        stick(s, (float)atof(w[1]), (float)atof(w[2]));
    } else if (!strcmp(w[0], "pad") && n >= 3 && name_index(w[1], pads, D2R_APPLE_PAD_COUNT) >= 0) {
        int button = name_index(w[1], pads, D2R_APPLE_PAD_COUNT), tap = !strcmp(w[2], "tap");
        pad(s, button, tap || !strcmp(w[2], "down"));
        if (tap) defer(s, s->now + 120, LATER_PAD_UP, button, 0);
    } else if (!strcmp(w[0], "sticks") && n >= 3) {
        set_sticks(s, (float)atof(w[1]), (float)atof(w[2]), n > 3 ? (float)atof(w[3]) : 0,
                   n > 4 ? (float)atof(w[4]) : 0);
    } else if (!strcmp(w[0], "point") && n >= 2 && name_index(w[1], k_roles, D2R_GAME_ROLE_COUNT) > 0) {
        s->point_role = name_index(w[1], k_roles, D2R_GAME_ROLE_COUNT);
        s->point_deadline = s->now + (n >= 3 ? strtoull(w[2], NULL, 0) : 8000u);
    } else if ((!strcmp(w[0], "go") || !strcmp(w[0], "walk")) && n >= 4 &&
               name_index(w[1], k_roles, D2R_GAME_ROLE_COUNT) > 0) {
        /* go ROLE DX DY [MS]: to that many tiles from the nearest of them, and with it if it moves */
        const d2r_game_snapshot *g = &s->play->snap;
        const d2r_game_unit *by = NULL;
        int role = name_index(w[1], k_roles, D2R_GAME_ROLE_COUNT);
        for (unsigned i = 0; i < g->unit_count; ++i)
            if (g->units[i].role == role && (!by || g->units[i].dist < by->dist)) by = &g->units[i];
        if (!by) { fail(s, "nothing of that kind to go to", NULL); return; }
        s->going = 1;
        s->go_touch = w[0][0] == 'w';
        s->go_type = by->type; s->go_id = by->id;
        s->go_x = atoi(w[2]); s->go_y = atoi(w[3]);
        s->go_deadline = s->now + (n >= 5 ? strtoull(w[4], NULL, 0) : 20000u);
    } else if ((!strcmp(w[0], "go") || !strcmp(w[0], "walk")) && n >= 3) {
        s->going = 1;
        s->go_touch = w[0][0] == 'w';
        s->go_type = 0; s->go_id = 0;
        s->go_x = atoi(w[1]); s->go_y = atoi(w[2]);
        s->go_deadline = s->now + (n >= 4 ? strtoull(w[3], NULL, 0) : 20000u);
    } else if (!strcmp(w[0], "units")) {
        log_units(s, n >= 2 ? w[1] : "-");
    } else if (!strcmp(w[0], "key") && n >= 3) {
        unsigned vk = (unsigned)strtoul(w[1], NULL, 0);
        int tap = !strcmp(w[2], "tap");
        if (s->host.key) s->host.key(s->host.user, vk, tap || !strcmp(w[2], "down"));
        if (tap) defer(s, s->now + 60, LATER_KEY_UP, (int)vk, 0);
    } else if (!strcmp(w[0], "shot") && n >= 2) {
        if (s->host.screenshot) s->host.screenshot(s->host.user, w[1]);
    } else if (!strcmp(w[0], "log")) {
        log_state(s, n >= 2 ? w[1] : "");
    } else if (!strcmp(w[0], "hud")) {
        log_hud(s, n >= 2 ? w[1] : "-");
    } else if (!strcmp(w[0], "stop-if-failed")) {
        if (s->failed) {
            say(s, "stopping here: something it waited for did not come", NULL);
            s->done = 1;
        }
    } else if (!strcmp(w[0], "quit")) {
        s->done = 1;
        if (s->host.quit) s->host.quit(s->host.user, s->failed);
    } else {
        fail(s, "not understood:", w[0]);
    }
}
d2r_apple_script *d2r_apple_script_open(const char *path, d2r_apple_play *play,
                                        const d2r_apple_script_host *host) {
    FILE *f = path && play ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    d2r_apple_script *s = calloc(1, sizeof *s);
    char *text = malloc(SCRIPT_MAX + 1);
    size_t size = s && text ? fread(text, 1, SCRIPT_MAX, f) : 0;
    fclose(f);
    if (!s || !text) { free(s); free(text); return NULL; }
    text[size] = '\0';
    s->play = play;
    if (host) s->host = *host;
    s->text = text;
    s->size = size;
    return s;
}
int d2r_apple_script_tick(d2r_apple_script *s, uint64_t now) {
    if (!s) return 0;
    s->now = now;
    for (int i = 0; i < LATER_MAX; ++i) {
        later *l = &s->laters[i];
        if (l->kind == LATER_NONE || now < l->at) continue;
        if (l->kind == LATER_TOUCH_UP) finger(s, TAP_FINGER, -1, l->a, l->b, 1);
        else if (l->kind == LATER_CONTROL_UP) d2r_apple_play_control(s->play, (d2r_apple_hud_id)l->a, 0, now);
        else if (l->kind == LATER_KEY_UP && s->host.key) s->host.key(s->host.user, (unsigned)l->a, 0);
        else if (l->kind == LATER_PAD_UP) pad(s, l->a, 0);
        else if (l->kind == LATER_PRESS_UP || l->kind == LATER_PRESS_CHECK) {
            /* Not before the finger is known to be on its control: by the
             * host's touch events it gets there a pass or two after it left. */
            uint64_t since = (now & ~(uint64_t)0x3fffffff) | (uint64_t)l->b;
            if (since > now) since -= 0x40000000u;
            int landed = press_landed(s, l->a, since);
            if (!landed) { l->at = now + 15; continue; }
            if (l->kind == LATER_PRESS_UP || landed < 0)
                send_touch(s, PRESS_FINGER + l->a, -1, s->press_at[l->a][0], s->press_at[l->a][1]);
        }
        l->kind = LATER_NONE;
    }
    /* Without a controller of the host's the sticks are held here. */
    if (!s->host.sticks && (s->pad_fed || s->pad_sticks[0] != 0 || s->pad_sticks[1] != 0 ||
                            s->pad_sticks[2] != 0 || s->pad_sticks[3] != 0)) {
        float dt = s->pad_fed && now > s->pad_fed ? (float)(now - s->pad_fed) / 1000.0f : 0;
        d2r_apple_play_pad_sticks(s->play, s->pad_sticks[0], s->pad_sticks[1], s->pad_sticks[2],
                                  s->pad_sticks[3], dt > 0.1f ? 0.1f : dt);
        s->pad_fed = now;
    }
    if (s->point_role && point_step(s)) return 1; /* nothing else while the cursor is steered */
    if (s->going && go_step(s)) return 1;         /* or the hero walked */
    while (!s->done) {
        if (s->waiting) {
            if (satisfied(s)) s->waiting = 0;
            else if (now >= s->deadline) {
                char what[80];
                snprintf(what, sizeof what, "%s %s", s->want[1], s->want[2]);
                if (s->trying) say(s, "went on without", what);
                else {
                    fail(s, "gave up waiting for", what);
                    log_state(s, "TIMEOUT");
                }
                s->waiting = 0;
            } else break;
        }
        if (now < s->due) break;
        if (s->at >= s->size) { s->done = 1; break; }
        char *line = s->text + s->at, *end = memchr(line, '\n', s->size - s->at);
        s->at = end ? (size_t)(end - s->text) + 1 : s->size;
        if (end) *end = '\0';
        ++s->line;
        char *comment = strchr(line, '#');
        if (comment) *comment = '\0';
        run_line(s, line);
        if (s->point_role || s->going) break; /* the next line waits for the cursor or the hero */
    }
    return !s->done;
}
int d2r_apple_script_failed(const d2r_apple_script *s) { return s ? s->failed : 0; }
void d2r_apple_script_close(d2r_apple_script *s) {
    if (!s) return;
    free(s->text);
    free(s);
}
