/* apple_play.c -- see apple_play.h for what this layer is. */
#include "apple_play.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Times are in milliseconds, distances on screen in window points unless a
 * name says game pixels, distances in the world in the game's sub-tiles. */
enum {
    HOLD_MS = 120,      /* a press lasts three of the game's 40 ms frames */
    GAP_MS = 90,        /* between a release and a press on something else: the
                           game does not move a held click to a new target */
    SETTLE_MS = 90,     /* cursor at rest before a click the game aims itself */
    KEY_MS = 80,        /* a tapped key stays down this long */
    FKEY_MS = 30,       /* a skill key goes down this long before its click */
    LONG_MS = 450,
    TAP_WAIT_MS = 300,  /* longest a tap waits to learn what it landed on */
    LOOT_MS = 1500,     /* labels stay this long after loot was last near */
    PICK_MS = 1000,     /* and the pick-up key this long, with nothing left to do */
    ALT_MS = 400,       /* Alt held this long without labels: press it again */
    IDLE_MS = 600,      /* hero idle with Attack held: press again */
    BUSY_MS = 1200,     /* a press waits this long at most for the hero to be free */
    AIM_MS = 2500,      /* a cursor moved with the right stick aims this long */
    ESC_MS = 500,       /* and one at rest keeps still this long after Esc, for the menu that opens */
    ESC_OPEN_MS = 240,  /* that menu is in the look this soon after the key, or none came */
    ESC_LATE_MS = 400,  /* Esc goes down this long after it was asked for at the latest */
    PARK_X = 2, PARK_Y = 2, /* game pixels: here the cursor lies on no entry of the game's menu */
    SLOP = 12,          /* a finger may wander this far and still tap */
    EDGE_PT = 24,       /* a finger that comes down this near the top or bottom of the screen */
    EDGE_MS = 50,       /* is held back this long, */
    EDGE_RUN = 16,      /* and one that runs this far from the edge meanwhile was a swipe for the system; */
    EDGE_FAR = 60,      /* so was one that ran this far */
    EDGE_SOON_MS = 250, /* this soon after it had begun */
    FINGER = 26,        /* a tap this near something is meant for it */
    ENEMY_RANGE = 30, ITEM_RANGE = 16, NPC_RANGE = 18, OBJECT_RANGE = 12,
    LOOT_RANGE = 26, EXIT_RANGE = 14,
    CAME_STEPS = 4,     /* tiles from where the hero came into an area before its doorway is offered */
    BAR = 48            /* game pixels: the game's own bar under the playfield */
};
enum { ROLE_NONE, ROLE_ITEM, ROLE_STICK, ROLE_PICTURE, ROLE_SECOND, ROLE_DEAD, ROLE_HOT, ROLE_GAP, ROLE_EDGE };
enum { G_NONE, G_DIRECT, G_DOWN, G_DRAG, G_HOVER };
enum { OWNER_NONE, OWNER_STICK, OWNER_ATTACK, OWNER_CONTEXT, OWNER_CAST, OWNER_TOUCH,
       OWNER_CLICK, OWNER_PAD };
enum { BY_TOUCH = 1, BY_PAD = 2 };

/* What the mouse should be doing right now. */
typedef struct want {
    uint8_t left, right, shift, owner, has_point;
    int x, y;                 /* game pixels */
    uint32_t word0, word1;    /* target, as d2r_game_target_pack */
    uint32_t seq;             /* a different number means a different press */
    uint8_t acts;             /* a press that asks the hero to do something */
    unsigned settle;          /* cursor must have rested this long */
    uint64_t not_before;
} want;

/* Someone cancelled the controls under this layer (focus lost, the app went
 * to the background, the input queue overflowed): they hold nothing now, so
 * neither does it. Every entry point starts with this. */
static void follow_cancel(d2r_apple_play *p);

#define UI(index) D2R_GAME_UI_BIT(D2R_GAME_UI_##index)
static const uint64_t PANEL_BITS =
    UI(INVENTORY) | UI(CHARACTER) | UI(SKILL_TREE) | UI(SHOP) | UI(QUEST_LOG) | UI(WAYPOINT) |
    UI(STASH) | UI(HELP) |
    /* not measured, see game_control.h */
    UI(KEY_CONFIG) | UI(ANVIL) | UI(PARTY) | UI(TRADE) | UI(MESSAGES) | UI(CUBE) | UI(HIRELING);

typedef struct look { uint8_t shape, glyph, tone; const char *label; } look;
#define KEY D2R_APPLE_SHAPE_KEY
#define ROUND D2R_APPLE_SHAPE_ROUND
#define G(name) D2R_APPLE_GLYPH_##name
#define GOLD D2R_APPLE_TONE_GOLD
#define RUBY D2R_APPLE_TONE_RUBY
#define BLUE D2R_APPLE_TONE_SAPPHIRE
static const look k_look[D2R_APPLE_HUD_COUNT] = {
    [D2R_APPLE_HUD_STICK]   = {D2R_APPLE_SHAPE_RING, G(NONE), GOLD, ""},
    [D2R_APPLE_HUD_ATTACK]  = {ROUND, G(ATTACK), GOLD, "Attack"},
    [D2R_APPLE_HUD_CAST1]   = {ROUND, G(RUNE), BLUE, "F1"},
    [D2R_APPLE_HUD_CAST2]   = {ROUND, G(RUNE), BLUE, "F2"},
    [D2R_APPLE_HUD_CAST3]   = {ROUND, G(RUNE), BLUE, "F3"},
    [D2R_APPLE_HUD_CAST4]   = {ROUND, G(RUNE), BLUE, "F4"},
    [D2R_APPLE_HUD_CAST5]   = {KEY, G(RUNE), BLUE, "F5"},
    [D2R_APPLE_HUD_CAST6]   = {KEY, G(RUNE), BLUE, "F6"},
    [D2R_APPLE_HUD_CAST7]   = {KEY, G(RUNE), BLUE, "F7"},
    [D2R_APPLE_HUD_CAST8]   = {KEY, G(RUNE), BLUE, "F8"},
    [D2R_APPLE_HUD_PICKUP]  = {D2R_APPLE_SHAPE_WIDE, G(LOOT), GOLD, "Pick up"},
    [D2R_APPLE_HUD_POTION1] = {KEY, G(POTION), RUBY, "1"},
    [D2R_APPLE_HUD_POTION2] = {KEY, G(POTION), RUBY, "2"},
    [D2R_APPLE_HUD_POTION3] = {KEY, G(POTION), RUBY, "3"},
    [D2R_APPLE_HUD_POTION4] = {KEY, G(POTION), RUBY, "4"},
    [D2R_APPLE_HUD_MENU]    = {KEY, G(MENU), GOLD, "Menu"},
    [D2R_APPLE_HUD_ITEMS]   = {KEY, G(ITEMS), GOLD, "Items"},
    [D2R_APPLE_HUD_HERO]    = {KEY, G(HERO), GOLD, "Hero"},
    [D2R_APPLE_HUD_SKILLS]  = {KEY, G(SKILLS), GOLD, "Skills"},
    [D2R_APPLE_HUD_QUESTS]  = {KEY, G(QUESTS), GOLD, "Quests"},
    [D2R_APPLE_HUD_MAP]     = {KEY, G(MAP), GOLD, "Map"},
    [D2R_APPLE_HUD_MORE]    = {KEY, G(MORE), GOLD, "More"},
    [D2R_APPLE_HUD_KEYS]    = {KEY, G(KEYS), GOLD, "Keys"},
    [D2R_APPLE_HUD_SWAP]    = {KEY, G(SWAP), GOLD, "Swap"},
    [D2R_APPLE_HUD_RUN]     = {KEY, G(RUN), GOLD, "Run"},
    [D2R_APPLE_HUD_LOOT]    = {KEY, G(LOOT), GOLD, "Loot"},
    [D2R_APPLE_HUD_STAND]   = {KEY, G(STAND), GOLD, "Stand"},
    [D2R_APPLE_HUD_BIND]    = {KEY, G(CAST), BLUE, "Bind"},
    [D2R_APPLE_HUD_CLOSE]   = {KEY, G(CLOSE), GOLD, "Close"},
    [D2R_APPLE_HUD_ZOOM]    = {KEY, G(ZOOM), GOLD, "Zoom"},
    [D2R_APPLE_HUD_SHIFT]   = {KEY, G(STAND), GOLD, "Shift"},
    [D2R_APPLE_HUD_UP]      = {KEY, G(UP), GOLD, "Up"},
    [D2R_APPLE_HUD_DOWN]    = {KEY, G(DOWN), GOLD, "Down"},
    [D2R_APPLE_HUD_SELECT]  = {KEY, G(ENTER), GOLD, "Select"},
    [D2R_APPLE_HUD_BACK]    = {KEY, G(BACK), GOLD, "Back"},
    [D2R_APPLE_HUD_CASTS]   = {ROUND, G(NONE), BLUE, "5-8"},
};

/* The key a control taps, or -1 when it does something else. */
static int item_action(int id) {
    switch (id) {
    case D2R_APPLE_HUD_POTION1: return D2R_APPLE_POTION1;
    case D2R_APPLE_HUD_POTION2: return D2R_APPLE_POTION2;
    case D2R_APPLE_HUD_POTION3: return D2R_APPLE_POTION3;
    case D2R_APPLE_HUD_POTION4: return D2R_APPLE_POTION4;
    case D2R_APPLE_HUD_MENU: case D2R_APPLE_HUD_CLOSE: case D2R_APPLE_HUD_BACK:
        return D2R_APPLE_ESCAPE;
    case D2R_APPLE_HUD_ITEMS: return D2R_APPLE_INVENTORY;
    case D2R_APPLE_HUD_HERO: return D2R_APPLE_CHARACTER;
    case D2R_APPLE_HUD_SKILLS: return D2R_APPLE_SKILLTREE;
    case D2R_APPLE_HUD_QUESTS: return D2R_APPLE_QUESTS;
    case D2R_APPLE_HUD_MAP: return D2R_APPLE_MAP;
    case D2R_APPLE_HUD_SWAP: return D2R_APPLE_SWAP;
    case D2R_APPLE_HUD_RUN: return D2R_APPLE_RUN;
    case D2R_APPLE_HUD_UP: return D2R_APPLE_UP;
    case D2R_APPLE_HUD_DOWN: return D2R_APPLE_DOWN;
    case D2R_APPLE_HUD_SELECT: return D2R_APPLE_ENTER;
    default: return -1;
    }
}
static int is_cast(int id) { return id >= D2R_APPLE_HUD_CAST1 && id <= D2R_APPLE_HUD_CAST8; }
static const uint8_t k_potion_key[4] = {D2R_APPLE_POTION1, D2R_APPLE_POTION2, D2R_APPLE_POTION3,
                                        D2R_APPLE_POTION4};
static d2r_apple_action skill_action(int slot) {
    return (d2r_apple_action)(slot < 4 ? D2R_APPLE_SKILL1 + slot : D2R_APPLE_SKILL5 + slot - 4);
}

const char *d2r_apple_hud_name(int id) {
    static const char *const names[D2R_APPLE_HUD_COUNT] = {
        "none", "stick", "attack", "cast1", "cast2", "cast3", "cast4", "cast5", "cast6", "cast7",
        "cast8", "pickup", "potion1", "potion2", "potion3", "potion4", "menu", "items", "hero",
        "skills", "quests", "map", "more", "keys", "swap", "run", "loot", "stand", "bind", "close",
        "zoom", "shift", "up", "down", "select", "back", "casts"};
    return id >= 0 && id < D2R_APPLE_HUD_COUNT ? names[id] : "none";
}
const char *d2r_apple_pad_name(int button) {
    static const char *const names[D2R_APPLE_PAD_COUNT] = {
        "south", "east", "west", "north", "l1", "r1", "l2", "r2", "up", "down", "left", "right",
        "start", "back", "l3", "r3"};
    return button >= 0 && button < D2R_APPLE_PAD_COUNT ? names[button] : "none";
}
const char *d2r_apple_play_mode_name(int mode) {
    static const char *const names[D2R_APPLE_PLAY_MODE_COUNT] =
        {"front", "world", "panel", "menu", "picker", "text"};
    return mode >= 0 && mode < D2R_APPLE_PLAY_MODE_COUNT ? names[mode] : "?";
}

