/* tests/glm_wave2/save_variant_matrix_test.c — authored-variant coverage
 * matrix for the .d2s parser (runtime/src/d2s.c), wave 44
 * glm2-save-variant-matrix lane.
 *
 * Every fixture is AUTHORED BYTES built in this file by a tiny LSB-first
 * bit-writer against the documented format (docs/research/formats.md §8,
 * runtime/include/d2r/d2s.h layout constants). The production serializer
 * (d2r_d2s_save) is never used to make an input, so an expected outcome can
 * never be round-tripped through the code under test. Checksums are
 * computed by an in-test rotate-left sum (the documented format fact),
 * cross-checked once against d2r_d2s_checksum as an agreement anchor.
 *
 * The matrix covers, per docs/fleet/SAVE_VARIANTS.md:
 *   A. minimal valid saves + each parsed section present/absent
 *      (stats "gf", skills "if", item list "JM", corpse, expansion tail
 *      "jf"/merc/"kf"/golem);
 *   B. header validation: version/magic/size/checksum/npc-tag, strict vs
 *      lenient modes;
 *   C. section order and gates (merc list needs merc_seed, golem flag);
 *   D. bit-stream boundaries: attribute stream ending exactly on a byte
 *      edge, item alignment pads, empty vs populated mod lists, chained
 *      mods, ear names up to the 15-char cap;
 *   E. rejections with the parser's real error codes: bad record magic,
 *      bad quality, oversized counts (item list 8193/0xFFFF, corpse 2,
 *      513 stats), unknown stat id, unknown-item policy;
 *   F. truncation at EVERY byte boundary (lenient + strict sweeps, mirroring
 *      the decoder fuzz convention in runtime/src/d2s_test.c) and a
 *      deterministic bit-flip fuzz: clean error, never a crash, document
 *      always freeable.
 *
 * All bytes are authored format facts — no Blizzard bytes, no real saves,
 * no boot. Deterministic; alarm-guarded; self-verifying main. A failed
 * parse leaves a zeroed document, so every field assertion goes through
 * NULL-safe accessors and the matrix keeps reporting instead of crashing.
 *
 * Exact link set — the shipped d2s test lane from the Makefile's generic
 * runtime rule (runtime/src/d2s_test.c + d2s.c + address_space.c):
 *
 *   tests/glm_wave2/save_variant_matrix_test.c
 *   runtime/src/d2s.c runtime/src/address_space.c
 *
 * Reproduce (repository root, unique output dir per run):
 *
 *   out=$(mktemp -d build/glm2-save-variants/run-XXXXXXXX); mkdir -p "$out"
 *   for cc in gcc clang; do
 *     $cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
 *         -o "$out/$cc" tests/glm_wave2/save_variant_matrix_test.c \
 *         runtime/src/d2s.c runtime/src/address_space.c
 *     timeout 120s "$out/$cc"
 *   done
 *
 * Optional: `... --emit DIR` dumps every authored fixture to DIR/<case>.d2s
 * (untracked) so any matrix row has a byte-exact reproducer on disk.
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/d2s.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_fail = 0;
static int g_checks = 0;
static int g_case_fail = 0;
static int g_last_rc = 0;
static unsigned g_emit = 0;
static const char *g_emit_dir = ".";

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        g_checks++;                                                            \
        if (!(cond)) {                                                         \
            if (g_last_rc)                                                     \
                printf("FAIL: %s [%s] (%s:%d)\n", msg,                         \
                       d2r_d2s_errstr(g_last_rc), __FILE__, __LINE__);         \
            else                                                               \
                printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__);         \
            g_fail++;                                                          \
            g_case_fail++;                                                     \
        }                                                                      \
    } while (0)

/* ------------------------------------------------------------------ *
 * Authored schema: ItemStatCost facts (CSvBits / Save Bits / Save Add),
 * same column meanings as runtime/src/d2s_test.c. Sparse ids on purpose:
 * d2r_d2s_schema_find must fall back to the linear scan for them.
 * ------------------------------------------------------------------ */
static d2r_d2s_stat_def g_defs[] = {
    {   0, 10, 0, 0,  8, 0, 1, 32 }, /* strength: csv 10, item value 8   */
    {   7, 21, 0, 8,  9, 0, 1, 32 }, /* maxhp: csv 21 (saved << 8)       */
    {  12,  7, 0, 0,  0, 0, 1,  0 }, /* level: csv 7                     */
    {  13, 32, 0, 0,  0, 0, 1,  0 }, /* experience: csv 32               */
    {  17,  0, 0, 0,  9, 0, 2,  0 }, /* item_maxdamage_percent (+18)     */
    {  18,  0, 0, 0,  9, 0, 1,  0 }, /* item_mindamage_percent           */
    {  31,  0, 0, 0, 11, 0, 1, 10 }, /* armorclass: 11-bit item defense  */
    {  72,  0, 0, 0,  9, 0, 1,  0 }, /* durability                       */
    {  73,  0, 0, 0,  8, 0, 1,  0 }, /* maxdurability                    */
    { 107,  0, 0, 0,  3, 9, 1,  0 }, /* item_singleskill: param + value  */
    { 356,  0, 0, 0,  2, 0, 1,  0 }, /* quest item difficulty            */
};

static const d2r_d2s_stat_schema g_schema = {
    g_defs, sizeof(g_defs) / sizeof(g_defs[0])
};

/* Authored item database: the traits each code carries (Armor/Weapons/
 * Misc/ItemTypes facts for these codes), used by the parser via the
 * callback below. Fixture encoder and parser db share this one table. */
static int test_traits(const char *code, d2r_d2s_item_traits *out)
{
    memset(out, 0, sizeof(*out));
    if (!strcmp(code, "cap") || !strcmp(code, "lrg")) { out->armor = 1;  return 1; }
    if (!strcmp(code, "swd") || !strcmp(code, "7cr")) { out->weapon = 1; return 1; }
    if (!strcmp(code, "jav")) { out->weapon = 1; out->stackable = 1; return 1; }
    if (!strcmp(code, "tbk")) { out->tome = 1; out->stackable = 1;   return 1; }
    if (!strcmp(code, "bks") || !strcmp(code, "vip")) { out->quest = 1; return 1; }
    if (!strcmp(code, "amu") || !strcmp(code, "rin") ||
        !strcmp(code, "gcv"))
        return 1; /* known, no optional fields */
    return 0;
}

static int db_lookup(void *ud, const char code[5], d2r_d2s_item_traits *out)
{
    (void)ud;
    return test_traits(code, out);
}
static const d2r_d2s_item_db g_db = { NULL, db_lookup };

/* ------------------------------------------------------------------ *
 * Authored checksum: the documented rotate-left sum, bytes 0x0C..0x0F
 * read as zero. Independent of runtime/src/d2s.c (agreement with
 * d2r_d2s_checksum is asserted once, in t_checksum).
 * ------------------------------------------------------------------ */
static uint32_t authored_checksum(const uint8_t *b, size_t n)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t v = (i >= D2R_D2S_OFF_CHECKSUM &&
                     i < D2R_D2S_OFF_CHECKSUM + 4) ? 0 : b[i];
        sum = (sum << 1) | (sum >> 31);
        sum += v;
    }
    return sum;
}

/* ------------------------------------------------------------------ *
 * Fixture builder: LSB-first bit writer + header/body compositors.
 * ------------------------------------------------------------------ */
typedef struct fx {
    uint8_t buf[4096];
    size_t  nbits;
    int     overflow;
} fx;

static void fx_bits(fx *f, unsigned nbits, uint32_t v)
{
    for (unsigned i = 0; i < nbits; i++) {
        size_t byte = f->nbits >> 3;
        if (byte >= sizeof(f->buf)) {
            f->overflow = 1;
            return;
        }
        if (i < 32 && ((v >> i) & 1u)) /* v contributes only its 32 bits */
            f->buf[byte] |= (uint8_t)(1u << (f->nbits & 7));
        f->nbits++;
    }
}

static void fx_align(fx *f, uint8_t pad_value)
{
    unsigned pad = (unsigned)((8 - (f->nbits & 7)) & 7);
    fx_bits(f, pad, pad_value);
}

static void fx_u16(fx *f, uint16_t v)
{
    fx_bits(f, 8, v & 0xFFu);
    fx_bits(f, 8, (v >> 8) & 0xFFu);
}

static void fx_bytes(fx *f, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++)
        fx_bits(f, 8, b[i]);
}

static void fx_name7(fx *f, const char *s)
{
    for (const char *p = s; *p; p++)
        fx_bits(f, 7, (uint8_t)*p & 0x7Fu);
    fx_bits(f, 7, 0); /* NUL terminator */
}

