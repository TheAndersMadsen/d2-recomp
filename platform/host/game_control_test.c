/* game_control_test.c — the state reader and the target override against a
 * made-up game image (no game data). `make test-game-control`. */
#include "game_control.h"

#include "d2r/address_space.h"
#include "d2r/cpu.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static d2r_memory *g_mem;

static void put32(uint32_t addr, uint32_t v) {
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    memcpy(d2r_mem_host_ptr(g_mem, addr, 4), b, 4);
}
static void put16(uint32_t addr, uint32_t v) {
    uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
    memcpy(d2r_mem_host_ptr(g_mem, addr, 2), b, 2);
}
static void put8(uint32_t addr, uint32_t v) {
    *(uint8_t *)d2r_mem_host_ptr(g_mem, addr, 1) = (uint8_t)v;
}

enum {
    ARENA = 0x00a00000, UNITS = 0x00900000, UNIT_STEP = 0x400,
    ROW_ENEMY = 0x00880000, ROW_NPC = 0x00880200, ROW_CRITTER = 0x00880400,
    ROW_CHEST = 0x00881000
};
static uint32_t g_next_unit = UNITS;

/* A unit at the head of its hash bucket; returns its address. Paths sit at
 * +0x100, stat lists at +0x200, inventories at +0x300 of the unit's block. */
static uint32_t unit(unsigned type, uint32_t klass, uint32_t id, uint32_t mode,
                     uint32_t flags, int x, int y) {
    uint32_t at = g_next_unit;
    g_next_unit += UNIT_STEP;
    uint32_t head = D2R_GAME_UNIT_TABLES + type * 512u + (id & 127u) * 4u;
    uint32_t old = 0;
    memcpy(&old, d2r_mem_host_ptr(g_mem, head, 4), 4);
    put32(at + 0x00, type);
    put32(at + 0x04, klass);
    put32(at + 0x0c, id);
    put32(at + 0x10, mode);
    put32(at + 0x2c, at + 0x100);
    put32(at + 0x5c, at + 0x200);
    put32(at + 0x60, at + 0x300);
    put32(at + 0xc4, flags);
    put32(at + 0xe4, old);
    put32(head, at);
    if (type == D2R_GAME_UNIT_PLAYER || type == D2R_GAME_UNIT_MONSTER) {
        put16(at + 0x102, (uint32_t)x);
        put16(at + 0x106, (uint32_t)y);
    } else {
        put32(at + 0x10c, (uint32_t)x);
        put32(at + 0x110, (uint32_t)y);
    }
    return at;
}
static void stat(uint32_t unit_at, unsigned index, unsigned id, int32_t value) {
    uint32_t list = unit_at + 0x200, rows = unit_at + 0x280;
    put32(list + 0x24, rows);
    put16(list + 0x28, index + 1u);
    put16(rows + index * 8u + 2u, id);
    put32(rows + index * 8u + 4u, (uint32_t)value);
}
static const d2r_game_unit *find(const d2r_game_snapshot *s, unsigned type, uint32_t id) {
    const d2r_game_unit *u = d2r_game_find(s, type, id);
    assert(u);
    return u;
}

