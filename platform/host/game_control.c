/* game_control.c — see game_control.h. */
#include "game_control.h"

#include "d2r/address_space.h"
#include "d2r/cpu.h"

#include <stdatomic.h>
#include <string.h>

/* ---- the game's structures (only the fields used) --------------------------
 * UnitAny: +0x00 type, +0x04 class, +0x0c id, +0x10 mode, +0x14 type data,
 *          +0x2c path, +0x5c stat list, +0x60 inventory, +0xc4 flags,
 *          +0xe4 next unit in the same hash bucket.
 * Path of a player, monster or missile: +0x00 x fraction, +0x02 x, +0x04 y
 *          fraction, +0x06 y (16-bit each: a 16.16 position per axis; a
 *          standing figure is at the middle of its sub-tile, fraction 0x8000),
 *          +0x1c room, whose +0x10 is the map room, whose +0x58 is the area,
 *          whose +0x1d0 is the area number.
 * Path of an object, item or tile: +0x0c x, +0x10 y (32-bit sub-tiles).
 * MonsterData +0x00 -> monster table row, whose +0x0c holds the row's flags.
 * ObjectData  +0x00 -> object table row, whose +0xc4 is eight bytes saying
 *          whether the object can be clicked in each of its modes.
 * Inventory   +0x0c first item, +0x20 item on the cursor.
 * ItemData    +0x64 next item in the same inventory, +0x69 where the item is
 *          kept (2: the belt, whose slot is the x of the item's path; slots
 *          0 to 3 are the bottom row, the ones the belt keys drink).
 * Stat list   +0x10 flags (bit 31: +0x48 holds the totals), +0x24 / +0x48
 *          {stat *, uint16 count}; a stat is {uint16 layer, uint16 id, int32}.
 */
enum {
    UNIT_BYTES = 0xe8, UNIT_BUCKETS = 128, BUCKET_STEPS = 64,
    MONSTER_NPC = 1 << 8, MONSTER_INTERACT = 1 << 9,
    UNIT_FLAG_HIRELING = 0x200,     /* not measured: no hireling in the test game */
    MONSTER_MODE_DEATH = 0, MONSTER_MODE_DEAD = 12,
    PLAYER_MODE_DEATH = 0, PLAYER_MODE_DEAD = 17,
    ITEM_MODE_GROUND = 3, ITEM_MODE_DROPPING = 5,
    STAT_ALIGNMENT = 172,
    ITEM_STEPS = 256, ITEM_PAGE_BELT = 2,
    /* rows of the item table: the five healing and the five mana potions, the
     * two rejuvenation potions */
    ITEM_HEALING_FIRST = 587, ITEM_MANA_FIRST = 592, ITEM_REJUV = 515, ITEM_FULL_REJUV = 516
};

typedef struct reader {
    d2r_game_read_fn fn;
    void *user;
} reader;

typedef struct raw_unit {
    uint32_t type, klass, id, mode, data, path, stats, inventory, flags, next;
} raw_unit;

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

/* Guest pointers below the first 64 KiB are never data. */
static int rd(const reader *r, uint32_t addr, void *out, uint32_t len) {
    return addr >= 0x10000u && addr + len >= addr && r->fn(r->user, addr, out, len);
}
static int rd32(const reader *r, uint32_t addr, uint32_t *out) {
    uint8_t b[4];
    if (!rd(r, addr, b, 4)) return 0;
    *out = le32(b);
    return 1;
}

static int read_unit(const reader *r, uint32_t addr, raw_unit *u) {
    uint8_t b[UNIT_BYTES];
    if (!rd(r, addr, b, sizeof b)) return 0;
    u->type = le32(b + 0x00);
    u->klass = le32(b + 0x04);
    u->id = le32(b + 0x0c);
    u->mode = le32(b + 0x10);
    u->data = le32(b + 0x14);
    u->path = le32(b + 0x2c);
    u->stats = le32(b + 0x5c);
    u->inventory = le32(b + 0x60);
    u->flags = le32(b + 0xc4);
    u->next = le32(b + 0xe4);
    return 1;
}