static void fx_header(fx *f, uint32_t version, const char *name,
                      uint8_t status, uint8_t progression, uint8_t cls,
                      uint8_t level, uint32_t merc_seed)
{
    size_t nl = strlen(name) < 16 ? strlen(name) : 16;

    memset(f->buf, 0, sizeof(f->buf));
    f->nbits = 0;
    f->overflow = 0;
    fx_bits(f, 8, 0x55); fx_bits(f, 8, 0xAA); /* magic 0xAA55AA55 LE @0x00 */
    fx_bits(f, 8, 0x55); fx_bits(f, 8, 0xAA);
    for (unsigned i = 0; i < 4; i++)
        fx_bits(f, 8, (version >> (8 * i)) & 0xFFu);       /* version @0x04 */
    for (unsigned i = 0; i < 8; i++)
        fx_bits(f, 8, 0);                  /* size @0x08, checksum @0x0C   */
    fx_bits(f, 8, 0); fx_bits(f, 8, 0);    /* active weapon @0x10          */
    fx_bits(f, 8, 0); fx_bits(f, 8, 0);
    fx_bytes(f, name, nl);                 /* name @0x14                   */
    f->nbits = 0x24 * 8;
    fx_bits(f, 8, status);                 /* status @0x24                 */
    fx_bits(f, 8, progression);            /* progression @0x25            */
    f->nbits = 0x28 * 8;
    fx_bits(f, 8, cls);                    /* class @0x28                  */
    f->nbits = 0x2B * 8;
    fx_bits(f, 8, level);                  /* level @0x2B                  */
    f->nbits = 0x30 * 8;
    for (unsigned i = 0; i < 4; i++)
        fx_bits(f, 8, 0x40);               /* timestamp @0x30              */
    f->nbits = 0xA8 * 8;
    fx_bits(f, 8, 0x84);                   /* difficulty: act 4, active    */
    fx_bits(f, 8, 0x02);
    fx_bits(f, 8, 0x00);
    f->nbits = 0xB3 * 8;
    for (unsigned i = 0; i < 4; i++)
        fx_bits(f, 8, (merc_seed >> (8 * i)) & 0xFFu); /* merc seed @0xB3  */
    f->nbits = D2R_D2S_OFF_QUESTS * 8;
    fx_bytes(f, "Woo!\x06\x00\x00\x00\x2a\x01", 10); /* quest tag @0x14F  */
    f->nbits = D2R_D2S_OFF_WAYPOINTS * 8;
    fx_bytes(f, "WS\x01\x00\x00\x00\x50\x00", 8);    /* waypoint tag      */
    f->nbits = D2R_D2S_OFF_WP_TRAILER * 8;
    fx_bits(f, 8, 0x01);                   /* waypoint trailer @0x2C9      */
    f->nbits = D2R_D2S_OFF_NPC * 8;
    fx_bytes(f, "w4", 2);                  /* npc tag @0x2CA               */
    f->nbits = D2R_D2S_HEADER_SIZE * 8;
}

/* --- item specs ------------------------------------------------------ */
typedef struct mspec {
    uint16_t id;
    unsigned n;              /* 1, or 2 for the chained pair 17/18       */
    uint32_t param;          /* only param-carrying ids (107) use this   */
    uint32_t v[2];
} mspec;

static mspec m1(uint16_t id, uint32_t val)
{
    mspec m = { id, 1, 0, { val, 0 } };
    return m;
}
static mspec m2(uint16_t id, uint32_t v0, uint32_t v1)
{
    mspec m = { id, 2, 0, { v0, v1 } };
    return m;
}
static mspec mp(uint16_t id, uint32_t param, uint32_t val)
{
    mspec m = { id, 1, param, { val, 0 } };
    return m;
}

typedef struct ispec {
    int      ear;
    const char *ear_name;
    uint8_t  ear_class, ear_level;
    const char *code;
    int      simple, socketed, identified, ethereal, personalized;
    int      runeword, picked_up, starter;
    uint8_t  loc, equip, x, y, store;
    uint16_t item_version;
    int      quality;        /* extended only                            */
    uint32_t uid;
    uint8_t  ilvl;
    int      sockets_filled; /* authored; children follow the record     */
    int      total_sockets;
    int      defense, max_dur, dur, quantity, tome_bits, quest_diff;
    uint8_t  low_id, superior_id, rare_name1, rare_name2, rare_mask;
    uint16_t prefix, suffix, set_id, unique_id, runeword_id;
    uint16_t rare_affix[6];
    uint8_t  set_mask;
    mspec    mods[6];        unsigned nmods;
    mspec    rw_mods[3];     unsigned n_rw;
    mspec    set_lists[D2R_D2S_MAX_SET_LISTS][2];
    unsigned n_set[D2R_D2S_MAX_SET_LISTS];
    uint8_t  pad;            /* alignment-bit VALUE (0 in most saves)    */
} ispec;

static ispec ispec_def(const char *code)
{
    ispec it;
    memset(&it, 0, sizeof(it));
    it.code = code;
    it.identified = 1;
    it.item_version = 101;   /* 1.10+ item version */
    it.quality = D2R_D2S_Q_NORMAL;
    it.uid = 1;
    it.ilvl = 1;
    it.sockets_filled = -1;  /* author 0 unless socketed                 */
    it.total_sockets = -1;
    it.defense = it.max_dur = it.dur = -1;
    it.quantity = it.tome_bits = it.quest_diff = -1;
    return it;
}

static ispec ear_def(const char *name, uint8_t cls, uint8_t level)
{
    ispec it = ispec_def(NULL);
    it.ear = 1;
    it.simple = 1;
    it.ear_name = name;
    it.ear_class = cls;
    it.ear_level = level;
    return it;
}

static ispec c_amu_simple(void)
{
    ispec it = ispec_def("amu");
    it.simple = 1;
    it.loc = D2R_D2S_LOC_EQUIPPED;
    return it;
}

/* One mod id -> (param bits, value bits) per chained member, from the
 * authored schema table above. */
static void encode_mod(fx *f, const mspec *m)
{
    static const struct { uint16_t id; unsigned pb, vb, chain; } w[] = {
        {   0, 0,  8, 1 }, {  17, 0, 9, 2 }, {  31, 0, 11, 1 },
        { 107, 9,  3, 1 }, { 356, 0, 2, 1 },
    };
    unsigned pb = 0, vb = 0, chain = 1;
    for (size_t i = 0; i < sizeof(w) / sizeof(w[0]); i++)
        if (w[i].id == m->id) {
            pb = w[i].pb; vb = w[i].vb; chain = w[i].chain;
        }
    fx_bits(f, 9, m->id);
    for (unsigned i = 0; i < chain && i < m->n; i++) {
        if (pb)
            fx_bits(f, pb, i ? 0 : m->param);
        fx_bits(f, vb, m->v[i]);
    }
}

static void encode_mod_list(fx *f, const mspec *mods, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        encode_mod(f, &mods[i]);
    fx_bits(f, 9, D2R_D2S_STAT_ID_END); /* 0x1FF terminator */
}

