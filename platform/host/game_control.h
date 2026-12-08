/* game_control.h — what a host can know about, and tell, the running game.
 *
 * Diablo II 1.14d only: every address below belongs to that Game.exe.
 *
 *   snapshot  What is on screen: which interface layers are up, the hero, and
 *             each unit the client holds with its place on the picture and
 *             what it is to the player (enemy, townsperson, loot, something
 *             to operate). Nothing but reads of guest memory, through a
 *             callback, so the reader runs against a made-up image in tests.
 *             Take it on the guest thread where the game pumps messages
 *             (nothing moves then) and hand copies to other threads.
 *
 *   target    Which unit the game treats as "under the cursor". The game asks
 *             one function for it (0x00467a10) at every click and for every
 *             frame a button stays down. Built with
 *             `build_game.py --guest-hook 467a10` a host can answer that call
 *             by unit id, so a click reaches the unit the player meant even
 *             when its picture is a few pixels wide or hidden behind another.
 *             Without the hook point the override does nothing and
 *             d2r_game_target_ready() stays 0: aim the cursor instead.
 *
 * Everything here was measured on the running game through the headless
 * driver's `snap` and `target` commands (boot_probe.c): positions against the
 * game's own getters, each interface index by opening that screen, the roles
 * on townspeople, monsters, loot, the stash and a waypoint, and the override
 * by talking, operating, picking up and fighting with the cursor parked
 * somewhere else. What was not measured is marked.
 */
#ifndef D2R_GAME_CONTROL_H
#define D2R_GAME_CONTROL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- addresses (Game.exe 1.14d, image base 0x00400000) -------------------- */

#define D2R_GAME_PLAYER_UNIT     0x007a6a70u /* UnitAny *, 0 outside a game      */
#define D2R_GAME_UNIT_TABLES     0x007a5e70u /* [type][128] hash heads            */
#define D2R_GAME_UI_TABLE        0x007a27c0u /* 38 dwords, non-zero = shown       */
#define D2R_GAME_SCREEN_W        0x0071146cu
#define D2R_GAME_SCREEN_H        0x00711470u
#define D2R_GAME_VIEWPORT_Y      0x007a5208u /* Y first in memory                 */
#define D2R_GAME_VIEWPORT_X      0x007a520cu
#define D2R_GAME_CAMERA_Z        0x007a5214u
#define D2R_GAME_PANEL_SIDE      0x007a5210u /* D2R_GAME_SIDE_*                   */
#define D2R_GAME_MOUSE_Y         0x007a6aacu
#define D2R_GAME_MOUSE_X         0x007a6ab0u
#define D2R_GAME_HOVER_BLOCK     0x007a6a78u /* +0 id, +0x14 type, +0x1c active   */
#define D2R_GAME_HOVER_ITEM      0x007bcbf4u /* UnitAny * of the item pointed at  */
#define D2R_GAME_SELECTED_UNIT   0x00467a10u /* UnitAny *GetSelectedUnit(void)    */

/* Indices into the interface table. In the world with nothing open, 0x00 and
 * 0x15 are set, usually with 0x22 and 0x23. The pause menu clears 0x15. */
enum {
    D2R_GAME_UI_GAME = 0x00,
    D2R_GAME_UI_INVENTORY = 0x01,    /* right half                              */
    D2R_GAME_UI_CHARACTER = 0x02,    /* left half                               */
    D2R_GAME_UI_SKILL_PICKER = 0x03, /* the fly-out from either skill icon      */
    D2R_GAME_UI_SKILL_TREE = 0x04,   /* right half                              */
    D2R_GAME_UI_CHAT = 0x05,         /* the line Enter opens: text entry        */
    D2R_GAME_UI_NEW_STATS = 0x06,    /* the button a level brings, over the life
                                      * globe, while there are points to spend  */
    D2R_GAME_UI_NEW_SKILL = 0x07,    /* its twin over the mana globe            */
    D2R_GAME_UI_NPC_MENU = 0x08,     /* stays set under a shop                  */
    D2R_GAME_UI_ESC_MENU = 0x09,
    D2R_GAME_UI_AUTOMAP = 0x0a,
    D2R_GAME_UI_SHOP = 0x0c,         /* both halves                             */
    D2R_GAME_UI_ALT = 0x0d,          /* item labels shown (Alt held)            */
    D2R_GAME_UI_QUEST_LOG = 0x0f,    /* left half                               */
    D2R_GAME_UI_QUEST_BUTTON = 0x11, /* the "new quest entry" button, no panel  */
    D2R_GAME_UI_WAYPOINT = 0x14,
    D2R_GAME_UI_MINI_PANEL = 0x15,
    D2R_GAME_UI_STASH = 0x19,        /* both halves                             */
    D2R_GAME_UI_HELP = 0x21,
    D2R_GAME_UI_HELP_BUTTON = 0x22,  /* a new hero's Help button, over New Skill;
                                      * gone once the game menu has been open   */
    /* Not measured (no cube, hireling or second player in the test game);
     * the numbers are the modding community's for this table. */
    D2R_GAME_UI_KEY_CONFIG = 0x0b, D2R_GAME_UI_ANVIL = 0x0e, D2R_GAME_UI_PARTY = 0x16,
    D2R_GAME_UI_TRADE = 0x17, D2R_GAME_UI_MESSAGES = 0x18, D2R_GAME_UI_CUBE = 0x1a,
    D2R_GAME_UI_HIRELING = 0x24,
    D2R_GAME_UI_COUNT = 38
};
#define D2R_GAME_UI_BIT(index) (UINT64_C(1) << (index))

