/* ds1_test.c — correctness + robustness for the DS1 parser (d2r/ds1.h).
 *
 * Synthetic fixtures are hand-encoded here (every field written explicitly),
 * so the expected values are exact, not round-tripped through the same code:
 *   1. v3 classic: fixed 5-stream schema (Wall1,Floor1,Orient1,Subst,Shadow),
 *      v<7 orientation lookup folded, file list, objects
 *   2. v9: act, the 8 unknown bytes, 2 wall layers
 *   3. v12 + substitution type 1: substitution stream + 4-dword groups
 *      (v12 has no per-group "unknown"; v13 fixtures add it)
 *   3b. v13: 5-dword groups (unknown dword present)
 *   3c. v12 short group tail: count overstates the data (shipped
 *       trees.ds1 shape) -> missing dwords zero, parse still OK
 *   3d. v18 without the trailing NPC-count dword (shipped
 *       xtransition.ds1 shape) -> npc_count 0, parse OK
 *   4. v18: floor count 2, unknown2, NPC paths WITH actions (v>15), npc
 *      binding by (x,y) including the no-matching-object skip path
 *   5. v7: orientation lookup NOT applied
 *   6. malformed: truncation at EVERY byte offset, absurd counts, bad
 *      version, oversized grid, unterminated string — never crash
 *      (run under ASan/UBSan via make runtime)
 *
 * Real-asset smoke (skipped when run without arguments by `make runtime`):
 *   build/ds1_test FILE.ds1
 * prints version, dims, layer counts and an FNV-1a over every layer word in
 * schema order (cross-check target for tools/mapview.py).
 */
#include "d2r/ds1.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities
 * ------------------------------------------------------------------ */

typedef struct {
    uint8_t *buf;
    size_t   len, cap;
} vec;

static void vec_put(vec *v, const void *p, size_t n) {
    if (v->len + n > v->cap) {
        v->cap = (v->len + n) * 2 + 64;
        v->buf = (uint8_t *)realloc(v->buf, v->cap);
    }
    memcpy(v->buf + v->len, p, n);
    v->len += n;
}

static void vec_u32(vec *v, uint32_t x) {
    uint8_t b[4] = { (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)(x >> 16),
                     (uint8_t)(x >> 24) };
    vec_put(v, b, 4);
}

static void vec_i32(vec *v, int32_t x) { vec_u32(v, (uint32_t)x); }

static void vec_str(vec *v, const char *s) { vec_put(v, s, strlen(s) + 1); }

static void vec_zero(vec *v, size_t n) {
    static const uint8_t zeros[16] = { 0 };
    while (n) {
        size_t k = n < 16 ? n : 16;
        vec_put(v, zeros, k);
        n -= k;
    }
}

static void vec_free(vec *v) { free(v->buf); v->buf = NULL; v->len = v->cap = 0; }

/* A 2x2 grid of hand-picked words exercising every bitfield. */
static const uint32_t k_words[4] = {
    0xAB3A9567u, /* prop1=67 seq=15 unk1=2A style=33 unk2=0A hidden=1    */
    0x00001234u, /* prop1=34 seq=12                                     */
    0x7FFFFFFFu, /* all fields max, hidden=0                            */
    0x00000000u, /* empty cell                                          */
};

/* ------------------------------------------------------------------ *
 * 1. v3 classic
 * ------------------------------------------------------------------ */