static int unit_position(const reader *r, const raw_unit *u, int32_t *wx, int32_t *wy) {
    uint8_t b[8];
    if (u->type == D2R_GAME_UNIT_PLAYER || u->type == D2R_GAME_UNIT_MONSTER ||
        u->type == D2R_GAME_UNIT_MISSILE) {
        if (!rd(r, u->path, b, 8)) return 0;
        *wx = (int32_t)(le16(b + 2) << 16 | le16(b + 0));
        *wy = (int32_t)(le16(b + 6) << 16 | le16(b + 4));
        return 1;
    }
    if (!rd(r, u->path + 0x0cu, b, 8)) return 0;
    uint32_t x = le32(b), y = le32(b + 4);
    if (x > 0x7fffu || y > 0x7fffu) return 0;
    *wx = (int32_t)(x << 16);
    *wy = (int32_t)(y << 16);
    return 1;
}

/* One stat from a unit's list; 0 when the unit has none of it. */
static int32_t unit_stat(const reader *r, uint32_t list, unsigned stat) {
    uint8_t head[0x50];
    if (!rd(r, list, head, sizeof head)) return 0;
    unsigned at = le32(head + 0x10) & 0x80000000u ? 0x48u : 0x24u;
    uint32_t stats = le32(head + at);
    uint32_t count = le16(head + at + 4);
    if (count > 512u) return 0;
    while (count) {
        uint8_t rows[32 * 8];
        uint32_t n = count < 32u ? count : 32u;
        if (!rd(r, stats, rows, n * 8u)) return 0;
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t id = le16(rows + i * 8u + 2u);
            if (id == stat) return (int32_t)le32(rows + i * 8u + 4u);
            if (id > stat) return 0; /* the list is sorted by id */
        }
        stats += n * 8u;
        count -= n;
    }
    return 0;
}

static uint8_t classify(const reader *r, const raw_unit *u) {
    uint32_t row = 0, flags = 0;
    switch (u->type) {
    case D2R_GAME_UNIT_PLAYER:
        return u->mode == PLAYER_MODE_DEATH || u->mode == PLAYER_MODE_DEAD
            ? D2R_GAME_ROLE_NONE : D2R_GAME_ROLE_PLAYER;
    case D2R_GAME_UNIT_MONSTER:
        if (u->mode == MONSTER_MODE_DEATH || u->mode == MONSTER_MODE_DEAD ||
            (u->flags & D2R_GAME_FLAG_DEAD) || !(u->flags & D2R_GAME_FLAG_SELECTABLE))
            return D2R_GAME_ROLE_NONE;
        if (u->flags & D2R_GAME_FLAG_ATTACKABLE) {
            /* What fights for the player is not a target: a hireling, or
             * anything carrying a non-zero alignment. */
            if ((u->flags & UNIT_FLAG_HIRELING) || unit_stat(r, u->stats, STAT_ALIGNMENT))
                return D2R_GAME_ROLE_NONE;
            return D2R_GAME_ROLE_ENEMY;
        }
        if (!rd32(r, u->data, &row) || !rd32(r, row + 0x0cu, &flags))
            return D2R_GAME_ROLE_NONE;
        return (flags & MONSTER_NPC) && (flags & MONSTER_INTERACT)
            ? D2R_GAME_ROLE_NPC : D2R_GAME_ROLE_NONE;
    case D2R_GAME_UNIT_OBJECT: {
        uint8_t selectable = 0;
        if (!(u->flags & D2R_GAME_FLAG_SELECTABLE) || !rd32(r, u->data, &row) ||
            !rd(r, row + 0xc4u + (u->mode < 8u ? u->mode : 7u), &selectable, 1))
            return D2R_GAME_ROLE_NONE;
        return selectable ? D2R_GAME_ROLE_OBJECT : D2R_GAME_ROLE_NONE;
    }
    case D2R_GAME_UNIT_ITEM:
        return u->mode == ITEM_MODE_GROUND || u->mode == ITEM_MODE_DROPPING
            ? D2R_GAME_ROLE_ITEM : D2R_GAME_ROLE_NONE;
    case D2R_GAME_UNIT_TILE:
        return D2R_GAME_ROLE_EXIT;
    default:
        return D2R_GAME_ROLE_NONE;
    }
}

/* What each belt key would drink. Returns 0, with nothing said about the
 * belt, unless the hero's whole list of items could be walked. */