static void test_snapshot(void) {
    static d2r_game_snapshot s;
    /* No hero: only the screen size is known. */
    put32(D2R_GAME_SCREEN_W, 640);
    put32(D2R_GAME_SCREEN_H, 480);
    assert(!d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s));
    assert(!s.in_game && s.screen_w == 640 && s.screen_h == 480 && !s.unit_count);
    assert(!d2r_game_snapshot_read(NULL, NULL, &s) && !s.screen_w);

    put32(ROW_ENEMY + 0x0c, 1u << 15);                       /* killable */
    put32(ROW_NPC + 0x0c, 1u << 8 | 1u << 9 | 1u << 10);     /* npc, interact, in town */
    put32(ROW_CRITTER + 0x0c, 1u << 8);                      /* npc, nothing to say */
    put8(ROW_CHEST + 0xc4 + 0, 1);                           /* closed: clickable */
    put8(ROW_CHEST + 0xc4 + 2, 0);                           /* opened: not */

    /* The hero stands at sub-tile (100.5, 200.25); the view is set so that
     * he is drawn at (320, 216), where a 640x480 game keeps him. */
    uint32_t hero = unit(D2R_GAME_UNIT_PLAYER, 1, 1, 1, 0, 100, 200);
    put16(hero + 0x100, 0x8000);
    put16(hero + 0x104, 0x4000);
    put32(D2R_GAME_PLAYER_UNIT, hero);
    int view_x = (100 * 16 + 8 - (200 * 16 + 4)) - 320, view_y = (300 * 8 + 6) - 216;
    put32(D2R_GAME_VIEWPORT_X, (uint32_t)(view_x + 77));
    put32(D2R_GAME_CAMERA_Z, 77);
    put32(D2R_GAME_VIEWPORT_Y, (uint32_t)view_y);
    put32(D2R_GAME_MOUSE_X, 123);
    put32(D2R_GAME_MOUSE_Y, 45);
    put32(D2R_GAME_UI_TABLE + D2R_GAME_UI_GAME * 4, 1);
    put32(D2R_GAME_UI_TABLE + D2R_GAME_UI_INVENTORY * 4, 1);
    put32(D2R_GAME_UI_TABLE + 37 * 4, 7);
    put32(D2R_GAME_HOVER_BLOCK + 0x00, 31);
    put32(D2R_GAME_HOVER_BLOCK + 0x14, D2R_GAME_UNIT_MONSTER);
    put32(D2R_GAME_HOVER_BLOCK + 0x1c, 1);

    uint32_t enemy = unit(D2R_GAME_UNIT_MONSTER, 5, 30, 1, 0x0f, 103, 204);
    put32(enemy + 0x14, enemy + 0x380);
    put32(enemy + 0x380, ROW_ENEMY);
    uint32_t npc = unit(D2R_GAME_UNIT_MONSTER, 148, 31, 1, 0x0b, 90, 200);
    put32(npc + 0x14, npc + 0x380);
    put32(npc + 0x380, ROW_NPC);
    uint32_t corpse = unit(D2R_GAME_UNIT_MONSTER, 5, 32, 12, 0x3001002d, 101, 201);
    put32(corpse + 0x14, corpse + 0x380);
    put32(corpse + 0x380, ROW_ENEMY);
    uint32_t hireling = unit(D2R_GAME_UNIT_MONSTER, 271, 33, 1, 0x20f, 101, 200);
    put32(hireling + 0x14, hireling + 0x380);
    put32(hireling + 0x380, ROW_ENEMY);
    /* A summoned ally: an enemy's table row, but aligned with the player.
     * Same bucket as the enemy (id 30 + 128), so the chain is walked. */
    uint32_t ally = unit(D2R_GAME_UNIT_MONSTER, 363, 158, 1, 0x0f, 100, 203);
    put32(ally + 0x14, ally + 0x380);
    put32(ally + 0x380, ROW_ENEMY);
    stat(ally, 0, 6, 100);
    stat(ally, 1, 172, 2);
    put32(ally + 0x200 + 0x10, 0x80000000u);     /* totals live at +0x48 */
    put32(ally + 0x200 + 0x48, ally + 0x280);
    put16(ally + 0x200 + 0x4c, 2);
    put16(ally + 0x200 + 0x28, 0);
    uint32_t critter = unit(D2R_GAME_UNIT_MONSTER, 149, 34, 1, 0x0b, 99, 199);
    put32(critter + 0x14, critter + 0x380);
    put32(critter + 0x380, ROW_CRITTER);
    uint32_t dying = unit(D2R_GAME_UNIT_MONSTER, 5, 35, 0, 0x0d, 99, 201);
    put32(dying + 0x14, dying + 0x380);
    put32(dying + 0x380, ROW_ENEMY);
    unit(D2R_GAME_UNIT_MONSTER, 152, 36, 1, 0x09, 99, 202);   /* a stroller: not selectable */
    unit(D2R_GAME_UNIT_MONSTER, 5, 37, 1, 0x0b, 98, 202);     /* selectable, no table row */

    uint32_t chest = unit(D2R_GAME_UNIT_OBJECT, 1, 40, 0, 0x30000002, 110, 190);
    put32(chest + 0x14, chest + 0x380);
    put32(chest + 0x380, ROW_CHEST);
    uint32_t opened = unit(D2R_GAME_UNIT_OBJECT, 1, 41, 2, 0x30000002, 111, 190);
    put32(opened + 0x14, opened + 0x380);
    put32(opened + 0x380, ROW_CHEST);
    uint32_t torch = unit(D2R_GAME_UNIT_OBJECT, 37, 42, 0, 0x30000001, 112, 190);
    put32(torch + 0x14, torch + 0x380);
    put32(torch + 0x380, ROW_CHEST);                           /* row says yes, flag no */
    unit(D2R_GAME_UNIT_ITEM, 529, 50, 3, 0x30000023, 100, 210);
    unit(D2R_GAME_UNIT_ITEM, 530, 51, 5, 0, 101, 210);
    unit(D2R_GAME_UNIT_ITEM, 531, 52, 0, 0x21, 0, 0);          /* in a bag */
    unit(D2R_GAME_UNIT_TILE, 4, 60, 0, 0, 120, 220);
    unit(D2R_GAME_UNIT_PLAYER, 3, 2, 1, 0, 105, 200);
    unit(D2R_GAME_UNIT_PLAYER, 3, 3, 17, 0, 106, 200);         /* a dead player */
    unit(D2R_GAME_UNIT_MISSILE, 9, 70, 1, 0, 100, 200);        /* never listed */

    assert(d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s));
    assert(s.in_game && s.screen_w == 640 && s.screen_h == 480);
    assert(s.hero.id == 1 && s.hero.type == D2R_GAME_UNIT_PLAYER);
    assert(s.hero.wx == (100 << 16 | 0x8000) && s.hero.wy == (200 << 16 | 0x4000));
    assert(s.hero.sx == 320 && s.hero.sy == 216);
    assert(s.ui == (D2R_GAME_UI_BIT(D2R_GAME_UI_GAME) |
                    D2R_GAME_UI_BIT(D2R_GAME_UI_INVENTORY) | D2R_GAME_UI_BIT(37)));
    assert(s.hover_active && s.hover_id == 31 && s.hover_type == D2R_GAME_UNIT_MONSTER);
    assert(s.mouse_x == 123 && s.mouse_y == 45 && !s.cursor_item && !s.hover_item);
    assert(s.unit_count == 18 && !s.dropped);
    assert(s.panel_side == D2R_GAME_SIDE_NONE && s.level == 0);

    const d2r_game_unit *u = find(&s, D2R_GAME_UNIT_MONSTER, 30);
    assert(u->role == D2R_GAME_ROLE_ENEMY && u->klass == 5 && u->mode == 1 && u->flags == 0x0f);
    assert(u->wx == 103 << 16 && u->wy == 204 << 16 && u->dist == 5);
    /* (103 - 204) * 16 and (103 + 204) * 8 against the same view. */
    assert(u->sx == (103 - 204) * 16 - view_x && u->sy == (103 + 204) * 8 - view_y);
    int ax = 0, ay = 0;
    d2r_game_unit_aim(u, &ax, &ay);
    assert(ax == u->sx && ay == u->sy - 30);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 31)->role == D2R_GAME_ROLE_NPC);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 31)->dist == 10);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 32)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 33)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 158)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 34)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 35)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 36)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 37)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_OBJECT, 40)->role == D2R_GAME_ROLE_OBJECT);
    assert(find(&s, D2R_GAME_UNIT_OBJECT, 41)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_OBJECT, 42)->role == D2R_GAME_ROLE_NONE);
    u = find(&s, D2R_GAME_UNIT_ITEM, 50);
    assert(u->role == D2R_GAME_ROLE_ITEM && u->wx == 100 << 16 && u->wy == 210 << 16);
    d2r_game_unit_aim(u, &ax, &ay);
    assert(ax == u->sx && ay == u->sy);
    assert(find(&s, D2R_GAME_UNIT_ITEM, 51)->role == D2R_GAME_ROLE_ITEM);
    assert(find(&s, D2R_GAME_UNIT_ITEM, 52)->role == D2R_GAME_ROLE_NONE);
    assert(find(&s, D2R_GAME_UNIT_TILE, 60)->role == D2R_GAME_ROLE_EXIT);
    assert(find(&s, D2R_GAME_UNIT_PLAYER, 2)->role == D2R_GAME_ROLE_PLAYER);
    assert(find(&s, D2R_GAME_UNIT_PLAYER, 3)->role == D2R_GAME_ROLE_NONE);
    assert(!d2r_game_find(&s, D2R_GAME_UNIT_PLAYER, 1));       /* the hero is not a unit */
    assert(!d2r_game_find(&s, D2R_GAME_UNIT_MISSILE, 70));
    assert(!d2r_game_find(NULL, 0, 0));

    /* The cursor carries an item; it rests on one in a panel. The inventory
     * covers the right half, and the hero stands in area 2. */
    put32(hero + 0x300 + 0x20, 0x00123456);
    put32(D2R_GAME_HOVER_ITEM, 0x00123456);
    put32(D2R_GAME_HOVER_BLOCK + 0x1c, 0);
    put32(D2R_GAME_PANEL_SIDE, D2R_GAME_SIDE_RIGHT);
    put32(hero + 0x100 + 0x1c, 0x00890000);                   /* path -> room */
    put32(0x00890000 + 0x10, 0x00890100);                     /* room -> map room */
    put32(0x00890100 + 0x58, 0x00890200);                     /* map room -> area */
    put32(0x00890200 + 0x1d0, 2);
    assert(d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s));
    assert(s.cursor_item && s.hover_item && !s.hover_active);
    assert(s.panel_side == D2R_GAME_SIDE_RIGHT && s.level == 2);
    put32(D2R_GAME_PANEL_SIDE, 7);                            /* not a side: ignored */
    assert(d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s) && !s.panel_side);
    put32(D2R_GAME_PANEL_SIDE, D2R_GAME_SIDE_NONE);

    /* Lists that loop or point nowhere end the walk, not the reader. */
    put32(enemy + 0xe4, enemy);
    put32(npc + 0xe4, 0x00000040);
    put32(chest + 0xe4, 0xfffffff0u);
    assert(d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s));
    assert(s.in_game && s.unit_count >= 64 && find(&s, D2R_GAME_UNIT_MONSTER, 31));
    put32(enemy + 0xe4, 0);
    put32(npc + 0xe4, 0);
    put32(chest + 0xe4, 0);

    /* More units than fit: scenery gives way to what can be acted on. */
    uint32_t mark = g_next_unit;
    g_next_unit = 0x00600000;                 /* clear of the game's globals */
    for (unsigned i = 0; i < D2R_GAME_MAX_UNITS; ++i)
        unit(D2R_GAME_UNIT_OBJECT, 2, 1000 + i, 0, 0, 100, 100);  /* no row: scenery */
    assert(g_next_unit <= 0x00640000);
    g_next_unit = mark;
    assert(d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s));
    assert(s.unit_count == D2R_GAME_MAX_UNITS && s.dropped == 18);
    assert(find(&s, D2R_GAME_UNIT_MONSTER, 30)->role == D2R_GAME_ROLE_ENEMY);
    assert(find(&s, D2R_GAME_UNIT_ITEM, 50) && find(&s, D2R_GAME_UNIT_OBJECT, 40));
    assert(find(&s, D2R_GAME_UNIT_TILE, 60) && find(&s, D2R_GAME_UNIT_PLAYER, 2));

    /* A hero pointer that is not a player unit is not a game. */
    put32(D2R_GAME_PLAYER_UNIT, enemy);
    assert(!d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s) && !s.in_game);
    put32(D2R_GAME_PLAYER_UNIT, 0x00000010);
    assert(!d2r_game_snapshot_read(d2r_game_read_memory, g_mem, &s));
    put32(D2R_GAME_PLAYER_UNIT, hero);
}