static void test_v3(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 3);      /* version                                     */
    vec_i32(&f, 1);      /* width-1                                     */
    vec_i32(&f, 1);      /* height-1                                    */
    vec_i32(&f, 1);      /* file count                                  */
    vec_str(&f, "data\\global\\tiles\\a.dt1");
    /* fixed schema: Wall1, Floor1, Orient1, Subst, Shadow (2x2 each)     */
    for (int i = 0; i < 4; i++) vec_u32(&f, k_words[i]);        /* wall   */
    for (int i = 0; i < 4; i++) vec_u32(&f, 0x100 + (uint32_t)i); /* floor */
    for (int i = 0; i < 4; i++) vec_u32(&f, 5);   /* orient 5 -> lookup 3 */
    for (int i = 0; i < 4; i++) vec_u32(&f, 0x200 + (uint32_t)i); /* subst */
    for (int i = 0; i < 4; i++) vec_u32(&f, 0x300 + (uint32_t)i); /* shadow*/
    vec_i32(&f, 1);      /* object count                                */
    vec_i32(&f, 1);      /* type                                        */
    vec_i32(&f, 2);      /* id                                          */
    vec_i32(&f, 10);     /* x                                           */
    vec_i32(&f, 20);     /* y                                           */
    vec_i32(&f, 0);      /* flags                                       */

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d.version == 3 && d.width == 2 && d.height == 2);
    assert(d.file_count == 1 && d.files[0] &&
           strcmp(d.files[0], "data\\global\\tiles\\a.dt1") == 0);
    assert(d.wall_count == 1 && d.floor_count == 1);
    assert(d.subst_words && d.shadow_words);
    assert(d.object_count == 1);
    assert(d.objects[0].type == 1 && d.objects[0].id == 2 &&
           d.objects[0].x == 10 && d.objects[0].y == 20 && d.objects[0].flags == 0);
    assert(d.npc_count == 0 && d.subgroup_count == 0);

    /* wall word bitfields */
    assert(d2r_ds1_prop1(d.wall_words[0][0]) == 0x67);
    assert(d2r_ds1_sequence(d.wall_words[0][0]) == 0x15);
    assert(d2r_ds1_unknown1(d.wall_words[0][0]) == 0x2A);
    assert(d2r_ds1_style(d.wall_words[0][0]) == 0x33);
    assert(d2r_ds1_unknown2(d.wall_words[0][0]) == 0x0A);
    assert(d2r_ds1_hidden(d.wall_words[0][0]) == 1);
    assert(d2r_ds1_hidden(d.wall_words[0][1]) == 0);
    assert(d2r_ds1_prop1(d.wall_words[0][2]) == 0xFF);
    assert(d2r_ds1_sequence(d.wall_words[0][2]) == 0x3F);
    assert(d2r_ds1_style(d.wall_words[0][2]) == 0x3F);
    /* floors/subst/shadow verbatim */
    assert(d.floor_words[0][2] == 0x102);
    assert(d.subst_words[1] == 0x201);
    assert(d.shadow_words[3] == 0x303);
    /* v3 < 7: orientation byte 5 maps through the lookup to 3 */
    assert(d2r_ds1_orientation(d.orient_words[0][0]) == 3);

    d2r_ds1_free(&d);
    vec_free(&f);
    puts("ds1: v3 classic schema, bitfields, v<7 orientation lookup");
}

/* ------------------------------------------------------------------ *
 * 2. v9: act + 8 unknown bytes + 2 wall layers
 * ------------------------------------------------------------------ */

static void test_v9(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 9);
    vec_i32(&f, 1);      /* width-1 -> 2                                */
    vec_i32(&f, 0);      /* height-1 -> 1                               */
    vec_i32(&f, 1);      /* act (v8+)                                   */
    vec_i32(&f, 2);      /* file count (no subst type before v10)       */
    vec_str(&f, "b.dt1");
    vec_str(&f, "c.dt1");
    uint8_t unk8[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    vec_put(&f, unk8, 8); /* v9-13 unknown bytes                        */
    vec_i32(&f, 2);      /* wall count (v4+, no floor count before v16) */
    /* streams: W1 O1 W2 O2 F1 Shadow, 2 cells each                       */
    for (int s = 0; s < 6; s++)
        for (int i = 0; i < 2; i++) vec_u32(&f, (uint32_t)(0x1000u * (s + 1) + i));
    vec_i32(&f, 0);      /* object count (v3+)                          */

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d.version == 9 && d.act == 1 && d.substitution_type == 0);
    assert(d.width == 2 && d.height == 1);
    assert(d.file_count == 2 && !strcmp(d.files[1], "c.dt1"));
    assert(d.wall_count == 2 && d.floor_count == 1);
    assert(d.wall_words[0][0] == 0x1000 && d.orient_words[0][1] == 0x2001);
    assert(d.wall_words[1][0] == 0x3000 && d.orient_words[1][1] == 0x4001);
    assert(d.floor_words[0][0] == 0x5000);
    assert(d.shadow_words[0] == 0x6000);
    assert(!d.subst_words); /* type 0: no substitution layer            */
    /* v9 >= 7: no lookup fold; orientation byte stays verbatim           */
    assert(d2r_ds1_orientation(d.orient_words[0][0]) == 0x00);
    assert(d2r_ds1_orientation(d.orient_words[0][1]) == 0x01);

    d2r_ds1_free(&d);
    vec_free(&f);
    puts("ds1: v9 act, 8 unknown bytes, two wall layers");
}