static int read_belt(const reader *r, uint32_t inventory, uint8_t belt[4]) {
    uint8_t found[4] = {0};
    uint32_t at = 0;
    unsigned step = 0;
    if (!inventory || !rd32(r, inventory + 0x0cu, &at)) return 0;
    for (; at && step < ITEM_STEPS; ++step) {
        raw_unit u;
        uint8_t data[0x6c];
        uint32_t slot = 0;
        if (!read_unit(r, at, &u) || u.type != D2R_GAME_UNIT_ITEM || !rd(r, u.data, data, sizeof data))
            return 0;
        at = le32(data + 0x64);
        if (data[0x69] != ITEM_PAGE_BELT || !rd32(r, u.path + 0x0cu, &slot) || slot >= 4u) continue;
        found[slot] = u.klass >= ITEM_HEALING_FIRST && u.klass < ITEM_HEALING_FIRST + 5u ? D2R_GAME_BELT_LIFE
                    : u.klass >= ITEM_MANA_FIRST && u.klass < ITEM_MANA_FIRST + 5u ? D2R_GAME_BELT_MANA
                    : u.klass == ITEM_REJUV || u.klass == ITEM_FULL_REJUV ? D2R_GAME_BELT_BOTH
                    : D2R_GAME_BELT_OTHER;
    }
    if (at) return 0; /* longer than any hero's list: not a list */
    memcpy(belt, found, sizeof found);
    return 1;
}

