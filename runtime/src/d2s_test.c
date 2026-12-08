/* d2r/d2s_test.c — tests for the .d2s parser/writer (runtime/src/d2s.c).
 *
 * All data is synthetic (no Blizzard bytes): a save is BUILT with our own
 * writer, re-parsed, field-compared, re-serialized byte-identically, then
 * corrupted, truncated and fuzzed. Field widths in the synthetic schema are
 * ItemStatCost facts (CSvBits / Save Bits / Save Add / Save Param Bits).
 *
 *   d2s_test                         self tests
 *   d2s_test FILE.d2s ISC.txt        parse a real save, print a digest
 *   d2s_test --smoke OUTDIR ISC.txt  write a synthetic save using the real
 *                                    ItemStatCost schema, re-read it,
 *                                    check the round trip, print a digest
 */
#include "d2r/d2s.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
static int g_checks = 0;

#define CHECK(cond, msg)                                                   \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__);         \
            g_fail++;                                                      \
        }                                                                  \
    } while (0)

/* ------------------------------------------------------------------ *
 * Synthetic schema
 * ------------------------------------------------------------------ */
/* id, csv_bits, csv_signed, val_shift, save_bits, save_param_bits, chain,
 * save_add */
static d2r_d2s_stat_def g_defs[] = {
    {   0, 10, 0, 0,  8,  0, 1,  32 }, /* strength */
    {   1, 10, 0, 0,  7,  0, 1,  32 }, /* energy */
    {   2, 10, 0, 0,  7,  0, 1,  32 }, /* dexterity */
    {   3, 10, 0, 0,  7,  0, 1,  32 }, /* vitality */
    {   4, 10, 0, 0,  0,  0, 1,   0 }, /* statpts */
    {   5,  8, 0, 0,  0,  0, 1,   0 }, /* newskills */
    {   6, 21, 0, 8,  0,  0, 1,   0 }, /* hitpoints (saved <<8) */
    {   7, 21, 0, 8,  9,  0, 1,  32 }, /* maxhp */
    {   8, 21, 0, 8,  0,  0, 1,   0 }, /* mana */
    {   9, 21, 0, 8,  8,  0, 1,  32 }, /* maxmana */
    {  10, 21, 0, 8,  0,  0, 1,   0 }, /* stamina */
    {  11, 21, 0, 8,  8,  0, 1,  32 }, /* maxstamina */
    {  12,  7, 0, 0,  0,  0, 1,   0 }, /* level */
    {  13, 32, 0, 0,  0,  0, 1,   0 }, /* experience */
    {  14, 25, 0, 0,  0,  0, 1,   0 }, /* gold */
    {  15, 25, 0, 0,  0,  0, 1,   0 }, /* goldbank */
    {  17,  0, 0, 0,  9,  0, 2,   0 }, /* item_maxdamage_percent (+18) */
    {  18,  0, 0, 0,  9,  0, 1,   0 }, /* item_mindamage_percent */
    {  31,  0, 0, 0, 11,  0, 1,  10 }, /* armorclass */
    {  54,  0, 0, 0,  8,  0, 3,   0 }, /* coldmindam (+55 +56) */
    {  55,  0, 0, 0,  9,  0, 1,   0 }, /* coldmaxdam */
    {  56,  0, 0, 0,  8,  0, 1,   0 }, /* coldlength */
    {  72,  0, 0, 0,  9,  0, 1,   0 }, /* durability */
    {  73,  0, 0, 0,  8,  0, 1,   0 }, /* maxdurability */
    { 107,  0, 0, 0,  3,  9, 1,   0 }, /* item_singleskill: skill param */
    { 204,  0, 0, 0, 16, 16, 1,   0 }, /* item_charged_skill */
    { 356,  0, 0, 0,  2,  0, 1,   0 }, /* questitemdifficulty */
};

static const d2r_d2s_stat_schema g_schema = {
    g_defs, sizeof(g_defs) / sizeof(g_defs[0])
};

/* Item db stand-in for Armor/Weapons/Misc/ItemTypes. */
static int db_lookup(void *ud, const char code[5], d2r_d2s_item_traits *out)
{
    (void)ud;
    if (!strcmp(code, "cap") || !strcmp(code, "lrg")) { out->armor = 1;     return 1; }
    if (!strcmp(code, "swd") || !strcmp(code, "7cr")) { out->weapon = 1;    return 1; }
    if (!strcmp(code, "jav")) { out->weapon = 1; out->stackable = 1;         return 1; }
    if (!strcmp(code, "tbk")) { out->tome = 1; out->stackable = 1;           return 1; }
    if (!strcmp(code, "bks") || !strcmp(code, "vip")) { out->quest = 1;     return 1; }
    return 0; /* amu, rin, gems: none of the optional fields */
}
static const d2r_d2s_item_db g_db = { NULL, db_lookup };

/* ------------------------------------------------------------------ *
 * Builders
 * ------------------------------------------------------------------ */
static d2r_d2s_item *new_items(uint32_t n)
{
    d2r_d2s_item *v = calloc(n, sizeof(*v));
    if (!v)
        abort();
    return v;
}

static void item_base(d2r_d2s_item *it, const char *code)
{
    memset(it, 0, sizeof(*it));
    it->socket_of = 0xFFFFFFFFu;
    snprintf(it->code, sizeof(it->code), "%s", code);
    it->version = 101;     /* 1.10+ item version */
    it->unk_bit39 = 1;
    it->identified = 1;
}

static void add_mod_to(d2r_d2s_mod **list, uint32_t *count, uint16_t id,
                       unsigned nvals, const uint32_t *param,
                       const uint32_t *raw)
{
    d2r_d2s_mod *arr = realloc(*list, (*count + 1) * sizeof(*arr));
    if (!arr)
        abort();
    *list = arr;
    memset(&arr[*count], 0, sizeof(arr[0]));
    arr[*count].id = id;
    arr[*count].nvals = (uint8_t)nvals;
    for (unsigned i = 0; i < nvals; i++) {
        arr[*count].param[i] = param ? param[i] : 0;
        arr[*count].raw[i] = raw[i];
    }
    (*count)++;
}

static void add_mod(d2r_d2s_item *it, uint16_t id, uint32_t v)
{
    add_mod_to(&it->mods, &it->mod_count, id, 1, NULL, &v);
}