/* ------------------------------------------------------------------ *
 * 3. v12 + substitution type 1: subst stream + 4-dword groups
 * ------------------------------------------------------------------ */

static void test_v12_subst(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 12);
    vec_i32(&f, 0);      /* width-1 -> 1                                */
    vec_i32(&f, 0);      /* height-1 -> 1                               */
    vec_i32(&f, 2);      /* act                                         */
    vec_i32(&f, 1);      /* substitution type 1 -> subst layer + groups */
    vec_i32(&f, 0);      /* file count                                  */
    vec_zero(&f, 8);     /* v9-13 unknown bytes                         */
    vec_i32(&f, 1);      /* wall count                                  */
    /* streams: W1 O1 F1 Shadow Subst (1 cell each)                       */
    vec_u32(&f, 1); vec_u32(&f, 2); vec_u32(&f, 3);
    vec_u32(&f, 4); vec_u32(&f, 5);
    vec_i32(&f, 0);      /* object count                                */
    /* substitution groups: v12 entries are 4 dwords (x, y, w, h) — the
     * 5th "unknown" dword starts at v13 (OpenD2 DS1.cpp, Diablerie)      */
    vec_i32(&f, 2);      /* group count                                 */
    vec_i32(&f, 0); vec_i32(&f, 0); vec_i32(&f, 2); vec_i32(&f, 2);
    vec_i32(&f, 3); vec_i32(&f, 4); vec_i32(&f, 1); vec_i32(&f, 1);

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d.substitution_type == 1);
    assert(d.subst_words && d.subst_words[0] == 5);
    assert(d.subgroup_count == 2);
    assert(d.subgroups[0].x == 0 && d.subgroups[0].y == 0 &&
           d.subgroups[0].width == 2 && d.subgroups[0].height == 2 &&
           d.subgroups[0].unknown == 0); /* v12: no unknown dword        */
    assert(d.subgroups[1].x == 3 && d.subgroups[1].y == 4 &&
           d.subgroups[1].width == 1 && d.subgroups[1].height == 1 &&
           d.subgroups[1].unknown == 0);

    d2r_ds1_free(&d);
    vec_free(&f);
    puts("ds1: v12 substitution stream + 4-dword groups");
}

/* ------------------------------------------------------------------ *
 * 3b. v13 + substitution type 2: groups gain the 5th "unknown" dword
 * ------------------------------------------------------------------ */