/* Which halves of the picture panels cover; the game moves the hero into the
 * free half (to a quarter of the width from its edge). */
enum { D2R_GAME_SIDE_NONE = 0, D2R_GAME_SIDE_RIGHT = 1, D2R_GAME_SIDE_LEFT = 2,
       D2R_GAME_SIDE_BOTH = 3 };

enum {
    D2R_GAME_UNIT_PLAYER = 0, D2R_GAME_UNIT_MONSTER = 1, D2R_GAME_UNIT_OBJECT = 2,
    D2R_GAME_UNIT_MISSILE = 3, D2R_GAME_UNIT_ITEM = 4, D2R_GAME_UNIT_TILE = 5,
    D2R_GAME_UNIT_TYPES = 6
};

/* What a unit is to the player. */
typedef enum d2r_game_role {
    D2R_GAME_ROLE_NONE = 0, /* scenery, a corpse, a companion: leave it alone  */
    D2R_GAME_ROLE_ENEMY,    /* attack                                          */
    D2R_GAME_ROLE_NPC,      /* talk                                            */
    D2R_GAME_ROLE_ITEM,     /* on the ground: pick up                          */
    D2R_GAME_ROLE_OBJECT,   /* chest, door, shrine, waypoint, stash: operate   */
    D2R_GAME_ROLE_EXIT,     /* stairs or a doorway to another area             */
    D2R_GAME_ROLE_PLAYER,   /* another player                                  */
    D2R_GAME_ROLE_COUNT
} d2r_game_role;
#define D2R_GAME_ROLE_BIT(role) (1u << (role))

/* What a belt key would drink: the potion at the bottom of its column. */
enum { D2R_GAME_BELT_EMPTY = 0, D2R_GAME_BELT_LIFE, D2R_GAME_BELT_MANA,
       D2R_GAME_BELT_BOTH,      /* a rejuvenation potion: life and mana       */
       D2R_GAME_BELT_OTHER };   /* anything else that fits a belt            */

/* Unit flags the roles rest on. The game sets SELECTABLE on what the cursor
 * can pick (townspeople, live monsters, loot on the ground, the stash) and
 * clears it at death; ATTACKABLE is on monsters and not on townspeople.
 * That is the client's copy of a unit, the one this reads and the one that
 * was measured. The server's copy is another matter: there a corpse that can
 * still be used keeps the bit (d2-recon's notes on the monsters' AI, see
 * docs/RELATED_PROJECTS.md), so the bit by itself is never taken for
 * "alive": death is the mode and DEAD. */
#define D2R_GAME_FLAG_SELECTABLE 0x00000002u
#define D2R_GAME_FLAG_ATTACKABLE 0x00000004u
#define D2R_GAME_FLAG_DEAD       0x00010000u

typedef struct d2r_game_unit {
    uint32_t id;
    uint32_t klass;      /* row in the game's table for this unit type          */
    uint32_t mode;
    uint32_t flags;      /* UnitAny +0xc4, D2R_GAME_FLAG_*                      */
    int32_t  wx, wy;     /* world position in sub-tiles, 16.16 fixed point      */
    int16_t  sx, sy;     /* where its feet are drawn, game pixels (may be off)  */
    uint16_t dist;       /* from the hero, sub-tiles, saturating                */
    uint8_t  type;       /* D2R_GAME_UNIT_*                                     */
    uint8_t  role;       /* d2r_game_role                                       */
} d2r_game_unit;