/* One item record exactly in parse_item_inner's field order. */
static void fx_item(fx *f, const ispec *it)
{
    d2r_d2s_item_traits tr;
    int quest = 0, armor = 0, weapon = 0, stackable = 0, tome = 0;

    if (!it->ear && it->code && test_traits(it->code, &tr)) {
        quest = tr.quest; armor = tr.armor;
        weapon = tr.weapon; stackable = tr.stackable; tome = tr.tome;
    }

    fx_bits(f, 16, 0x4D4A);                  /* "JM"                      */
    fx_bits(f, 4, 0);
    fx_bits(f, 1, (unsigned)it->identified);
    fx_bits(f, 6, 0);
    fx_bits(f, 1, (unsigned)it->socketed);
    fx_bits(f, 1, 0);
    fx_bits(f, 1, (unsigned)it->picked_up);
    fx_bits(f, 2, 0);
    fx_bits(f, 1, (unsigned)it->ear);
    fx_bits(f, 1, (unsigned)it->starter);
    fx_bits(f, 3, 0);
    fx_bits(f, 1, (unsigned)it->simple);
    fx_bits(f, 1, (unsigned)it->ethereal);
    fx_bits(f, 1, 0);
    fx_bits(f, 1, (unsigned)it->personalized);
    fx_bits(f, 1, 0);
    fx_bits(f, 1, (unsigned)it->runeword);
    fx_bits(f, 5, 0);
    fx_bits(f, 10, it->item_version);
    fx_bits(f, 3, it->loc);
    fx_bits(f, 4, it->equip);
    fx_bits(f, 4, it->x);
    fx_bits(f, 4, it->y);
    fx_bits(f, 3, it->store);

    if (it->ear) {
        fx_bits(f, 3, it->ear_class);
        fx_bits(f, 7, it->ear_level);
        fx_name7(f, it->ear_name);
        fx_align(f, it->pad);
        return;
    }
    {
        char raw[4];
        size_t nc = strlen(it->code) < 4 ? strlen(it->code) : 4;
        memset(raw, ' ', 4);
        memcpy(raw, it->code, nc);
        fx_bytes(f, raw, 4);
    }
    if (quest)
        fx_bits(f, 2, (unsigned)(it->quest_diff >= 0 ? it->quest_diff : 0));
    fx_bits(f, (unsigned)((it->simple || quest) ? 1 : 3),
            (unsigned)(it->sockets_filled >= 0 ? it->sockets_filled : 0));
    if (it->simple) {
        fx_align(f, it->pad);
        return;
    }

    fx_bits(f, 32, it->uid);
    fx_bits(f, 7, it->ilvl);
    fx_bits(f, 4, (unsigned)it->quality);
    fx_bits(f, 1, 0);                        /* has_pictures              */
    fx_bits(f, 1, 0);                        /* is_class_specific         */
    switch (it->quality) {
    case D2R_D2S_Q_LOW:      fx_bits(f, 3, it->low_id); break;
    case D2R_D2S_Q_SUPERIOR: fx_bits(f, 3, it->superior_id); break;
    case D2R_D2S_Q_MAGIC:
        fx_bits(f, 11, it->prefix);
        fx_bits(f, 11, it->suffix);
        break;
    case D2R_D2S_Q_SET:      fx_bits(f, 12, it->set_id); break;
    case D2R_D2S_Q_RARE:
        fx_bits(f, 8, it->rare_name1);
        fx_bits(f, 8, it->rare_name2);
        for (unsigned i = 0; i < 6; i++) {
            unsigned on = (it->rare_mask >> i) & 1u;
            fx_bits(f, 1, on);
            if (on)
                fx_bits(f, 11, it->rare_affix[i]);
        }
        break;
    case D2R_D2S_Q_UNIQUE:   fx_bits(f, 12, it->unique_id); break;
    default: /* D2R_D2S_Q_NORMAL: no payload */ break;
    }
    if (it->runeword) {
        fx_bits(f, 12, it->runeword_id);
        fx_bits(f, 4, 0);
    }
    if (it->personalized)
        fx_name7(f, "Named");
    if (tome)
        fx_bits(f, 5, (unsigned)(it->tome_bits >= 0 ? it->tome_bits : 0));
    fx_bits(f, 1, 0);                        /* timestamp bit             */
    if (armor)
        fx_bits(f, 11, (unsigned)(it->defense >= 0 ? it->defense : 0));
    if (armor || weapon) {
        unsigned mx = (unsigned)(it->max_dur >= 0 ? it->max_dur : 0);
        fx_bits(f, 8, mx);
        if (mx > 0)
            fx_bits(f, 9, (unsigned)(it->dur >= 0 ? it->dur : 0));
    }
    if (stackable)
        fx_bits(f, 9, (unsigned)(it->quantity >= 0 ? it->quantity : 0));
    if (it->socketed)
        fx_bits(f, 4, (unsigned)(it->total_sockets >= 0 ? it->total_sockets
                                                        : 0));
    if (it->quality == D2R_D2S_Q_SET)
        fx_bits(f, 5, it->set_mask);
    /* parser order: main mod list, then set lists, then runeword list */
    encode_mod_list(f, it->mods, it->nmods);
    if (it->quality == D2R_D2S_Q_SET) {
        for (unsigned i = 0; i < D2R_D2S_MAX_SET_LISTS; i++)
            if (it->set_mask & (1u << i))
                encode_mod_list(f, it->set_lists[i], it->n_set[i]);
    }
    if (it->runeword)
        encode_mod_list(f, it->rw_mods, it->n_rw);
    fx_align(f, it->pad);
}

/* "JM" + u16 TREE count + trees (a tree = parent + its socket children,
 * exactly count_trees' walk: children belong to the parent's tree). */
static void fx_item_list(fx *f, const ispec *items, unsigned n)
{
    unsigned trees = 0, i = 0;
    while (i < n) {
        unsigned kids = (items[i].simple || items[i].ear) ? 0 :
                        (items[i].sockets_filled > 0 ?
                         (unsigned)items[i].sockets_filled : 0);
        i += 1u + kids;
        trees++;
    }
    fx_bits(f, 16, 0x4D4A);
    fx_u16(f, (uint16_t)trees);
    for (i = 0; i < n; i++)
        fx_item(f, &items[i]);
}

static void fx_stats(fx *f, const uint16_t *ids, const uint32_t *vals,
                     unsigned n, uint8_t pad)
{
    fx_bytes(f, "gf", 2);
    for (unsigned i = 0; i < n; i++) {
        unsigned csv = 0;
        for (size_t k = 0; k < sizeof(g_defs) / sizeof(g_defs[0]); k++)
            if (g_defs[k].id == ids[i])
                csv = g_defs[k].csv_bits;
        fx_bits(f, 9, ids[i]);
        fx_bits(f, csv, vals[i]);
    }
    fx_bits(f, 9, D2R_D2S_STAT_ID_END);
    fx_align(f, pad);
}

static void fx_skills(fx *f)
{
    uint8_t sk[D2R_D2S_SKILL_SLOTS];
    fx_bytes(f, "if", 2);
    for (unsigned i = 0; i < D2R_D2S_SKILL_SLOTS; i++)
        sk[i] = (uint8_t)(i * 7 + 1); /* authored pattern */
    fx_bytes(f, sk, sizeof(sk));
}

/* Patch size @0x08 and checksum @0x0C; returns final byte length. */
static size_t fx_finish(fx *f)
{
    uint32_t sum;
    fx_align(f, 0);
    if (f->overflow) {
        printf("FAIL: fixture builder overflowed\n");
        g_fail++;
        g_case_fail++;
        return 0;
    }
    f->buf[0x08] = (uint8_t)(f->nbits >> 3);
    f->buf[0x09] = (uint8_t)((f->nbits >> 3) >> 8);
    f->buf[0x0A] = (uint8_t)((f->nbits >> 3) >> 16);
    f->buf[0x0B] = (uint8_t)((f->nbits >> 3) >> 24);
    sum = authored_checksum(f->buf, f->nbits >> 3);
    f->buf[0x0C] = (uint8_t)sum;
    f->buf[0x0D] = (uint8_t)(sum >> 8);
    f->buf[0x0E] = (uint8_t)(sum >> 16);
    f->buf[0x0F] = (uint8_t)(sum >> 24);
    return f->nbits >> 3;
}

/* Parse an authored fixture; dump it first when --emit is active. */
static int fx_parse(const char *name, fx *f, const d2r_d2s_item_db *db,
                    int strict, unsigned flags, d2r_d2s_doc *doc)
{
    size_t len = f->nbits >> 3;
    if (g_emit) {
        char path[1024];
        FILE *fp;
        snprintf(path, sizeof(path), "%s/%s.d2s", g_emit_dir, name);
        fp = fopen(path, "wb");
        g_checks++;
        if (!fp || fwrite(f->buf, 1, len, fp) != len) {
            printf("FAIL: emit %s\n", path);
            g_fail++;
            g_case_fail++;
        }
        if (fp)
            fclose(fp);
    }
    memset(doc, 0, sizeof(*doc));
    g_last_rc = d2r_d2s_parse_ex(f->buf, len, &g_schema, db, strict, flags,
                                 doc);
    return g_last_rc;
}

static int fx_parse_ok(const char *name, fx *f, const d2r_d2s_item_db *db,
                       int strict, d2r_d2s_doc *doc)
{
    return fx_parse(name, f, db, strict, 0, doc);
}

/* NULL-safe accessors: a rejected parse leaves the doc zeroed, and the
 * matrix must keep reporting (never crash) — field checks against the
 * zero item/stat simply fail and name the mismatch. */
static const d2r_d2s_item g_nil_item;
static const d2r_d2s_stat g_nil_stat;

static const d2r_d2s_item *di(const d2r_d2s_doc *d, unsigned i)
{
    return d->items && i < d->item_count ? &d->items[i] : &g_nil_item;
}

static const d2r_d2s_item *di_corpse(const d2r_d2s_doc *d, unsigned i)
{
    return d->corpse_items && i < d->corpse_item_count ?
        &d->corpse_items[i] : &g_nil_item;
}

static const d2r_d2s_item *di_merc(const d2r_d2s_doc *d, unsigned i)
{
    return d->merc_items && i < d->merc_item_count ?
        &d->merc_items[i] : &g_nil_item;
}

static const d2r_d2s_item *di_golem(const d2r_d2s_doc *d, unsigned i)
{
    return d->golem_items && i < d->golem_item_count ?
        &d->golem_items[i] : &g_nil_item;
}

static const d2r_d2s_stat *st_at(const d2r_d2s_doc *d, unsigned i)
{
    return d->stats && i < d->stat_count ? &d->stats[i] : &g_nil_stat;
}

/* ------------------------------------------------------------------ *
 * Shared fixture shape: full-featured expansion save.
 * ------------------------------------------------------------------ */