static int16_t clamp16(int64_t v) {
    return (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
}
static uint32_t isqrt64(uint64_t v) {
    uint64_t r = 0, bit = UINT64_C(1) << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (uint32_t)r;
}

typedef struct view { int32_t x, y; } view;

static void place(d2r_game_unit *out, const raw_unit *u, int32_t wx, int32_t wy,
                  const view *v, const d2r_game_unit *hero) {
    out->id = u->id;
    out->klass = u->klass;
    out->mode = u->mode;
    out->flags = u->flags;
    out->type = (uint8_t)u->type;
    out->wx = wx;
    out->wy = wy;
    /* The game's projection: 16 px per sub-tile across, 8 down. */
    out->sx = clamp16((((int64_t)wx - wy) * 16 >> 16) - v->x);
    out->sy = clamp16((((int64_t)wx + wy) * 8 >> 16) - v->y);
    if (hero) {
        int64_t dx = (wx >> 16) - (hero->wx >> 16), dy = (wy >> 16) - (hero->wy >> 16);
        uint32_t d = isqrt64((uint64_t)(dx * dx + dy * dy));
        out->dist = (uint16_t)(d > 0xffffu ? 0xffffu : d);
    }
}

static void keep(d2r_game_snapshot *s, const d2r_game_unit *u) {
    if (s->unit_count < D2R_GAME_MAX_UNITS) {
        s->units[s->unit_count++] = *u;
        return;
    }
    ++s->dropped;
    if (u->role == D2R_GAME_ROLE_NONE) return;
    /* Full: something the player can act on is worth more than scenery. */
    for (unsigned i = D2R_GAME_MAX_UNITS; i-- > 0;)
        if (s->units[i].role == D2R_GAME_ROLE_NONE) { s->units[i] = *u; return; }
}

int d2r_game_snapshot_read(d2r_game_read_fn read, void *user, d2r_game_snapshot *out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (!read) return 0;
    reader r = {read, user};
    uint32_t w = 0, h = 0, hero_at = 0;
    if (rd32(&r, D2R_GAME_SCREEN_W, &w) && rd32(&r, D2R_GAME_SCREEN_H, &h) &&
        w >= 320u && w <= 4096u && h >= 200u && h <= 4096u) {
        out->screen_w = (uint16_t)w;
        out->screen_h = (uint16_t)h;
    }
    raw_unit hero;
    if (!rd32(&r, D2R_GAME_PLAYER_UNIT, &hero_at) || !read_unit(&r, hero_at, &hero) ||
        hero.type != D2R_GAME_UNIT_PLAYER)
        return 0;
    int32_t hx = 0, hy = 0;
    uint32_t vy = 0, vx = 0, cz = 0;
    if (!unit_position(&r, &hero, &hx, &hy) || !rd32(&r, D2R_GAME_VIEWPORT_Y, &vy) ||
        !rd32(&r, D2R_GAME_VIEWPORT_X, &vx) || !rd32(&r, D2R_GAME_CAMERA_Z, &cz))
        return 0;
    view v = {(int32_t)vx - (int32_t)cz, (int32_t)vy};
    place(&out->hero, &hero, hx, hy, &v, NULL);
    out->hero.role = D2R_GAME_ROLE_PLAYER;
    out->in_game = 1;

    uint8_t table[D2R_GAME_UI_COUNT * 4];
    if (rd(&r, D2R_GAME_UI_TABLE, table, sizeof table))
        for (unsigned i = 0; i < D2R_GAME_UI_COUNT; ++i)
            if (le32(table + i * 4u)) out->ui |= D2R_GAME_UI_BIT(i);
    uint8_t hover[0x20];
    if (rd(&r, D2R_GAME_HOVER_BLOCK, hover, sizeof hover) && le32(hover + 0x1c)) {
        out->hover_active = 1;
        out->hover_id = le32(hover);
        out->hover_type = (uint8_t)le32(hover + 0x14);
    }
    uint32_t value = 0;
    if (rd32(&r, D2R_GAME_MOUSE_X, &value)) out->mouse_x = (int32_t)value;
    if (rd32(&r, D2R_GAME_MOUSE_Y, &value)) out->mouse_y = (int32_t)value;
    if (rd32(&r, hero.inventory + 0x20u, &value)) out->cursor_item = value != 0;
    out->belt_known = (uint8_t)read_belt(&r, hero.inventory, out->belt);
    if (rd32(&r, D2R_GAME_HOVER_ITEM, &value)) out->hover_item = value != 0;
    if (rd32(&r, D2R_GAME_PANEL_SIDE, &value) && value <= D2R_GAME_SIDE_BOTH)
        out->panel_side = (uint8_t)value;
    uint32_t room = 0, map_room = 0, area = 0;
    if (rd32(&r, hero.path + 0x1cu, &room) && rd32(&r, room + 0x10u, &map_room) &&
        rd32(&r, map_room + 0x58u, &area) && rd32(&r, area + 0x1d0u, &value) && value < 0x400u)
        out->level = (uint16_t)value;

    static const uint8_t types[] = {D2R_GAME_UNIT_MONSTER, D2R_GAME_UNIT_ITEM,
        D2R_GAME_UNIT_OBJECT, D2R_GAME_UNIT_TILE, D2R_GAME_UNIT_PLAYER};
    for (unsigned t = 0; t < sizeof types; ++t) {
        uint8_t heads[UNIT_BUCKETS * 4];
        if (!rd(&r, D2R_GAME_UNIT_TABLES + types[t] * (UNIT_BUCKETS * 4u), heads, sizeof heads))
            continue;
        for (unsigned b = 0; b < UNIT_BUCKETS; ++b) {
            uint32_t at = le32(heads + b * 4u);
            for (unsigned step = 0; at && step < BUCKET_STEPS; ++step) {
                raw_unit u;
                int32_t wx, wy;
                if (!read_unit(&r, at, &u) || u.type != types[t]) break;
                at = u.next;
                if (u.type == D2R_GAME_UNIT_PLAYER && u.id == hero.id) continue;
                if (!unit_position(&r, &u, &wx, &wy)) continue;
                d2r_game_unit unit = {0};
                place(&unit, &u, wx, wy, &v, &out->hero);
                unit.role = classify(&r, &u);
                keep(out, &unit);
            }
        }
    }
    return 1;
}

int d2r_game_read_memory(void *memory, uint32_t addr, void *out, uint32_t len) {
    d2r_memory *mem = memory;
    if (!mem || !len || !d2r_mem_can_access(mem, addr, len, D2R_PROT_READ)) return 0;
    const void *host = d2r_mem_host_ptr(mem, addr, len);
    if (!host) return 0;
    memcpy(out, host, len);
    return 1;
}

void d2r_game_unit_aim(const d2r_game_unit *unit, int *x, int *y) {
    /* Measured: a standing figure answers the cursor from its feet to about
     * 90 px above them; things lying on the ground answer at their spot. */
    int up = 0;
    if (unit->type == D2R_GAME_UNIT_PLAYER || unit->type == D2R_GAME_UNIT_MONSTER) up = 30;
    else if (unit->type == D2R_GAME_UNIT_OBJECT || unit->type == D2R_GAME_UNIT_TILE) up = 10;
    if (x) *x = unit->sx;
    if (y) *y = unit->sy - up;
}

const d2r_game_unit *d2r_game_find(const d2r_game_snapshot *snapshot, unsigned type,
                                   uint32_t id) {
    if (!snapshot || !snapshot->in_game) return NULL;
    for (unsigned i = 0; i < snapshot->unit_count; ++i)
        if (snapshot->units[i].type == type && snapshot->units[i].id == id)
            return &snapshot->units[i];
    return NULL;
}

/* ---- target override ------------------------------------------------------- */

static _Atomic uint64_t g_target;         /* mode << 40 | type << 32 | id */
static _Atomic uint64_t g_target_answers;
static _Atomic int g_target_unnamed;      /* the lab's: units are left to the cursor */

static uint64_t target_word(d2r_game_target_mode mode, unsigned type, uint32_t id) {
    if (mode != D2R_GAME_TARGET_UNIT) return (uint64_t)(mode == D2R_GAME_TARGET_NOTHING) << 40;
    if (type >= D2R_GAME_UNIT_TYPES) return 0;
    return (uint64_t)D2R_GAME_TARGET_UNIT << 40 | (uint64_t)type << 32 | id;
}

/* The unit the game itself holds under (type, id): the lookup its own
 * FindUnit does, minus the checks against the cursor. */
static uint32_t live_unit(d2r_memory *mem, unsigned type, uint32_t id) {
    reader r = {d2r_game_read_memory, mem};
    uint32_t at = 0;
    if (!rd32(&r, D2R_GAME_UNIT_TABLES + type * (UNIT_BUCKETS * 4u) + (id & 127u) * 4u, &at))
        return 0;
    for (unsigned step = 0; at && step < BUCKET_STEPS; ++step) {
        raw_unit u;
        if (!read_unit(&r, at, &u) || u.type != type) return 0;
        if (u.id == id) {
            if (type == D2R_GAME_UNIT_MONSTER &&
                (u.mode == MONSTER_MODE_DEATH || u.mode == MONSTER_MODE_DEAD))
                return 0;
            return at;
        }
        at = u.next;
    }
    return 0;
}

static int target_hook(d2r_cpu *c, void *user) {
    (void)user;
    uint64_t t = atomic_load_explicit(&g_target, memory_order_acquire);
    unsigned mode = (unsigned)(t >> 40) & 3u;
    if (mode == D2R_GAME_TARGET_CURSOR) return 0;
    if (mode == D2R_GAME_TARGET_UNIT && atomic_load_explicit(&g_target_unnamed, memory_order_relaxed)) return 0;
    uint32_t unit = 0;
    if (mode == D2R_GAME_TARGET_UNIT)
        unit = live_unit(c->mem, (unsigned)(t >> 32) & 0xffu, (uint32_t)t);
    /* The whole of GetSelectedUnit as its callers see it: the answer in EAX
     * and the return address gone from the stack. */
    d2r_reg_put(c, D2R_REG_EAX, 4, unit);
    d2r_reg_put(c, D2R_REG_ESP, 4, (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4) + 4u);
    atomic_fetch_add_explicit(&g_target_answers, 1, memory_order_relaxed);
    return 1;
}

int d2r_game_target_install(void) {
    atomic_store(&g_target, 0);
    return d2r_guest_hook_set(D2R_GAME_SELECTED_UNIT, target_hook, NULL);
}
void d2r_game_target_named(int named) {
    atomic_store(&g_target_unnamed, !named);
}
void d2r_game_target_uninstall(void) {
    atomic_store(&g_target, 0);
    (void)d2r_guest_hook_set(D2R_GAME_SELECTED_UNIT, NULL, NULL);
}
void d2r_game_target_set(d2r_game_target_mode mode, unsigned type, uint32_t id) {
    atomic_store_explicit(&g_target, target_word(mode, type, id), memory_order_release);
}
d2r_game_target_mode d2r_game_target_get(unsigned *type, uint32_t *id) {
    uint64_t t = atomic_load_explicit(&g_target, memory_order_acquire);
    if (type) *type = (unsigned)(t >> 32) & 0xffu;
    if (id) *id = (uint32_t)t;
    return (d2r_game_target_mode)((t >> 40) & 3u);
}
int d2r_game_target_ready(void) {
    return d2r_guest_hook_calls(D2R_GAME_SELECTED_UNIT) != 0;
}
uint64_t d2r_game_target_answers(void) {
    return atomic_load_explicit(&g_target_answers, memory_order_relaxed);
}
void d2r_game_target_pack(d2r_game_target_mode mode, unsigned type, uint32_t id,
                          uint32_t *word0, uint32_t *word1) {
    uint64_t t = target_word(mode, type, id);
    if (word0) *word0 = (uint32_t)(t >> 32);
    if (word1) *word1 = (uint32_t)t;
}
void d2r_game_target_apply(uint32_t word0, uint32_t word1) {
    unsigned mode = (word0 >> 8) & 3u;
    d2r_game_target_set((d2r_game_target_mode)mode, word0 & 0xffu, word1);
}