static void test_v13_subst(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 13);
    vec_i32(&f, 0);      /* width-1 -> 1                                */
    vec_i32(&f, 0);      /* height-1 -> 1                               */
    vec_i32(&f, 0);      /* act                                         */
    vec_i32(&f, 2);      /* substitution type 2                         */
    vec_i32(&f, 0);      /* file count                                  */
    vec_zero(&f, 8);     /* v9-13 unknown bytes                         */
    vec_i32(&f, 1);      /* wall count                                  */
    /* streams: W1 O1 F1 Shadow Subst (1 cell each)                       */
    vec_u32(&f, 1); vec_u32(&f, 2); vec_u32(&f, 3);
    vec_u32(&f, 4); vec_u32(&f, 5);
    vec_i32(&f, 0);      /* object count                                */
    vec_i32(&f, 2);      /* group count                                 */
    vec_i32(&f, 0); vec_i32(&f, 0); vec_i32(&f, 2); vec_i32(&f, 2);
    vec_i32(&f, 9);      /* v13+: the unknown dword is present          */
    vec_i32(&f, 3); vec_i32(&f, 4); vec_i32(&f, 1); vec_i32(&f, 1);
    vec_i32(&f, 7);

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d.version == 13 && d.substitution_type == 2);
    assert(d.subgroup_count == 2);
    assert(d.subgroups[0].x == 0 && d.subgroups[0].width == 2 &&
           d.subgroups[0].unknown == 9);
    assert(d.subgroups[1].x == 3 && d.subgroups[1].y == 4 &&
           d.subgroups[1].unknown == 7);
    d2r_ds1_free(&d);
    vec_free(&f);
    puts("ds1: v13 groups carry the 5th unknown dword");
}

/* ------------------------------------------------------------------ *
 * 3c. v12 short group tail (trees.ds1 shape): count overstates the
 * data; missing dwords parse as zero instead of failing. Shipped
 * trees.ds1 declares 20 groups but stops 4 bytes into the 14th.
 * ------------------------------------------------------------------ */

static void test_v12_short_groups(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 12);
    vec_i32(&f, 0);
    vec_i32(&f, 0);
    vec_i32(&f, 0);      /* act                                         */
    vec_i32(&f, 1);      /* substitution type 1                         */
    vec_i32(&f, 0);      /* file count                                  */
    vec_zero(&f, 8);     /* v9-13 unknown bytes                         */
    vec_i32(&f, 1);      /* wall count                                  */
    vec_u32(&f, 1); vec_u32(&f, 2); vec_u32(&f, 3);
    vec_u32(&f, 4); vec_u32(&f, 5); /* W1 O1 F1 Shadow Subst, 1 cell     */
    vec_i32(&f, 0);      /* object count                                */
    vec_i32(&f, 3);      /* group count: 3 declared ...                 */
    vec_i32(&f, 0); vec_i32(&f, 6); vec_i32(&f, 3); vec_i32(&f, 3); /* g0 */
    vec_i32(&f, 5); vec_i32(&f, 6); vec_i32(&f, 3); vec_i32(&f, 3); /* g1 */
    vec_i32(&f, 11);     /* g2: only x present, then EOF (trees.ds1)    */

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d.subgroup_count == 3);
    assert(d.subgroups[0].x == 0 && d.subgroups[0].y == 6 &&
           d.subgroups[0].width == 3 && d.subgroups[0].height == 3);
    assert(d.subgroups[1].x == 5 && d.subgroups[1].y == 6);
    /* tail group: zero-filled like the engine's bounds-checked reads     */
    assert(d.subgroups[2].x == 11 && d.subgroups[2].y == 0 &&
           d.subgroups[2].width == 0 && d.subgroups[2].height == 0);
    d2r_ds1_free(&d);

    /* truncation at every byte offset: tolerant tail stays safe          */
    for (size_t cut = 0; cut <= f.len; cut++) {
        if (d2r_ds1_parse(&d, f.buf, cut) == D2R_DS1_OK) d2r_ds1_free(&d);
    }
    vec_free(&f);
    puts("ds1: v12 short group tail zero-fills (trees.ds1 shape)");
}

/* ------------------------------------------------------------------ *
 * 3d. v18 ending without the NPC-count dword (xtransition.ds1 shape:
 * walls=0, sub=0, EOF right after the object count) parses with
 * npc_count = 0.
 * ------------------------------------------------------------------ */