#define D2R_GAME_MAX_UNITS 192

typedef struct d2r_game_snapshot {
    uint32_t serial;         /* set by whoever publishes snapshots              */
    uint8_t  in_game;        /* a hero exists; nothing else is valid without it  */
    uint8_t  cursor_item;    /* the hero carries an item on the cursor          */
    uint8_t  hover_active;   /* the game sees a unit under the cursor           */
    uint8_t  hover_type;
    uint32_t hover_id;
    uint8_t  hover_item;     /* the cursor rests on an item in a panel           */
    uint8_t  panel_side;     /* D2R_GAME_SIDE_*                                 */
    uint16_t level;          /* area number the hero stands in, 0 if unknown    */
    uint16_t screen_w, screen_h;
    int32_t  mouse_x, mouse_y;
    uint64_t ui;             /* bit n set: interface layer n is shown           */
    uint8_t  belt[4];        /* D2R_GAME_BELT_*, by column (keys 1 to 4)        */
    uint8_t  belt_known;     /* the belt was read; without it `belt` says nothing */
    d2r_game_unit hero;
    uint16_t unit_count;
    uint16_t dropped;        /* units that did not fit                          */
    d2r_game_unit units[D2R_GAME_MAX_UNITS];
} d2r_game_snapshot;

/* Copy `len` bytes of guest memory at `addr`; 1 when all of it was readable. */
typedef int (*d2r_game_read_fn)(void *user, uint32_t addr, void *out, uint32_t len);

/* Fill `out` from the game. Returns 1 when a hero exists (out->in_game), else
 * 0 with `out` zeroed apart from the screen size. Never follows a pointer it
 * could not read, and stops walking a list after a fixed number of steps. */
int d2r_game_snapshot_read(d2r_game_read_fn read, void *user, d2r_game_snapshot *out);

/* A reader over the dispatcher's guest arena (the usual one). */
struct d2r_memory;
int d2r_game_read_memory(void *memory, uint32_t addr, void *out, uint32_t len);

/* Screen point a click on this unit should use when the cursor has to do the
 * choosing: the middle of what the game treats as the unit's picture. */
void d2r_game_unit_aim(const d2r_game_unit *unit, int *x, int *y);

/* Unit `id` of `type` in a snapshot, or NULL. */
const d2r_game_unit *d2r_game_find(const d2r_game_snapshot *snapshot, unsigned type,
                                   uint32_t id);

/* ---- target override ------------------------------------------------------- */

typedef enum d2r_game_target_mode {
    D2R_GAME_TARGET_CURSOR = 0, /* the game chooses by cursor, as it always did */
    D2R_GAME_TARGET_NOTHING,    /* no unit: a click means the ground under it   */
    D2R_GAME_TARGET_UNIT        /* this unit, wherever the cursor is            */
} d2r_game_target_mode;

/* Put the override in front of the game's own choice. 0 on success. Call
 * before the guest runs; harmless when the build has no hook point. */
int d2r_game_target_install(void);
void d2r_game_target_uninstall(void);
/* For looking at what naming a unit buys: with `named` 0 a press that names
 * a unit is left to the game's cursor again, while "no unit" (walking) goes
 * on being answered. The default is 1. */
void d2r_game_target_named(int named);
/* Any thread. Takes effect at the game's next question. A unit that no longer
 * exists, or a dead monster, answers as NOTHING. */
void d2r_game_target_set(d2r_game_target_mode mode, unsigned type, uint32_t id);
d2r_game_target_mode d2r_game_target_get(unsigned *type, uint32_t *id);
/* 1 once the game has asked through the hook point: the override works. */
int d2r_game_target_ready(void);
/* Questions answered by the override so far (not left to the game). */
uint64_t d2r_game_target_answers(void);

/* A target change as two 32-bit words, for hosts that queue it between input
 * messages so it applies in order with the clicks around it. */
void d2r_game_target_pack(d2r_game_target_mode mode, unsigned type, uint32_t id,
                          uint32_t *word0, uint32_t *word1);
void d2r_game_target_apply(uint32_t word0, uint32_t word1);

#ifdef __cplusplus
}
#endif
#endif /* D2R_GAME_CONTROL_H */