static uint32_t ask(d2r_cpu *cpu, int *answered) {
    d2r_reg_put(cpu, D2R_REG_ESP, 4, 0x00010000u);
    d2r_reg_put(cpu, D2R_REG_EAX, 4, 0xdeadbeefu);
    *answered = d2r_guest_hook_run(D2R_GAME_SELECTED_UNIT, cpu);
    /* An answer pops the return address; a pass leaves the stack alone. */
    assert(d2r_reg_get(cpu, D2R_REG_ESP, 4) == (*answered ? 0x00010004u : 0x00010000u));
    return (uint32_t)d2r_reg_get(cpu, D2R_REG_EAX, 4);
}

static void test_target(void) {
    static d2r_cpu cpu;
    cpu.mem = g_mem;
    int answered = 0;
    unsigned type = 9;
    uint32_t id = 9, w0 = 0, w1 = 0;

    d2r_guest_hook_reset();
    assert(!d2r_game_target_ready());
    assert(d2r_game_target_install() == 0);
    assert(d2r_game_target_get(&type, &id) == D2R_GAME_TARGET_CURSOR && !type && !id);
    assert(!d2r_game_target_ready());            /* the game has not asked yet */
    assert(ask(&cpu, &answered) == 0xdeadbeefu && !answered);
    assert(d2r_game_target_ready() && d2r_game_target_answers() == 0);

    d2r_game_target_set(D2R_GAME_TARGET_NOTHING, 3, 77);
    assert(d2r_game_target_get(&type, &id) == D2R_GAME_TARGET_NOTHING && !type && !id);
    assert(ask(&cpu, &answered) == 0 && answered);

    uint32_t enemy = 0, item = 0;
    memcpy(&enemy, d2r_mem_host_ptr(g_mem, D2R_GAME_UNIT_TABLES + 512u + 30u * 4u, 4), 4);
    memcpy(&item, d2r_mem_host_ptr(g_mem, D2R_GAME_UNIT_TABLES + 4u * 512u + 50u * 4u, 4), 4);
    assert(enemy && item);
    /* Id 158 shares the enemy's bucket and sits before it. */
    d2r_game_target_set(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 30);
    assert(d2r_game_target_get(&type, &id) == D2R_GAME_TARGET_UNIT && type == 1 && id == 30);
    uint32_t got = ask(&cpu, &answered);
    assert(answered && got != enemy);            /* the bucket head is the ally */
    uint32_t got_id = 0;
    memcpy(&got_id, d2r_mem_host_ptr(g_mem, got + 0x0c, 4), 4);
    assert(got_id == 30);
    d2r_game_target_set(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_ITEM, 50);
    assert(ask(&cpu, &answered) == item && answered);
    /* Gone, dead or dying: nothing, never a stale pointer. */
    d2r_game_target_set(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 999);
    assert(ask(&cpu, &answered) == 0 && answered);
    d2r_game_target_set(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 32);
    assert(ask(&cpu, &answered) == 0 && answered);
    d2r_game_target_set(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_MONSTER, 35);
    assert(ask(&cpu, &answered) == 0 && answered);
    d2r_game_target_set(D2R_GAME_TARGET_UNIT, 6, 30);          /* no such unit type */
    assert(d2r_game_target_get(NULL, NULL) == D2R_GAME_TARGET_CURSOR);
    assert(d2r_game_target_answers() == 6);

    /* A change carried between input messages. */
    d2r_game_target_pack(D2R_GAME_TARGET_UNIT, D2R_GAME_UNIT_OBJECT, 0x89abcdefu, &w0, &w1);
    d2r_game_target_apply(w0, w1);
    assert(d2r_game_target_get(&type, &id) == D2R_GAME_TARGET_UNIT && type == 2 &&
           id == 0x89abcdefu);
    d2r_game_target_pack(D2R_GAME_TARGET_NOTHING, 0, 0, &w0, &w1);
    d2r_game_target_apply(w0, w1);
    assert(d2r_game_target_get(NULL, NULL) == D2R_GAME_TARGET_NOTHING);
    d2r_game_target_pack(D2R_GAME_TARGET_CURSOR, 0, 0, &w0, &w1);
    assert(!w0 && !w1);
    d2r_game_target_apply(w0, w1);
    assert(ask(&cpu, &answered) == 0xdeadbeefu && !answered);

    d2r_game_target_set(D2R_GAME_TARGET_NOTHING, 0, 0);
    d2r_game_target_uninstall();
    assert(d2r_game_target_get(NULL, NULL) == D2R_GAME_TARGET_CURSOR);
    assert(ask(&cpu, &answered) == 0xdeadbeefu && !answered);
    d2r_guest_hook_reset();
}

int main(void) {
    g_mem = d2r_mem_create(ARENA);
    assert(g_mem);
    test_snapshot();
    test_target();
    d2r_mem_destroy(g_mem);
    puts("game control: PASS");
    return 0;
}