static void build_doc(d2r_d2s_doc *doc)
{
    memset(doc, 0, sizeof(*doc));

    d2r_d2s_header *h = &doc->hdr;
    h->magic = 0xAA55AA55u;
    h->version = D2R_D2S_VERSION;
    snprintf(h->name, sizeof(h->name), "%s", "OracleHero");
    h->status = 0x20;           /* expansion */
    h->progression = 3;
    h->cls = 2;
    h->level = 42;
    h->timestamp = 1728000000u;
    h->difficulty[0] = 0x84;
    h->difficulty[1] = 0x02;
    h->map_id = 0xDEADBEEFu;
    h->merc_seed = 0x11223344u;
    h->merc_name_id = 17;
    h->merc_type = 2;
    h->merc_xp = 987654321u;
    for (unsigned i = 0; i < 64; i++)
        h->hotkeys[i] = (uint8_t)(i * 3 + 1);
    h->mouse_l = 1; h->mouse_r = 2; h->mouse_l_sw = 3; h->mouse_r_sw = 4;
    for (unsigned i = 0; i < 32; i++)
        h->menu_appearance[i] = (uint8_t)(i * 7);
    for (unsigned i = 0; i < 2; i++) {
        h->unknown_26[i] = (uint8_t)(0xA0 + i);
        h->unknown_29[i] = (uint8_t)(0xB0 + i);
        h->unknown_af[i] = (uint8_t)(0xC0 + i);
    }
    for (unsigned i = 0; i < 4; i++) {
        h->unknown_2c[i] = (uint8_t)(0xD0 + i);
        h->unknown_34[i] = (uint8_t)(0xE0 + i);
    }
    for (unsigned i = 0; i < 144; i++)
        h->unknown_bf[i] = (uint8_t)(i * 5 + 3);
    memcpy(h->quest_tag, "Woo!\x06\x00\x00\x00\x2a\x01", 10);
    for (unsigned d = 0; d < 3; d++)
        for (unsigned i = 0; i < D2R_D2S_QUEST_BLOCK; i++)
            h->quest[d][i] = (uint8_t)(i + d * 11);
    memcpy(h->waypoint_tag, "WS\x01\x00\x00\x00\x50\x00", 8);
    for (unsigned d = 0; d < 3; d++) {
        h->waypoint[d][0] = 0x02;
        h->waypoint[d][1] = 0x01;
        h->waypoint[d][2] = (uint8_t)(0x7F + d);
    }
    h->waypoint_trailer = 0x01;
    memcpy(h->npc_tag, "w4", 2);
    for (unsigned i = 0; i < D2R_D2S_NPC_BLOCK; i++)
        h->npc[i] = (uint8_t)(i * 2 + 1);

    {
        static const d2r_d2s_stat stats[] = {
            { 0, 55 },     { 1, 30 },      { 2, 44 },      { 3, 39 },
            { 4, 12 },     { 5, 3 },       { 6, 52275 },   { 7, 51200 },
            { 8, 25600 },  { 9, 25600 },   { 10, 20480 },  { 11, 20480 },
            { 12, 42 },    { 13, 358912345 }, { 14, 12345 }, { 15, 678901 },
        };
        doc->stat_count = sizeof(stats) / sizeof(stats[0]);
        doc->stats = malloc(sizeof(stats));
        if (!doc->stats)
            abort();
        memcpy(doc->stats, stats, sizeof(stats));
    }
    for (unsigned i = 0; i < D2R_D2S_SKILL_SLOTS; i++)
        doc->ch.skills[i] = (uint8_t)(i % 21);

    d2r_d2s_item *it;
    doc->item_count = 12;
    doc->items = new_items(doc->item_count);

    /* [0] simple amulet slot item with non-zero alignment padding */
    it = &doc->items[0];
    item_base(it, "amu");
    it->simple = 1;
    it->loc = D2R_D2S_LOC_EQUIPPED;
    it->equip_slot = 2;
    it->pad_bits = 0x5;

    /* [1] magic socketed armor, 2 gems inside ([2],[3]) */
    it = &doc->items[1];
    item_base(it, "cap");
    it->store = D2R_D2S_STORE_INV;
    it->x = 2; it->y = 3;
    it->uid = 0xCAFEBABEu;
    it->ilvl = 36;
    it->quality = D2R_D2S_Q_MAGIC;
    it->magic_prefix = 123;
    it->magic_suffix = 456;
    it->socketed = 1;
    it->total_sockets = 3;
    it->sockets_filled = 2;
    it->has_defense = 1;
    it->defense = 432;
    it->has_durability = 1;
    it->max_durability = 12;
    it->durability = 200;
    add_mod(it, 0, 37);              /* +5 str, raw (save add 32) */
    {
        uint32_t raw[3] = { 10, 20, 50 };
        add_mod_to(&it->mods, &it->mod_count, 54, 3, NULL, raw);
    }
    {
        uint32_t param[1] = { 301 }, raw[1] = { 3 };
        add_mod_to(&it->mods, &it->mod_count, 107, 1, param, raw);
    }
    for (unsigned g = 0; g < 2; g++) {
        it = &doc->items[2 + g];
        item_base(it, "gcv");
        it->simple = 1;
        it->loc = D2R_D2S_LOC_SOCKET;
        it->x = (uint8_t)g;
        it->socket_of = 1;
    }

    /* [4] personalized runeword sword, max_durability 0 (no current dur) */
    it = &doc->items[4];
    item_base(it, "swd");
    it->loc = D2R_D2S_LOC_EQUIPPED;
    it->equip_slot = 4;
    it->runeword = 1;
    it->runeword_id = 27;
    it->runeword_unk = 5;
    it->personalized = 1;
    snprintf(it->personal_name, sizeof(it->personal_name), "%s", "Booo radley");
    it->ilvl = 1;
    it->quality = D2R_D2S_Q_NORMAL;
    it->has_durability = 1;
    it->max_durability = 0;
    {
        uint32_t raw[2] = { 120, 200 };
        add_mod_to(&it->mods, &it->mod_count, 17, 2, NULL, raw);
        uint32_t p2[1] = { 0x1234 }, r2[1] = { 0xABCD };
        add_mod_to(&it->runeword_mods, &it->runeword_mod_count, 204, 1, p2, r2);
    }

    /* [5] ear */
    it = &doc->items[5];
    memset(it, 0, sizeof(*it));
    it->socket_of = 0xFFFFFFFFu;
    it->ear = 1;
    it->simple = 1;
    it->ear_class = 4;
    it->ear_level = 99;
    snprintf(it->ear_name, sizeof(it->ear_name), "%s", "Victim");
    it->store = D2R_D2S_STORE_STASH;
    it->version = 101;

    /* [6] stackable throwing weapon */
    it = &doc->items[6];
    item_base(it, "jav");
    it->store = D2R_D2S_STORE_INV;
    it->x = 9;
    it->ilvl = 90;
    it->quality = D2R_D2S_Q_SUPERIOR;
    it->superior_id = 4;
    it->has_durability = 1;
    it->max_durability = 4;
    it->durability = 3;
    it->has_quantity = 1;
    it->quantity = 321;
    it->timestamp_bit = 1;

    /* [7] tome: 5-bit field + quantity */
    it = &doc->items[7];
    item_base(it, "tbk");
    it->store = D2R_D2S_STORE_INV;
    it->y = 4;
    it->ilvl = 1;
    it->quality = D2R_D2S_Q_NORMAL;
    it->has_tome = 1;
    it->tome_bits = 13;
    it->has_quantity = 1;
    it->quantity = 20;

    /* [8] set item with two set lists (mask bits 0 and 2) */
    it = &doc->items[8];
    item_base(it, "lrg");
    it->ilvl = 50;
    it->quality = D2R_D2S_Q_SET;
    it->set_id = 99;
    it->has_defense = 1;
    it->defense = 77;
    it->has_durability = 1;
    it->max_durability = 60;
    it->durability = 41;
    it->set_list_mask = 0x05;
    add_mod(it, 7, 40);
    {
        uint32_t v = 19;
        add_mod_to(&it->set_mods[0], &it->set_mod_count[0], 9, 1, NULL, &v);
        v = 33;
        add_mod_to(&it->set_mods[2], &it->set_mod_count[2], 11, 1, NULL, &v);
    }

    /* [9] rare with 4 of 6 affix slots and pictures + class specific */
    it = &doc->items[9];
    item_base(it, "rin");
    it->ilvl = 77;
    it->quality = D2R_D2S_Q_RARE;
    it->rare_name1 = 12;
    it->rare_name2 = 200;
    it->rare_affix_present = 0x2D;
    it->rare_affix[0] = 1001; it->rare_affix[2] = 3; it->rare_affix[3] = 2047;
    it->rare_affix[5] = 512;
    it->has_pictures = 1;
    it->picture_id = 2;
    it->is_class_specific = 1;
    it->automagic_id = 1500;
    it->pad_bits = 0;

    /* [10] simple quest item with difficulty */
    it = &doc->items[10];
    item_base(it, "bks");
    it->simple = 1;
    it->has_quest_diff = 1;
    it->quest_diff = 2;
    it->store = D2R_D2S_STORE_CUBE;

    /* [11] unique, low-quality ids exercised elsewhere */
    it = &doc->items[11];
    item_base(it, "7cr");
    it->ilvl = 85;
    it->quality = D2R_D2S_Q_UNIQUE;
    it->unique_id = 4000;
    it->ethereal = 1;
    it->has_durability = 1;
    it->max_durability = 250;
    it->durability = 250;

    /* corpse with one low-quality item */
    {
        static const uint8_t unk[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
        memcpy(doc->corpse_unknown, unk, 12);
        doc->corpse_count = 1;
        doc->corpse_item_count = 1;
        doc->corpse_items = new_items(1);
        it = &doc->corpse_items[0];
        item_base(it, "swd");
        it->quality = D2R_D2S_Q_LOW;
        it->low_quality_id = 2;
        it->has_durability = 1;
        it->max_durability = 30;
        it->durability = 1;
    }

    /* merc: one simple item */
    doc->has_expansion_tail = 1;
    doc->merc_item_count = 1;
    doc->merc_items = new_items(1);
    item_base(&doc->merc_items[0], "amu");
    doc->merc_items[0].simple = 1;
    doc->merc_items[0].loc = D2R_D2S_LOC_EQUIPPED;

    /* golem: socketed sword + one gem */
    doc->has_golem = 1;
    doc->golem_item_count = 2;
    doc->golem_items = new_items(2);
    it = &doc->golem_items[0];
    item_base(it, "swd");
    it->quality = D2R_D2S_Q_NORMAL;
    it->socketed = 1;
    it->total_sockets = 1;
    it->sockets_filled = 1;
    it->has_durability = 1;
    it->max_durability = 10;
    it->durability = 10;
    it = &doc->golem_items[1];
    item_base(it, "gcv");
    it->simple = 1;
    it->loc = D2R_D2S_LOC_SOCKET;
    it->socket_of = 0;
}

static void free_built(d2r_d2s_doc *doc)
{
    /* Built docs use the same ownership rules as parsed ones. */
    d2r_d2s_free(doc);
}

/* ------------------------------------------------------------------ *
 * Comparison
 * ------------------------------------------------------------------ */
static int mods_eq(const d2r_d2s_mod *a, uint32_t na, const d2r_d2s_mod *b,
                   uint32_t nb)
{
    if (na != nb)
        return 0;
    for (uint32_t i = 0; i < na; i++) {
        if (a[i].id != b[i].id || a[i].nvals != b[i].nvals)
            return 0;
        for (unsigned k = 0; k < a[i].nvals; k++)
            if (a[i].param[k] != b[i].param[k] || a[i].raw[k] != b[i].raw[k])
                return 0;
    }
    return 1;
}

static int item_eq(const d2r_d2s_item *a, const d2r_d2s_item *b)
{
    if (strcmp(a->code, b->code) || a->simple != b->simple ||
        a->socketed != b->socketed || a->sockets_filled != b->sockets_filled ||
        a->loc != b->loc || a->equip_slot != b->equip_slot || a->x != b->x ||
        a->y != b->y || a->store != b->store || a->identified != b->identified ||
        a->ear != b->ear || a->starter != b->starter ||
        a->ethereal != b->ethereal || a->personalized != b->personalized ||
        a->runeword != b->runeword || a->picked_up != b->picked_up ||
        a->version != b->version || a->unk_bit39 != b->unk_bit39 ||
        a->pad_bits != b->pad_bits || a->socket_of != b->socket_of)
        return 0;
    if (a->ear && (a->ear_class != b->ear_class || a->ear_level != b->ear_level ||
                   strcmp(a->ear_name, b->ear_name)))
        return 0;
    if (a->has_quest_diff != b->has_quest_diff || a->quest_diff != b->quest_diff)
        return 0;
    if (a->simple)
        return 1;
    if (a->uid != b->uid || a->ilvl != b->ilvl || a->quality != b->quality ||
        a->has_pictures != b->has_pictures || a->picture_id != b->picture_id ||
        a->is_class_specific != b->is_class_specific ||
        a->automagic_id != b->automagic_id ||
        a->low_quality_id != b->low_quality_id ||
        a->superior_id != b->superior_id ||
        a->magic_prefix != b->magic_prefix ||
        a->magic_suffix != b->magic_suffix || a->set_id != b->set_id ||
        a->rare_name1 != b->rare_name1 || a->rare_name2 != b->rare_name2 ||
        a->rare_affix_present != b->rare_affix_present ||
        a->unique_id != b->unique_id || a->runeword_id != b->runeword_id ||
        a->runeword_unk != b->runeword_unk ||
        strcmp(a->personal_name, b->personal_name) ||
        a->has_tome != b->has_tome || a->tome_bits != b->tome_bits ||
        a->timestamp_bit != b->timestamp_bit ||
        a->has_defense != b->has_defense || a->defense != b->defense ||
        a->has_durability != b->has_durability ||
        a->max_durability != b->max_durability ||
        a->durability != b->durability || a->has_quantity != b->has_quantity ||
        a->quantity != b->quantity || a->total_sockets != b->total_sockets ||
        a->set_list_mask != b->set_list_mask)
        return 0;
    for (unsigned i = 0; i < 6; i++)
        if ((a->rare_affix_present >> i & 1) && a->rare_affix[i] != b->rare_affix[i])
            return 0;
    if (!mods_eq(a->mods, a->mod_count, b->mods, b->mod_count) ||
        !mods_eq(a->runeword_mods, a->runeword_mod_count, b->runeword_mods,
                 b->runeword_mod_count))
        return 0;
    for (unsigned i = 0; i < D2R_D2S_MAX_SET_LISTS; i++)
        if (!mods_eq(a->set_mods[i], a->set_mod_count[i], b->set_mods[i],
                     b->set_mod_count[i]))
            return 0;
    return 1;
}

static void cmp_items(const d2r_d2s_item *a, uint32_t na,
                      const d2r_d2s_item *b, uint32_t nb, const char *what)
{
    char msg[96];
    snprintf(msg, sizeof(msg), "%s: count %u vs %u", what, na, nb);
    CHECK(na == nb, msg);
    for (uint32_t i = 0; i < na && i < nb; i++) {
        snprintf(msg, sizeof(msg), "%s[%u] (%s) round trip", what, i, a[i].code);
        CHECK(item_eq(&a[i], &b[i]), msg);
    }
}

/* ------------------------------------------------------------------ *
 * Digest (cross-language / smoke output)
 * ------------------------------------------------------------------ */
static void emit_digest(const d2r_d2s_doc *doc)
{
    printf("DIGEST D2S2|name=%s|ver=%u|size=%u|cls=%u|lvl=%u|status=%02x|"
           "sum=%08x|stats=%u|items=%u|corpse=%u/%u|merc=%u|golem=%u/%u\n",
           doc->hdr.name, doc->hdr.version, doc->hdr.file_size, doc->hdr.cls,
           doc->hdr.level, doc->hdr.status, doc->hdr.checksum,
           doc->stat_count, doc->item_count, doc->corpse_count,
           doc->corpse_item_count, doc->merc_item_count, doc->has_golem,
           doc->golem_item_count);
    for (uint32_t i = 0; i < doc->item_count; i++) {
        const d2r_d2s_item *it = &doc->items[i];
        printf("  item %2u %-4s q=%u loc=%u store=%u xy=%u,%u%s%s mods=%u\n",
               i, it->ear ? "ear" : it->code, it->quality, it->loc, it->store,
               it->x, it->y, it->simple ? " simple" : "",
               it->socket_of != 0xFFFFFFFFu ? " socketed-child" : "",
               it->mod_count);
    }
}

/* ------------------------------------------------------------------ *
 * File helpers
 * ------------------------------------------------------------------ */
static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    long n;
    uint8_t *buf;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc(n > 0 ? (size_t)n + 1 : 1);
    if (!buf || n < 0 || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(buf);
        return NULL;
    }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

static int load_isc(const char *path, d2r_d2s_stat_def **defs,
                    d2r_d2s_stat_schema *schema)
{
    size_t len;
    uint32_t n;
    uint8_t *txt = read_file(path, &len);
    int rc;
    if (!txt) {
        printf("cannot read %s\n", path);
        return 1;
    }
    rc = d2r_d2s_schema_from_isc((const char *)txt, len, defs, &n);
    free(txt);
    if (rc) {
        printf("ItemStatCost parse failed: %s\n", d2r_d2s_errstr(rc));
        return 1;
    }
    schema->defs = *defs;
    schema->count = n;
    return 0;
}

static int run_digest(const char *path, const char *isc)
{
    d2r_d2s_stat_def *defs = NULL;
    d2r_d2s_stat_schema schema;
    d2r_d2s_doc doc;
    size_t len;
    uint8_t *buf;
    int rc;

    if (load_isc(isc, &defs, &schema))
        return 1;
    buf = read_file(path, &len);
    if (!buf) {
        printf("DIGEST-ERR open failed\n");
        free(defs);
        return 1;
    }
    /* No item db for a foreign save: real saves need a txt-backed db; the
     * digest still reports how far the stream parses. */
    rc = d2r_d2s_parse(buf, len, &schema, NULL, 1, &doc);
    if (rc)
        printf("DIGEST-ERR %s\n", d2r_d2s_errstr(rc));
    else
        emit_digest(&doc);
    d2r_d2s_free(&doc);
    free(buf);
    free(defs);
    return rc ? 1 : 0;
}

/* Real-schema smoke: build the synthetic save under the user's own
 * ItemStatCost widths, write it, read it back, re-save byte-identically. */
static int run_smoke(const char *outdir, const char *isc)
{
    d2r_d2s_stat_def *defs = NULL;
    d2r_d2s_stat_schema schema;
    d2r_d2s_doc doc, back = {0};
    char path[1024];
    size_t need = 0, written = 0, rlen = 0, w2 = 0;
    uint8_t *buf, *rbuf, *buf2;
    FILE *f;
    int rc;

    if (load_isc(isc, &defs, &schema))
        return 1;
    printf("ItemStatCost: %u ids; armorclass save_bits=%u add=%d; "
           "maxdurability=%u durability=%u; questitemdifficulty=%u; "
           "charged skill param=%u value=%u\n",
           schema.count, d2r_d2s_schema_find(&schema, 31)->save_bits,
           d2r_d2s_schema_find(&schema, 31)->save_add,
           d2r_d2s_schema_find(&schema, 73)->save_bits,
           d2r_d2s_schema_find(&schema, 72)->save_bits,
           d2r_d2s_schema_find(&schema, 356)
               ? d2r_d2s_schema_find(&schema, 356)->save_bits : 0,
           d2r_d2s_schema_find(&schema, 204)->save_param_bits,
           d2r_d2s_schema_find(&schema, 204)->save_bits);

    build_doc(&doc);
    rc = d2r_d2s_measure(&doc, &schema, &need);
    CHECK(rc == D2R_D2S_OK, rc ? d2r_d2s_errstr(rc) : "measure (real schema)");
    buf = malloc(need ? need : 1);
    if (!buf)
        abort();
    rc = d2r_d2s_save(&doc, &schema, buf, need, &written);
    CHECK(rc == D2R_D2S_OK && written == need, "save (real schema)");
    CHECK(d2r_d2s_fix_checksum(buf, written) == D2R_D2S_OK, "fix checksum");
    snprintf(path, sizeof(path), "%s/synthetic.d2s", outdir);
    f = fopen(path, "wb");
    CHECK(f && fwrite(buf, 1, written, f) == written, "write synthetic.d2s");
    if (f)
        fclose(f);

    rbuf = read_file(path, &rlen);
    CHECK(rbuf && rlen == written, "re-read synthetic.d2s");
    rc = rbuf ? d2r_d2s_parse(rbuf, rlen, &schema, &g_db, 1, &back)
              : D2R_D2S_ERR_ARG;
    CHECK(rc == D2R_D2S_OK, rc ? d2r_d2s_errstr(rc) : "parse (real schema)");
    if (rc == D2R_D2S_OK) {
        emit_digest(&back);
        buf2 = malloc(written);
        if (!buf2)
            abort();
        CHECK(d2r_d2s_save(&back, &schema, buf2, written, &w2) == D2R_D2S_OK &&
              w2 == written && memcmp(buf2, rbuf, written) == 0,
              "re-save byte-identical (real schema)");
        printf("smoke: %s %zu bytes, checksum %08x, round trip %s\n", path,
               written, back.hdr.checksum,
               (w2 == written && memcmp(buf2, rbuf, written) == 0) ? "identical"
                                                                   : "DIFFERS");
        free(buf2);
    }
    d2r_d2s_free(&back);
    free_built(&doc);
    free(rbuf);
    free(buf);
    free(defs);
    printf("d2s smoke: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

/* ------------------------------------------------------------------ *
 * Self tests
 * ------------------------------------------------------------------ */
static void test_checksum_vector(void)
{
    uint8_t b[20];
    uint64_t ref = 0;
    for (unsigned i = 0; i < sizeof(b); i++)
        b[i] = (uint8_t)(0xF0 + i * 13);
    /* independent formulation: 64-bit shift then fold the carry back */
    for (unsigned i = 0; i < sizeof(b); i++) {
        uint8_t v = (i >= 12 && i < 16) ? 0 : b[i];
        ref = ((ref << 1) & 0xFFFFFFFFu) | (ref >> 31);
        ref = (ref + v) & 0xFFFFFFFFu;
    }
    CHECK(d2r_d2s_checksum(b, sizeof(b)) == (uint32_t)ref, "checksum vector");
    /* the checksum field itself never contributes */
    b[13] ^= 0xFF;
    CHECK(d2r_d2s_checksum(b, sizeof(b)) == (uint32_t)ref,
          "checksum ignores 0x0C..0x0F");
    CHECK(d2r_d2s_checksum(NULL, 4) == 0, "checksum NULL");
}

static void test_isc_parse(void)
{
    static const char txt[] =
        "Stat\tID\tSend Other\tCSvSigned\tCSvBits\tValShift\tSave Bits\t"
        "Save Add\tSave Param Bits\t*eol\r\n"
        "strength\t0\t\t\t10\t\t8\t32\t\t0\r\n"
        "maxhp\t7\t\t\t21\t8\t9\t32\t\t0\r\n"
        "item_maxdamage_percent\t17\t\t\t\t\t9\t0\t\t0\r\n"
        "coldmindam\t54\t\t\t\t\t8\t\t\t0\r\n"
        "item_charged_skill\t204\t\t\t\t\t16\t\t16\t0\r\n"
        "signed\t300\t\t1\t12\t\t\t-5\t\t0\r\n"
        "\t\t\t\t\t\t\t\t\t\r\n";
    d2r_d2s_stat_def *defs = NULL;
    uint32_t n = 0;
    int rc = d2r_d2s_schema_from_isc(txt, sizeof(txt) - 1, &defs, &n);
    CHECK(rc == D2R_D2S_OK, "isc parse");
    if (rc)
        return;
    d2r_d2s_stat_schema s = { defs, n };
    CHECK(n == 301, "isc dense count = max id + 1");
    const d2r_d2s_stat_def *d = d2r_d2s_schema_find(&s, 7);
    CHECK(d && d->csv_bits == 21 && d->val_shift == 8 && d->save_bits == 9 &&
          d->save_add == 32 && d->chain == 1, "isc maxhp row");
    d = d2r_d2s_schema_find(&s, 17);
    CHECK(d && d->chain == 2 && d->save_bits == 9, "isc chain 17");
    d = d2r_d2s_schema_find(&s, 54);
    CHECK(d && d->chain == 3, "isc chain 54");
    d = d2r_d2s_schema_find(&s, 204);
    CHECK(d && d->save_param_bits == 16 && d->save_bits == 16, "isc param");
    d = d2r_d2s_schema_find(&s, 300);
    CHECK(d && d->csv_signed == 1 && d->csv_bits == 12 && d->save_add == -5,
          "isc signed/negative add");
    CHECK(d2r_d2s_schema_find(&s, 1) == NULL, "isc hole is absent");
    CHECK(d2r_d2s_schema_find(&s, 0x1FF) == NULL, "isc terminator id absent");
    free(defs);

    CHECK(d2r_d2s_schema_from_isc("ID\tfoo\n1\t2\n", 11, &defs, &n) ==
          D2R_D2S_ERR_SCHEMA, "isc missing columns rejected");
    CHECK(d2r_d2s_schema_from_isc("no newline", 10, &defs, &n) ==
          D2R_D2S_ERR_TRUNCATED, "isc no header line");
    CHECK(d2r_d2s_default_chain(57) == 3 && d2r_d2s_default_chain(48) == 2 &&
          d2r_d2s_default_chain(49) == 1, "default chains");
}

static uint8_t *save_doc(const d2r_d2s_doc *doc, size_t *len)
{
    size_t need = 0, w = 0;
    uint8_t *buf;
    if (d2r_d2s_measure(doc, &g_schema, &need) != D2R_D2S_OK)
        return NULL;
    buf = malloc(need);
    if (!buf)
        abort();
    if (d2r_d2s_save(doc, &g_schema, buf, need, &w) != D2R_D2S_OK || w != need) {
        free(buf);
        return NULL;
    }
    d2r_d2s_fix_checksum(buf, w);
    *len = w;
    return buf;
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void test_round_trip(void)
{
    d2r_d2s_doc doc, back;
    size_t len = 0;
    uint8_t *buf;
    int rc;

    build_doc(&doc);
    buf = save_doc(&doc, &len);
    CHECK(buf != NULL, "build -> save");
    if (!buf) {
        free_built(&doc);
        return;
    }

    /* header layout (krisives/d2s-format) */
    CHECK(rd32(buf) == 0xAA55AA55u, "magic @0x00");
    CHECK(rd32(buf + 0x04) == 96, "version @0x04");
    CHECK(rd32(buf + 0x08) == len, "file size @0x08");
    CHECK(rd32(buf + 0x0C) == d2r_d2s_checksum(buf, len), "checksum @0x0C");
    CHECK(memcmp(buf + 0x14, "OracleHero\0\0\0\0\0\0", 16) == 0, "name @0x14");
    CHECK(buf[0x2B] == 42 && buf[0x28] == 2, "level @0x2B, class @0x28");
    CHECK(memcmp(buf + 0x14F, "Woo!", 4) == 0, "quests @0x14F");
    CHECK(memcmp(buf + 0x279, "WS", 2) == 0, "waypoints @0x279");
    CHECK(buf[0x2C9] == 0x01, "waypoint trailer @0x2C9");
    CHECK(memcmp(buf + 0x2CA, "w4", 2) == 0 && buf[0x2CC] == 1 &&
          buf[0x2FC] == (uint8_t)(48 * 2 + 1), "npc @0x2CA..0x2FC");
    CHECK(memcmp(buf + 0x2FD, "gf", 2) == 0, "stats tag @765");
    CHECK(d2r_d2s_verify(buf, len) == D2R_D2S_OK, "verify");

    rc = d2r_d2s_parse(buf, len, &g_schema, &g_db, 1, &back);
    CHECK(rc == D2R_D2S_OK, rc ? d2r_d2s_errstr(rc) : "parse back");
    if (rc == D2R_D2S_OK) {
        CHECK(strcmp(back.hdr.name, "OracleHero") == 0, "name");
        CHECK(back.hdr.version == 96 && back.hdr.file_size == len, "ver/size");
        CHECK(back.hdr.level == 42 && back.hdr.cls == 2, "level/class");
        CHECK(back.hdr.map_id == 0xDEADBEEFu && back.hdr.merc_xp == 987654321u,
              "map id / merc xp");
        CHECK(memcmp(back.hdr.unknown_bf, doc.hdr.unknown_bf, 144) == 0,
              "unknown_bf");
        CHECK(memcmp(back.hdr.npc, doc.hdr.npc, D2R_D2S_NPC_BLOCK) == 0, "npc");
        CHECK(memcmp(back.hdr.waypoint, doc.hdr.waypoint, 72) == 0, "waypoints");
        CHECK(back.hdr.waypoint_trailer == 1, "trailer");
        {
            int same = back.stat_count == doc.stat_count;
            for (uint32_t i = 0; same && i < doc.stat_count; i++)
                same = back.stats[i].id == doc.stats[i].id &&
                       back.stats[i].value == doc.stats[i].value;
            CHECK(same, "stats");
        }
        CHECK(d2r_d2s_stat_find(&back, 13) &&
              d2r_d2s_stat_find(&back, 13)->value == 358912345, "stat_find");
        CHECK(d2r_d2s_stat_find(&back, 99) == NULL, "stat_find missing");
        CHECK(memcmp(back.ch.skills, doc.ch.skills, 30) == 0, "skills");
        cmp_items(doc.items, doc.item_count, back.items, back.item_count, "items");
        cmp_items(doc.corpse_items, doc.corpse_item_count, back.corpse_items,
                  back.corpse_item_count, "corpse");
        CHECK(memcmp(back.corpse_unknown, doc.corpse_unknown, 12) == 0,
              "corpse bytes");
        cmp_items(doc.merc_items, doc.merc_item_count, back.merc_items,
                  back.merc_item_count, "merc");
        cmp_items(doc.golem_items, doc.golem_item_count, back.golem_items,
                  back.golem_item_count, "golem");
        CHECK(back.has_expansion_tail && back.has_golem, "expansion tail");

        /* parsed doc re-saves byte-identically */
        size_t len2 = 0;
        uint8_t *buf2 = save_doc(&back, &len2);
        CHECK(buf2 && len2 == len && memcmp(buf, buf2, len) == 0,
              "re-save byte-identical");
        free(buf2);

        /* the item tail is exactly what the spec says: re-encode one bit */
        d2r_d2s_free(&back);
    }

    /* checksum mismatch: strict rejects, lenient parses */
    buf[0x20] ^= 0x01;
    rc = d2r_d2s_parse(buf, len, &g_schema, &g_db, 1, &back);
    CHECK(rc == D2R_D2S_ERR_CHECKSUM, "strict rejects bad checksum");
    d2r_d2s_free(&back);
    rc = d2r_d2s_parse(buf, len, &g_schema, &g_db, 0, &back);
    CHECK(rc == D2R_D2S_OK, "lenient parses bad checksum");
    d2r_d2s_free(&back);
    buf[0x20] ^= 0x01;

    /* version and size fields */
    buf[0x04] = 0x5C;
    d2r_d2s_fix_checksum(buf, len);
    CHECK(d2r_d2s_verify(buf, len) == D2R_D2S_ERR_VERSION, "version 92 rejected");
    buf[0x04] = 0x60;
    d2r_d2s_fix_checksum(buf, len);
    CHECK(d2r_d2s_verify(buf, len - 1) != D2R_D2S_OK, "short buffer rejected");

    /* schema missing an id used by the stream */
    {
        d2r_d2s_stat_schema small = { g_defs, 4 };
        rc = d2r_d2s_parse(buf, len, &small, &g_db, 1, &back);
        CHECK(rc == D2R_D2S_ERR_SCHEMA, "missing schema entry rejected");
        d2r_d2s_free(&back);
    }

    /* every truncation errors cleanly (also run under ASan) */
    {
        int errs = 0, total = 0;
        for (size_t cut = 0; cut < len; cut++) {
            rc = d2r_d2s_parse(buf, cut, &g_schema, &g_db, 0, &back);
            total++;
            if (rc != D2R_D2S_OK)
                errs++;
            d2r_d2s_free(&back);
        }
        CHECK(errs == total, "every truncation rejected");
    }

    /* bit-flip fuzz over the body: never crash, always freeable */
    {
        uint32_t seed = 12345;
        uint8_t *m = malloc(len);
        if (!m)
            abort();
        for (unsigned iter = 0; iter < 4000; iter++) {
            memcpy(m, buf, len);
            for (unsigned k = 0; k < 1 + iter % 4; k++) {
                seed = seed * 1103515245u + 12345u;
                size_t pos = D2R_D2S_HEADER_SIZE +
                             (seed >> 8) % (len - D2R_D2S_HEADER_SIZE);
                m[pos] ^= (uint8_t)(1u << ((seed >> 4) & 7));
            }
            rc = d2r_d2s_parse(m, len, &g_schema, &g_db, 0, &back);
            d2r_d2s_free(&back);
        }
        free(m);
        CHECK(1, "fuzz survived");
    }

    free(buf);
    free_built(&doc);
}

static void test_classic_minimal(void)
{
    d2r_d2s_doc d, back;
    size_t len = 0;
    uint8_t *buf;
    int rc;
    d2r_d2s_stat st[] = { { 12, 1 } };

    memset(&d, 0, sizeof(d));
    d.hdr.magic = 0xAA55AA55u;
    d.hdr.version = D2R_D2S_VERSION;
    snprintf(d.hdr.name, sizeof(d.hdr.name), "NewChar");
    memcpy(d.hdr.quest_tag, "Woo!\x06\x00\x00\x00\x2a\x01", 10);
    memcpy(d.hdr.waypoint_tag, "WS\x01\x00\x00\x00\x50\x00", 8);
    memcpy(d.hdr.npc_tag, "w4", 2);
    d.hdr.waypoint_trailer = 0x01;
    d.stats = st;
    d.stat_count = 1;

    buf = save_doc(&d, &len);
    CHECK(buf != NULL, "classic save");
    if (!buf)
        return;
    /* header + gf(2) + 9+7+9 bits -> 4 bytes + if(32) + JM(4) + corpse JM(4) */
    CHECK(len == D2R_D2S_HEADER_SIZE + 2 + 4 + 32 + 4 + 4, "classic length");
    rc = d2r_d2s_parse(buf, len, &g_schema, &g_db, 1, &back);
    CHECK(rc == D2R_D2S_OK, "classic parse");
    if (rc == D2R_D2S_OK)
        CHECK(back.stat_count == 1 && back.stats[0].value == 1 &&
              back.item_count == 0 && back.corpse_count == 0 &&
              !back.has_expansion_tail && back.merc_item_count == 0,
              "classic contents");
    d2r_d2s_free(&back);

    /* a trailing byte is rejected in strict mode */
    {
        uint8_t *b2 = malloc(len + 1);
        if (!b2)
            abort();
        memcpy(b2, buf, len);
        b2[len] = 0;
        b2[0x08] = (uint8_t)(len + 1);
        b2[0x09] = (uint8_t)((len + 1) >> 8);
        d2r_d2s_fix_checksum(b2, len + 1);
        rc = d2r_d2s_parse(b2, len + 1, &g_schema, &g_db, 1, &back);
        CHECK(rc == D2R_D2S_ERR_SIZE, "trailing byte rejected");
        d2r_d2s_free(&back);
        free(b2);
    }
    free(buf);

    /* classic + merc items is not a valid document */
    {
        d2r_d2s_item merc;
        size_t n;
        item_base(&merc, "amu");
        merc.simple = 1;
        d.merc_items = &merc;
        d.merc_item_count = 1;
        CHECK(d2r_d2s_measure(&d, &g_schema, &n) == D2R_D2S_ERR_ITEM,
              "classic merc rejected");
        d.merc_items = NULL;
        d.merc_item_count = 0;
    }

    /* expansion without a merc: "jf" directly followed by "kf" */
    d.hdr.status = 0x20;
    buf = save_doc(&d, &len);
    CHECK(buf && memcmp(buf + len - 5, "jfkf\0", 5) == 0, "jf kf no merc");
    if (buf) {
        rc = d2r_d2s_parse(buf, len, &g_schema, &g_db, 1, &back);
        CHECK(rc == D2R_D2S_OK && back.has_expansion_tail && !back.has_golem,
              "expansion no-merc parse");
        d2r_d2s_free(&back);
    }
    free(buf);
}

/* Focused boundary/checksum regressions (w12-saves): writer capacity and
 * argument checks, strict-mode truncation, checksum repair, mod-list cap,
 * writer structure validation. All synthetic, no format assumptions beyond
 * what the parser/writer already pin. */
static void modcap_doc(d2r_d2s_doc *d, uint32_t nmods)
{
    d2r_d2s_item *it;
    memset(d, 0, sizeof(*d));
    d->hdr.magic = 0xAA55AA55u;
    d->hdr.version = D2R_D2S_VERSION;
    snprintf(d->hdr.name, sizeof(d->hdr.name), "ModCap");
    memcpy(d->hdr.quest_tag, "Woo!\x06\x00\x00\x00\x2a\x01", 10);
    memcpy(d->hdr.waypoint_tag, "WS\x01\x00\x00\x00\x50\x00", 8);
    memcpy(d->hdr.npc_tag, "w4", 2);
    d->hdr.waypoint_trailer = 0x01;
    {
        d2r_d2s_stat *st = malloc(sizeof(*st));
        if (!st)
            abort();
        st->id = 12;
        st->value = 1;
        d->stats = st;
        d->stat_count = 1;
    }
    d->item_count = 1;
    d->items = new_items(1);
    it = &d->items[0];
    item_base(it, "amu"); /* not in the db: no optional fields */
    it->uid = 1;
    it->ilvl = 1;
    it->quality = D2R_D2S_Q_NORMAL;
    for (uint32_t i = 0; i < nmods; i++)
        add_mod(it, 0, i & 0xFF); /* strength, 8 stored bits */
}

static void test_boundaries(void)
{
    d2r_d2s_doc doc, back;
    size_t need = 0, w = 0;
    uint8_t *buf, *ref;
    int rc;

    build_doc(&doc);
    CHECK(d2r_d2s_measure(&doc, &g_schema, &need) == D2R_D2S_OK && need > 0,
          "measure for boundaries");
    buf = malloc(need);
    ref = malloc(need);
    if (!buf || !ref)
        abort();

    /* --- writer capacity / argument boundary --- */
    memset(buf, 0xAA, need);
    w = 999;
    CHECK(d2r_d2s_save(&doc, &g_schema, buf, need - 1, &w) ==
          D2R_D2S_ERR_TRUNCATED, "save one byte short rejected");
    CHECK(w == 0, "short save reports zero written");
    CHECK(buf[0] == 0xAA && buf[8] == 0xAA && buf[need - 1] == 0xAA,
          "short save wrote nothing");
    CHECK(d2r_d2s_save(&doc, &g_schema, NULL, need, &w) == D2R_D2S_ERR_ARG,
          "save NULL buf");
    CHECK(d2r_d2s_save(&doc, &g_schema, buf, need, NULL) == D2R_D2S_ERR_ARG,
          "save NULL written");
    w = 0;
    CHECK(d2r_d2s_save(&doc, &g_schema, buf, need, &w) == D2R_D2S_OK &&
          w == need, "save exact capacity");
    d2r_d2s_fix_checksum(buf, w);
    CHECK(d2r_d2s_verify(buf, w) == D2R_D2S_OK, "boundary save verifies");

    /* --- strict-mode truncation sweep (the lenient one lives in
     * test_round_trip) --- */
    {
        int errs = 0, total = 0;
        for (size_t cut = 0; cut < need; cut++) {
            total++;
            if (d2r_d2s_parse(buf, cut, &g_schema, &g_db, 1, &back) !=
                D2R_D2S_OK)
                errs++;
            d2r_d2s_free(&back);
        }
        CHECK(errs == total, "every truncation rejected (strict)");
    }

    memcpy(ref, buf, need);
    /* --- checksum repair, case (a): the checksum field itself was
     * damaged; fix_checksum restores the exact original file --- */
    buf[D2R_D2S_OFF_CHECKSUM + 2] ^= 0x80;
    CHECK(d2r_d2s_parse(buf, need, &g_schema, &g_db, 1, &back) ==
          D2R_D2S_ERR_CHECKSUM, "bad stored checksum strict reject");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_fix_checksum(buf, need) == D2R_D2S_OK, "fix stored checksum");
    CHECK(memcmp(buf, ref, need) == 0, "fix restored exact original bytes");
    CHECK(d2r_d2s_verify(buf, need) == D2R_D2S_OK, "verify after fix");
    CHECK(d2r_d2s_parse(buf, need, &g_schema, &g_db, 1, &back) == D2R_D2S_OK,
          "strict parse after fix");
    d2r_d2s_free(&back);

    /* --- case (b): a body bit was damaged; strict still rejects, the
     * fix makes the file loadable again (the flipped bit stays, exactly
     * like a repair tool), and the parsed doc re-saves self-consistently
     * --- */
    buf[need - 1] ^= 0x01;
    CHECK(d2r_d2s_parse(buf, need, &g_schema, &g_db, 1, &back) ==
          D2R_D2S_ERR_CHECKSUM, "corrupt body strict reject");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_fix_checksum(buf, need) == D2R_D2S_OK, "fix after corrupt");
    CHECK(d2r_d2s_verify(buf, need) == D2R_D2S_OK, "verify after body fix");
    CHECK(d2r_d2s_parse(buf, need, &g_schema, &g_db, 1, &back) == D2R_D2S_OK,
          "strict parse after body fix");
    if (back.items || back.stats) { /* parsed doc re-saves identically */
        size_t w2 = 0;
        uint8_t *buf2 = malloc(need);
        if (!buf2)
            abort();
        CHECK(d2r_d2s_save(&back, &g_schema, buf2, need, &w2) == D2R_D2S_OK &&
              w2 == need && memcmp(buf2, buf, need) == 0,
              "re-save of repaired doc stable");
        free(buf2);
    }
    d2r_d2s_free(&back);
    memcpy(buf, ref, need);
    free_built(&doc);

    /* --- mod-list cap: D2R_D2S_MAX_MODS exactly passes, +1 is a limit --- */
    {
        d2r_d2s_doc mdoc;
        size_t mlen = 0;
        uint8_t *mbuf;
        modcap_doc(&mdoc, D2R_D2S_MAX_MODS);
        mbuf = save_doc(&mdoc, &mlen);
        CHECK(mbuf != NULL, "256 mods save");
        if (mbuf) {
            rc = d2r_d2s_parse(mbuf, mlen, &g_schema, &g_db, 1, &back);
            CHECK(rc == D2R_D2S_OK, "256 mods parse");
            if (rc == D2R_D2S_OK) {
                int same = back.item_count == 1 &&
                           back.items[0].mod_count == D2R_D2S_MAX_MODS;
                for (uint32_t i = 0; same && i < back.items[0].mod_count; i++)
                    same = back.items[0].mods[i].id == 0 &&
                           back.items[0].mods[i].raw[0] == (i & 0xFF);
                CHECK(same, "256 mods round trip");
            }
            d2r_d2s_free(&back);
            free(mbuf);
        }
        free_built(&mdoc);

        modcap_doc(&mdoc, D2R_D2S_MAX_MODS + 1);
        mbuf = save_doc(&mdoc, &mlen);
        CHECK(mbuf != NULL, "257 mods save (writer uncapped)");
        if (mbuf) {
            rc = d2r_d2s_parse(mbuf, mlen, &g_schema, &g_db, 1, &back);
            CHECK(rc == D2R_D2S_ERR_LIMIT, "257 mods rejected as limit");
            d2r_d2s_free(&back);
            free(mbuf);
        }
        free_built(&mdoc);
    }

    /* --- writer structure validation --- */
    {
        d2r_d2s_doc sdoc;
        size_t n = 0;
        memset(&sdoc, 0, sizeof(sdoc));
        sdoc.hdr.magic = 0xAA55AA55u;
        sdoc.hdr.version = D2R_D2S_VERSION;
        snprintf(sdoc.hdr.name, sizeof(sdoc.hdr.name), "Struct");
        memcpy(sdoc.hdr.quest_tag, "Woo!\x06\x00\x00\x00\x2a\x01", 10);
        memcpy(sdoc.hdr.waypoint_tag, "WS\x01\x00\x00\x00\x50\x00", 8);
        memcpy(sdoc.hdr.npc_tag, "w4", 2);
        sdoc.hdr.waypoint_trailer = 0x01;
        sdoc.hdr.status = 0x20;
        sdoc.has_golem = 1;
        CHECK(d2r_d2s_measure(&sdoc, &g_schema, &n) == D2R_D2S_ERR_ITEM,
              "golem flag without golem item");
        sdoc.has_golem = 1;
        sdoc.golem_item_count = 1;
        sdoc.golem_items = new_items(1);
        item_base(&sdoc.golem_items[0], "swd");
        sdoc.golem_items[0].quality = D2R_D2S_Q_NORMAL;
        sdoc.golem_items[0].sockets_filled = 1; /* claims a missing child */
        sdoc.golem_items[0].has_durability = 1;
        sdoc.golem_items[0].max_durability = 10;
        CHECK(d2r_d2s_measure(&sdoc, &g_schema, &n) == D2R_D2S_ERR_ITEM,
              "golem tree with missing child");
        d2r_d2s_free(&sdoc);
    }

    free(buf);
    free(ref);
}

/* A complete authored db recognizes even codes with no optional fields. */
static int policy_lookup(void *ud, const char code[5], d2r_d2s_item_traits *out)
{
    unsigned *calls = ud;
    if (calls)
        (*calls)++;
    if (!strcmp(code, "amu") || !strcmp(code, "rin") || !strcmp(code, "gcv"))
        return 1;
    return db_lookup(NULL, code, out);
}

static uint8_t *policy_save(const d2r_d2s_doc *doc, size_t *len)
{
    uint8_t *buf;
    size_t written = 0;
    if (d2r_d2s_measure(doc, &g_schema, len) != D2R_D2S_OK)
        abort();
    buf = malloc(*len);
    if (!buf || d2r_d2s_save(doc, &g_schema, buf, *len, &written) ||
        written != *len || d2r_d2s_fix_checksum(buf, *len))
        abort();
    return buf;
}

static void test_unknown_item_policy(void)
{
    const unsigned reject = D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS;
    unsigned calls = 0;
    d2r_d2s_item_db db = { &calls, policy_lookup }, no_lookup = {0};
    d2r_d2s_doc doc, back = {0};
    size_t len, len2;
    uint8_t *buf, *buf2;
    build_doc(&doc);
    buf = policy_save(&doc, &len);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject, &back) == 0,
          "policy: known items across all containers");
    CHECK(calls == 15, "policy: lookup all non-ear records, bypass ear");
    CHECK(back.items && back.items[1].defense == 432 &&
          back.items[2].socket_of == 1 && back.items[10].quest_diff == 2 &&
          back.golem_items && back.golem_items[1].socket_of == 0,
          "policy: known traits and socket links preserved");
    buf2 = policy_save(&back, &len2);
    CHECK(len == len2 && !memcmp(buf, buf2, len), "policy: byte exact known roundtrip");
    free(buf2);
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &g_db, 1, 0, &back) == 0,
          "policy: zero flags retain incomplete db fallback");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &g_db, 1, reject, &back) ==
          D2R_D2S_ERR_UNKNOWN_ITEM, "policy: reject incomplete db");
    d2r_d2s_free(&back);
    for (unsigned i = 0; i < 2; i++) {
        const d2r_d2s_item_db *missing = i ? &no_lookup : NULL;
        CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, missing, 1, reject, &back) ==
              D2R_D2S_ERR_UNKNOWN_ITEM, "policy: absent db/callback rejects non-ear");
        d2r_d2s_free(&back);
    }
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, 2u, &back) ==
          D2R_D2S_ERR_ARG, "policy: unsupported flags");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject, NULL) ==
          D2R_D2S_ERR_ARG, "policy: NULL output");
    buf[12] ^= 1;
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject, &back) ==
          D2R_D2S_ERR_CHECKSUM, "policy: strict checksum validation retained");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 0, reject, &back) == 0,
          "policy: lenient header validation retained");
    d2r_d2s_free(&back);
    free(buf);
    d2r_d2s_free(&doc);

    /* Unknown compact/extended/main/socket/corpse/merc/golem records.
     * Prior parsed items own main/set/runeword mod allocations; free the
     * partial result twice to exercise cleanup after every rejection. */
    for (unsigned target = 0; target < 7; target++) {
        d2r_d2s_item *it;
        build_doc(&doc);
        switch (target) {
        case 0: it = &doc.items[0]; break;
        case 1: it = &doc.items[9]; break;
        case 2: it = &doc.items[2]; break;
        case 3: it = &doc.corpse_items[0]; break;
        case 4: it = &doc.merc_items[0]; break;
        case 5: it = &doc.golem_items[0]; break;
        default: it = &doc.golem_items[1]; break;
        }
        memcpy(it->code, "zzz", 4);
        memset(it->code_raw, 0, sizeof(it->code_raw));
        it->has_durability = 0;
        buf = policy_save(&doc, &len);
        for (int strict = 0; strict <= 1; strict++) {
            CHECK(d2r_d2s_parse(buf, len, &g_schema, &db, strict, &back) == 0,
                  "policy: legacy unknown fallback remains");
            d2r_d2s_free(&back);
            CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, strict, 0, &back) == 0,
                  "policy: explicit default unknown fallback remains");
            d2r_d2s_free(&back);
            CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, strict, reject, &back) ==
                  D2R_D2S_ERR_UNKNOWN_ITEM, "policy: unknown rejected in each container");
            CHECK(back.stat_count == doc.stat_count &&
                  (target < 3 || back.item_count == doc.item_count),
                  "policy: partial allocations retained for cleanup");
            d2r_d2s_free(&back);
            d2r_d2s_free(&back);
            CHECK(!back.stats && !back.items && !back.corpse_items &&
                  !back.merc_items && !back.golem_items && !back.item_count,
                  "policy: failure cleanup clears document");
        }
        free(buf);
        d2r_d2s_free(&doc);
    }

    /* No db is needed when the document contains no item codes. */
    build_doc(&doc);
    d2r_d2s_header hdr = doc.hdr;
    d2r_d2s_item ear = doc.items[5];
    d2r_d2s_free(&doc);
    doc.hdr = hdr;
    doc.hdr.merc_seed = 0;
    doc.items = new_items(1);
    doc.items[0] = ear;
    doc.item_count = 1;
    for (unsigned i = 0; i < 2; i++) {
        const d2r_d2s_item_db *missing = i ? &no_lookup : NULL;
        buf = policy_save(&doc, &len);
        CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, missing, 1, reject, &back) == 0 &&
              back.items && back.items[0].ear && !strcmp(back.items[0].ear_name, "Victim"),
              "policy: ear-only document needs no db");
        d2r_d2s_free(&back);
        free(buf);
    }
    d2r_d2s_free(&doc);
    doc.hdr = hdr;
    doc.hdr.merc_seed = 0;
    buf = policy_save(&doc, &len);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, NULL, 1, reject, &back) == 0,
          "policy: empty item containers need no db");
    d2r_d2s_free(&back);
    d2r_d2s_free(&doc);
    free(buf);
    CHECK(!strcmp(d2r_d2s_errstr(D2R_D2S_ERR_UNKNOWN_ITEM), "unknown item code"),
          "policy: distinct error string");
}