static void test_v18_no_npc_count(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 18);
    vec_i32(&f, 10);     /* width-1 -> 11                               */
    vec_i32(&f, 18);     /* height-1 -> 19                              */
    vec_i32(&f, 4);      /* act                                         */
    vec_i32(&f, 0);      /* substitution type 0: no subst layer/groups  */
    vec_i32(&f, 1);      /* file count                                  */
    vec_str(&f, "\\d2\\data\\global\\tiles\\rockclifffloor.dt1");
    vec_i32(&f, 0);      /* wall count 0 (xtransition.ds1)              */
    vec_i32(&f, 2);      /* floor count                                 */
    /* streams: F1 F2 Shadow, 11*19 = 209 cells each                      */
    for (int s = 0; s < 3; s++)
        for (size_t i = 0; i < 209; i++)
            vec_u32(&f, (uint32_t)(s * 209 + (int)i));
    vec_i32(&f, 0);      /* object count ... then EOF: no NPC count     */

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d.version == 18 && d.wall_count == 0 && d.floor_count == 2);
    assert(d.width == 11 && d.height == 19);
    assert(d.object_count == 0);
    assert(d.npc_count == 0); /* absent count dword reads as 0          */
    assert(d.subgroup_count == 0 && !d.subst_words && !d.wall_words[0]);
    assert(d.floor_words[0][208] == 208 && d.floor_words[1][0] == 209);
    d2r_ds1_free(&d);
    vec_free(&f);
    puts("ds1: v18 absent NPC-count dword parses as 0 (xtransition shape)");
}

/* ------------------------------------------------------------------ *
 * 4. v18: two floor layers, unknown2, NPC paths with actions
 * ------------------------------------------------------------------ */

static void test_v18(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 18);
    vec_i32(&f, 1);      /* width-1 -> 2                                */
    vec_i32(&f, 0);      /* height-1 -> 1                               */
    vec_i32(&f, 0);      /* act                                         */
    vec_i32(&f, 2);      /* substitution type 2                         */
    vec_i32(&f, 0);      /* file count                                  */
    vec_i32(&f, 1);      /* wall count                                  */
    vec_i32(&f, 2);      /* floor count (v16+)                          */
    /* streams: W1 O1 F1 F2 Shadow Subst (2 cells each)                   */
    for (int s = 0; s < 6; s++)
        for (int i = 0; i < 2; i++) vec_u32(&f, (uint32_t)(10 * (s + 1) + i));
    /* objects: one that will match the NPC's (x,y), one that won't       */
    vec_i32(&f, 2);      /* object count                                */
    vec_i32(&f, 1); vec_i32(&f, 100); vec_i32(&f, 4); vec_i32(&f, 5); vec_i32(&f, 0);
    vec_i32(&f, 2); vec_i32(&f, 101); vec_i32(&f, 8); vec_i32(&f, 8); vec_i32(&f, 3);
    /* substitution groups (v18: u32 unknown2 first)                      */
    vec_u32(&f, 0xDEAD); /* unknown2                                    */
    vec_i32(&f, 1);      /* group count                                 */
    vec_i32(&f, 0); vec_i32(&f, 0); vec_i32(&f, 1); vec_i32(&f, 1); vec_i32(&f, 0);
    /* NPCs (v15+): paths have actions (v16+)                             */
    vec_i32(&f, 2);      /* npc count                                   */
    /* npc 0: no matching object -> same bytes, parser skips by stride    */
    vec_i32(&f, 1);      /* path count                                  */
    vec_i32(&f, 99); vec_i32(&f, 99); /* x,y (no object there)           */
    vec_i32(&f, 1); vec_i32(&f, 2); vec_i32(&f, 3); /* x,y,action        */
    /* npc 1: matches object 0 at (4,5)                                   */
    vec_i32(&f, 2);      /* path count                                  */
    vec_i32(&f, 4); vec_i32(&f, 5); /* x,y                                */
    vec_i32(&f, 10); vec_i32(&f, 11); vec_i32(&f, 12); /* path 0 + action */
    vec_i32(&f, 13); vec_i32(&f, 14); vec_i32(&f, 15); /* path 1 + action */

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d.version == 18 && d.wall_count == 1 && d.floor_count == 2);
    assert(d.floor_words[0][1] == 31 && d.floor_words[1][0] == 40);
    assert(d.subst_words && d.subst_words[0] == 60);
    assert(d.object_count == 2);
    assert(d.subgroup_count == 1);
    assert(d.npc_count == 2);
    /* npc 0 (unbound) still consumed exactly, with its point+action      */
    assert(d.npcs[0].x == 99 && d.npcs[0].y == 99);
    assert(d.npcs[0].path_count == 1);
    assert(d.npcs[0].paths[0].x == 1 && d.npcs[0].paths[0].y == 2 &&
           d.npcs[0].paths[0].action == 3);
    /* npc 1: matches object 0's (4,5)                                    */
    assert(d.npcs[1].x == 4 && d.npcs[1].y == 5);
    assert(d.npcs[1].path_count == 2);
    assert(d.npcs[1].paths[0].x == 10 && d.npcs[1].paths[0].y == 11 &&
           d.npcs[1].paths[0].action == 12);
    assert(d.npcs[1].paths[1].x == 13 && d.npcs[1].paths[1].y == 14 &&
           d.npcs[1].paths[1].action == 15);

    d2r_ds1_free(&d);
    vec_free(&f);
    puts("ds1: v18 floor layers, unknown2, NPC paths with actions");
}