static void build_full(fx *f)
{
    ispec main_items[3], corpse[1], merc[1], golem[1];
    ispec gem;
    uint16_t ids[3] = { 0, 12, 13 };
    uint32_t vals[3] = { 55, 42, 1000000 };

    fx_header(f, D2R_D2S_VERSION, "MatrixHero", 0x20, 1, 2, 42,
              0x11223344u);
    fx_stats(f, ids, vals, 3, 3);
    fx_skills(f);

    main_items[0] = ispec_def("cap");
    main_items[0].quality = D2R_D2S_Q_MAGIC;
    main_items[0].prefix = 123;
    main_items[0].suffix = 456;
    main_items[0].loc = D2R_D2S_LOC_EQUIPPED;
    main_items[0].defense = 432;
    main_items[0].max_dur = 12;
    main_items[0].dur = 200;
    main_items[0].socketed = 1;
    main_items[0].total_sockets = 1;
    main_items[0].sockets_filled = 1;
    main_items[0].mods[0] = m1(0, 37);
    main_items[0].nmods = 1;
    gem = ispec_def("gcv");
    gem.simple = 1;
    gem.loc = D2R_D2S_LOC_SOCKET;
    main_items[1] = gem;
    main_items[2] = c_amu_simple();
    fx_item_list(f, main_items, 3);

    fx_bytes(f, "JM", 2);                    /* corpse: count 1           */
    fx_u16(f, 1);
    {
        static const uint8_t unk[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
                                         11, 12 };
        fx_bytes(f, unk, 12);
    }
    corpse[0] = ispec_def("swd");
    corpse[0].quality = D2R_D2S_Q_LOW;
    corpse[0].low_id = 2;
    corpse[0].max_dur = 30;
    corpse[0].dur = 1;
    fx_item_list(f, corpse, 1);

    fx_bytes(f, "jf", 2);                    /* merc list                 */
    merc[0] = c_amu_simple();
    fx_item_list(f, merc, 1);

    fx_bytes(f, "kf", 2);                    /* golem: flag 1 + tree      */
    fx_bits(f, 8, 1);
    golem[0] = ispec_def("swd");
    golem[0].max_dur = 10;
    golem[0].dur = 10;
    fx_item(f, &golem[0]);
}

/* ------------------------------------------------------------------ *
 * A. minimal valid saves / section presence
 * ------------------------------------------------------------------ */
static void t_classic_minimal(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 42 };
    d2r_d2s_doc d;
    size_t len;

    fx_header(&f, D2R_D2S_VERSION, "Classic1", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* empty item list           */
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* no corpse                 */
    len = fx_finish(&f);
    CHECK(len == 811, "classic minimal authored length 811");
    CHECK(fx_parse_ok("classic_minimal", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "classic_minimal parses strict");
    CHECK(d.hdr.version == 96 && d.hdr.file_size == len, "hdr ver/size");
    CHECK(!strcmp(d.hdr.name, "Classic1"), "hdr name");
    CHECK(d.stat_count == 1 && st_at(&d, 0)->id == 12 &&
          st_at(&d, 0)->value == 42, "one level stat");
    CHECK(d.item_count == 0 && d.corpse_count == 0 &&
          !d.has_expansion_tail && d.merc_item_count == 0 && !d.has_golem,
          "all lists absent");
    d2r_d2s_free(&d);
}

static void t_expansion_minimal(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;
    size_t len;

    fx_header(&f, D2R_D2S_VERSION, "Expand1", 0x20, 0, 3, 2, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);                   /* no merc (seed 0)          */
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 0);                       /* no golem                  */
    len = fx_finish(&f);
    CHECK(len == 816, "expansion minimal authored length 816");
    CHECK(fx_parse_ok("expansion_minimal", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "expansion_minimal parses strict");
    CHECK(d.has_expansion_tail && d.merc_item_count == 0 && !d.has_golem,
          "tail present, merc/golem absent");
    d2r_d2s_free(&d);
}

static void t_expansion_merc(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec merc[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "MercGuy", 0x20, 0, 2, 30, 0x11223344u);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);
    merc[0] = c_amu_simple();
    fx_item_list(&f, merc, 1);
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 0);
    fx_finish(&f);
    CHECK(fx_parse_ok("expansion_merc_simple", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "expansion_merc_simple parses strict");
    CHECK(d.merc_item_count == 1 && di_merc(&d, 0)->simple &&
          !strcmp(di_merc(&d, 0)->code, "amu"), "merc item parsed");
    d2r_d2s_free(&d);
}

static void t_expansion_golem(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec golem[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "Necro1", 0x20, 0, 2, 10, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 1);
    golem[0] = ispec_def("swd");
    golem[0].max_dur = 10;
    golem[0].dur = 10;
    fx_item(&f, &golem[0]);
    fx_finish(&f);
    CHECK(fx_parse_ok("expansion_golem_simple", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "expansion_golem_simple parses strict");
    CHECK(d.has_golem && d.golem_item_count == 1 &&
          !strcmp(di_golem(&d, 0)->code, "swd") &&
          di_golem(&d, 0)->max_durability == 10 &&
          di_golem(&d, 0)->durability == 10, "golem tree parsed");
    d2r_d2s_free(&d);
}

static void t_expansion_merc_golem(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec merc[1], golem[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "BothOne", 0x20, 0, 5, 9, 0x0000BEEFu);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);
    merc[0] = c_amu_simple();
    fx_item_list(&f, merc, 1);
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 1);
    golem[0] = ispec_def("swd");
    golem[0].max_dur = 0;                    /* no current durability     */
    fx_item(&f, &golem[0]);
    fx_finish(&f);
    CHECK(fx_parse_ok("expansion_merc_golem", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "expansion_merc_golem parses strict");
    CHECK(d.merc_item_count == 1 && d.has_golem &&
          d.golem_item_count == 1 &&
          di_golem(&d, 0)->has_durability &&
          di_golem(&d, 0)->max_durability == 0,
          "merc + golem, max_dur 0 (no current durability)");
    d2r_d2s_free(&d);
}

static void t_ear_only_no_db(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec items[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "EarKeeper", 0x00, 0, 0, 5, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ear_def("Champion", 3, 88);
    items[0].store = D2R_D2S_STORE_STASH;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    /* NULL db + reject policy: ears never require a lookup. */
    CHECK(fx_parse("ear_only_no_db", &f, NULL, 1,
                   D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS, &d) == D2R_D2S_OK,
          "ear_only_no_db parses with NULL db + reject policy");
    CHECK(d.item_count == 1 && di(&d, 0)->ear &&
          !strcmp(di(&d, 0)->ear_name, "Champion") &&
          di(&d, 0)->ear_class == 3 && di(&d, 0)->ear_level == 88,
          "ear payload exact");
    d2r_d2s_free(&d);
}

static void t_extended_magic_armor(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec items[2];
    ispec gem;
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "Armored", 0x00, 0, 4, 20, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("cap");
    items[0].quality = D2R_D2S_Q_MAGIC;
    items[0].prefix = 123;
    items[0].suffix = 456;
    items[0].store = D2R_D2S_STORE_INV;
    items[0].x = 2;
    items[0].y = 3;
    items[0].uid = 0xCAFEBABEu;
    items[0].ilvl = 36;
    items[0].defense = 432;
    items[0].max_dur = 12;
    items[0].dur = 200;
    items[0].socketed = 1;
    items[0].total_sockets = 1;
    items[0].sockets_filled = 1;
    items[0].mods[0] = m1(0, 37);            /* strength +5 (save add 32) */
    items[0].nmods = 1;
    gem = ispec_def("gcv");
    gem.simple = 1;
    gem.loc = D2R_D2S_LOC_SOCKET;
    items[1] = gem;                          /* socket child of items[0]  */
    fx_item_list(&f, items, 2);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse_ok("extended_magic_armor", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "extended_magic_armor parses strict");
    CHECK(d.item_count == 2 && di(&d, 0)->socket_of == 0xFFFFFFFFu &&
          di(&d, 1)->socket_of == 0, "socket link");
    CHECK(di(&d, 0)->quality == D2R_D2S_Q_MAGIC &&
          di(&d, 0)->magic_prefix == 123 &&
          di(&d, 0)->magic_suffix == 456 &&
          di(&d, 0)->uid == 0xCAFEBABEu && di(&d, 0)->ilvl == 36 &&
          di(&d, 0)->defense == 432 && di(&d, 0)->max_durability == 12 &&
          di(&d, 0)->durability == 200 && di(&d, 0)->x == 2 &&
          di(&d, 0)->y == 3, "extended fields exact");
    CHECK(di(&d, 0)->mod_count == 1 && di(&d, 0)->mods &&
          di(&d, 0)->mods[0].id == 0 && di(&d, 0)->mods[0].nvals == 1 &&
          di(&d, 0)->mods[0].raw[0] == 37, "mod raw value exact");
    CHECK(di(&d, 1)->simple && !strcmp(di(&d, 1)->code, "gcv"),
          "socket child simple");
    d2r_d2s_free(&d);
}

static void t_socketed_parent_child(void)
{
    /* Pins the three-bit sockets field + tree counting with two children
     * and max_durability 0 (no current durability field). */
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec items[3];
    ispec gem;
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "Socket2", 0x00, 0, 2, 8, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("cap");
    items[0].socketed = 1;
    items[0].total_sockets = 2;
    items[0].sockets_filled = 2;
    items[0].max_dur = 0;
    gem = ispec_def("gcv");
    gem.simple = 1;
    gem.loc = D2R_D2S_LOC_SOCKET;
    items[1] = gem;
    gem.x = 1;
    items[2] = gem;
    fx_item_list(&f, items, 3);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse_ok("socketed_parent_two_children", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "socketed_parent_two_children parses strict");
    CHECK(d.item_count == 3 && di(&d, 0)->sockets_filled == 2 &&
          di(&d, 1)->socket_of == 0 && di(&d, 2)->socket_of == 0 &&
          di(&d, 0)->total_sockets == 2 &&
          di(&d, 0)->has_durability && di(&d, 0)->max_durability == 0,
          "two socket children linked, max_dur 0");
    d2r_d2s_free(&d);
}

static void t_corpse_one_item(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec corpse[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "DeadGuy", 0x08, 0, 1, 12, 0); /* died */
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 1);
    {
        static const uint8_t unk[12] = { 0xAA, 0xBB, 0xCC, 0xDD, 1, 2, 3, 4,
                                         5, 6, 7, 8 };
        fx_bytes(&f, unk, 12);
    }
    corpse[0] = ispec_def("swd");
    corpse[0].max_dur = 30;
    corpse[0].dur = 1;
    fx_item_list(&f, corpse, 1);
    fx_finish(&f);
    CHECK(fx_parse_ok("corpse_one_item", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "corpse_one_item parses strict");
    CHECK(d.corpse_count == 1 && d.corpse_item_count == 1 &&
          !strcmp(di_corpse(&d, 0)->code, "swd") &&
          d.corpse_unknown[0] == 0xAA && d.corpse_unknown[3] == 0xDD &&
          d.corpse_unknown[11] == 8, "corpse block + item exact");
    CHECK(d.hdr.status == 0x08, "died status bit echoed");
    d2r_d2s_free(&d);
}

static void t_stats_empty_list(void)
{
    fx f;
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "NoStats", 0x00, 0, 0, 1, 0);
    fx_stats(&f, NULL, NULL, 0, 0);          /* terminator only           */
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse_ok("stats_empty_list", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "stats_empty_list parses strict");
    CHECK(d.stat_count == 0 && d.stats == NULL && d.stat_pad_bits == 0,
          "empty stat list, zero pad");
    d2r_d2s_free(&d);
}