static void test_args(void)
{
    d2r_d2s_doc d;
    size_t n;
    uint8_t small[10] = { 0 };
    CHECK(d2r_d2s_parse(NULL, 0, &g_schema, &g_db, 1, &d) == D2R_D2S_ERR_ARG,
          "parse NULL");
    d2r_d2s_free(&d);
    CHECK(d2r_d2s_parse(small, sizeof(small), &g_schema, &g_db, 1, &d) ==
          D2R_D2S_ERR_ARG, "parse short");
    d2r_d2s_free(&d);
    CHECK(d2r_d2s_parse(small, 10, &g_schema, &g_db, 1, NULL) == D2R_D2S_ERR_ARG,
          "parse NULL doc");
    CHECK(d2r_d2s_measure(NULL, &g_schema, &n) == D2R_D2S_ERR_ARG, "measure NULL");
    CHECK(d2r_d2s_fix_checksum(small, sizeof(small)) == D2R_D2S_ERR_ARG,
          "fix short");
    CHECK(d2r_d2s_verify(NULL, 0) == D2R_D2S_ERR_ARG, "verify NULL");
    d2r_d2s_free(NULL);
    CHECK(strcmp(d2r_d2s_errstr(D2R_D2S_ERR_SCHEMA),
                 "stat id not in ItemStatCost schema") == 0, "errstr");
    CHECK(strcmp(d2r_d2s_errstr(999), "unknown error") == 0, "errstr unknown");
}

int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "--smoke") == 0)
        return run_smoke(argv[2], argv[3]);
    if (argc == 3)
        return run_digest(argv[1], argv[2]);
    if (argc != 1) {
        fprintf(stderr, "usage: %s [FILE.d2s ISC.txt | --smoke OUTDIR ISC.txt]\n",
                argv[0]);
        return 2;
    }

    test_checksum_vector();
    test_isc_parse();
    test_round_trip();
    test_classic_minimal();
    test_boundaries();
    test_args();
    test_unknown_item_policy();

    printf("d2s_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