/* ------------------------------------------------------------------ *
 * 5. v7: no orientation lookup; v15: paths without actions
 * ------------------------------------------------------------------ */

static void test_v7_v15(void) {
    vec f = { 0, 0, 0 };
    vec_i32(&f, 7);
    vec_i32(&f, 0);
    vec_i32(&f, 0);
    vec_i32(&f, 0);      /* file count                                  */
    vec_i32(&f, 1);      /* wall count                                  */
    vec_u32(&f, 1);      /* W1                                          */
    vec_u32(&f, 5);      /* O1: raw 5 must stay 5 (v7 >= 7: no lookup)  */
    vec_u32(&f, 2);      /* F1                                          */
    vec_u32(&f, 3);      /* Shadow                                      */
    vec_i32(&f, 0);      /* object count                                */

    d2r_ds1 d;
    assert(d2r_ds1_parse(&d, f.buf, f.len) == D2R_DS1_OK);
    assert(d2r_ds1_orientation(d.orient_words[0][0]) == 5);
    assert(d.npc_count == 0); /* v7 < 15: no NPC section                 */
    d2r_ds1_free(&d);
    vec_free(&f);

    /* v15: NPC paths present but WITHOUT action dwords                   */
    vec g = { 0, 0, 0 };
    vec_i32(&g, 15);
    vec_i32(&g, 0);
    vec_i32(&g, 0);
    vec_i32(&g, 1);      /* act (v8+)                                   */
    vec_i32(&g, 0);      /* substitution type (v10+)                    */
    vec_i32(&g, 0);      /* file count                                  */
    vec_i32(&g, 1);      /* wall count                                  */
    vec_u32(&g, 1);      /* W1 */ vec_u32(&g, 2); /* O1                */
    vec_u32(&g, 3);      /* F1 */ vec_u32(&g, 4); /* Shadow            */
    vec_i32(&g, 1);      /* object count                                */
    vec_i32(&g, 1); vec_i32(&g, 1); vec_i32(&g, 7); vec_i32(&g, 8); vec_i32(&g, 0);
    vec_i32(&g, 1);      /* npc count                                   */
    vec_i32(&g, 1);      /* path count                                  */
    vec_i32(&g, 7); vec_i32(&g, 8); /* binds to the object               */
    vec_i32(&g, 30); vec_i32(&g, 31); /* x,y only, no action (v15)      */

    assert(d2r_ds1_parse(&d, g.buf, g.len) == D2R_DS1_OK);
    assert(d.npc_count == 1 && d.npcs[0].path_count == 1);
    assert(d.npcs[0].paths[0].x == 30 && d.npcs[0].paths[0].y == 31 &&
           d.npcs[0].paths[0].action == 0);
    d2r_ds1_free(&d);
    vec_free(&g);
    puts("ds1: v7 keeps raw orientations; v15 paths without actions");
}