static void t_stats_byte_edge(void)
{
    /* 7 x 32-bit experience stats + 9-bit terminator = 296 bits = 37
     * bytes exactly: the attribute stream ends ON the byte edge. */
    fx f;
    uint16_t ids[7];
    uint32_t vals[7];
    d2r_d2s_doc d;
    size_t len;

    fx_header(&f, D2R_D2S_VERSION, "EdgeCase", 0x00, 0, 0, 1, 0);
    for (unsigned i = 0; i < 7; i++) {
        ids[i] = 13;
        vals[i] = 0x01000000u + i;
    }
    fx_stats(&f, ids, vals, 7, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    len = fx_finish(&f);
    CHECK(len == 765 + 2 + 37 + 32 + 4 + 4,
          "byte-edge stats authored length 844");
    CHECK(fx_parse_ok("stats_byte_edge", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "stats_byte_edge parses strict");
    CHECK(d.stat_count == 7 && d.stat_pad_bits == 0, "7 stats, pad 0");
    {
        int same = 1;
        for (unsigned i = 0; i < 7; i++)
            same = same && st_at(&d, i)->id == 13 &&
                   (uint32_t)st_at(&d, i)->value == 0x01000000u + i;
        CHECK(same, "all 7 stat values exact at byte edge");
    }
    d2r_d2s_free(&d);
}

static void t_stats_multibyte(void)
{
    fx f;
    uint16_t ids[3] = { 0, 7, 13 };
    uint32_t vals[3] = { 555, 0x155555u, 0xDEADBEEFu };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "WideBits", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 3, 5);           /* non-zero authored pad     */
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse_ok("stats_multibyte", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "stats_multibyte parses strict");
    CHECK(d.stat_count == 3 && d.stat_pad_bits == 5, "pad value 5 kept");
    CHECK(st_at(&d, 0)->value == 555, "10-bit strength exact");
    CHECK(st_at(&d, 1)->value == 0x155555, "21-bit maxhp exact");
    CHECK((uint32_t)st_at(&d, 2)->value == 0xDEADBEEFu, "32-bit xp exact");
    d2r_d2s_free(&d);
}

static void t_header_fields(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;
    uint8_t sk[D2R_D2S_SKILL_SLOTS];

    fx_header(&f, D2R_D2S_VERSION, "FieldHero", 0x2C, 4, 6, 99, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 0);
    fx_finish(&f);
    CHECK(fx_parse_ok("header_fields_skills_echo", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "header_fields_skills_echo parses strict");
    CHECK(d.hdr.status == 0x2C && d.hdr.progression == 4 &&
          d.hdr.cls == 6 && d.hdr.level == 99,
          "status/progression/class/level echoed");
    CHECK(d.hdr.difficulty[0] == 0x84 && d.hdr.timestamp == 0x40404040u,
          "difficulty/timestamp echoed");
    CHECK(d.hdr.quest_tag[0] == 'W' && d.hdr.waypoint_tag[0] == 'W' &&
          d.hdr.npc_tag[0] == 'w', "header section tags echoed");
    for (unsigned i = 0; i < D2R_D2S_SKILL_SLOTS; i++)
        sk[i] = (uint8_t)(i * 7 + 1);
    CHECK(memcmp(d.ch.skills, sk, sizeof(sk)) == 0, "30 skill bytes exact");
    d2r_d2s_free(&d);
}

/* ------------------------------------------------------------------ *
 * B. header validation (strict vs lenient)
 * ------------------------------------------------------------------ */
static void t_version(uint32_t version, const char *name, const char *label)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, version, "OldSave", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse(name, &f, &g_db, 1, 0, &d) == D2R_D2S_ERR_VERSION, label);
    d2r_d2s_free(&d);
}

static void t_version_89(void)
{
    t_version(89, "version_89_1_08era_rejected",
              "1.08-era version 89 rejected VERSION");
}

static void t_version_92(void)
{
    t_version(92, "version_92_1_09d_rejected",
              "1.09d version 92 rejected VERSION");
}

static void t_version_97(void)
{
    t_version(97, "version_97_future_rejected",
              "future version 97 rejected VERSION");
}