/* ---- small geometry -------------------------------------------------------- */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static d2r_apple_rect rect_of(int x, int y, int w, int h) { return (d2r_apple_rect){x, y, w, h}; }
static d2r_apple_rect square(int cx, int cy, int r) { return (d2r_apple_rect){cx - r, cy - r, 2 * r, 2 * r}; }
static int in_rect(d2r_apple_rect r, int x, int y, int slop) {
    return r.w > 0 && r.h > 0 && x >= r.x - slop && x < r.x + r.w + slop &&
           y >= r.y - slop && y < r.y + r.h + slop;
}
static int rects_meet(d2r_apple_rect a, d2r_apple_rect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
/* A square of half-side `r` on a circle around (cx, cy); degrees are counted
 * from the right, upwards. */
static d2r_apple_rect on_arc(int cx, int cy, int radius, int degrees, int r) {
    float a = (float)degrees * 0.01745329f;
    return square(cx + (int)lroundf(cosf(a) * (float)radius), cy - (int)lroundf(sinf(a) * (float)radius), r);
}
/* The part of the game image that is on screen, in game pixels. */
static d2r_apple_rect shown_part(const d2r_apple_play *p) {
    if (p->hud.crop.w > 0 && p->hud.crop.h > 0) return p->hud.crop;
    return rect_of(0, 0, p->frame_w, p->frame_h);
}
int d2r_apple_play_to_game(const d2r_apple_play *p, int wx, int wy, int *gx, int *gy) {
    d2r_apple_rect pic = p->hud.layout.game, src = shown_part(p);
    if (pic.w <= 0 || pic.h <= 0 || src.w <= 0 || src.h <= 0) return 0;
    long long dx = (long long)wx - pic.x, dy = (long long)wy - pic.y;
    int inside = dx >= 0 && dx < pic.w && dy >= 0 && dy < pic.h;
    if (dx < 0) dx = 0;
    if (dy < 0) dy = 0;
    if (dx > pic.w - 1) dx = pic.w - 1;
    if (dy > pic.h - 1) dy = pic.h - 1;
    if (gx) *gx = src.x + (int)(dx * src.w / pic.w);
    if (gy) *gy = src.y + (int)(dy * src.h / pic.h);
    return inside;
}
/* Where game pixel `k` of `n` lies along `size` window points: a point that
 * maps back to exactly that pixel whenever the picture is at least life size
 * (the first point of its span), else the middle of its share of a point. */
static int span_point(int k, int n, int size) {
    if (size >= n) return (int)(((long long)k * size + n - 1) / n);
    return (int)(((long long)(2 * k + 1) * size) / (2LL * n));
}
int d2r_apple_play_to_window(const d2r_apple_play *p, int gx, int gy, int *wx, int *wy) {
    d2r_apple_rect pic = p->hud.layout.game, src = shown_part(p);
    if (pic.w <= 0 || pic.h <= 0 || src.w <= 0 || src.h <= 0) return 0;
    if (gx < src.x || gy < src.y || gx >= src.x + src.w || gy >= src.y + src.h) return 0;
    if (wx) *wx = pic.x + span_point(gx - src.x, src.w, pic.w);
    if (wy) *wy = pic.y + span_point(gy - src.y, src.h, pic.h);
    return 1;
}
/* Game size the play rules work in: the snapshot's while a hero exists. */
static int field_w(const d2r_apple_play *p) { return p->snap.in_game && p->snap.screen_w ? p->snap.screen_w : p->frame_w; }
static int field_h(const d2r_apple_play *p) { return p->snap.in_game && p->snap.screen_h ? p->snap.screen_h : p->frame_h; }
/* The game's own buttons that come and go on the play screen: the two a
 * level brings, a new hero's Help, and Quest Log, which a new entry in the
 * log brings and which stays until the log has been opened. Measured at
 * 640 x 480 as offsets from the globes' middles (70 in from either side, 46
 * up from the bottom), in game pixels, the first three on a phone and the
 * fourth in the lab (2026-12-08, on entering the Den of Evil); a button is
 * 32 across. Other sizes take the same offsets. */
enum { GAME_BUTTONS = 4 };
static const struct game_button { uint8_t bit, mana; int8_t dx; int16_t dy; } k_game_buttons[GAME_BUTTONS] = {
    {D2R_GAME_UI_NEW_STATS, 0, -13, -76}, {D2R_GAME_UI_NEW_SKILL, 1, 15, -76},
    {D2R_GAME_UI_HELP_BUTTON, 1, 13, -131}, {D2R_GAME_UI_QUEST_BUTTON, 0, -13, -131}};
/* Keep an aim point on the playfield: a click on the game's bar is not a
 * click on the ground, and neither is one on a button of the game's (a
 * monster standing under Help would open the help screen instead of being
 * hit). Such a point steps off the button toward the middle; what is meant is
 * named to the game apart from where the click lands. */
static int game_button_at(const d2r_apple_play *p, int x, int y, int slack) {
    int fw = field_w(p), fh = field_h(p);
    for (int i = 0; p->snap.in_game && i < GAME_BUTTONS; ++i) {
        const struct game_button *b = &k_game_buttons[i];
        if (!(p->snap.ui & D2R_GAME_UI_BIT(b->bit))) continue;
        if (abs(x - ((b->mana ? fw - 70 : 70) + b->dx)) <= 16 + slack && abs(y - (fh - 46 + b->dy)) <= 16 + slack)
            return i;
    }
    return -1; /* none of them showing there */
}
static void into_field(const d2r_apple_play *p, int *x, int *y) {
    int fw = field_w(p), fh = field_h(p);
    *x = clampi(*x, 4, fw - 5);
    *y = clampi(*y, 4, fh - BAR - 8);
    int on = game_button_at(p, *x, *y, 4);
    if (on >= 0) { /* the two on one side are one above the other: sideways clears both */
        const struct game_button *b = &k_game_buttons[on];
        *x = b->mana ? fw - 70 + b->dx - 22 : 70 + b->dx + 22;
    }
}
static int on_field(const d2r_apple_play *p, int x, int y) {
    return x >= 0 && x < field_w(p) && y >= 0 && y < field_h(p) - BAR;
}

/* ---- reading the game ------------------------------------------------------ */

static int mode_of(const d2r_game_snapshot *s) {
    if (!s->in_game) return D2R_APPLE_PLAY_FRONT;
    if (s->ui & UI(ESC_MENU)) return D2R_APPLE_PLAY_MENU;
    if (s->ui & UI(CHAT)) return D2R_APPLE_PLAY_TEXT;
    if (s->ui & UI(SKILL_PICKER)) return D2R_APPLE_PLAY_PICKER;
    if ((s->ui & PANEL_BITS) || s->panel_side) return D2R_APPLE_PLAY_PANEL;
    if (s->ui & UI(NPC_MENU)) return D2R_APPLE_PLAY_MENU;
    return D2R_APPLE_PLAY_WORLD;
}
/* In the middle of a swing, a spell or a blow taken the game drops a new
 * click instead of keeping it for afterwards (measured with the pick-up key:
 * three of three presses made during a swing were lost, two of two made
 * standing were taken). Player modes: 4 hit, 7 to 16 attacks, casts, throws
 * and skills, 18 a sequence, 19 knocked back. */
static int hero_busy(const d2r_apple_play *p) {
    unsigned m = p->snap.hero.mode;
    return p->snap.in_game && (m == 4 || (m >= 7 && m <= 16) || m == 18 || m == 19);
}
static void stick_now(const d2r_apple_play *p, float *x, float *y) {
    if (p->stick_held) { *x = p->stick_x; *y = p->stick_y; }
    else { *x = p->pad_x; *y = p->pad_y; }
}
/* The enemy Attack and the cast keys go to: the nearest on the playfield,
 * leaning toward the one already fought (so two at the same distance do not
 * take turns) and, more strongly, toward where the stick points: with Attack
 * held the stick does not walk, it chooses. */
static const d2r_game_unit *likely_enemy(const d2r_apple_play *p) {
    const d2r_game_snapshot *s = &p->snap;
    const d2r_game_unit *best = NULL;
    int best_score = 0;
    float sx, sy;
    stick_now(p, &sx, &sy);
    for (unsigned i = 0; i < s->unit_count; ++i) {
        const d2r_game_unit *u = &s->units[i];
        if (u->role != D2R_GAME_ROLE_ENEMY || u->dist > ENEMY_RANGE) continue;
        int ax, ay;
        d2r_game_unit_aim(u, &ax, &ay);
        if (!on_field(p, ax, ay)) continue;
        int score = u->dist * 16;
        if (sx != 0 || sy != 0) {
            float dx = (float)(u->sx - s->hero.sx), dy = (float)(u->sy - s->hero.sy);
            float len = sqrtf(dx * dx + dy * dy);
            if (len > 1) score -= (int)((dx * sx + dy * sy) / len * 96.0f);
        }
        if (u->id == p->attack_id) score -= 64;
        if (!best || score < best_score) { best = u; best_score = score; }
    }
    return best;
}
static const d2r_game_unit *pick_enemy(d2r_apple_play *p) {
    const d2r_game_unit *best = likely_enemy(p);
    p->attack_id = best ? best->id : 0;
    return best;
}
/* What is at hand. The context (a controller's buttons, and where the game's
 * own cursor rests): loot first, then people, then things to operate, then
 * the way into a cave or down a stair. The pick-up key: the nearest piece of
 * loot whose label shows. The main button: whoever or whatever stands next
 * to the hero, while there is nobody to fight.
 *
 * The hero comes into an area standing in its doorway, so the way back is at
 * hand at once, and a press still held when he arrives, or the next one,
 * takes him back (in the lab, 2026-12-08: through the Den of Evil's doorway
 * five times in one run that meant to go in once and come out once, twice a
 * third of a second after going in). A doorway is therefore not offered until he
 * has taken a few steps from where he came in; a finger on it still is a
 * click on it. */
static void update_context(d2r_apple_play *p) {
    const d2r_game_snapshot *s = &p->snap;
    const d2r_game_unit *best = NULL, *loot = NULL, *act = NULL;
    int best_score = 0, act_score = 0, foes = 0;
    for (unsigned i = 0; s->in_game && i < s->unit_count; ++i) {
        const d2r_game_unit *u = &s->units[i];
        int score;
        if (u->role == D2R_GAME_ROLE_ENEMY) {
            int ax, ay;
            d2r_game_unit_aim(u, &ax, &ay);
            if (u->dist <= ENEMY_RANGE && on_field(p, ax, ay)) foes = 1; /* as pick_enemy sees it */
            continue;
        }
        if (u->role == D2R_GAME_ROLE_ITEM) {
            if (u->dist <= LOOT_RANGE && on_field(p, u->sx, u->sy) && (!loot || u->dist < loot->dist))
                loot = u;
            if (u->dist > ITEM_RANGE) continue;
            score = u->dist * 16 - 32;
        } else if (u->role == D2R_GAME_ROLE_NPC && u->dist <= NPC_RANGE) score = u->dist * 16;
        else if (u->role == D2R_GAME_ROLE_OBJECT && u->dist <= OBJECT_RANGE) score = u->dist * 16 + 16;
        else if (u->role == D2R_GAME_ROLE_EXIT && u->dist <= EXIT_RANGE && !p->just_came) score = u->dist * 16 + 48;
        else continue;
        if (!best || score < best_score) { best = u; best_score = score; }
        if (u->role != D2R_GAME_ROLE_ITEM && (!act || score < act_score)) { act = u; act_score = score; }
    }
    p->ctx_role = best ? best->role : 0;
    p->ctx_type = best ? best->type : 0;
    p->ctx_id = best ? best->id : 0;
    p->loot_type = loot ? loot->type : 0;
    p->loot_id = loot ? loot->id : 0;
    p->act_role = act ? act->role : 0;
    p->act_type = act ? act->type : 0;
    p->act_id = act ? act->id : 0;
    p->main_role = act && !foes ? act->role : 0;
}
/* A fingertip is not a cursor: the game picks what is under one exact pixel,
 * and a chest or a ring on the ground may be a few pixels wide. So a touch on
 * the picture that lands within a fingertip of something is given to it, the
 * nearest such thing winning: a figure counts from the box around its body,
 * anything else from a small box around its middle. Game pixels. */
static void snap_touch(d2r_apple_play *p, int gx, int gy) {
    const d2r_game_snapshot *s = &p->snap;
    const d2r_game_unit *best = NULL;
    int best_d = 0;
    /* How far a fingertip reaches, in game pixels at the scale shown. */
    d2r_apple_rect pic = p->hud.layout.game, src = shown_part(p);
    int reach = pic.w > 0 ? FINGER * src.w / pic.w : FINGER;
    if (reach < 16) reach = 16;
    p->pic_unit = 0;
    for (unsigned i = 0; s->in_game && i < s->unit_count; ++i) {
        const d2r_game_unit *u = &s->units[i];
        int left, right, top, bottom;
        if (u->role == D2R_GAME_ROLE_ENEMY || u->role == D2R_GAME_ROLE_NPC) {
            left = u->sx - 20; right = u->sx + 20; top = u->sy - 70; bottom = u->sy + 8;
        } else if (u->role == D2R_GAME_ROLE_ITEM || u->role == D2R_GAME_ROLE_OBJECT) {
            int ax, ay;
            d2r_game_unit_aim(u, &ax, &ay);
            left = ax - 12; right = ax + 12; top = ay - 12; bottom = ay + 12;
        } else continue;
        int dx = gx < left ? left - gx : gx > right ? gx - right : 0;
        int dy = gy < top ? top - gy : gy > bottom ? gy - bottom : 0;
        if (dx > reach || dy > reach) continue;
        int d = dx * dx + dy * dy;
        if (d > reach * reach) continue;
        /* Inside two boxes at once: the one whose middle is nearer. */
        d = d * 64 + (abs(gx - (left + right) / 2) + abs(gy - (top + bottom) / 2)) / 4;
        if (!best || d < best_d) { best = u; best_d = d; }
    }
    if (best) { p->pic_unit = 1; p->pic_type = best->type; p->pic_id = best->id; }
}

/* ---- the HUD --------------------------------------------------------------- */

static d2r_apple_hud_item *add(d2r_apple_hud *hud, int id, d2r_apple_rect r) {
    if (hud->count >= D2R_APPLE_HUD_MAX || r.w < 12 || r.h < 12) return NULL;
    d2r_apple_hud_item *item = &hud->items[hud->count++];
    item->id = (uint8_t)id;
    item->shape = k_look[id].shape;
    item->glyph = k_look[id].glyph;
    item->tone = k_look[id].tone;
    item->rect = r;
    snprintf(item->label, sizeof item->label, "%s", k_look[id].label);
    return item;
}
/* n equal keys side by side, centred in `area`, as high as it is. */
static void add_row(d2r_apple_hud *hud, const uint8_t *ids, int n, d2r_apple_rect area, int gap, int max_w) {
    int w = (area.w - (n - 1) * gap) / n;
    if (w > max_w) w = max_w;
    int x = area.x + (area.w - (n * w + (n - 1) * gap)) / 2;
    for (int i = 0; i < n; ++i) add(hud, ids[i], rect_of(x + i * (w + gap), area.y, w, area.h));
}
/* n keys in `cols` columns from the top of `area`. */
static void add_grid(d2r_apple_hud *hud, const uint8_t *ids, int n, d2r_apple_rect area, int cols,
                     int key_h, int gap) {
    int w = (area.w - (cols - 1) * gap) / cols;
    if (w > 84) w = 84;
    int x = area.x + (area.w - (cols * w + (cols - 1) * gap)) / 2;
    for (int i = 0; i < n; ++i)
        add(hud, ids[i], rect_of(x + (i % cols) * (w + gap), area.y + (i / cols) * (key_h + gap), w, key_h));
}
/* A round key whatever its usual shape. */
static d2r_apple_hud_item *add_round(d2r_apple_hud *hud, int id, d2r_apple_rect r) {
    d2r_apple_hud_item *item = add(hud, id, r);
    if (item) item->shape = D2R_APPLE_SHAPE_ROUND;
    return item;
}
/* One of the small round keys that show their picture alone. */
static void add_icon(d2r_apple_hud *hud, int id, d2r_apple_rect r) {
    d2r_apple_hud_item *item = add_round(hud, id, r);
    if (item) item->icon = 1;
}
/* The deck's cluster: Attack in the lower right corner of `area` with F1-F4
 * in an arc around it, where the right thumb sweeps. Sizes are for scale 1. */
static void add_cluster(d2r_apple_hud *hud, d2r_apple_rect area, float s) {
    static const int at[4][2] = {{-91, 16}, {-75, -53}, {-16, -91}, {49, -78}};
    int ax = area.x + area.w - (int)(82 * s), ay = area.y + area.h - (int)(78 * s);
    add(hud, D2R_APPLE_HUD_ATTACK, square(ax, ay, (int)(48 * s)));
    for (int i = 0; i < 4; ++i)
        add(hud, D2R_APPLE_HUD_CAST1 + i,
            square(ax + (int)((float)at[i][0] * s), ay + (int)((float)at[i][1] * s), (int)(28 * s)));
}
/* n keys one under the other at the right edge of `band`: down from its top,
 * or up from its bottom, where the thumb is. A band too narrow for captions
 * gets round keys that show their picture; the numbered ones keep their
 * number. */
static void add_stack(d2r_apple_hud *hud, const uint8_t *ids, int n, d2r_apple_rect band, int from_bottom,
                      int key_h) {
    int gap = 6, w = clampi(band.w - 8, 24, 84), slim = w < 60;
    int h = clampi((band.h - 12 - (n - 1) * gap) / n, 24, slim && key_h > w ? w : key_h);
    if (n > 1 && n * h + (n - 1) * gap > band.h - 12) gap = clampi((band.h - 12 - n * h) / (n - 1), 0, gap);
    int total = n * h + (n - 1) * gap, x = band.x + band.w - 4 - w;
    int y = from_bottom ? band.y + band.h - 6 - total : band.y + 6;
    for (int i = 0; i < n; ++i) {
        d2r_apple_rect r = rect_of(x, y + i * (h + gap), w, h);
        if (!slim) add(hud, ids[i], r);
        else if (is_cast(ids[i])) add(hud, ids[i], r);
        else add_icon(hud, ids[i], square(r.x + r.w / 2, r.y + r.h / 2, (w < h ? w : h) / 2));
    }
}

static const uint8_t k_strip[2][7] = {
    {D2R_APPLE_HUD_MENU, D2R_APPLE_HUD_ITEMS, D2R_APPLE_HUD_HERO, D2R_APPLE_HUD_SKILLS,
     D2R_APPLE_HUD_QUESTS, D2R_APPLE_HUD_MAP, D2R_APPLE_HUD_MORE},
    {D2R_APPLE_HUD_KEYS, D2R_APPLE_HUD_SWAP, D2R_APPLE_HUD_RUN, D2R_APPLE_HUD_LOOT,
     D2R_APPLE_HUD_STAND, D2R_APPLE_HUD_BIND, D2R_APPLE_HUD_MORE}};
static const uint8_t k_belt[4] = {D2R_APPLE_HUD_POTION1, D2R_APPLE_HUD_POTION2,
                                  D2R_APPLE_HUD_POTION3, D2R_APPLE_HUD_POTION4};
static const uint8_t k_casts[8] = {D2R_APPLE_HUD_CAST1, D2R_APPLE_HUD_CAST2, D2R_APPLE_HUD_CAST3,
                                   D2R_APPLE_HUD_CAST4, D2R_APPLE_HUD_CAST5, D2R_APPLE_HUD_CAST6,
                                   D2R_APPLE_HUD_CAST7, D2R_APPLE_HUD_CAST8};
/* Where the picture has the screen: the small keys that are always there,
 * and the rest, which More lays out beside them. */
static const uint8_t k_rail[4] = {D2R_APPLE_HUD_MENU, D2R_APPLE_HUD_ITEMS, D2R_APPLE_HUD_MAP,
                                  D2R_APPLE_HUD_MORE};
static const uint8_t k_more[9] = {D2R_APPLE_HUD_HERO, D2R_APPLE_HUD_SKILLS, D2R_APPLE_HUD_QUESTS,
                                  D2R_APPLE_HUD_SWAP, D2R_APPLE_HUD_RUN, D2R_APPLE_HUD_STAND,
                                  D2R_APPLE_HUD_LOOT, D2R_APPLE_HUD_KEYS, D2R_APPLE_HUD_BIND};
static int in_fly_out(int id) {
    for (unsigned i = 0; i < sizeof k_more; ++i)
        if (k_more[i] == id) return 1;
    return 0;
}

/* An upright window: everything in the deck under the picture. */
static void place_world_deck(d2r_apple_play *p, d2r_apple_hud *hud) {
    const uint8_t *strip = k_strip[p->page ? 1 : 0];
    d2r_apple_rect d = hud->layout.deck;
    int m = 6, right = d.x + d.w, bottom = d.y + d.h, y = d.y + m;
    int strip_h = d.h >= 330 ? 40 : 34, key = 36, belt = 4 * key + 3 * m;
    add_row(hud, strip, 7, rect_of(d.x + m, y, d.w - 2 * m, strip_h), 4, 76);
    y += strip_h + m;
    add(hud, D2R_APPLE_HUD_PICKUP, rect_of(d.x + m, y, clampi(d.w - 2 * m - belt - 10, 60, 220), key));
    add_row(hud, k_belt, 4, rect_of(right - m - belt, y, belt, key), m, key);
    y += key + m;
    /* The second row of skill keys comes only when the thumbs keep most of
     * their room. */
    int room = bottom - y, second = room - 40 >= 175, row_y = y, row_w = 4 * 44 + 3 * m;
    if (second) room -= 40;
    float s = fminf(fminf((float)room / 206.0f, (float)d.w / 376.0f), 1.2f);
    if (s < 0.55f) s = 0.55f;
    if (second) add_row(hud, k_casts + 4, 4, rect_of(right - m - row_w, row_y, row_w, 34), m, 44);
    add_cluster(hud, d, s);
    p->stick_r = p->stick_rest_r = (int)(75 * s);
    p->stick_globe = 0;
    p->stick_cx = d.x + (int)(95 * s);
    p->stick_cy = bottom - (int)(124 * s);
    int zone_top = bottom - (int)(206 * s), zone_right = right - (int)(201 * s) - 6;
    if (zone_top < y) zone_top = y;
    p->stick_zone = rect_of(d.x, zone_top, zone_right - d.x, bottom - zone_top);
}
/* The game's globes on the picture: some 80 of its pixels across, their
 * middles 70 in from its sides and 46 above its bottom. */
typedef struct globes { int r, y, life_x, mana_x; } globes;
static globes globes_of(const d2r_apple_play *p, d2r_apple_rect pic) {
    int fw = p->frame_w > 0 ? p->frame_w : 640, fh = p->frame_h > 0 ? p->frame_h : 480;
    globes g = {pic.h * 45 / fh, pic.y + pic.h - pic.h * 46 / fh, pic.x + pic.w * 70 / fw,
                pic.x + pic.w - pic.w * 70 / fw};
    return g;
}
/* The game's own buttons on the play screen are small and sit over the
 * globes, where the keys are, so the keys keep off them or they could not be
 * pressed. Returns how many are showing; `out` gets where, in window points,
 * with a little room around each. */
static int game_buttons(const d2r_apple_play *p, d2r_apple_rect pic, globes g, d2r_apple_rect out[GAME_BUTTONS]) {
    const struct game_button *at = k_game_buttons;
    int fw = p->frame_w > 0 ? p->frame_w : 640, fh = p->frame_h > 0 ? p->frame_h : 480, n = 0;
    if (!p->snap.in_game || p->hud.crop.w) return 0;
    for (int i = 0; i < GAME_BUTTONS; ++i) {
        if (!(p->snap.ui & D2R_GAME_UI_BIT(at[i].bit))) continue;
        int cx = (at[i].mana ? g.mana_x : g.life_x) + at[i].dx * pic.w / fw, cy = g.y + at[i].dy * pic.h / fh;
        int half = 16 * pic.w / fw + 5;
        out[n++] = square(cx, cy, half);
    }
    return n;
}
static int meets_any(d2r_apple_rect r, const d2r_apple_rect *shut, int shuts) {
    for (int i = 0; i < shuts; ++i)
        if (rects_meet(r, shut[i])) return 1;
    return 0;
}
static int within(d2r_apple_rect r, d2r_apple_rect in) {
    return r.x >= in.x && r.y >= in.y && r.x + r.w <= in.x + in.w && r.y + r.h <= in.y + in.h;
}
/* Where on a ring the four keys of the arc can be while buttons of the
 * game's show: every key clear of what is `shut` and inside `in`, no nearer
 * the next than keys can be, and all of them as near the places they `want`
 * as that allows. Degrees as on_arc counts them, first key first. Returns 0
 * when this ring has no such places. */
static int arc_clear(int cx, int cy, int ring, int rc, d2r_apple_rect in, const d2r_apple_rect *shut, int shuts,
                     const int want[4], int ang[4]) {
    enum { LOW = 20, HIGH = 200, N = HIGH - LOW + 1 };
    int cost[4][N], next[4][N];
    int apart = (int)ceilf(2.0f * asinf(fminf((float)(rc + 2) / (float)ring, 1.0f)) * 57.29578f);
    for (int k = 3; k >= 0; --k) {
        int best = -1, best_at = -1; /* the cheapest places for the keys after this one, so far */
        for (int i = 0; i < N; ++i) {
            int j = i - apart, d = LOW + i - want[k];
            if (k < 3 && j >= 0 && cost[k + 1][j] >= 0 && (best < 0 || cost[k + 1][j] < best)) {
                best = cost[k + 1][j];
                best_at = j;
            }
            d2r_apple_rect r = on_arc(cx, cy, ring, LOW + i, rc);
            cost[k][i] = next[k][i] = -1;
            if (!within(r, in) || meets_any(r, shut, shuts)) continue;
            if (k == 3) cost[k][i] = d * d;
            else if (best >= 0) { cost[k][i] = best + d * d; next[k][i] = best_at; }
        }
    }
    int at = -1;
    for (int i = 0; i < N; ++i)
        if (cost[0][i] >= 0 && (at < 0 || cost[0][i] < cost[0][at])) at = i;
    if (at < 0) return 0;
    for (int k = 0; k < 4; ++k) { ang[k] = LOW + at; at = next[k][at]; }
    return 1;
}
/* Any other window: the picture has the screen and the controls float on it.
 *
 * The right thumb gets the main button with the four cast keys in an arc
 * around it, and the pick-up key further out while there is something to
 * take. The button is the game's mana globe, with a rim around it; only where
 * the picture leaves a margin does it stand in the corner of that margin. The
 * belt goes up the band at the right edge from the arc, its first key lowest;
 * the small keys are at the top of that band. The left thumb gets the stick,
 * wherever it lands in the left part of the screen; at rest its ring lies
 * around the life globe if that is where the corner is. */
static void place_world_over(d2r_apple_play *p, d2r_apple_hud *hud) {
    const d2r_apple_layout *l = &hud->layout;
    d2r_apple_rect s = l->safe, pic = l->game, rb = l->right;
    int right = s.x + s.w, bottom = s.y + s.h, top = s.y + 6;
    float u = fminf(fmaxf((float)s.h / 480.0f, 0.80f), 1.15f);
    globes g = globes_of(p, pic);
    /* The band is clear of the picture, and wide enough for the cluster? */
    int margin = rb.x >= pic.x + pic.w && rb.w >= 108;
    int ra = (int)(46 * u), rc = (int)(25 * u), rt = (int)(17 * u), cx, cy, on_globe = 0;
    /* The arc: four keys that clear the main button and each other, 40
     * degrees apart from the left over the top to the upper right ... */
    int ring = ra + rc + 8, chord = (int)((float)(2 * rc + 4) / 0.684f) + 1, first = 168, step = 40;
    if (margin) {
        if (ring < chord) ring = chord;
        int reach = ring * 669 / 1000 + rc; /* its last key, at 48 degrees */
        cx = right - 10 - (reach > ra ? reach : ra);
        cy = bottom - 10 - ra;
    } else {
        /* The globe itself, where it is large enough to be a button and its
         * middle is in reach; else a button of its own in the corner. */
        on_globe = g.r >= 30 && in_rect(s, g.mana_x, g.y, 0);
        ra = on_globe ? (g.r < 80 ? g.r : 80) : (int)(46 * u);
        cx = on_globe ? g.mana_x : right - 6 - ra;
        cy = on_globe ? g.y : bottom - 6 - ra;
        ring = ra + rc + 8;
        if (ring < chord) ring = chord;
        if (cx + ring * 669 / 1000 + rc > right + 4) {
            /* ... or, with the button at the edge, a quarter circle 30
             * degrees apart, from just over the game's bar to straight up,
             * turned further left for as long as its last key passes the
             * edge. */
            step = 30;
            first = 170;
            ring = ra + rc + 8;
            chord = (int)((float)(2 * rc + 6) / 0.5176f) + 1;
            if (ring < chord) ring = chord;
            while (first < 200 &&
                   cx + (int)lroundf(cosf((float)(first - 90) * 0.01745329f) * (float)ring) + rc > right + 4)
                first += 2;
        }
    }
    int tight = step == 30;
    d2r_apple_hud_item *main_button = add(hud, D2R_APPLE_HUD_ATTACK, square(cx, cy, ra));
    if (main_button) main_button->hollow = (uint8_t)on_globe;
    /* The game's own buttons over the globes keep their place: the arc opens
     * around them. Its keys go no lower than the first of them was, which
     * keeps them off the game's bar; where they do not fit like that they
     * get smaller, down to what a finger still hits, and then the ring
     * wider. Only when nothing else is clear may the first key go lower. */
    d2r_apple_rect shut[GAME_BUTTONS], reach_all = rect_of(s.x - 4, s.y - 4, s.w + 8, s.h + 8);
    int shuts = game_buttons(p, pic, g, shut), ang[4], pick_at = tight ? first - 45 : 70;
    for (int i = 0; i < 4; ++i) ang[i] = first - i * step;
    if (shuts) {
        d2r_apple_rect was = on_arc(cx, cy, ring, first, rc), in = reach_all;
        int want[4], small = rc < 22 ? rc : 22, found = 0;
        memcpy(want, ang, sizeof want);
        /* (Beside the picture there is no bar under the keys to keep off.) */
        for (int pass = margin ? 1 : 0; pass < 2 && !found; ++pass) {
            if (!pass) in.h = was.y + was.h + 2 - in.y; else in.h = reach_all.h;
            for (int less = 0; !found && rc - less >= small; less += 2)
                if (arc_clear(cx, cy, ring, rc - less, in, shut, shuts, want, ang)) { rc -= less; found = 1; }
            for (int more = 4; !found && more <= 40; more += 4)
                if (arc_clear(cx, cy, ring + more, small, in, shut, shuts, want, ang)) {
                    ring += more; rc = small; found = 1;
                }
        }
    }
    /* The pick-up key, on a ring further out: where it would be, or as near
     * that as it covers none of those buttons. */
    int outer = ring + 2 * rc + 6;
    for (int turn = 0; shuts && turn <= 80; ++turn) {
        int at = pick_at + ((turn & 1) ? -2 : 2) * ((turn + 1) / 2);
        d2r_apple_rect r = on_arc(cx, cy, outer, at, rc);
        if (!within(r, reach_all) || meets_any(r, shut, shuts)) continue;
        pick_at = at;
        break;
    }
    d2r_apple_rect key[4], pick = on_arc(cx, cy, outer, pick_at, rc);
    for (int i = 0; i < 4; ++i) {
        key[i] = on_arc(cx, cy, ring, ang[i], rc);
        add_round(hud, D2R_APPLE_HUD_CAST1 + i + (p->cast_page ? 4 : 0), key[i]);
    }
    /* The pick-up key comes with the loot and outlasts it by a moment: taken
     * away with the last piece, it left the next tap of a thumb still going
     * to land on the ground behind it, and the hero walked off (seen on a
     * phone, 2026-12-08). Dim, it does nothing. */
    if (p->loot_id || (p->context.held && p->context.more) ||
        (p->loot_seen && p->now - p->loot_seen < PICK_MS))
        add_round(hud, D2R_APPLE_HUD_PICKUP, pick);
    int keys_bottom, block_left; /* of the small keys, for the fly-out beside them */

    if (margin) {
        /* In the margin: the belt in a row over the arc (and over where the
         * pick-up key comes), the F5-F8 key at its left end, the small keys
         * two abreast in the top corner. */
        int crown_top = cy - ring - rc, pick_top = pick.y;
        int pw = (int)(38 * u), ph = (int)(34 * u), strip = 4 * pw + 3 * 4;
        int py = (pick_top < crown_top ? pick_top : crown_top) - 8 - ph;
        add_row(hud, k_belt, 4, rect_of(right - 8 - strip, py, strip, ph), 4, pw);
        add_round(hud, D2R_APPLE_HUD_CASTS, square(right - 8 - strip - 6 - rt, py + ph / 2, rt));
        int ri = clampi((py - 8 - top - 6) / 4, 14, 23);
        for (int i = 0; i < 4; ++i)
            add_icon(hud, k_rail[i], square(right - 6 - ri - (1 - i % 2) * (2 * ri + 6),
                                            top + ri + (i / 2) * (2 * ri + 6), ri));
        keys_bottom = py - 6;
        block_left = right - 6 - 4 * ri - 6;
    } else {
        /* Up the band from whatever of the cluster reaches into it: the key
         * that turns the arc to F5-F8 (beside F1 instead where the arc is a
         * quarter circle), then the belt, its first key lowest and nearest
         * the thumb. The small keys from the top: one under the other where
         * all of that fits, else two abreast. */
        int mid = rb.x + rb.w / 2, bw = clampi(rb.w - 8, 24, 44), ri = clampi((rb.w - 8) / 2, 14, 22);
        d2r_apple_rect column = rect_of(mid - bw / 2, s.y, bw, s.h), reach[6 + GAME_BUTTONS] = {square(cx, cy, ra), pick};
        memcpy(reach + 2, key, sizeof key);
        memcpy(reach + 6, shut, (size_t)shuts * sizeof shut[0]); /* the game's buttons stay clear too */
        int low = bottom - 6;
        for (int i = 0; i < 6 + shuts; ++i)
            if (rects_meet(reach[i], column) && reach[i].y - 8 < low) low = reach[i].y - 8;
        if (tight) {
            add_round(hud, D2R_APPLE_HUD_CASTS, square(key[0].x - 8 - rt, key[0].y + rc, rt));
        } else {
            add_round(hud, D2R_APPLE_HUD_CASTS, square(mid, low - rt, rt));
            low -= 2 * rt + 8;
        }
        int abreast = low - top < 4 * (bw + 4) + 4 * (2 * ri + 6);
        int keys_top = top + (abreast ? 2 : 4) * (2 * ri + 6);
        while (4 * (bw + 4) > low - keys_top && bw > 28) bw -= 2;
        for (int i = 0; i < 4; ++i)
            add_icon(hud, k_belt[i], square(mid, low - bw / 2 - i * (bw + 4), bw / 2));
        for (int i = 0; i < 4; ++i)
            add_icon(hud, k_rail[i],
                     abreast ? square(right - 4 - ri - (1 - i % 2) * (2 * ri + 6), top + ri + (i / 2) * (2 * ri + 6), ri)
                             : square(mid, top + ri + i * (2 * ri + 6), ri));
        keys_bottom = low < top + 160 ? low : top + 160;
        block_left = abreast ? right - 4 - 4 * ri - 6 : mid - ri;
    }
    if (p->page) {
        /* More: the other keys, three by three beside the small ones. */
        int kw = 52, kh = clampi((keys_bottom - top - 8) / 3, 26, 44), w = 3 * kw + 8;
        int x = block_left - 8 - w;
        if (x < s.x + 4) x = s.x + 4;
        add_grid(hud, k_more, 9, rect_of(x, top, w, 3 * (kh + 4)), 3, kh, 4);
    }

    int r = clampi((int)(62 * u), 44, 72);
    p->stick_r = r;
    /* The left thumb's part of the screen, down to where the picture ends:
     * its bar may lie under the home indicator, and the thumb rests on it. */
    p->stick_zone = l->left;
    if (pic.y + pic.h > bottom) p->stick_zone.h = pic.y + pic.h - p->stick_zone.y;
    p->stick_globe = pic.x - s.x < 24 && g.r >= 30 && in_rect(s, g.life_x, g.y, 0);
    if (p->stick_globe) {
        p->stick_rest_r = g.r < 80 ? g.r : 80;
        p->stick_cx = g.life_x;
        p->stick_cy = g.y;
    } else {
        p->stick_rest_r = r;
        p->stick_cx = s.x + 16 + r;
        p->stick_cy = bottom - 12 - r;
        if (p->stick_cx < s.x + 2 + r) p->stick_cx = s.x + 2 + r;
        if (p->stick_cy > bottom - 2 - r) p->stick_cy = bottom - 2 - r;
    }
}
/* A short list of keys: across the top of a deck, or down the room beside
 * the picture, from its top or up from its bottom, where the thumb is. */
static void place_keys(d2r_apple_hud *hud, const uint8_t *ids, int n, int key_h, int max_w, int from_bottom);
/* A menu of the game's (its own, a townsman's): the lines are small and its
 * keys are the keyboard's. Where the globes are the buttons in play, Select
 * is on the mana globe, where the main button was, and Back on the life
 * globe; Up and Down go up the band from the bottom, or from over the globe
 * where the band lies on it. */
static void place_menu(d2r_apple_play *p, d2r_apple_hud *hud) {
    static const uint8_t menu[4] = {D2R_APPLE_HUD_UP, D2R_APPLE_HUD_DOWN, D2R_APPLE_HUD_SELECT, D2R_APPLE_HUD_BACK};
    const d2r_apple_layout *l = &hud->layout;
    d2r_apple_rect s = l->safe, band = l->right;
    globes g = globes_of(p, l->game);
    int on_globes = l->mode == D2R_APPLE_LAYOUT_OVER && !hud->crop.w && g.r >= 22 &&
                    in_rect(s, g.mana_x, g.y, 0) && in_rect(s, g.life_x, g.y, 0) &&
                    !(band.x >= l->game.x + l->game.w && band.w >= 108);
    if (!on_globes) { place_keys(hud, menu, 4, 60, 110, 1); return; }
    int r = g.r < 80 ? g.r : 80;
    d2r_apple_hud_item *select = add_round(hud, D2R_APPLE_HUD_SELECT, square(g.mana_x, g.y, r));
    d2r_apple_hud_item *back = add_round(hud, D2R_APPLE_HUD_BACK, square(g.life_x, g.y, r));
    if (select) select->hollow = 1;
    if (back) back->hollow = 1;
    if (rects_meet(band, square(g.mana_x, g.y, r))) band.h = g.y - r - 2 - band.y;
    add_stack(hud, menu, 2, band, 1, 60);
}
static void place_keys(d2r_apple_hud *hud, const uint8_t *ids, int n, int key_h, int max_w, int from_bottom) {
    const d2r_apple_layout *l = &hud->layout;
    if (l->mode == D2R_APPLE_LAYOUT_DECK) {
        d2r_apple_rect d = l->deck;
        int m = d.h >= key_h + 24 ? 12 : d.h >= key_h + 12 ? 6 : 2, h = clampi(d.h - 2 * m, 24, key_h);
        add_row(hud, ids, n, rect_of(d.x + 6, d.y + m, d.w - 12, h), n > 5 ? 4 : 8, max_w);
        return;
    }
    add_stack(hud, ids, n, l->right, from_bottom, key_h < 48 ? key_h : 48);
}
/* A panel is open. In a deck, and in a column wide enough for captions beside
 * the picture, all its keys go there. Otherwise Close is the mana globe and
 * Shift the life globe -- under the thumbs, where the game draws in front of
 * every panel and has nothing to press -- and the keys that open the other
 * panels go down the strip beside the picture or, where there is none, down
 * the edge of the half that still shows the world: off the panel. */
static void place_panel(d2r_apple_play *p, d2r_apple_hud *hud, int zoomable) {
    const d2r_apple_layout *l = &hud->layout;
    uint8_t ids[7] = {D2R_APPLE_HUD_CLOSE, D2R_APPLE_HUD_ITEMS, D2R_APPLE_HUD_HERO,
                      D2R_APPLE_HUD_SKILLS, D2R_APPLE_HUD_QUESTS, D2R_APPLE_HUD_SHIFT, 0};
    int n = 6;
    if (zoomable) ids[n++] = D2R_APPLE_HUD_ZOOM;
    d2r_apple_rect s = l->safe, pic = l->game, band = l->right;
    int beside = band.x >= pic.x + pic.w;
    if (l->mode != D2R_APPLE_LAYOUT_OVER || (beside && band.w >= 108)) {
        place_keys(hud, ids, n, 40, 76, 0);
        return;
    }
    globes g = globes_of(p, pic);
    int on_globes = !hud->crop.w && g.r >= 22 && in_rect(s, g.mana_x, g.y, 0) && in_rect(s, g.life_x, g.y, 0);
    int r = g.r < 80 ? g.r : 80, side = p->snap.in_game ? p->snap.panel_side : 0;
    if (!beside && side == D2R_GAME_SIDE_RIGHT) band.x = s.x; /* the world is on the left */
    if (!on_globes) {
        add_stack(hud, ids, n, band, 0, 40);
        return;
    }
    d2r_apple_hud_item *close = add_round(hud, D2R_APPLE_HUD_CLOSE, square(g.mana_x, g.y, r));
    d2r_apple_hud_item *shift = add_round(hud, D2R_APPLE_HUD_SHIFT, square(g.life_x, g.y, r));
    if (close) close->hollow = 1;
    if (shift) shift->hollow = 1;
    if (!beside && side == D2R_GAME_SIDE_BOTH) return; /* nowhere off the panels */
    int ri = clampi((band.w - 8) / 2, 14, 22), mid = band.x + band.w / 2;
    for (int i = 1; i < n; ++i) {
        if (ids[i] == D2R_APPLE_HUD_SHIFT) continue;
        int k = i - 1 - (i > 5);
        add_icon(hud, ids[i], square(mid, s.y + 6 + ri + k * (2 * ri + 6), ri));
    }
}
static void place_picker(d2r_apple_hud *hud) {
    const d2r_apple_layout *l = &hud->layout;
    static const uint8_t close[1] = {D2R_APPLE_HUD_CLOSE};
    if (l->mode == D2R_APPLE_LAYOUT_DECK) {
        d2r_apple_rect d = l->deck;
        int h = clampi((d.h - 60) / 2, 24, 44), y = d.y + 8;
        add_row(hud, k_casts, 4, rect_of(d.x + 6, y, d.w - 12, h), 6, 84);
        add_row(hud, k_casts + 4, 4, rect_of(d.x + 6, y + h + 6, d.w - 12, h), 6, 84);
        add_row(hud, close, 1, rect_of(d.x + 6, y + 2 * (h + 6), d.w - 12, clampi(d.h - 2 * (h + 6) - 14, 24, 40)), 0, 120);
    } else if (l->right.w >= 108) {
        d2r_apple_rect b = l->right;
        int kw = clampi((b.w - 12) / 2, 24, 84), kh = clampi((b.h - 12 - 40 - 6 - 3 * 4) / 4, 24, 52);
        int w = 2 * kw + 4, x = b.x + b.w - 4 - w;
        add(hud, D2R_APPLE_HUD_CLOSE, rect_of(x, b.y + 6, w, 40));
        add_grid(hud, k_casts, 8, rect_of(x, b.y + 52, w, 4 * (kh + 4)), 2, kh, 4);
    } else {
        uint8_t ids[9] = {D2R_APPLE_HUD_CLOSE};
        memcpy(ids + 1, k_casts, sizeof k_casts);
        add_stack(hud, ids, 9, l->right, 0, 44);
    }
    /* Here the F keys bind; they are plain keys, not the round cast buttons. */
    for (int i = 0; i < hud->count; ++i)
        if (is_cast(hud->items[i].id)) hud->items[i].shape = D2R_APPLE_SHAPE_KEY;
}
/* Would showing `crop` instead of the whole image make things at least a
 * quarter larger? */
static int zoom_gains(const d2r_apple_layout_input *whole_in, const d2r_apple_layout *whole,
                      d2r_apple_rect crop, d2r_apple_layout *zoomed) {
    d2r_apple_layout_input in = *whole_in;
    in.game_w = crop.w; in.game_h = crop.h; in.deck_min = 52;
    if (!d2r_apple_layout_compute(&in, zoomed)) return 0;
    return (long long)zoomed->game.w * whole_in->game_w * 100 >=
           (long long)whole->game.w * crop.w * 125;
}
static int picture_touched(const d2r_apple_play *p) {
    for (int i = 0; i < D2R_APPLE_PLAY_TOUCHES; ++i)
        if (p->touches[i].active && (p->touches[i].role == ROLE_PICTURE || p->touches[i].role == ROLE_SECOND))
            return 1;
    return 0;
}
/* What a controller's player is shown. With Back held, a sheet of what Back
 * reaches, laid out as the controller is: the four face buttons as their
 * diamond at the right, the shoulder buttons in the upper corners with the
 * triggers above the bumpers. Where a key lies says which button it is,
 * whatever is printed on the controller in hand (A is at the bottom of one
 * maker's diamond and at the right of another's). Only what does something on
 * this screen is there. Without Back, the bottom of the diamond says what its
 * button would do now, when that is not to fight: the game lights up the one
 * it is for, under the cursor that rests on it (rest_unit). */
static int enemy_close(const d2r_apple_play *p, int range);
static void place_pad(const d2r_apple_play *p, d2r_apple_hud *hud) {
    enum { M = 8, KEY_W = 64, KEY_H = 40, GAP = 6, R = 28, STEP = 56, CAPTION = 22 };
    d2r_apple_rect s = hud->layout.safe;
    int world = p->mode == D2R_APPLE_PLAY_WORLD, panels = world || p->mode == D2R_APPLE_PLAY_PANEL;
    int left = s.x + M, right = s.x + s.w - M - KEY_W, top = s.y + M;
    int cx = s.x + s.w - M - R - STEP, cy = s.y + s.h / 2;
    int high = top + 2 * KEY_H + GAP + M + R + STEP, low = s.y + s.h - M - R - STEP;
    /* Above a button of the game's and what the game writes over it. */
    d2r_apple_rect shut[GAME_BUTTONS];
    int shuts = game_buttons(p, hud->layout.game, globes_of(p, hud->layout.game), shut);
    for (int i = 0; i < shuts; ++i) {
        d2r_apple_rect over = rect_of(shut[i].x, shut[i].y - CAPTION, shut[i].w, shut[i].h + CAPTION);
        if (rects_meet(square(cx, cy + STEP, R), over) || rects_meet(square(cx + STEP, cy, R), over) ||
            rects_meet(square(cx - STEP, cy, R), over))
            cy = over.y - 2 - R - STEP;
    }
    if (cy < high) cy = high; /* clear of the shoulder keys */
    if (cy > low) cy = low;   /* and on the screen first of all */
    d2r_apple_hud_item *item;
    if (!p->pad_more) {
        int role = world && !enemy_close(p, 10) ? p->ctx_role : 0;
        if (!role || !(item = add_round(hud, D2R_APPLE_HUD_ATTACK, square(cx, cy + STEP, R)))) return;
        item->glyph = D2R_APPLE_GLYPH_HAND;
        item->faint = 1;
        snprintf(item->label, sizeof item->label, "%s",
                 role == D2R_GAME_ROLE_ITEM ? "Pick up" : role == D2R_GAME_ROLE_NPC ? "Talk" :
                 role == D2R_GAME_ROLE_EXIT ? "Enter" : "Use");
        return;
    }
    if ((item = add(hud, D2R_APPLE_HUD_KEYS, rect_of(left, top, KEY_W, KEY_H))) != NULL) {
        snprintf(item->label, sizeof item->label, "L2 Keys");
        item->lit = p->keyboard != 0;
    }
    if (world && (item = add(hud, D2R_APPLE_HUD_BIND, rect_of(right, top, KEY_W, KEY_H))) != NULL)
        snprintf(item->label, sizeof item->label, "R2 Bind");
    if (!panels) return;
    if ((item = add(hud, D2R_APPLE_HUD_SWAP, rect_of(left, top + KEY_H + GAP, KEY_W, KEY_H))) != NULL)
        snprintf(item->label, sizeof item->label, "L1 Swap");
    if ((item = add(hud, D2R_APPLE_HUD_RUN, rect_of(right, top + KEY_H + GAP, KEY_W, KEY_H))) != NULL)
        snprintf(item->label, sizeof item->label, "R1 Run");
    add_round(hud, D2R_APPLE_HUD_HERO, square(cx, cy - STEP, R));
    add_round(hud, D2R_APPLE_HUD_SKILLS, square(cx - STEP, cy, R));
    add_round(hud, D2R_APPLE_HUD_QUESTS, square(cx + STEP, cy, R));
    add_round(hud, D2R_APPLE_HUD_ITEMS, square(cx, cy + STEP, R));
}
static void build(d2r_apple_play *p, d2r_apple_hud *hud) {
    memset(hud, 0, sizeof *hud);
    hud->shown = p->touch_ui && p->attached;
    hud->mode = p->mode;
    hud->keyboard = p->keyboard != 0;
    int fw = p->frame_w > 0 ? p->frame_w : 800, fh = p->frame_h > 0 ? p->frame_h : 600;
    d2r_apple_layout_input in = {p->win_w, p->win_h, p->safe, fw, fh, hud->shown, 0};
    d2r_apple_layout whole, zoomed;
    if (!d2r_apple_layout_compute(&in, &whole)) return;
    hud->layout = whole;
    p->stick_zone = rect_of(0, 0, 0, 0);
    p->stick_r = p->stick_rest_r = p->stick_globe = 0;
    if (!hud->shown) return;
    /* The whole picture, as the game shows it with a panel open: what goes
     * on beside the panel stays in sight. Where filling the picture with the
     * open half makes it larger, the Zoom key offers that. */
    int side = p->snap.in_game ? p->snap.panel_side : 0, zoomable = 0;
    d2r_apple_rect half = rect_of(0, 0, fw / 2, fh), crop = rect_of(0, 0, 0, 0);
    if (p->mode == D2R_APPLE_PLAY_PANEL && side && fw >= 2 && zoom_gains(&in, &whole, half, &zoomed)) {
        zoomable = 1;
        int both = side == D2R_GAME_SIDE_BOTH;
        int which = !p->zoom ? 0 : !both ? (side == D2R_GAME_SIDE_LEFT ? 1 : 2) :
                    p->zoom == 2 ? 1 : p->zoom == 3 ? 2 : 0;
        /* Something in hand may have to cross to the other half. */
        if (p->snap.cursor_item && both) which = 0;
        if (which) crop = rect_of(which == 2 ? fw - fw / 2 : 0, 0, fw / 2, fh);
    }
    /* The picture never jumps under a finger that is on it. */
    if (picture_touched(p) && p->hud.shown && p->hud.mode == p->mode) {
        crop = p->hud.crop;
        if (crop.w > fw || crop.h > fh) crop = rect_of(0, 0, 0, 0);
    }
    if (crop.w > 0 && zoom_gains(&in, &whole, crop, &zoomed)) {
        hud->layout = zoomed;
        hud->crop = crop;
    }
    int over = hud->layout.mode == D2R_APPLE_LAYOUT_OVER;
    static const uint8_t text[3] = {D2R_APPLE_HUD_BACK, D2R_APPLE_HUD_SELECT, D2R_APPLE_HUD_KEYS};
    switch (p->mode) {
    case D2R_APPLE_PLAY_WORLD:
        if (over) place_world_over(p, hud); else place_world_deck(p, hud);
        break;
    case D2R_APPLE_PLAY_PANEL: place_panel(p, hud, zoomable); break;
    case D2R_APPLE_PLAY_MENU: place_menu(p, hud); break;
    case D2R_APPLE_PLAY_PICKER: place_picker(hud); break;
    default: place_keys(hud, text, 3, 48, 120, 1); break;
    }
    if (over) {
        /* A window too small for all of this still shows every key where it
         * can be touched. */
        d2r_apple_rect s = hud->layout.safe;
        for (int i = 0; i < hud->count; ++i) {
            d2r_apple_rect *at = &hud->items[i].rect;
            if (hud->items[i].hollow) continue;
            if (at->x + at->w > s.x + s.w + 4) at->x = s.x + s.w + 4 - at->w;
            if (at->y + at->h > s.y + s.h + 4) at->y = s.y + s.h + 4 - at->h;
            if (at->x < s.x - 4) at->x = s.x - 4;
            if (at->y < s.y - 4) at->y = s.y - 4;
        }
    }
    if (p->stick_r > 0) {
        /* The ring stays where it rests -- around the game's life globe,
         * where that is its place -- wherever in its part of the screen the
         * thumb comes down: a ring that jumps to the thumb reads as the
         * control moving away. Only the knob moves, by as much as the stick
         * is pushed. Over the picture nothing shows before the thumb has
         * moved, for until then it may be a tap on what is there. */
        int engaged = p->stick_held && (!over || p->stick_moved);
        int r = p->stick_rest_r, travel = r * 55 / 100, cx = p->stick_cx, cy = p->stick_cy;
        float sx, sy;
        stick_now(p, &sx, &sy);
        int idle = !engaged && sx == 0 && sy == 0, globe = over && p->stick_globe;
        d2r_apple_hud_item *ring = add(hud, D2R_APPLE_HUD_STICK, square(cx, cy, r));
        if (ring && over) {
            ring->faint = (uint8_t)(idle || globe);
            ring->hollow = (uint8_t)globe;
            ring->lit = (uint8_t)(globe && !idle);
        }
        hud->knob_x = cx + (int)(sx * (float)travel);
        hud->knob_y = cy + (int)(sy * (float)travel);
        /* At rest around the life globe, the globe is its knob; pushed, a
         * small one that leaves the globe to be read. */
        hud->knob_r = globe ? (idle ? 0 : r * 30 / 100) : r * 42 / 100;
    }
    for (int i = 0; i < hud->count; ++i) {
        d2r_apple_hud_item *item = &hud->items[i];
        for (int t = 0; t < D2R_APPLE_PLAY_TOUCHES; ++t)
            if (p->touches[t].active && p->touches[t].role == ROLE_ITEM && p->touches[t].item == item->id)
                item->pressed = 1;
        /* What lies on the picture lets it show through; the fly-out is
         * there for a moment and has to be read. */
        if (over && item->id != D2R_APPLE_HUD_STICK &&
            !(p->mode == D2R_APPLE_PLAY_WORLD && in_fly_out(item->id)))
            item->faint = (uint8_t)rects_meet(item->rect, hud->layout.game);
        switch (item->id) {
        case D2R_APPLE_HUD_ATTACK: {
            /* It says what a press would do; a press keeps what it took. */
            int role = (p->attack.held & BY_TOUCH) ? 0 : p->main_took ? p->main_took : p->main_role;
            item->lit = p->attack.held != 0 || p->main_took != 0;
            if (role) {
                item->glyph = D2R_APPLE_GLYPH_HAND;
                snprintf(item->label, sizeof item->label, "%s",
                         role == D2R_GAME_ROLE_NPC ? "Talk" : role == D2R_GAME_ROLE_EXIT ? "Enter" : "Use");
            }
            break;
        }
        case D2R_APPLE_HUD_PICKUP:
            item->dim = !p->loot_id;
            item->lit = over && !item->dim; /* it came because there is something to take */
            break;
        case D2R_APPLE_HUD_CASTS:
            item->lit = p->cast_page != 0;
            snprintf(item->label, sizeof item->label, "%s", p->cast_page ? "1-4" : "5-8");
            break;
        case D2R_APPLE_HUD_POTION1: case D2R_APPLE_HUD_POTION2:
        case D2R_APPLE_HUD_POTION3: case D2R_APPLE_HUD_POTION4:
            if (p->snap.in_game && p->snap.belt_known) {
                /* What it would drink. */
                unsigned kind = p->snap.belt[item->id - D2R_APPLE_HUD_POTION1];
                item->tone = kind == D2R_GAME_BELT_LIFE ? D2R_APPLE_TONE_RUBY :
                             kind == D2R_GAME_BELT_MANA ? D2R_APPLE_TONE_SAPPHIRE : D2R_APPLE_TONE_GOLD;
                item->dim = kind == D2R_GAME_BELT_EMPTY;
            }
            break;
        case D2R_APPLE_HUD_LOOT: item->lit = p->latch_loot != 0; break;
        case D2R_APPLE_HUD_STAND: case D2R_APPLE_HUD_SHIFT: item->lit = p->latch_shift != 0; break;
        case D2R_APPLE_HUD_KEYS: item->lit = p->keyboard != 0; break;
        case D2R_APPLE_HUD_MORE:
            /* Folded away, it still shows that one of its latches is on. */
            item->lit = p->page != 0 || (over && (p->latch_loot || p->latch_shift));
            break;
        case D2R_APPLE_HUD_ZOOM: item->lit = hud->crop.w > 0; break;
        case D2R_APPLE_HUD_SELECT:
            if (p->mode != D2R_APPLE_PLAY_MENU) snprintf(item->label, sizeof item->label, "Enter");
            break;
        default:
            if (is_cast(item->id) && p->mode == D2R_APPLE_PLAY_WORLD)
                item->lit = p->cast_slot == item->id - D2R_APPLE_HUD_CAST1 && p->cast.held;
            break;
        }
    }
    if (p->by_pad) {
        /* A controller plays: the keys for thumbs step aside and leave the
         * picture clear (where they are stays as it was, for the finger that
         * brings them back). */
        memset(hud->items, 0, sizeof hud->items);
        hud->count = 0;
        hud->knob_x = hud->knob_y = hud->knob_r = 0;
        place_pad(p, hud);
    }
}
static void refresh(d2r_apple_play *p) {
    d2r_apple_hud next;
    build(p, &next);
    next.serial = p->hud.serial;
    if (memcmp(&next, &p->hud, sizeof next)) {
        next.serial++;
        p->hud = next;
    }
}
const d2r_apple_hud *d2r_apple_play_hud(const d2r_apple_play *p) { return &p->hud; }
static const d2r_apple_hud_item *find_item(const d2r_apple_play *p, int id) {
    for (int i = 0; i < p->hud.count; ++i)
        if (p->hud.items[i].id == id) return &p->hud.items[i];
    return NULL;
}
static int hit_item(const d2r_apple_play *p, int x, int y) {
    for (int i = p->hud.count - 1; i >= 0; --i) {
        const d2r_apple_hud_item *item = &p->hud.items[i];
        if (item->id == D2R_APPLE_HUD_STICK) continue;
        if (item->shape == D2R_APPLE_SHAPE_ROUND) {
            int r = item->rect.w / 2 + 5, dx = x - (item->rect.x + item->rect.w / 2),
                dy = y - (item->rect.y + item->rect.h / 2);
            if (dx * dx + dy * dy <= r * r) return item->id;
        } else if (in_rect(item->rect, x, y, 2)) return item->id;
    }
    return 0;
}
/* The round keys that float on the picture in play are one cluster to a
 * thumb. A touch that comes down between them, or just off the rim of one,
 * was meant for a key or for nothing (the base of a thumb brushing the glass
 * on its way to one); it was not a click on the ground behind them. On a
 * phone, five touches in half a minute fell into the hole between two cast
 * keys and the main button, and each sent the hero walking off in the middle
 * of a fight (2026-12-08). So such a touch does nothing. The game's own bar
 * and its buttons over the globes keep what lands on them. Window points. */
static int beside_a_key(const d2r_apple_play *p, int x, int y) {
    enum { RIM = 16 };
    if (p->mode != D2R_APPLE_PLAY_WORLD) return 0;
    int near = 0;
    for (int i = 0; i < p->hud.count && !near; ++i) {
        const d2r_apple_hud_item *item = &p->hud.items[i];
        if (item->id == D2R_APPLE_HUD_STICK || item->shape != D2R_APPLE_SHAPE_ROUND) continue;
        int r = item->rect.w / 2 + RIM, dx = x - (item->rect.x + item->rect.w / 2),
            dy = y - (item->rect.y + item->rect.h / 2);
        near = dx * dx + dy * dy <= r * r;
    }
    if (!near) return 0;
    int gx = 0, gy = 0;
    if (!d2r_apple_play_to_game(p, x, y, &gx, &gy)) return 1; /* beside the picture: nothing there anyway */
    return gy < field_h(p) - BAR && game_button_at(p, gx, gy, 2) < 0;
}

/* ---- output: keys ---------------------------------------------------------- */

static void send(d2r_apple_play *p, d2r_apple_action action, int down) {
    d2r_apple_controls_action(p->controls, action, D2R_APPLE_SOURCE_PLAY, down);
}
static void set_alt(d2r_apple_play *p, int down) {
    if (p->alt_down == down) return;
    p->alt_down = down;
    p->alt_at = p->now;
    p->alt_snaps = p->snaps;
    send(p, D2R_APPLE_ALT, down);
}
/* Windows turns a key pressed under Alt into a system key, which the game
 * does not take for its hotkeys; so the labels' Alt steps aside for it. */
static void key_send(d2r_apple_play *p, int action) {
    set_alt(p, 0);
    send(p, (d2r_apple_action)action, 1);
    p->key_at[action] = p->now ? p->now : 1;
    if (action == D2R_APPLE_ESCAPE) p->esc_at = p->key_at[action];
}
static void key_down(d2r_apple_play *p, int action) {
    if (action < 0 || action >= D2R_APPLE_ACTION_COUNT) return;
    p->key_held[action] = 1;
    /* Esc in the world opens the game's menu, which wants the cursor out of
     * its way first: the key goes down from the tick (see parked). */
    if (action == D2R_APPLE_ESCAPE && p->mode == D2R_APPLE_PLAY_WORLD && !p->key_at[action]) {
        if (!p->esc_asked) p->esc_asked = p->now ? p->now : 1;
        return;
    }
    key_send(p, action);
}
static void key_up(d2r_apple_play *p, int action) {
    if (action >= 0 && action < D2R_APPLE_ACTION_COUNT) p->key_held[action] = 0;
}
static int keys_busy(const d2r_apple_play *p) {
    if (p->cast_key_at || p->esc_asked) return 1;
    for (int i = 0; i < D2R_APPLE_ACTION_COUNT; ++i)
        if (p->key_at[i]) return 1;
    return 0;
}
static void set_keyboard(d2r_apple_play *p, int visible, int by_itself) {
    /* The sink may report back through d2r_apple_play_keyboard; what this
     * call meant is recorded after it. */
    d2r_apple_controls_keyboard(p->controls, visible);
    p->keyboard = visible;
    p->keyboard_auto = visible && by_itself;
}
void d2r_apple_play_keyboard(d2r_apple_play *p, int visible) {
    p->keyboard = visible != 0;
    p->keyboard_auto = 0;
    refresh(p);
}

/* ---- output: the mouse ----------------------------------------------------- */

static void click(d2r_apple_play *p, int gx, int gy, int right) {
    if (p->click_count >= D2R_APPLE_PLAY_CLICKS) return;
    d2r_apple_play_click *c = &p->clicks[p->click_count++];
    c->x = (int16_t)gx; c->y = (int16_t)gy;
    c->right = (uint8_t)(right != 0);
    c->seq = ++p->click_seq;
}
static void out_synced(d2r_apple_play *p) {
    p->out.x = p->controls->x; p->out.y = p->controls->y;
    p->out.placed = 1;
    p->out.moved_at = p->now;
    p->out.moved_snaps = p->snaps;
}
static void out_move(d2r_apple_play *p, int x, int y) {
    if (p->out.placed && p->out.x == x && p->out.y == y) return;
    d2r_apple_controls_pointer(p->controls, x, y);
    out_synced(p);
    p->out.x = x; p->out.y = y;
}
/* Does the newest look show the game with the cursor where it is now? A look
 * is taken after a frame is drawn, so one in which the game's own cursor
 * agrees was drawn with it there. Where the game keeps the cursor somewhere
 * else (it clamps it), three looks after the move are taken as enough. */
static int look_is_fresh(const d2r_apple_play *p) {
    uint32_t looks = p->snaps - p->out.moved_snaps;
    if (!p->out.placed || !looks) return 0;
    if (p->snap.mouse_x == p->out.x && p->snap.mouse_y == p->out.y) return 1;
    return looks >= 3;
}
static void target_words(d2r_game_target_mode mode, unsigned type, uint32_t id, want *w) {
    d2r_game_target_pack(mode, type, id, &w->word0, &w->word1);
}
static void aim_from_hero(const d2r_apple_play *p, float dx, float dy, want *w) {
    int reach = field_h(p) / 5;
    w->x = p->snap.hero.sx + (int)(dx * (float)reach);
    w->y = p->snap.hero.sy + (int)(dy * (float)reach);
    into_field(p, &w->x, &w->y);
    w->has_point = 1;
}
static void aim_at_unit(const d2r_apple_play *p, const d2r_game_unit *u, want *w) {
    d2r_game_unit_aim(u, &w->x, &w->y);
    into_field(p, &w->x, &w->y);
    w->has_point = 1;
    target_words(D2R_GAME_TARGET_UNIT, u->type, u->id, w);
}
/* Whom the cursor rests on with nothing in hand: whoever the next press of
 * the main button would be for. The game lights up and names what is under
 * its cursor, a monster with its life, so this is how a player sees the
 * target before the press. With a finger that is the enemy Attack would
 * take, or else what is at hand; a controller's South takes what is at hand
 * unless something is close enough to bite. */
static const d2r_game_unit *rest_unit(const d2r_apple_play *p) {
    const d2r_game_unit *near = p->ctx_role ? d2r_game_find(&p->snap, p->ctx_type, p->ctx_id) : NULL;
    const d2r_game_unit *foe = likely_enemy(p);
    if (!foe) return near;
    if (p->by_pad && near && !enemy_close(p, 10)) return near;
    return foe;
}
static int touch_want(const d2r_apple_play *p, want *w) {
    if (p->gesture != G_DIRECT && !p->pic_owed) return 0;
    w->owner = OWNER_TOUCH;
    w->has_point = 1; w->x = p->pic_x; w->y = p->pic_y;
    w->seq = p->pic_seq;
    if (p->pic_right) w->right = 1; else w->left = 1;
    if (p->pic_unit) target_words(D2R_GAME_TARGET_UNIT, p->pic_type, p->pic_id, w);
    else if (p->mode == D2R_APPLE_PLAY_WORLD) w->not_before = p->pic_at + SETTLE_MS;
    /* On something in the world or on the ground, not on the game's own bar and buttons. */
    w->acts = (uint8_t)(p->mode == D2R_APPLE_PLAY_WORLD &&
                        (p->pic_unit || (on_field(p, w->x, w->y) && game_button_at(p, w->x, w->y, 0) < 0)));
    return 1;
}
static int assists_on(const d2r_apple_play *p) { return p->touch_ui || p->by_pad; }
static void world_want(d2r_apple_play *p, want *w) {
    float sx, sy;
    stick_now(p, &sx, &sy);
    float fx = p->face_x, fy = p->face_y;
    if (sx != 0 || sy != 0) {
        float len = sqrtf(sx * sx + sy * sy);
        fx = sx / len; fy = sy / len;
    }
    if (p->cast.held || p->cast.owed) {
        w->owner = OWNER_CAST;
        w->seq = p->cast_seq;
        if (!p->cast_ready) return; /* its skill key first */
        w->right = 1;
        w->acts = 1;
        const d2r_game_unit *enemy;
        if (p->cast_aim) {
            w->x = p->snap.hero.sx + (int)(p->cast_dx * (float)field_w(p) * 0.42f);
            w->y = p->snap.hero.sy + (int)(p->cast_dy * (float)(field_h(p) - BAR) * 0.42f);
            into_field(p, &w->x, &w->y);
            w->has_point = 1;
        } else if (p->aim_at && p->now - p->aim_at < AIM_MS) {
            /* aimed with the right stick: cast where the cursor is */
        } else if ((enemy = pick_enemy(p)) != NULL) {
            aim_at_unit(p, enemy, w);
        } else {
            aim_from_hero(p, fx, fy, w);
            target_words(D2R_GAME_TARGET_NOTHING, 0, 0, w);
        }
        return;
    }
    if (p->attack.held || p->attack.owed) {
        const d2r_game_unit *enemy = pick_enemy(p);
        w->owner = OWNER_ATTACK;
        w->seq = p->attack_seq;
        w->left = 1;
        w->acts = 1;
        if (enemy) aim_at_unit(p, enemy, w);
        else {
            /* Nothing to hit: swing or shoot where the hero faces. */
            w->shift = 1;
            aim_from_hero(p, fx, fy, w);
            target_words(D2R_GAME_TARGET_NOTHING, 0, 0, w);
        }
        return;
    }
    if (p->context.held || p->context.owed) {
        const d2r_game_unit *u = d2r_game_find(&p->snap, p->context.type, p->context.id);
        if ((!u || u->role == D2R_GAME_ROLE_NONE) && p->context.held && p->context.more && p->loot_id) {
            /* That piece is taken and the key is still held: the next one. */
            p->context.type = p->loot_type;
            p->context.id = p->loot_id;
            u = d2r_game_find(&p->snap, p->context.type, p->context.id);
        }
        if (u && u->role != D2R_GAME_ROLE_NONE) {
            w->owner = OWNER_CONTEXT;
            w->left = 1;
            w->acts = 1;
            aim_at_unit(p, u, w);
            return;
        }
        p->context.owed = 0; /* it is gone (picked up, walked away) */
    }
    if (touch_want(p, w)) return;
    if (sx != 0 || sy != 0) {
        w->owner = OWNER_STICK;
        w->left = 1;
        aim_from_hero(p, sx, sy, w);
        target_words(D2R_GAME_TARGET_NOTHING, 0, 0, w);
        return;
    }
    /* Hands off: rest the game's own cursor on what the context key would
     * act on, so the game lights it up and names it as it does under a
     * mouse. Not while a controller steers the cursor. Nor just after Esc:
     * the game's menu opens on Return to Game, but takes the entry a moving
     * cursor crosses, and the look that shows the menu comes a frame or two
     * after the key. A cursor that followed a townsperson through those
     * frames left the menu on Save and Exit Game (in the lab, 2026-12-08).
     * An Esc pressed in the world has put it in a corner by then (parked). */
    if (assists_on(p)) {
        const d2r_game_unit *near = rest_unit(p);
        if (near && !(p->aim_at && p->now - p->aim_at < AIM_MS) && !(p->esc_at && p->now - p->esc_at < ESC_MS)) {
            d2r_game_unit_aim(near, &w->x, &w->y);
            if (on_field(p, w->x, w->y)) w->has_point = 1;
        }
    }
}
/* The game's menu opens on Return to Game, but it can take the entry the
 * cursor lies on instead. Opened for the second time in a game, with the
 * cursor at rest on the chest, where Save and Exit Game is written, it stood
 * on that entry, and Up and Select led into Options (in the lab, 2026-12-08;
 * the first menu of a game had not done that with the cursor in such a place,
 * so it seems to go by where it last saw the cursor). So Esc in the world
 * waits. The cursor goes to a corner of the picture, where no entry of the
 * menu or of the pages under Options is, with no button down; it rests there
 * as long as it does before a click; then the key goes down, and the cursor
 * stays until the menu is in the look (nothing moves it after that) or it is
 * plain that none came. A thumb on the stick or on a key waits that long too. */
static int parked(const d2r_apple_play *p) {
    if (p->mode != D2R_APPLE_PLAY_WORLD) return 0;
    return p->esc_asked || (p->esc_sent && p->now - p->esc_sent < ESC_OPEN_MS);
}
static void compute_want(d2r_apple_play *p, want *w) {
    memset(w, 0, sizeof *w);
    w->shift = (uint8_t)(p->latch_shift || (p->pad[D2R_APPLE_PAD_L2] && !p->pad_more));
    if (parked(p)) { w->has_point = 1; w->x = PARK_X; w->y = PARK_Y; return; }
    if (p->click_count) {
        const d2r_apple_play_click *c = &p->clicks[0];
        w->owner = OWNER_CLICK;
        w->seq = c->seq;
        w->has_point = 1; w->x = c->x; w->y = c->y;
        w->settle = SETTLE_MS;
        if (c->right) w->right = 1; else w->left = 1;
        return;
    }
    if (p->mode == D2R_APPLE_PLAY_WORLD) { world_want(p, w); return; }
    if (touch_want(p, w)) return;
    if (p->gesture == G_DOWN) { w->has_point = 1; w->x = p->pic_ox; w->y = p->pic_oy; }
    else if (p->gesture == G_DRAG || p->gesture == G_HOVER) { w->has_point = 1; w->x = p->pic_x; w->y = p->pic_y; }
    else if (p->tap_wait) { w->has_point = 1; w->x = p->tap_x; w->y = p->tap_y; }
    else if (p->pad_click) {
        /* A controller clicks where its cursor is. */
        w->owner = OWNER_PAD;
        if (p->pad_click & 1) w->left = 1; else w->right = 1;
    }
}
static void apply(d2r_apple_play *p, const want *w) {
    unsigned held = p->out.left | (unsigned)(p->out.right << 1);
    unsigned wanted = w->left | (unsigned)(w->right << 1);
    int same_target = w->word0 == p->out.word0 && w->word1 == p->out.word1;
    if (held) {
        if (wanted == held && same_target && w->shift == p->out.shift && w->seq == p->out.seq) {
            if (w->has_point) out_move(p, w->x, w->y); /* the same hold: follow the aim */
            return;
        }
        if (p->now - p->out.pressed_at < HOLD_MS) return;
        if (p->out.left) send(p, D2R_APPLE_LEFT, 0);
        if (p->out.right) send(p, D2R_APPLE_RIGHT, 0);
        p->out.left = p->out.right = 0;
        p->out.owner = OWNER_NONE;
        p->out.released_at = p->now ? p->now : 1;
        return;
    }
    if (w->shift != p->out.shift) {
        send(p, D2R_APPLE_SHIFT, w->shift);
        p->out.shift = w->shift;
    }
    if (!same_target) {
        d2r_apple_controls_target(p->controls, w->word0, w->word1);
        p->out.word0 = w->word0; p->out.word1 = w->word1;
    }
    if (w->has_point) out_move(p, w->x, w->y);
    if (!wanted) { p->out.waited_since = 0; return; }
    if (p->out.released_at && p->now - p->out.released_at < GAP_MS) return;
    if (w->settle && p->now - p->out.moved_at < w->settle) return;
    if (p->now < w->not_before) return;
    /* A press that asks the hero for something waits until it is free to do
     * it; the game would drop it now. The stick does not wait: its button
     * stays down, and the game takes a held one up by itself. */
    if (w->acts && hero_busy(p)) {
        if (!p->out.waited_since) p->out.waited_since = p->now ? p->now : 1;
        if (p->now - p->out.waited_since < BUSY_MS) return;
    }
    p->out.waited_since = 0;
    if (w->left) send(p, D2R_APPLE_LEFT, 1);
    if (w->right) send(p, D2R_APPLE_RIGHT, 1);
    p->out.left = w->left; p->out.right = w->right;
    p->out.owner = w->owner;
    p->out.seq = w->seq;
    p->out.pressed_at = p->now;
}

/* ---- controls -------------------------------------------------------------- */

static void cast_stop_key(d2r_apple_play *p) {
    if (!p->cast_key_at) return;
    send(p, skill_action(p->cast_slot), 0);
    p->cast_key_at = 0;
}
static void cast_begin(d2r_apple_play *p, int slot, int by, const d2r_apple_hud_item *item) {
    cast_stop_key(p);
    p->cast_slot = slot;
    p->cast.held |= (uint8_t)by;
    p->cast.owed = 1;
    p->cast_aim = 0;
    p->cast_ready = 0;
    p->cast_seq++;
    if (item) {
        p->cast_cx = item->rect.x + item->rect.w / 2;
        p->cast_cy = item->rect.y + item->rect.h / 2;
        p->cast_cr = item->rect.w / 2;
    }
    set_alt(p, 0);
    send(p, skill_action(slot), 1);
    p->cast_key_at = p->now ? p->now : 1;
}
static void cast_end(d2r_apple_play *p, int slot, int by) {
    if (p->cast_slot == slot) p->cast.held &= (uint8_t)~by;
}
/* Hold the left button on one unit until the hold ends or the unit is gone. */
static void hold_unit(d2r_apple_play *p, int by, unsigned type, uint32_t id, int more) {
    p->context.held |= (uint8_t)by;
    p->context.owed = 1;
    p->context.type = (uint8_t)type;
    p->context.id = id;
    p->context.more = (uint8_t)(more != 0);
}
static void context_begin(d2r_apple_play *p, int by) {
    if (p->ctx_role) hold_unit(p, by, p->ctx_type, p->ctx_id, 0);
}
static void item_down(d2r_apple_play *p, int id) {
    const d2r_apple_hud_item *item = find_item(p, id);
    /* Where the other keys are a fly-out, the next key pressed folds it away. */
    if (p->page && p->hud.layout.mode == D2R_APPLE_LAYOUT_OVER && id != D2R_APPLE_HUD_MORE) p->page = 0;
    if (is_cast(id)) {
        int slot = id - D2R_APPLE_HUD_CAST1;
        if (p->mode == D2R_APPLE_PLAY_WORLD) cast_begin(p, slot, BY_TOUCH, item);
        else key_down(p, skill_action(slot)); /* the picker: bind */
        return;
    }
    switch (id) {
    case D2R_APPLE_HUD_ATTACK:
        if (p->main_role && p->act_id) {
            /* Nobody to fight and someone or something at hand. */
            hold_unit(p, BY_TOUCH, p->act_type, p->act_id, 0);
            p->main_took = p->main_role;
        } else {
            p->attack.held |= BY_TOUCH;
            p->attack.owed = 1;
        }
        return;
    case D2R_APPLE_HUD_PICKUP:
        if (p->loot_id) hold_unit(p, BY_TOUCH, p->loot_type, p->loot_id, 1);
        return;
    case D2R_APPLE_HUD_CASTS: p->cast_page = !p->cast_page; return;
    case D2R_APPLE_HUD_MORE: p->page = !p->page; return;
    case D2R_APPLE_HUD_KEYS: set_keyboard(p, !p->keyboard, 0); return;
    case D2R_APPLE_HUD_LOOT: p->latch_loot = !p->latch_loot; return;
    case D2R_APPLE_HUD_STAND: case D2R_APPLE_HUD_SHIFT: p->latch_shift = !p->latch_shift; return;
    case D2R_APPLE_HUD_BIND:
        /* The right-hand skill icon on the game's bar opens its fly-out. */
        click(p, field_w(p) / 2 + 179, field_h(p) - 24, 0);
        p->page = 0;
        return;
    case D2R_APPLE_HUD_ZOOM:
        if (p->snap.panel_side == D2R_GAME_SIDE_BOTH) p->zoom = p->zoom < 2 ? 2 : p->zoom == 2 ? 3 : 0;
        else p->zoom = !p->zoom;
        return;
    default: key_down(p, item_action(id)); return;
    }
}
static void item_up(d2r_apple_play *p, int id) {
    if (is_cast(id)) {
        cast_end(p, id - D2R_APPLE_HUD_CAST1, BY_TOUCH);
        key_up(p, skill_action(id - D2R_APPLE_HUD_CAST1));
        return;
    }
    if (id == D2R_APPLE_HUD_ATTACK) {
        p->attack.held &= (uint8_t)~BY_TOUCH;
        if (p->main_took) p->context.held &= (uint8_t)~BY_TOUCH;
        p->main_took = 0;
    } else if (id == D2R_APPLE_HUD_PICKUP) p->context.held &= (uint8_t)~BY_TOUCH;
    else key_up(p, item_action(id));
}
void d2r_apple_play_control(d2r_apple_play *p, d2r_apple_hud_id id, int down, uint64_t now) {
    follow_cancel(p);
    p->now = now;
    if (!p->attached || !find_item(p, id)) return;
    if (down) item_down(p, id); else item_up(p, id);
    refresh(p);
}

/* ---- touches --------------------------------------------------------------- */

static void stick_update(d2r_apple_play *p, const d2r_apple_play_finger *t) {
    float travel = (float)p->stick_r * 0.55f;
    if (travel < 8) travel = 8;
    float dx = (float)(t->x - p->stick_bx) / travel, dy = (float)(t->y - p->stick_by) / travel;
    float mag = sqrtf(dx * dx + dy * dy);
    if (mag > 1.8f) {
        /* The ring follows a thumb that runs off, so turning back is quick. */
        p->stick_bx += (int)(dx / mag * (mag - 1.8f) * travel);
        p->stick_by += (int)(dy / mag * (mag - 1.8f) * travel);
    }
    if (mag > 1) { dx /= mag; dy /= mag; }
    if (mag < 0.25f) { p->stick_x = p->stick_y = 0; return; }
    p->stick_moved = 1;
    p->stick_x = dx; p->stick_y = dy;
    float len = sqrtf(dx * dx + dy * dy);
    p->face_x = dx / len; p->face_y = dy / len;
}
static void picture_begin(d2r_apple_play *p, int gx, int gy) {
    p->pic_x = p->pic_ox = gx; p->pic_y = p->pic_oy = gy;
    p->pic_at = p->now;
    p->pic_long = p->pic_right = p->pic_decide = p->pic_owed = 0;
    p->pic_unit = 0;
    p->pic_seq = ++p->click_seq;
    p->tap_wait = 0;
    switch (p->mode) {
    case D2R_APPLE_PLAY_PANEL: p->gesture = G_DOWN; break;
    case D2R_APPLE_PLAY_PICKER: p->gesture = G_HOVER; break;
    case D2R_APPLE_PLAY_WORLD:
        p->gesture = G_DIRECT; p->pic_owed = 1;
        snap_touch(p, gx, gy);
        break;
    default: p->gesture = G_DIRECT; p->pic_owed = 1; break;
    }
}
/* An item was put down here, so the cursor rests on it and the game shows
 * what it is: the same as after a tap that read it, and the next tap on it
 * lifts it. (A tap that only read it again looked like a tap that failed.) */
static void rests_on_it(d2r_apple_play *p, int gx, int gy) {
    p->read_at = p->now ? p->now : 1;
    p->read_x = gx; p->read_y = gy;
}
static void picture_end(d2r_apple_play *p, int cancelled) {
    switch (p->gesture) {
    case G_DOWN:
        if (!cancelled && !p->pic_long && !p->pic_decide) {
            p->tap_wait = 1;
            p->tap_wait_at = p->now;
            p->tap_x = p->pic_ox; p->tap_y = p->pic_oy;
        }
        break;
    case G_DRAG:
        /* Put it down where the finger left; a cancelled drag keeps it in hand. */
        if (!cancelled) {
            click(p, p->pic_x, p->pic_y, 0);
            rests_on_it(p, p->pic_x, p->pic_y);
        }
        break;
    case G_HOVER:
        if (!cancelled && p->mode == D2R_APPLE_PLAY_PICKER) click(p, p->pic_x, p->pic_y, 0);
        break;
    case G_DIRECT:
        if (cancelled) p->pic_owed = 0;
        break;
    default: break;
    }
    p->gesture = G_NONE;
    p->pic_right = p->pic_decide = 0;
    for (int i = 0; i < D2R_APPLE_PLAY_TOUCHES; ++i)
        if (p->touches[i].active && p->touches[i].role == ROLE_SECOND) p->touches[i].role = ROLE_DEAD;
}
/* The game's own bar under a fingertip. A slot of its belt: drink from that
 * column (a click would lift the potion out). One of its globes: the first
 * potion in the belt that fills it. Returns the key to tap, or -1. */
static int hot_spot(const d2r_apple_play *p, int gx, int gy) {
    if (p->mode != D2R_APPLE_PLAY_WORLD || !p->snap.in_game || p->snap.cursor_item) return -1;
    int w = field_w(p), h = field_h(p);
    int bx = gx - (w / 2 + 22), by = gy - (h - 40);
    if (bx >= 0 && bx < 4 * 31 && by >= 0 && by < 32) return k_potion_key[bx / 31];
    int dy = gy - (h - 46), dl = gx - 70, dr = gx - (w - 70);
    unsigned kind = dl * dl + dy * dy <= 40 * 40 ? D2R_GAME_BELT_LIFE :
                    dr * dr + dy * dy <= 40 * 40 ? D2R_GAME_BELT_MANA : D2R_GAME_BELT_EMPTY;
    if (kind == D2R_GAME_BELT_EMPTY || !p->snap.belt_known) return -1;
    for (int pass = 0; pass < 2; ++pass) /* a potion for just that, else one for both */
        for (int i = 0; i < 4; ++i)
            if (p->snap.belt[i] == (pass ? D2R_GAME_BELT_BOTH : kind)) return k_potion_key[i];
    return -1;
}
/* A touch on the picture at a game pixel, come and gone: a tap. */
static void picture_tap(d2r_apple_play *p, int gx, int gy) {
    int key = hot_spot(p, gx, gy);
    if (key >= 0) { key_down(p, key); key_up(p, key); return; }
    picture_begin(p, gx, gy);
    picture_end(p, 0);
}
/* What a finger does from now on. `came` keeps it: the screen may change under
 * a finger that is still down, and that takes its role away (drop_everything). */
static void take(d2r_apple_play_finger *t, int role) {
    t->role = t->came = (uint8_t)role;
}
static void touch_begin(d2r_apple_play *p, d2r_apple_play_finger *t) {
    take(t, ROLE_DEAD);
    if (!p->attached) return;
    int gx = 0, gy = 0, on_picture = d2r_apple_play_to_game(p, t->x, t->y, &gx, &gy);
    if (p->hud.shown) {
        int over = p->hud.layout.mode == D2R_APPLE_LAYOUT_OVER;
        int id = hit_item(p, t->x, t->y);
        if (id) {
            take(t, ROLE_ITEM); t->item = (uint8_t)id;
            item_down(p, id);
            return;
        }
        if (over) p->page = 0; /* a touch anywhere else folds the fly-out away */
        if (beside_a_key(p, t->x, t->y)) { take(t, ROLE_GAP); return; }
        if (p->mode == D2R_APPLE_PLAY_WORLD && !p->stick_held && in_rect(p->stick_zone, t->x, t->y, 0)) {
            /* The stick comes to the thumb, wherever in its part of the screen
             * that lands: nothing moves until the thumb does. Where that is on
             * the picture, a thumb that never moves was a tap there. */
            take(t, ROLE_STICK);
            p->stick_held = 1;
            p->stick_moved = 0;
            p->stick_tap = over && on_picture;
            p->stick_bx = t->x; p->stick_by = t->y;
            stick_update(p, t);
            return;
        }
    }
    if (!on_picture) return;
    if (p->gesture != G_NONE) {
        /* A second finger on the picture: the right button where the first points. */
        if (p->gesture == G_DIRECT) { take(t, ROLE_SECOND); p->pic_right = 1; }
        return;
    }
    int key = hot_spot(p, gx, gy);
    if (key >= 0) { take(t, ROLE_HOT); key_down(p, key); key_up(p, key); return; }
    take(t, ROLE_PICTURE);
    picture_begin(p, gx, gy);
}
static void touch_move(d2r_apple_play *p, d2r_apple_play_finger *t) {
    if (t->role == ROLE_STICK) stick_update(p, t);
    else if (t->role == ROLE_PICTURE) {
        (void)d2r_apple_play_to_game(p, t->x, t->y, &p->pic_x, &p->pic_y);
        if (p->gesture == G_DOWN && t->moved && !p->pic_long) p->pic_decide = 1;
    } else if (t->role == ROLE_ITEM && is_cast(t->item) && p->mode == D2R_APPLE_PLAY_WORLD &&
               p->cast_slot == t->item - D2R_APPLE_HUD_CAST1) {
        /* Off the key: the thumb now points where the cast goes. */
        float dx = (float)(t->x - p->cast_cx), dy = (float)(t->y - p->cast_cy);
        float d = sqrtf(dx * dx + dy * dy);
        p->cast_aim = d > (float)p->cast_cr + 14.0f;
        if (p->cast_aim) {
            float n = fminf(d / 80.0f, 1.0f);
            p->cast_dx = dx / d * n; p->cast_dy = dy / d * n;
        }
    }
}
/* What a finger was doing ends; the finger itself may still be down. */
static void end_role(d2r_apple_play *p, d2r_apple_play_finger *t, int cancelled) {
    if (t->role == ROLE_ITEM) item_up(p, t->item);
    else if (t->role == ROLE_STICK) {
        int tap = p->stick_tap && !p->stick_moved && !cancelled && p->now - t->t0 < LONG_MS &&
                  p->gesture == G_NONE;
        int gx = 0, gy = 0;
        p->stick_held = p->stick_moved = p->stick_tap = 0;
        p->stick_x = p->stick_y = 0;
        if (tap && d2r_apple_play_to_game(p, t->x0, t->y0, &gx, &gy)) picture_tap(p, gx, gy);
    }
    else if (t->role == ROLE_PICTURE) picture_end(p, cancelled);
    else if (t->role == ROLE_SECOND) p->pic_right = 0;
}
static void touch_end(d2r_apple_play *p, d2r_apple_play_finger *t, int cancelled) {
    end_role(p, t, cancelled);
    t->active = 0;
}
/* The top and bottom edges of the screen are the system's: a swipe up from
 * the bottom goes home, one down from the top brings its panels. The app asks
 * the system to wait for a second swipe (SDL_HINT_IOS_HIDE_HOME_INDICATOR in
 * apple_ui.c), or a thumb pushing the stick up from the bottom would leave
 * the game. That also means the first swipe, and any the system does not
 * take, arrives here whole. On a phone, six swipes up in three seconds that
 * were made to leave the app drank a potion, talked to a townsperson and
 * clicked on the ground and in his list (2026-12-08). So a finger that comes
 * down in that strip is held back for a moment. One that runs from the edge
 * was not for the game and does nothing. One that stays, or is gone again
 * without having run, is the touch it would have been, where it came down.
 * The stick is not held back: a thumb that lands low on its ring and pushes
 * up is just such a swipe, and all a swipe can do there is a step. */
static int edge_of(const d2r_apple_play *p, int y) {
    if (p->win_h < 8 * EDGE_PT) return 0;
    return y >= p->win_h - EDGE_PT ? 1 : y < EDGE_PT ? 2 : 0;
}
static int edge_run(const d2r_apple_play_finger *t) {
    return t->edge == 1 ? t->y0 - t->y : t->edge == 2 ? t->y - t->y0 : 0;
}
static int starts_stick(const d2r_apple_play *p, int x, int y) {
    return p->hud.shown && p->mode == D2R_APPLE_PLAY_WORLD && !p->stick_held &&
           in_rect(p->stick_zone, x, y, 0) && !hit_item(p, x, y) && !beside_a_key(p, x, y);
}
/* A touch that was held back begins, where it came down. */
static void edge_begin(d2r_apple_play *p, d2r_apple_play_finger *t) {
    int x = t->x, y = t->y;
    t->waits = 0;
    t->x = t->x0; t->y = t->y0;
    touch_begin(p, t);
    t->x = x; t->y = y;
    if (t->moved) touch_move(p, t);
}
/* It had begun, and then ran from the edge after all. */
static int edge_ran(const d2r_apple_play *p, const d2r_apple_play_finger *t) {
    return t->edge && (t->role == ROLE_ITEM || t->role == ROLE_PICTURE || t->role == ROLE_SECOND) &&
           p->now - t->t0 < EDGE_SOON_MS && edge_run(t) >= EDGE_FAR;
}
const char *d2r_apple_play_finger_on(const d2r_apple_play *p, int64_t finger,
                                     const d2r_apple_play_finger **seen) {
    const d2r_apple_play_finger *t = NULL;
    for (int i = 0; i < D2R_APPLE_PLAY_TOUCHES; ++i) {
        const d2r_apple_play_finger *at = &p->touches[i];
        if (at->id != finger || at->came == ROLE_NONE) continue;
        if (!t || at->active || (!t->active && at->t0 > t->t0)) t = at;
        if (at->active) break;
    }
    if (seen) *seen = t;
    if (!t) return NULL;
    switch (t->came) {
    case ROLE_ITEM: return d2r_apple_hud_name(t->item);
    case ROLE_STICK: return "stick";
    case ROLE_PICTURE: return "picture";
    case ROLE_SECOND: return "second";
    case ROLE_HOT: return "belt";
    case ROLE_GAP: return "gap";
    case ROLE_EDGE: return "edge";
    default: return "none";
    }
}
void d2r_apple_play_touch(d2r_apple_play *p, int64_t finger, int phase, int x, int y, uint64_t now) {
    follow_cancel(p);
    p->now = now;
    if (!p->touch_ui) return;
    d2r_apple_play_finger *t = NULL, *spare = NULL;
    for (int i = 0; i < D2R_APPLE_PLAY_TOUCHES; ++i) {
        if (p->touches[i].active && p->touches[i].id == finger) t = &p->touches[i];
        else if (!p->touches[i].active && !spare) spare = &p->touches[i];
    }
    if (phase > 0) {
        if (t) touch_end(p, t, 1); /* a second down without an up */
        else t = spare;
        if (!t) return;
        memset(t, 0, sizeof *t);
        t->id = finger; t->active = 1;
        t->x0 = t->x = x; t->y0 = t->y = y;
        t->t0 = now;
        t->edge = (uint8_t)edge_of(p, y);
        if (p->by_pad && p->attached) {
            /* The controls had stepped aside for a controller. This touch
             * brings them back; it cannot have been meant for one of them. */
            p->by_pad = 0;
            take(t, ROLE_DEAD);
        }
        else if (t->edge && p->attached && !starts_stick(p, x, y)) { take(t, ROLE_EDGE); t->waits = 1; }
        else touch_begin(p, t);
    } else if (!t) {
        return;
    } else if (phase == 0) {
        t->x = x; t->y = y;
        int dx = x - t->x0, dy = y - t->y0;
        if (dx > SLOP || dx < -SLOP || dy > SLOP || dy < -SLOP) t->moved = 1;
        if (dx > -4096 && dx < 4096 && dy > -4096 && dy < 4096 && dx * dx + dy * dy > t->reach2)
            t->reach2 = dx * dx + dy * dy;
        if (t->waits) {
            if (edge_run(t) >= EDGE_RUN) { t->waits = 0; t->role = ROLE_DEAD; } /* the system's: `came` says so */
            else if (now - t->t0 >= EDGE_MS) edge_begin(p, t);
        } else if (edge_ran(p, t)) {
            /* What it started is taken back, as far as that still goes: a
             * key is let go, a click that has not gone out never does. */
            end_role(p, t, 1);
            t->role = ROLE_DEAD; t->came = ROLE_EDGE;
        } else touch_move(p, t);
    } else {
        if (t->waits) {
            /* Gone before it was let through: the tap it would have been,
             * unless it went up far from where it came down. */
            int run = phase == -1 ? (t->edge == 1 ? t->y0 - y : y - t->y0) : EDGE_RUN;
            if (run < EDGE_RUN) edge_begin(p, t);
            else { t->waits = 0; t->role = ROLE_DEAD; }
        }
        if (phase == -1) {
            t->x = x; t->y = y;
            if (t->role == ROLE_PICTURE && p->gesture != G_DOWN)
                (void)d2r_apple_play_to_game(p, x, y, &p->pic_x, &p->pic_y);
        }
        touch_end(p, t, phase < -1);
    }
    refresh(p);
}

/* ---- controller ------------------------------------------------------------ */

static int enemy_close(const d2r_apple_play *p, int range) {
    for (unsigned i = 0; i < p->snap.unit_count; ++i)
        if (p->snap.units[i].role == D2R_GAME_ROLE_ENEMY && p->snap.units[i].dist <= range) return 1;
    return 0;
}
static void pad_key(d2r_apple_play *p, int action, int down) {
    if (down) key_down(p, action); else key_up(p, action);
}
/* The cast buttons: 1 to 5 for F1 to F5, 0 for any other button. */
static int pad_slot(d2r_apple_pad_button b) {
    static const int8_t slots[D2R_APPLE_PAD_COUNT] = {
        [D2R_APPLE_PAD_WEST] = 1, [D2R_APPLE_PAD_NORTH] = 2, [D2R_APPLE_PAD_R1] = 3,
        [D2R_APPLE_PAD_R2] = 4, [D2R_APPLE_PAD_L1] = 5};
    return slots[b];
}
static void pad_world(d2r_apple_play *p, d2r_apple_pad_button b, int down) {
    int slot = pad_slot(b);
    if (slot) {
        if (down) cast_begin(p, slot - 1, BY_PAD, NULL); else cast_end(p, slot - 1, BY_PAD);
        return;
    }
    switch (b) {
    case D2R_APPLE_PAD_SOUTH:
        /* The one button that does the obvious thing: whatever is at hand,
         * unless something is close enough to bite. */
        if (!down) { p->attack.held &= (uint8_t)~BY_PAD; p->context.held &= (uint8_t)~BY_PAD; }
        else if (p->ctx_role && !enemy_close(p, 10)) context_begin(p, BY_PAD);
        else { p->attack.held |= BY_PAD; p->attack.owed = 1; }
        break;
    case D2R_APPLE_PAD_EAST:
        if (down) context_begin(p, BY_PAD); else p->context.held &= (uint8_t)~BY_PAD;
        break;
    case D2R_APPLE_PAD_LEFT: pad_key(p, D2R_APPLE_POTION1, down); break;
    case D2R_APPLE_PAD_UP: pad_key(p, D2R_APPLE_POTION2, down); break;
    case D2R_APPLE_PAD_RIGHT: pad_key(p, D2R_APPLE_POTION3, down); break;
    case D2R_APPLE_PAD_DOWN: pad_key(p, D2R_APPLE_POTION4, down); break;
    case D2R_APPLE_PAD_START: pad_key(p, D2R_APPLE_ESCAPE, down); break;
    case D2R_APPLE_PAD_R3: pad_key(p, D2R_APPLE_INVENTORY, down); break;
    case D2R_APPLE_PAD_L3: if (down) p->latch_loot = !p->latch_loot; break;
    default: break; /* L2 is Shift for as long as it is held (compute_want) */
    }
}
/* Back, held, is a second set of buttons: everything the More list holds for
 * a thumb. A controller has no button to spare for the character sheet, the
 * skill tree, the quest log, the other weapons, running or the skill list,
 * and without these a player who holds only a controller could not reach
 * them at all. Let go with nothing else pressed, Back is the map as before. */
static const uint8_t k_more_keys[] = {D2R_APPLE_INVENTORY, D2R_APPLE_QUESTS, D2R_APPLE_SKILLTREE,
                                      D2R_APPLE_CHARACTER, D2R_APPLE_SWAP, D2R_APPLE_RUN};
static int pad_more(d2r_apple_play *p, d2r_apple_pad_button b, int down) {
    int panels = p->mode == D2R_APPLE_PLAY_WORLD || p->mode == D2R_APPLE_PLAY_PANEL;
    if (b == D2R_APPLE_PAD_BACK) {
        if (down) { p->pad_more = 1; p->pad_chord = 0; return 1; }
        if (!p->pad_more) return 1;
        p->pad_more = 0;
        for (unsigned i = 0; i < sizeof k_more_keys; ++i) key_up(p, k_more_keys[i]);
        if (!p->pad_chord && p->mode == D2R_APPLE_PLAY_WORLD) {
            key_down(p, D2R_APPLE_MAP);
            key_up(p, D2R_APPLE_MAP);
        }
        return 1;
    }
    if (!p->pad_more) return 0;
    int action = -1;
    switch (b) {
    case D2R_APPLE_PAD_SOUTH: action = D2R_APPLE_INVENTORY; break;
    case D2R_APPLE_PAD_EAST: action = D2R_APPLE_QUESTS; break;
    case D2R_APPLE_PAD_WEST: action = D2R_APPLE_SKILLTREE; break;
    case D2R_APPLE_PAD_NORTH: action = D2R_APPLE_CHARACTER; break;
    case D2R_APPLE_PAD_L1: action = D2R_APPLE_SWAP; break;
    case D2R_APPLE_PAD_R1: action = D2R_APPLE_RUN; break;
    case D2R_APPLE_PAD_L2:
        if (down) { p->pad_chord = 1; set_keyboard(p, !p->keyboard, 0); }
        return 1;
    case D2R_APPLE_PAD_R2:
        /* The right-hand skill icon on the game's bar opens its list. */
        if (down && p->mode == D2R_APPLE_PLAY_WORLD) click(p, field_w(p) / 2 + 179, field_h(p) - 24, 0);
        if (down) p->pad_chord = 1;
        return 1;
    default: return 0; /* the belt, the sticks' buttons and Start are what they are */
    }
    if (down) p->pad_chord = 1;
    if (panels) pad_key(p, action, down);
    return 1;
}
void d2r_apple_play_pad_button(d2r_apple_play *p, d2r_apple_pad_button b, int down, uint64_t now) {
    follow_cancel(p);
    p->now = now;
    if ((int)b < 0 || b >= D2R_APPLE_PAD_COUNT) return;
    down = down != 0;
    if (p->pad[b] == down) return;
    p->pad[b] = (uint8_t)down;
    if (!p->attached) return;
    if (down) p->by_pad = 1;
    if (pad_more(p, b, down)) { refresh(p); return; }
    if (p->mode == D2R_APPLE_PLAY_WORLD) pad_world(p, b, down);
    else if (p->mode == D2R_APPLE_PLAY_PICKER && pad_slot(b)) {
        /* In the skill list a cast button is its F key, as it is under a
         * thumb: it binds the skill the cursor is on. */
        pad_key(p, skill_action(pad_slot(b) - 1), down);
    }
    else if (b == D2R_APPLE_PAD_EAST) pad_key(p, D2R_APPLE_ESCAPE, down);
    else if (b == D2R_APPLE_PAD_START)
        pad_key(p, p->mode == D2R_APPLE_PLAY_FRONT ? D2R_APPLE_ENTER : D2R_APPLE_ESCAPE, down);
    else if (p->mode == D2R_APPLE_PLAY_MENU && b == D2R_APPLE_PAD_UP) pad_key(p, D2R_APPLE_UP, down);
    else if (p->mode == D2R_APPLE_PLAY_MENU && b == D2R_APPLE_PAD_DOWN) pad_key(p, D2R_APPLE_DOWN, down);
    else if (p->mode == D2R_APPLE_PLAY_MENU && b == D2R_APPLE_PAD_SOUTH) pad_key(p, D2R_APPLE_ENTER, down);
    else if (b == D2R_APPLE_PAD_SOUTH || b == D2R_APPLE_PAD_WEST) {
        /* Elsewhere they are the two mouse buttons, where the cursor is. Only
         * a press made on this screen counts: a button still down from the
         * world must not click on the panel that just opened under it. */
        uint8_t bit = b == D2R_APPLE_PAD_SOUTH ? 1 : 2;
        p->pad_click = (uint8_t)(down ? p->pad_click | bit : p->pad_click & ~bit);
    } else if (b == D2R_APPLE_PAD_NORTH && down) p->latch_shift = !p->latch_shift;
    refresh(p);
}
void d2r_apple_play_pad_sticks(d2r_apple_play *p, float lx, float ly, float rx, float ry, float dt) {
    follow_cancel(p);
    if (!p->attached) return;
    if (!isfinite(lx) || !isfinite(ly)) lx = ly = 0;
    if (!isfinite(rx) || !isfinite(ry)) rx = ry = 0;
    if (!p->by_pad && (lx * lx + ly * ly > 0.25f || rx * rx + ry * ry > 0.25f)) { p->by_pad = 1; refresh(p); }
    float cx = rx, cy = ry;
    if (p->mode == D2R_APPLE_PLAY_WORLD) {
        float mag = sqrtf(lx * lx + ly * ly);
        if (mag > 0.3f) {
            float n = fminf(mag, 1.0f);
            p->pad_x = lx / mag * n; p->pad_y = ly / mag * n;
            if (!p->stick_held) { p->face_x = lx / mag; p->face_y = ly / mag; }
        } else p->pad_x = p->pad_y = 0;
    } else {
        p->pad_x = p->pad_y = 0;
        if (fabsf(cx) < 0.18f && fabsf(cy) < 0.18f) { cx = lx; cy = ly; }
    }
    if (fabsf(cx) >= 0.18f || fabsf(cy) >= 0.18f) {
        d2r_apple_controls_stick(p->controls, cx, cy, dt);
        out_synced(p);
        p->aim_at = p->now ? p->now : 1;
    }
}

/* ---- the game's state arrives ---------------------------------------------- */

static void drop_everything(d2r_apple_play *p) {
    cast_stop_key(p);
    memset(&p->attack, 0, sizeof p->attack);
    memset(&p->context, 0, sizeof p->context);
    memset(&p->cast, 0, sizeof p->cast);
    p->cast_slot = -1;
    p->cast_aim = p->cast_ready = 0;
    p->click_count = 0;
    p->gesture = G_NONE;
    p->pic_owed = p->pic_right = p->pic_decide = p->tap_wait = 0;
    p->read_at = 0;
    p->stick_held = p->stick_moved = p->stick_tap = 0;
    p->stick_x = p->stick_y = 0;
    p->main_took = 0;
    p->idle_since = 0;
    p->pad_click = 0;
    for (int i = 0; i < D2R_APPLE_PLAY_TOUCHES; ++i)
        if (p->touches[i].active) { p->touches[i].role = ROLE_DEAD; p->touches[i].waits = 0; }
    memset(p->key_held, 0, sizeof p->key_held);
    p->esc_asked = p->esc_sent = 0; /* an Esc that was still waiting was meant for the screen that is gone */
}
static void set_mode(d2r_apple_play *p, int mode) {
    if (mode == p->mode) return;
    p->mode = mode;
    /* What a finger was doing belonged to the screen that is gone. */
    drop_everything(p);
    p->page = 0;
    /* Zoom is a choice that stays; which of two halves is not. */
    if (p->zoom > 1) p->zoom = 1;
    /* A keyboard belongs to the screen it came up on: the one the chat line
     * brought, and one opened by hand as well. Left up after a new hero was
     * named, it covered the lower part of the game that followed and kept the
     * picture pushed up (seen on a phone, 2026-12-08). */
    if (p->touch_ui && mode == D2R_APPLE_PLAY_TEXT) set_keyboard(p, 1, 1);
    else if (p->keyboard) set_keyboard(p, 0, 0);
}
void d2r_apple_play_snapshot(d2r_apple_play *p, const d2r_game_snapshot *snapshot) {
    follow_cancel(p);
    if (!snapshot) {
        memset(&p->snap, 0, sizeof p->snap);
        p->seen_level = 0;
        update_context(p);
        set_mode(p, D2R_APPLE_PLAY_FRONT);
        refresh(p);
        return;
    }
    p->snap = *snapshot;
    p->snaps++;
    {
        int32_t hx = snapshot->hero.wx >> 16, hy = snapshot->hero.wy >> 16;
        if (!snapshot->in_game) p->seen_level = 0;
        else if (snapshot->level != p->seen_level) {
            p->seen_level = snapshot->level;
            p->came_x = hx; p->came_y = hy;
            p->just_came = 1;
        } else if (p->just_came && (abs(hx - p->came_x) >= CAME_STEPS || abs(hy - p->came_y) >= CAME_STEPS))
            p->just_came = 0;
    }
    uint64_t panels = snapshot->in_game ? (snapshot->ui & PANEL_BITS) : 0;
    if (panels != p->panel_ui) {
        p->panel_ui = panels;
        if (p->zoom > 1) p->zoom = 1; /* the choice of half was for the one that is gone */
    }
    set_mode(p, mode_of(snapshot));
    update_context(p);
    if (p->mode == D2R_APPLE_PLAY_WORLD && p->loot_id) p->loot_seen = p->now ? p->now : 1;
    refresh(p);
}

/* ---- time ------------------------------------------------------------------ */

static void fulfil(d2r_apple_play *p) {
    switch (p->out.owner) {
    case OWNER_ATTACK: p->attack.owed = 0; break;
    case OWNER_CONTEXT: p->context.owed = 0; break;
    case OWNER_CAST: p->cast.owed = 0; break;
    case OWNER_TOUCH: p->pic_owed = 0; break;
    case OWNER_CLICK:
        if (p->click_count && p->clicks[0].seq == p->out.seq) {
            memmove(&p->clicks[0], &p->clicks[1], (size_t)(--p->click_count) * sizeof p->clicks[0]);
        }
        break;
    default: break;
    }
}
/* The panel grammar's decisions that wait for a fresh look at the game. */
static void panel_tick(d2r_apple_play *p) {
    int fresh = look_is_fresh(p), on_item = p->snap.hover_item && !p->snap.cursor_item;
    if (p->gesture == G_DOWN && p->pic_decide) {
        /* The finger left its spot: drag what was under it, or just look. */
        if (fresh || p->now - p->pic_at > 2 * TAP_WAIT_MS) {
            if (fresh && on_item) { click(p, p->pic_ox, p->pic_oy, 0); p->gesture = G_DRAG; }
            else p->gesture = G_HOVER;
            p->pic_decide = 0;
            p->read_at = 0; /* the cursor has left what the last tap read */
        }
    } else if (p->gesture == G_DOWN && !p->pic_long && p->now - p->pic_at >= LONG_MS && fresh && on_item) {
        click(p, p->pic_ox, p->pic_oy, 1);
        p->pic_long = 1;
        p->read_at = 0;
    }
    if (p->tap_wait && (fresh || p->now - p->tap_wait_at >= TAP_WAIT_MS)) {
        p->tap_wait = 0;
        int dx = p->tap_x - p->read_x, dy = p->tap_y - p->read_y;
        int again = p->read_at && dx * dx + dy * dy <= 20 * 20;
        p->read_at = 0;
        if (!fresh || !on_item || again) {
            /* Empty space, or the item the cursor already rests on (the last
             * tap read it, however long ago): this one lifts it. */
            click(p, p->tap_x, p->tap_y, 0);
            if (fresh && p->snap.cursor_item) rests_on_it(p, p->tap_x, p->tap_y); /* put down */
        } else {
            p->read_at = p->now ? p->now : 1; /* the first only reads it */
            p->read_x = p->tap_x; p->read_y = p->tap_y;
        }
    }
}
void d2r_apple_play_tick(d2r_apple_play *p, uint64_t now) {
    follow_cancel(p);
    p->now = now;
    if (!p->attached) { refresh(p); return; }
    /* A finger at the screen's edge that has stayed: it was not a swipe. */
    for (int i = 0; i < D2R_APPLE_PLAY_TOUCHES; ++i)
        if (p->touches[i].active && p->touches[i].waits && now - p->touches[i].t0 >= EDGE_MS)
            edge_begin(p, &p->touches[i]);
    for (int i = 0; i < D2R_APPLE_ACTION_COUNT; ++i)
        if (p->key_at[i] && !p->key_held[i] && now - p->key_at[i] >= KEY_MS) {
            send(p, (d2r_apple_action)i, 0);
            p->key_at[i] = 0;
        }
    if (p->cast_key_at && now - p->cast_key_at >= FKEY_MS) {
        cast_stop_key(p);
        p->cast_ready = 1;
    }
    if ((p->out.left || p->out.right) && now - p->out.pressed_at >= HOLD_MS) fulfil(p);
    if (p->cast_slot >= 0 && !p->cast.held && !p->cast.owed && !p->cast_key_at) {
        p->cast_slot = -1;
        p->cast_aim = p->cast_ready = 0;
    }
    /* A new press chooses afresh. */
    if (!p->attack.held && !p->attack.owed && !p->cast.held && !p->cast.owed) p->attack_id = 0;
    if (p->mode == D2R_APPLE_PLAY_PANEL) panel_tick(p);
    /* Attack held on a live enemy while the hero just stands there: the game
     * dropped the click (it does after a kill, or when its path was blocked). */
    if (p->mode == D2R_APPLE_PLAY_WORLD && p->out.owner == OWNER_ATTACK && p->out.left && p->attack_id &&
        (p->snap.hero.mode == 1 || p->snap.hero.mode == 5)) {
        if (!p->idle_since) p->idle_since = now ? now : 1;
        else if (now - p->idle_since >= IDLE_MS) { p->attack_seq++; p->idle_since = 0; }
    } else p->idle_since = 0;
    want w;
    compute_want(p, &w);
    apply(p, &w);
    if (p->esc_asked) {
        int clear = !p->out.left && !p->out.right && p->out.placed && p->out.x == PARK_X && p->out.y == PARK_Y &&
                    now - p->out.moved_at >= SETTLE_MS;
        if (clear || now - p->esc_asked >= ESC_LATE_MS) {
            p->esc_asked = 0;
            key_send(p, D2R_APPLE_ESCAPE);
            p->esc_sent = p->key_at[D2R_APPLE_ESCAPE];
        }
    }
    /* Item labels: while the latch is on, or loot lay near a moment ago. Not
     * while a key is being tapped (see key_down), and never when neither
     * touch UI nor controller assists are active. */
    int labels = assists_on(p) && p->mode == D2R_APPLE_PLAY_WORLD &&
                 (p->latch_loot || (p->loot_seen && now - p->loot_seen < LOOT_MS)) && !keys_busy(p);
    /* The game lets go of its keys by itself at times (its window lost the
     * keyboard for a moment) and nobody presses Alt again as a keyboard's
     * repeat would: held for a while, and the looks taken since say the
     * labels are not up, so let go now and press again on the next pass. */
    if (labels && p->alt_down && !(p->snap.ui & UI(ALT)) && p->snaps - p->alt_snaps >= 3 &&
        now - p->alt_at >= ALT_MS)
        labels = 0;
    set_alt(p, labels);
    refresh(p);
}

/* ---- life cycle ------------------------------------------------------------ */

/* Forget everything this layer holds down or is in the middle of. */
static void let_go(d2r_apple_play *p) {
    drop_everything(p);
    memset(p->touches, 0, sizeof p->touches);
    memset(p->key_at, 0, sizeof p->key_at);
    memset(p->pad, 0, sizeof p->pad);
    p->pad_x = p->pad_y = 0;
    p->cast_key_at = 0;
    p->alt_down = 0;
    p->out.left = p->out.right = p->out.shift = 0;
    p->out.owner = OWNER_NONE;
    p->out.word0 = p->out.word1 = 0;
}
static void follow_cancel(d2r_apple_play *p) {
    if (p->controls->cancels == p->seen_cancels) return;
    p->seen_cancels = p->controls->cancels;
    let_go(p);
}
void d2r_apple_play_cancel(d2r_apple_play *p) {
    let_go(p);
    d2r_apple_controls_release(p->controls, D2R_APPLE_SOURCE_PLAY);
    d2r_apple_controls_target(p->controls, 0, 0);
    refresh(p);
}
void d2r_apple_play_pc_input(d2r_apple_play *p) {
    if (!p) return;
    follow_cancel(p);
    int had_pad = p->by_pad;
    p->by_pad = 0;
    int active = p->out.left || p->out.right || p->out.shift || p->alt_down ||
                 p->out.word0 || p->out.word1 || p->click_count || p->gesture ||
                 p->stick_held || p->attack.held || p->attack.owed ||
                 p->context.held || p->context.owed || p->cast.held || p->cast.owed ||
                 p->pad_click || p->esc_asked || p->tap_wait;
    if (active) d2r_apple_play_cancel(p);
    else if (had_pad) refresh(p);
}
void d2r_apple_play_init(d2r_apple_play *p, d2r_apple_controls *controls) {
    memset(p, 0, sizeof *p);
    p->controls = controls;
    p->seen_cancels = controls->cancels;
    p->cast_slot = -1;
    p->face_x = 0; p->face_y = 1;
    refresh(p);
}
void d2r_apple_play_touch_ui(d2r_apple_play *p, int enabled) {
    enabled = enabled != 0;
    if (p->touch_ui == enabled) return;
    if (!enabled) {
        if (p->keyboard_auto) set_keyboard(p, 0, 0);
        d2r_apple_play_cancel(p);
    }
    p->touch_ui = enabled;
    refresh(p);
}
void d2r_apple_play_attached(d2r_apple_play *p, int attached) {
    attached = attached != 0;
    if (attached == p->attached) return;
    d2r_apple_play_cancel(p);
    p->attached = attached;
    if (!attached) {
        memset(&p->snap, 0, sizeof p->snap);
        p->mode = D2R_APPLE_PLAY_FRONT;
        p->latch_shift = p->latch_loot = 0;
        p->keyboard = p->keyboard_auto = 0;
        p->loot_seen = 0;
        p->page = p->cast_page = p->zoom = 0;
        update_context(p);
    }
    refresh(p);
}
void d2r_apple_play_window(d2r_apple_play *p, int win_w, int win_h, d2r_apple_rect safe) {
    p->win_w = win_w; p->win_h = win_h;
    p->safe = safe;
    refresh(p);
}
void d2r_apple_play_frame(d2r_apple_play *p, int game_w, int game_h) {
    if (game_w <= 0 || game_h <= 0 || (game_w == p->frame_w && game_h == p->frame_h)) return;
    p->frame_w = game_w; p->frame_h = game_h;
    refresh(p);
}