static void put32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (8u * i));
}

/* ------------------------------------------------------------------ *
 * 6. malformed input
 * ------------------------------------------------------------------ */

static void test_malformed(void) {
    /* reuse the v18 fixture */
    vec f = { 0, 0, 0 };
    vec_i32(&f, 18);
    vec_i32(&f, 1);
    vec_i32(&f, 0);
    vec_i32(&f, 0);      /* act (v8+)                                   */
    vec_i32(&f, 2);      /* substitution type 2                         */
    vec_i32(&f, 1);      /* file count                                  */
    vec_str(&f, "x.dt1");
    vec_i32(&f, 1);      /* walls                                       */
    vec_i32(&f, 1);      /* floors                                      */
    for (int s = 0; s < 6; s++) vec_u32(&f, (uint32_t)(s + 1));
    vec_i32(&f, 1);      /* objects                                     */
    vec_i32(&f, 1); vec_i32(&f, 1); vec_i32(&f, 0); vec_i32(&f, 0); vec_i32(&f, 0);
    vec_u32(&f, 0);      /* v18 unknown2                                */
    vec_i32(&f, 0);      /* group count                                 */
    vec_i32(&f, 1);      /* npc count                                   */
    vec_i32(&f, 1);      /* paths                                       */
    vec_i32(&f, 0); vec_i32(&f, 0); /* npc x,y                          */
    vec_i32(&f, 1); vec_i32(&f, 2); vec_i32(&f, 3); /* x,y,action       */

    d2r_ds1 d;
    /* version gates */
    assert(d2r_ds1_parse(&d, f.buf, 11) == D2R_DS1_ERR_TRUNCATED);
    {
        vec g = { 0, 0, 0 };
        vec_put(&g, f.buf, f.len);
        put32(g.buf + 0, 19); /* future version                          */
        assert(d2r_ds1_parse(&d, g.buf, g.len) == D2R_DS1_ERR_BAD_VERSION);
        put32(g.buf + 0, 0);
        assert(d2r_ds1_parse(&d, g.buf, g.len) == D2R_DS1_ERR_BAD_VERSION);
        put32(g.buf + 0, 18);
        put32(g.buf + 4, 0x7FFFFFFF); /* width huge                       */
        assert(d2r_ds1_parse(&d, g.buf, g.len) == D2R_DS1_ERR_BAD_SIZE);
        put32(g.buf + 4, 1);
        put32(g.buf + 8, 0x7FFFFFFF); /* height huge                      */
        assert(d2r_ds1_parse(&d, g.buf, g.len) == D2R_DS1_ERR_BAD_SIZE);
        put32(g.buf + 8, 0);
        put32(g.buf + 0x1E, 999); /* wall count absurd (after "x.dt1\0")  */
        assert(d2r_ds1_parse(&d, g.buf, g.len) == D2R_DS1_ERR_BAD_COUNT);
        /* unterminated file-list string: cut inside "x.dt1\0"          */
        assert(d2r_ds1_parse(&d, g.buf, 27) == D2R_DS1_ERR_STRING);
        vec_free(&g);
    }
    /* truncation at every byte offset: never crash, clean error or OK    */
    uint8_t *sub = (uint8_t *)malloc(f.len);
    for (size_t cut = 0; cut <= f.len; cut++) {
        memcpy(sub, f.buf, cut);
        int rc = d2r_ds1_parse(&d, sub, cut);
        if (rc == D2R_DS1_OK) d2r_ds1_free(&d);
        else assert(rc > D2R_DS1_OK && rc <= D2R_DS1_ERR_NOMEM);
    }
    free(sub);
    /* garble every byte: parse must stay safe */
    uint8_t *gar = (uint8_t *)malloc(f.len);
    for (size_t i = 0; i < f.len; i++) {
        memcpy(gar, f.buf, f.len);
        gar[i] = (uint8_t)(gar[i] ^ 0xFF);
        if (d2r_ds1_parse(&d, gar, f.len) == D2R_DS1_OK) d2r_ds1_free(&d);
    }
    free(gar);
    vec_free(&f);
    puts("ds1: malformed input (truncation+garble at every byte) handled");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke: build/ds1_test FILE.ds1
 * ------------------------------------------------------------------ */

static int smoke(int argc, char **argv) {
    (void)argc;
    const char *path = argv[1];
    uint8_t *bytes = NULL;
    size_t len = 0;
    d2r_ds1 d;
    int rc = d2r_ds1_from_file(&d, path, &bytes, &len);
    if (rc != D2R_DS1_OK) {
        fprintf(stderr, "smoke: %s: %s\n", path, d2r_ds1_errstr(rc));
        return 1;
    }
    printf("smoke ds1 %s: %zu bytes, version %d, %ux%u act=%d subst=%d\n",
           path, len, d.version, d.width, d.height, d.act,
           d.substitution_type);
    printf("  files=%u walls=%u floors=%u objects=%u subgroups=%u npcs=%u\n",
           d.file_count, d.wall_count, d.floor_count, d.object_count,
           d.subgroup_count, d.npc_count);
    for (uint32_t i = 0; i < d.file_count && i < 8; i++)
        printf("  ref[%u]: %s\n", i, d.files[i] ? d.files[i] : "(null)");

    /* FNV-1a over every layer word in schema order (matches mapview.py) */
    uint32_t h = 2166136261u;
    size_t cells = (size_t)d.width * d.height;
    unsigned streams = 0, nonzero = 0;
    for (uint32_t w = 0; w < d.wall_count; w++) {
        const uint32_t *grids[2] = { d.wall_words[w], d.orient_words[w] };
        for (int gi = 0; gi < 2; gi++) {
            for (size_t c = 0; c < cells; c++) {
                h ^= (uint8_t)(grids[gi][c]); h *= 16777619u;
                h ^= (uint8_t)(grids[gi][c] >> 8); h *= 16777619u;
                h ^= (uint8_t)(grids[gi][c] >> 16); h *= 16777619u;
                h ^= (uint8_t)(grids[gi][c] >> 24); h *= 16777619u;
                if (grids[gi][c]) nonzero++;
            }
            streams++;
        }
    }
    for (uint32_t fl = 0; fl < d.floor_count; fl++) {
        for (size_t c = 0; c < cells; c++) {
            uint32_t v = d.floor_words[fl][c];
            h ^= (uint8_t)v; h *= 16777619u;
            h ^= (uint8_t)(v >> 8); h *= 16777619u;
            h ^= (uint8_t)(v >> 16); h *= 16777619u;
            h ^= (uint8_t)(v >> 24); h *= 16777619u;
            if (v) nonzero++;
        }
        streams++;
    }
    for (int extra = 0; extra < 2; extra++) {
        const uint32_t *grid = extra ? d.subst_words : d.shadow_words;
        if (!grid) continue;
        for (size_t c = 0; c < cells; c++) {
            uint32_t v = grid[c];
            h ^= (uint8_t)v; h *= 16777619u;
            h ^= (uint8_t)(v >> 8); h *= 16777619u;
            h ^= (uint8_t)(v >> 16); h *= 16777619u;
            h ^= (uint8_t)(v >> 24); h *= 16777619u;
            if (v) nonzero++;
        }
        streams++;
    }
    printf("  layer streams=%u nonzero-cells=%u layerhash=%08x\n",
           streams, (unsigned)nonzero, h);
    d2r_ds1_free(&d);
    free(bytes);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2) return smoke(argc, argv);
    test_v3();
    test_v9();
    test_v12_subst();
    test_v13_subst();
    test_v12_short_groups();
    test_v18_no_npc_count();
    test_v18();
    test_v7_v15();
    test_malformed();
    puts("runtime ds1: PASS");
    return 0;
}