static void t_magic_corrupt(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "MagiCorr", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    f.buf[0] = 0x5A;                         /* magic byte flipped        */
    CHECK(fx_parse("magic_corrupt_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_MAGIC, "corrupt magic rejected strict");
    d2r_d2s_free(&d);
}

static void t_size_wrong(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "SizeOff", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    f.buf[0x08]++;                           /* size field now wrong      */
    CHECK(fx_parse("size_field_wrong_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_SIZE, "wrong size field rejected strict");
    d2r_d2s_free(&d);
}

static void t_checksum(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "CksumOk", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    /* agreement anchor: authored rotl-sum == production implementation */
    CHECK(d2r_d2s_checksum(f.buf, f.nbits >> 3) ==
          authored_checksum(f.buf, f.nbits >> 3),
          "authored checksum agrees with d2r_d2s_checksum");
    CHECK(fx_parse("checksum_valid", &f, &g_db, 1, 0, &d) == D2R_D2S_OK,
          "valid checksum accepted strict");
    d2r_d2s_free(&d);

    f.buf[0x30] ^= 0x01;                     /* corrupt one body byte     */
    CHECK(fx_parse("checksum_body_corrupt", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_CHECKSUM, "corrupt body rejected CHECKSUM strict");
    d2r_d2s_free(&d);
    CHECK(fx_parse("checksum_body_corrupt", &f, &g_db, 0, 0, &d) ==
          D2R_D2S_OK, "corrupt body accepted lenient (oracle mode)");
    d2r_d2s_free(&d);
    f.buf[0x30] ^= 0x01;

    f.buf[0x0C] = 0;                         /* zero the checksum field   */
    CHECK(fx_parse("checksum_field_zeroed", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_CHECKSUM, "zeroed checksum rejected strict");
    d2r_d2s_free(&d);
    CHECK(fx_parse("checksum_field_zeroed", &f, &g_db, 0, 0, &d) ==
          D2R_D2S_OK, "zeroed checksum accepted lenient");
    d2r_d2s_free(&d);
}

static void t_npc_tag(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "NoW4Tag", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    f.buf[D2R_D2S_OFF_NPC] = 'x';            /* "w4" -> "x4"              */
    fx_finish(&f);                           /* re-checksum the flip      */
    CHECK(fx_parse("npc_tag_missing", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_MAGIC, "missing w4 rejected strict");
    d2r_d2s_free(&d);
    CHECK(fx_parse("npc_tag_missing", &f, &g_db, 0, 0, &d) == D2R_D2S_OK,
          "missing w4 accepted lenient");
    d2r_d2s_free(&d);
}

static void t_classic_with_tail(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "MixMode", 0x00, 0, 0, 1, 0); /* classic */
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);                   /* expansion tail anyway     */
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 0);
    fx_finish(&f);
    CHECK(fx_parse("classic_with_expansion_tail", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_SIZE, "classic + tail rejected SIZE strict");
    d2r_d2s_free(&d);
    CHECK(fx_parse("classic_with_expansion_tail", &f, &g_db, 0, 0, &d) ==
          D2R_D2S_OK, "classic + tail accepted lenient (tail skipped)");
    CHECK(!d.has_expansion_tail, "classic doc reports no tail");
    d2r_d2s_free(&d);
}

/* ------------------------------------------------------------------ *
 * C. section order and gates
 * ------------------------------------------------------------------ */
static void bad_tag_case(const char *name, const char *repl, int want,
                         int which)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "TagBad", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    if (which == 0) {
        memcpy(f.buf + D2R_D2S_HEADER_SIZE, repl, 2); /* stats tag slot   */
        fx_skills(&f);
    } else if (which == 1) {
        fx_skills(&f);
        memcpy(f.buf + D2R_D2S_HEADER_SIZE + 2 + 4, repl, 2);
    } else {
        fx_skills(&f);
        f.nbits = (D2R_D2S_HEADER_SIZE + 2 + 4 + 32) * 8;
        fx_bytes(&f, repl, 2);                /* item list tag slot        */
        fx_u16(&f, 0);
    }
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse(name, &f, &g_db, 1, 0, &d) == want, name);
    d2r_d2s_free(&d);
}

static void t_stats_tag_bad(void)
{
    bad_tag_case("stats_tag_bad", "gx", D2R_D2S_ERR_MAGIC, 0);
}

static void t_skills_tag_bad(void)
{
    bad_tag_case("skills_tag_bad", "xy", D2R_D2S_ERR_MAGIC, 1);
}

static void t_item_list_tag_bad(void)
{
    bad_tag_case("item_list_tag_bad", "km", D2R_D2S_ERR_MAGIC, 2);
}

static void t_expansion_without_tail(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "NoTail", 0x20, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* stream ends after corpse  */
    fx_finish(&f);
    CHECK(fx_parse("expansion_without_tail", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_TRUNCATED, "expansion without tail: clean TRUNCATED");
    d2r_d2s_free(&d);
}

static void t_merc_list_without_seed(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec merc[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "GhostMer", 0x20, 0, 0, 1, 0); /* seed 0 */
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);
    merc[0] = c_amu_simple();                /* list the game wouldn't    */
    fx_item_list(&f, merc, 1);               /* write without a merc      */
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 0);
    fx_finish(&f);
    CHECK(fx_parse("merc_list_without_merc_seed", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_MAGIC, "merc list without seed: kf gate -> MAGIC");
    d2r_d2s_free(&d);
}

static void t_golem_flag_2(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "Golem2", 0x20, 0, 2, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "jf", 2);
    fx_bytes(&f, "kf", 2);
    fx_bits(&f, 8, 2);                       /* flag > 1                  */
    fx_finish(&f);
    CHECK(fx_parse("golem_flag_2_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_BAD_VALUE, "golem flag 2 rejected BAD_VALUE");
    d2r_d2s_free(&d);
}

/* ------------------------------------------------------------------ *
 * D. item codec boundaries
 * ------------------------------------------------------------------ */
static void ear_case(const char *name, const char *ename, int want_rc,
                     uint8_t want_pad)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec items[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "EarCase", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ear_def(ename, 0, 9);
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    {
        int rc = fx_parse(name, &f, &g_db, 1, 0, &d);
        CHECK(rc == want_rc, name);
        if (rc == D2R_D2S_OK)
            CHECK(d.item_count == 1 && di(&d, 0)->pad_bits == want_pad,
                  "ear pad bits exact");
    }
    d2r_d2s_free(&d);
}

static void t_ear_12(void)
{
    /* 75 header bits + 3 class + 7 level + 7*(12+1) name = 176 bits:
     * the ear record ends exactly on the byte edge (pad width 0). */
    ear_case("ear_name_12_byte_edge", "TwelveCharsX", D2R_D2S_OK, 0);
}

static void t_ear_15(void)
{
    /* 197 bits: pad width 3, authored pad value 0. */
    ear_case("ear_name_max15", "FifteenCharsXXX", D2R_D2S_OK, 0);
}

static void t_ear_16(void)
{
    /* One char past D2R_D2S_MAX_NAME: clean LIMIT, no crash. */
    ear_case("ear_name_16_rejected", "SixteenCharsXXXX",
             D2R_D2S_ERR_LIMIT, 0);
}

static void t_item_pads(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec items[1];
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "PadCase", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("amu");
    items[0].simple = 1;
    items[0].pad = 0x5;                      /* authored non-zero pad     */
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("item_pad_value5", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "item_pad_value5 parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->pad_bits == 5,
          "simple item pad value 5 kept");
    d2r_d2s_free(&d);

    fx_header(&f, D2R_D2S_VERSION, "PadZero", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("amu");
    items[0].simple = 1;
    items[0].pad = 0;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("item_pad_zero", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "item_pad_zero parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->pad_bits == 0,
          "simple item pad 0 kept");
    d2r_d2s_free(&d);
}

static void t_mod_variants(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec items[1];
    d2r_d2s_doc d;

    /* empty mod list */
    fx_header(&f, D2R_D2S_VERSION, "NoMods", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("amu");
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("mod_list_empty", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "mod_list_empty parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->mod_count == 0 &&
          di(&d, 0)->mods == NULL, "empty mod list");
    d2r_d2s_free(&d);

    /* single + param-carrying mods */
    fx_header(&f, D2R_D2S_VERSION, "ModPar", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("amu");
    items[0].mods[0] = m1(0, 37);
    items[0].mods[1] = mp(107, 301, 3);      /* +1 to skill 301           */
    items[0].nmods = 2;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("mod_single_and_param", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "mod_single_and_param parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->mod_count == 2 &&
          di(&d, 0)->mods && di(&d, 0)->mods[0].id == 0 &&
          di(&d, 0)->mods[0].raw[0] == 37 &&
          di(&d, 0)->mods[1].id == 107 &&
          di(&d, 0)->mods[1].param[0] == 301 &&
          di(&d, 0)->mods[1].raw[0] == 3, "param + value mods exact");
    d2r_d2s_free(&d);

    /* chained pair 17/18 */
    fx_header(&f, D2R_D2S_VERSION, "ModPair", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("amu");
    items[0].mods[0] = m2(17, 120, 200);     /* +max/min damage percent   */
    items[0].nmods = 1;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("mod_chained_pair", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "mod_chained_pair parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->mod_count == 1 &&
          di(&d, 0)->mods && di(&d, 0)->mods[0].id == 17 &&
          di(&d, 0)->mods[0].nvals == 2 &&
          di(&d, 0)->mods[0].raw[0] == 120 &&
          di(&d, 0)->mods[0].raw[1] == 200, "chained pair raws exact");
    d2r_d2s_free(&d);
}

static void t_item_optional_fields(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    ispec items[1];
    d2r_d2s_doc d;

    /* stackable weapon quantity + durability */
    fx_header(&f, D2R_D2S_VERSION, "StackIt", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("jav");
    items[0].quality = D2R_D2S_Q_SUPERIOR;
    items[0].superior_id = 4;
    items[0].max_dur = 4;
    items[0].dur = 3;
    items[0].quantity = 321;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("stackable_quantity", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "stackable_quantity parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->has_quantity &&
          di(&d, 0)->quantity == 321 && di(&d, 0)->has_durability &&
          di(&d, 0)->max_durability == 4 && di(&d, 0)->durability == 3 &&
          di(&d, 0)->superior_id == 4,
          "quantity/durability/superior exact");
    d2r_d2s_free(&d);

    /* tome field */
    fx_header(&f, D2R_D2S_VERSION, "TomeIt", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("tbk");
    items[0].tome_bits = 13;
    items[0].quantity = 20;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("tome_field", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "tome_field parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->has_tome &&
          di(&d, 0)->tome_bits == 13 && di(&d, 0)->quantity == 20,
          "tome bits + quantity exact");
    d2r_d2s_free(&d);

    /* quest difficulty */
    fx_header(&f, D2R_D2S_VERSION, "QuestIt", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("bks");
    items[0].simple = 1;
    items[0].quest_diff = 2;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("quest_difficulty_field", &f, &g_db, 1, &d) ==
          D2R_D2S_OK, "quest_difficulty_field parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->has_quest_diff &&
          di(&d, 0)->quest_diff == 2, "quest difficulty exact");
    d2r_d2s_free(&d);

    /* runeword mods */
    fx_header(&f, D2R_D2S_VERSION, "RuneIt", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("swd");
    items[0].runeword = 1;
    items[0].runeword_id = 27;
    items[0].rw_mods[0] = mp(107, 301, 5);   /* +1 skill 301; 9/3-bit widths */
    items[0].n_rw = 1;
    items[0].max_dur = 0;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("runeword_mods", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "runeword_mods parses strict");
    CHECK(d.item_count == 1 && di(&d, 0)->runeword &&
          di(&d, 0)->runeword_id == 27 &&
          di(&d, 0)->runeword_mod_count == 1 &&
          di(&d, 0)->runeword_mods &&
          di(&d, 0)->runeword_mods[0].id == 107 &&
          di(&d, 0)->runeword_mods[0].param[0] == 301 &&
          di(&d, 0)->runeword_mods[0].raw[0] == 5,
          "runeword id + mods exact");
    d2r_d2s_free(&d);

    /* set item with two set lists */
    fx_header(&f, D2R_D2S_VERSION, "SetItem", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("lrg");
    items[0].quality = D2R_D2S_Q_SET;
    items[0].set_id = 99;
    items[0].set_mask = 0x05;
    items[0].defense = 77;
    items[0].max_dur = 60;
    items[0].dur = 41;
    items[0].set_lists[0][0] = m1(0, 19);    /* ids from authored schema  */
    items[0].n_set[0] = 1;
    items[0].set_lists[2][0] = m1(31, 33);
    items[0].n_set[2] = 1;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("set_item_lists", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "set_item_lists parses strict");
    CHECK(d.item_count == 1 &&
          di(&d, 0)->quality == D2R_D2S_Q_SET && di(&d, 0)->set_id == 99 &&
          di(&d, 0)->set_list_mask == 0x05 &&
          di(&d, 0)->set_mod_count[0] == 1 && di(&d, 0)->set_mods[0] &&
          di(&d, 0)->set_mods[0][0].id == 0 &&
          di(&d, 0)->set_mods[0][0].raw[0] == 19 &&
          di(&d, 0)->set_mod_count[2] == 1 && di(&d, 0)->set_mods[2] &&
          di(&d, 0)->set_mods[2][0].id == 31 &&
          di(&d, 0)->set_mods[2][0].raw[0] == 33 &&
          di(&d, 0)->set_mod_count[1] == 0, "set lists exact");
    d2r_d2s_free(&d);

    /* rare with sparse affix mask */
    fx_header(&f, D2R_D2S_VERSION, "RareOne", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    items[0] = ispec_def("rin");
    items[0].quality = D2R_D2S_Q_RARE;
    items[0].rare_name1 = 12;
    items[0].rare_name2 = 200;
    items[0].rare_mask = 0x15;               /* slots 0, 2, 4             */
    items[0].rare_affix[0] = 1001;
    items[0].rare_affix[2] = 3;
    items[0].rare_affix[4] = 2047;
    fx_item_list(&f, items, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);                           /* corpse: none              */
    fx_finish(&f);
    CHECK(fx_parse_ok("rare_affix_sparse", &f, &g_db, 1, &d) == D2R_D2S_OK,
          "rare_affix_sparse parses strict");
    CHECK(d.item_count == 1 &&
          di(&d, 0)->rare_affix_present == 0x15 &&
          di(&d, 0)->rare_affix[0] == 1001 &&
          di(&d, 0)->rare_affix[2] == 3 &&
          di(&d, 0)->rare_affix[4] == 2047, "sparse rare affixes exact");
    d2r_d2s_free(&d);
}

/* ------------------------------------------------------------------ *
 * E. rejections
 * ------------------------------------------------------------------ */
static void one_item_case(const char *name, const ispec *it, unsigned flags,
                          int want_rc, const char *label)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    fx_header(&f, D2R_D2S_VERSION, "OneItem", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_item_list(&f, it, 1);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse(name, &f, &g_db, 1, flags, &d) == want_rc, label);
    d2r_d2s_free(&d);
}

static void t_item_negatives(void)
{
    ispec it;

    /* bad item record magic: forge raw bytes, not via fx_item */
    {
        fx f;
        uint16_t ids[1] = { 12 };
        uint32_t vals[1] = { 1 };
        d2r_d2s_doc d;
        fx_header(&f, D2R_D2S_VERSION, "BadRec", 0x00, 0, 0, 1, 0);
        fx_stats(&f, ids, vals, 1, 0);
        fx_skills(&f);
        fx_bits(&f, 16, 0x4D4A);             /* list "JM"                 */
        fx_u16(&f, 1);                       /* one tree                  */
        fx_bytes(&f, "XX", 2);               /* record magic is wrong     */
        fx_bits(&f, 8 * 30, 0);
        fx_bytes(&f, "JM", 2);
        fx_u16(&f, 0);
        fx_finish(&f);
        CHECK(fx_parse("item_bad_record_magic", &f, &g_db, 1, 0, &d) ==
              D2R_D2S_ERR_ITEM, "bad record magic -> ITEM");
        d2r_d2s_free(&d);
    }

    /* unknown code under both policies */
    {
        fx f;
        uint16_t ids[1] = { 12 };
        uint32_t vals[1] = { 1 };
        d2r_d2s_doc d;
        it = ispec_def("zzzz");
        fx_header(&f, D2R_D2S_VERSION, "ZapCode", 0x00, 0, 0, 1, 0);
        fx_stats(&f, ids, vals, 1, 0);
        fx_skills(&f);
        fx_item_list(&f, &it, 1);
        fx_bytes(&f, "JM", 2);
        fx_u16(&f, 0);
        fx_finish(&f);
        CHECK(fx_parse("unknown_code_legacy_ok", &f, &g_db, 1, 0, &d) ==
              D2R_D2S_OK, "unknown code parses under legacy policy");
        CHECK(d.item_count == 1 && !strcmp(di(&d, 0)->code, "zzzz") &&
              !di(&d, 0)->has_durability && di(&d, 0)->mod_count == 0,
              "unknown code item present, zero traits");
        d2r_d2s_free(&d);
        CHECK(fx_parse("unknown_code_rejected", &f, &g_db, 1,
                       D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS, &d) ==
              D2R_D2S_ERR_UNKNOWN_ITEM,
              "unknown code rejected under REJECT policy");
        d2r_d2s_free(&d);
    }

    /* truly empty (all-space) code, hand-packed extended item */
    {
        fx f;
        uint16_t ids[1] = { 12 };
        uint32_t vals[1] = { 1 };
        d2r_d2s_doc d;
        fx_header(&f, D2R_D2S_VERSION, "SpCode", 0x00, 0, 0, 1, 0);
        fx_stats(&f, ids, vals, 1, 0);
        fx_skills(&f);
        fx_bits(&f, 16, 0x4D4A);
        fx_u16(&f, 1);
        fx_bytes(&f, "    ", 4);             /* no code chars at all      */
        fx_bits(&f, 3, 0);                   /* sockets_filled            */
        fx_bits(&f, 32, 1);                  /* uid                       */
        fx_bits(&f, 7, 1);                   /* ilvl                      */
        fx_bits(&f, 4, 2);                   /* quality NORMAL            */
        fx_bits(&f, 1, 0);                   /* has_pictures              */
        fx_bits(&f, 1, 0);                   /* is_class_specific         */
        fx_bits(&f, 1, 0);                   /* timestamp                 */
        fx_bits(&f, 9, D2R_D2S_STAT_ID_END); /* empty mod list            */
        fx_align(&f, 0);
        fx_bytes(&f, "JM", 2);
        fx_u16(&f, 0);
        fx_finish(&f);
        CHECK(fx_parse("item_code_empty", &f, &g_db, 1, 0, &d) ==
              D2R_D2S_ERR_ITEM, "all-space code -> ITEM");
        d2r_d2s_free(&d);
    }

    /* ear that claims to be extended */
    it = ear_def("Wrong", 0, 1);
    it.simple = 0;
    one_item_case("ear_extended_rejected", &it, 0, D2R_D2S_ERR_ITEM,
                  "extended ear -> ITEM");

    /* quality 0 and quality 10 */
    it = ispec_def("amu");
    it.quality = 0;
    one_item_case("quality_zero_rejected", &it, 0, D2R_D2S_ERR_BAD_VALUE,
                  "quality 0 -> BAD_VALUE");
    it.quality = 10;
    one_item_case("quality_ten_rejected", &it, 0, D2R_D2S_ERR_BAD_VALUE,
                  "quality 10 -> BAD_VALUE");
}

static void t_oversized_counts(void)
{
    fx f;
    uint16_t ids[1] = { 12 };
    uint32_t vals[1] = { 1 };
    d2r_d2s_doc d;

    /* main item list tree count 8193 = D2R_D2S_MAX_ITEMS + 1 */
    fx_header(&f, D2R_D2S_VERSION, "BigList", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bits(&f, 16, 0x4D4A);
    fx_u16(&f, (uint16_t)(D2R_D2S_MAX_ITEMS + 1));
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse("item_count_8193_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_LIMIT, "tree count 8193 -> LIMIT");
    d2r_d2s_free(&d);

    /* 0xFFFF */
    fx_header(&f, D2R_D2S_VERSION, "HugeList", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bits(&f, 16, 0x4D4A);
    fx_u16(&f, 0xFFFF);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse("item_count_65535_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_LIMIT, "tree count 0xFFFF -> LIMIT");
    d2r_d2s_free(&d);

    /* corpse count 2 */
    fx_header(&f, D2R_D2S_VERSION, "TwoCorp", 0x00, 0, 0, 1, 0);
    fx_stats(&f, ids, vals, 1, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 2);
    fx_finish(&f);
    CHECK(fx_parse("corpse_count_2_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_LIMIT, "corpse count 2 -> LIMIT");
    d2r_d2s_free(&d);
}

static void t_stat_limits(void)
{
    fx f;
    d2r_d2s_doc d;

    /* 513 stats = D2R_D2S_MAX_STATS + 1 */
    fx_header(&f, D2R_D2S_VERSION, "ManySta", 0x00, 0, 0, 1, 0);
    fx_bytes(&f, "gf", 2);
    for (unsigned i = 0; i <= D2R_D2S_MAX_STATS; i++) {
        fx_bits(&f, 9, 12);
        fx_bits(&f, 7, 1);
    }
    fx_bits(&f, 9, D2R_D2S_STAT_ID_END);
    fx_align(&f, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse("stat_count_513_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_LIMIT, "513 stats -> LIMIT");
    d2r_d2s_free(&d);

    /* stat id absent from the schema */
    fx_header(&f, D2R_D2S_VERSION, "UnkStat", 0x00, 0, 0, 1, 0);
    fx_bytes(&f, "gf", 2);
    fx_bits(&f, 9, 499);                     /* not in g_defs             */
    fx_bits(&f, 16, 1);                      /* filler value bits         */
    fx_bits(&f, 9, D2R_D2S_STAT_ID_END);
    fx_align(&f, 0);
    fx_skills(&f);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_bytes(&f, "JM", 2);
    fx_u16(&f, 0);
    fx_finish(&f);
    CHECK(fx_parse("stat_unknown_id_rejected", &f, &g_db, 1, 0, &d) ==
          D2R_D2S_ERR_SCHEMA, "unknown stat id -> SCHEMA");
    d2r_d2s_free(&d);
}

/* ------------------------------------------------------------------ *
 * F. truncation sweeps + fuzz (decoder fuzz convention)
 * ------------------------------------------------------------------ */
static void t_truncation(void)
{
    fx f;
    d2r_d2s_doc d;
    size_t len;
    int errs, total;

    build_full(&f);
    len = fx_finish(&f);
    CHECK(len > 880, "full fixture built");

    /* spot boundaries first */
    {
        int rc = d2r_d2s_parse_ex(f.buf, D2R_D2S_HEADER_SIZE - 1, &g_schema,
                                  &g_db, 0, 0, &d);
        CHECK(rc == D2R_D2S_ERR_ARG, "cut 764 -> ARG (below header size)");
        d2r_d2s_free(&d);
        rc = d2r_d2s_parse_ex(f.buf, D2R_D2S_HEADER_SIZE, &g_schema, &g_db,
                              0, 0, &d);
        CHECK(rc == D2R_D2S_ERR_TRUNCATED, "cut 765 -> TRUNCATED (no gf)");
        d2r_d2s_free(&d);
    }

    errs = 0;
    total = 0;
    for (size_t cut = 0; cut < len; cut++) {
        if (d2r_d2s_parse_ex(f.buf, cut, &g_schema, &g_db, 0, 0, &d) !=
            D2R_D2S_OK)
            errs++;
        total++;
        d2r_d2s_free(&d);
    }
    CHECK(errs == total, "every lenient truncation rejected");
    (void)fx_parse_ok("truncation_sweep_lenient", &f, &g_db, 0, &d);
    d2r_d2s_free(&d);

    errs = 0;
    total = 0;
    for (size_t cut = 0; cut < len; cut++) {
        if (d2r_d2s_parse_ex(f.buf, cut, &g_schema, &g_db, 1, 0, &d) !=
            D2R_D2S_OK)
            errs++;
        total++;
        d2r_d2s_free(&d);
    }
    CHECK(errs == total, "every strict truncation rejected");
    (void)fx_parse_ok("truncation_sweep_strict", &f, &g_db, 1, &d);
    d2r_d2s_free(&d);

    /* sanity: the untruncated fixture itself parses */
    CHECK(d2r_d2s_parse_ex(f.buf, len, &g_schema, &g_db, 1, 0, &d) ==
          D2R_D2S_OK, "full fixture parses strict");
    CHECK(d.item_count == 3 && d.corpse_item_count == 1 &&
          d.merc_item_count == 1 && d.golem_item_count == 1,
          "full fixture containers exact");
    d2r_d2s_free(&d);
}

static void t_bitflip_fuzz(void)
{
    fx f;
    d2r_d2s_doc d;
    size_t len;
    uint32_t seed = 444555666u;
    uint8_t *m;

    build_full(&f);
    len = fx_finish(&f);
    m = malloc(len);
    if (!m)
        abort();
    for (unsigned iter = 0; iter < 2000; iter++) {
        memcpy(m, f.buf, len);
        for (unsigned k = 0; k < 1 + iter % 4; k++) {
            seed = seed * 1103515245u + 12345u;
            size_t pos = D2R_D2S_HEADER_SIZE +
                         (seed >> 8) % (len - D2R_D2S_HEADER_SIZE);
            m[pos] ^= (uint8_t)(1u << ((seed >> 4) & 7));
        }
        d2r_d2s_parse_ex(m, len, &g_schema, &g_db, 0, 0, &d);
        d2r_d2s_free(&d);
    }
    free(m);
    CHECK(1, "bitflip_fuzz_survives (2000 authored-variant flips)");
    (void)fx_parse_ok("bitflip_fuzz_survives", &f, &g_db, 0, &d);
    d2r_d2s_free(&d);
}

/* ------------------------------------------------------------------ *
 * Matrix driver
 * ------------------------------------------------------------------ */
typedef struct {
    const char *name;
    void (*fn)(void);
} mcase;

static const mcase g_cases[] = {
    { "classic_minimal",              t_classic_minimal },
    { "expansion_minimal",            t_expansion_minimal },
    { "expansion_merc_simple",        t_expansion_merc },
    { "expansion_golem_simple",       t_expansion_golem },
    { "expansion_merc_golem",         t_expansion_merc_golem },
    { "ear_only_no_db",               t_ear_only_no_db },
    { "extended_magic_armor",         t_extended_magic_armor },
    { "socketed_parent_two_children", t_socketed_parent_child },
    { "corpse_one_item",              t_corpse_one_item },
    { "stats_empty_list",             t_stats_empty_list },
    { "stats_byte_edge",              t_stats_byte_edge },
    { "stats_multibyte",              t_stats_multibyte },
    { "header_fields_skills_echo",    t_header_fields },
    { "version_89_1_08era_rejected",  t_version_89 },
    { "version_92_1_09d_rejected",    t_version_92 },
    { "version_97_future_rejected",   t_version_97 },
    { "magic_corrupt_rejected",       t_magic_corrupt },
    { "size_field_wrong_rejected",    t_size_wrong },
    { "checksum_body_corrupt",        t_checksum },
    { "npc_tag_missing",              t_npc_tag },
    { "classic_with_expansion_tail",  t_classic_with_tail },
    { "stats_tag_bad",                t_stats_tag_bad },
    { "skills_tag_bad",               t_skills_tag_bad },
    { "item_list_tag_bad",            t_item_list_tag_bad },
    { "expansion_without_tail",       t_expansion_without_tail },
    { "merc_list_without_merc_seed",  t_merc_list_without_seed },
    { "golem_flag_2_rejected",        t_golem_flag_2 },
    { "ear_name_12_byte_edge",        t_ear_12 },
    { "ear_name_max15",               t_ear_15 },
    { "ear_name_16_rejected",         t_ear_16 },
    { "item_pads",                    t_item_pads },
    { "mod_variants",                 t_mod_variants },
    { "item_optional_fields",         t_item_optional_fields },
    { "item_negatives",               t_item_negatives },
    { "oversized_counts",             t_oversized_counts },
    { "stat_limits",                  t_stat_limits },
    { "truncation_matrix",            t_truncation },
    { "bitflip_fuzz_survives",        t_bitflip_fuzz },
};

static void run_case(unsigned idx, const mcase *c)
{
    int before = g_fail;
    c->fn();
    printf("%s %2u %s\n", g_fail == before ? "ok  " : "FAIL", idx, c->name);
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--emit")) {
        g_emit = 1;
        g_emit_dir = argv[2];
    } else if (argc != 1) {
        fprintf(stderr, "usage: %s [--emit DIR]\n", argv[0]);
        return 2;
    }
    alarm(120);

    for (unsigned i = 0; i < sizeof(g_cases) / sizeof(g_cases[0]); i++)
        run_case(i + 1, &g_cases[i]);

    printf("save-variant-matrix: %s (%u cases, %d checks, %d failures)%s\n",
           g_fail ? "FAIL" : "PASS",
           (unsigned)(sizeof(g_cases) / sizeof(g_cases[0])), g_checks,
           g_fail, g_emit ? " [fixtures emitted]" : "");
    return g_fail ? 1 : 0;
}
