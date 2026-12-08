/* Authored fixtures only. Define D2R_D2S_ITEMDB_INTEGRATION and link d2s.c
 * to also run strict save roundtrips with the existing ItemStatCost parser. */
#include "d2r/d2s_itemdb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define TXT(s) (d2r_d2s_txt){s, sizeof(s) - 1}
static const char types[] =
    "\xef\xbb\xbfItemType\tEquiv2\tCode\tEquiv1\r\n"
    "Quest\t\tques\t\r\n"
    "Normal\t\tnorm\t\r\n"
    "Child\tques\tqsub\tnorm\r\n"
    "Grandchild\t\tdeep\tqsub\r\n"
    "Cycle one\tques\tcyc1\tcyc2\r\n"
    "Cycle two\t\tcyc2\tcyc1\r\n"
    "Isolated cycle\t\tloop\tloop\r\n"
    "Expansion\t\t\t\r\n"
    "Ignored non-record\t\t\t\r\n";
static const char empty[] = "code\tstackable\ttype\ttype2\n";
static const char armor[] =
    "name\tcode\tstackable\ttype\ttype2\n"
    "Authored armor\ta01 \t0\tnorm\t\n";
static const char weapons[] =
    "type\tstackable\tcode\n"
    "norm\t1\tw01\n"
    "norm\t\tw00\n";
static const char misc[] =
    "code\tstackable\ttype\ttype2\n"
    "tbk\t1\tnorm\t\n"
    "ibk\t1\tnorm\t\n"
    "q01\t0\tdeep\t\n"
    "q02\t0\tnorm\tqsub\n"
    "q03\t0\tcyc2\t\n"
    "n001\t0\tloop\t\n"
    "Expansion\t\t\t\n"
    "\t\t\t\n"
    "n02\t0\tnorm\t"; /* no final newline */
static d2r_d2s_itemdb *fixture(void)
{
    d2r_d2s_itemdb *db = NULL;
    CHECK(d2r_d2s_itemdb_create(TXT(armor), TXT(weapons), TXT(misc),
                               TXT(types), &db) == D2R_D2S_OK);
    return db;
}
static void traits(d2r_d2s_item_db view, const char *code,
                   int a, int w, int s, int t, int q)
{
    d2r_d2s_item_traits v;
    memset(&v, 0xff, sizeof(v));
    CHECK(view.lookup(view.ud, code, &v) == 1);
    CHECK(v.armor == a && v.weapon == w && v.stackable == s &&
          v.tome == t && v.quest == q);
}
static void test_lookup(void)
{
    d2r_d2s_itemdb *db = fixture();
    d2r_d2s_item_db view = d2r_d2s_itemdb_view(db);
    CHECK(d2r_d2s_itemdb_count(db) == 10);
    traits(view, "a01", 1, 0, 0, 0, 0);
    traits(view, "a01 ", 1, 0, 0, 0, 0);
    traits(view, "w01", 0, 1, 1, 0, 0);
    traits(view, "w00", 0, 1, 0, 0, 0);
    traits(view, "tbk", 0, 0, 1, 1, 0);
    traits(view, "ibk", 0, 0, 1, 1, 0);
    traits(view, "q01", 0, 0, 0, 0, 1);
    traits(view, "q02", 0, 0, 0, 0, 1);
    traits(view, "q03", 0, 0, 0, 0, 1);
    traits(view, "n001", 0, 0, 0, 0, 0);
    traits(view, "n02", 0, 0, 0, 0, 0);
    const char *missing[] = {"", "A01", "nope", "a 1", "xxxxx", NULL};
    for (size_t i = 0; i < sizeof(missing) / sizeof(missing[0]); ++i) {
        d2r_d2s_item_traits v = {1,1,1,1,1};
        CHECK(view.lookup(view.ud, missing[i], &v) == 0);
        CHECK(!v.armor && !v.weapon && !v.stackable && !v.tome && !v.quest);
    }
    CHECK(view.lookup(view.ud, "a01", NULL) == 0);
    view = d2r_d2s_itemdb_view(NULL);
    d2r_d2s_item_traits v = {1,1,1,1,1};
    CHECK(view.lookup(view.ud, "a01", &v) == 0 && !v.armor);
    CHECK(d2r_d2s_itemdb_count(NULL) == 0);
    d2r_d2s_itemdb_free(db);
    d2r_d2s_itemdb_free(NULL);
}
static void bad(d2r_d2s_txt a, d2r_d2s_txt w, d2r_d2s_txt m,
                d2r_d2s_txt t, int expected)
{
    d2r_d2s_itemdb *db = (d2r_d2s_itemdb *)&checks;
    CHECK(d2r_d2s_itemdb_create(a, w, m, t, &db) == expected);
    CHECK(db == NULL);
}
static void test_errors(void)
{
    static const char *invalid_items[] = {
        "code\ttype\nabc\tnorm\n", /* missing stackable */
        "code\tstackable\ttype\nabc\t2\tnorm\n",
        "code\tstackable\ttype\nabc\t-1\tnorm\n",
        "code\tstackable\ttype\nabc\t1x\tnorm\n",
        "code\tstackable\ttype\nabc\t0\tabsent\n",
        "code\tstackable\ttype\nabc\t0\n",
        "code\ttype\tstackable\nabc\tnorm\n",
        "code\tstackable\ttype\nabcde\t0\tnorm\n",
        "code\tstackable\ttype\na c\t0\tnorm\n",
        "code\tstackable\ttype\nabc\t0\tnorm\nabc\t0\tnorm\n",
        "code\tstackable\ttype\ttype2\nabc\t0\tnorm\tbad\n",
        "code\tcode\tstackable\ttype\nabc\tdef\t0\tnorm\n",
        "code\tstackable\ttype\ttype2\ttype2\n",
        "code\tstackable\n",
        "", "\n"
    };
    for (size_t i = 0; i < sizeof(invalid_items)/sizeof(invalid_items[0]); ++i)
        bad(TXT(empty), TXT(empty), (d2r_d2s_txt){invalid_items[i], strlen(invalid_items[i])},
            TXT(types), D2R_D2S_ERR_SCHEMA);
    static const char *invalid_types[] = {
        "Code\tEquiv1\nques\t\n",
        "Code\tEquiv1\tEquiv2\nques\t\t\nques\t\t\n",
        "Code\tEquiv1\tEquiv2\nques\tbad\t\n",
        "Code\tEquiv1\tEquiv2\nques\t\tbad\n",
        "Code\tEquiv1\tEquiv2\nlonger\t\t\n",
        "Code\tEquiv1\tEquiv2\nques\t\n",
        "Code\tEquiv1\tEquiv2\n",
        "Code\tEquiv1\tEquiv2\tCode\n",
        "Code\tEquiv1\tEquiv2\nques\tlonger\t\n"
    };
    for (size_t i = 0; i < sizeof(invalid_types)/sizeof(invalid_types[0]); ++i)
        bad(TXT(empty), TXT(empty), TXT(empty),
            (d2r_d2s_txt){invalid_types[i], strlen(invalid_types[i])}, D2R_D2S_ERR_SCHEMA);
    bad(TXT(armor), TXT(armor), TXT(misc), TXT(types), D2R_D2S_ERR_SCHEMA);
    bad((d2r_d2s_txt){NULL,0}, TXT(empty), TXT(empty), TXT(types), D2R_D2S_ERR_ARG);
    bad(TXT(empty), TXT(empty), TXT(empty), (d2r_d2s_txt){NULL,0}, D2R_D2S_ERR_ARG);
    bad(TXT(empty), TXT(empty), TXT(empty),
        (d2r_d2s_txt){types,64u*1024u*1024u+1}, D2R_D2S_ERR_LIMIT);
    const char nul[] = "code\tstackable\ttype\nabc\t0\tnorm\0junk";
    bad(TXT(empty), TXT(empty), TXT(nul), TXT(types), D2R_D2S_ERR_SCHEMA);
    CHECK(d2r_d2s_itemdb_create(TXT(armor), TXT(weapons), TXT(misc), TXT(types), NULL)
          == D2R_D2S_ERR_ARG);
    d2r_d2s_itemdb *db = NULL;
    CHECK(d2r_d2s_itemdb_create(TXT(empty), TXT(empty), TXT(empty), TXT(types), &db) == 0);
    CHECK(d2r_d2s_itemdb_count(db) == 0);
    d2r_d2s_itemdb_free(db);
    /* Inputs are bounded, non-NUL-terminated, borrowed only during creation. */
    char *copy = malloc(sizeof(armor)-1);
    CHECK(copy != NULL);
    if (copy) {
        memcpy(copy, armor, sizeof(armor)-1);
        CHECK(d2r_d2s_itemdb_create((d2r_d2s_txt){copy,sizeof(armor)-1}, TXT(empty),
                                   TXT(empty), TXT(types), &db) == 0);
        CHECK(!memcmp(copy, armor, sizeof(armor)-1));
        memset(copy, 'x', sizeof(armor)-1); free(copy);
        traits(d2r_d2s_itemdb_view(db), "a01", 1,0,0,0,0);
        d2r_d2s_itemdb_free(db);
    }
    char many_columns[2050];
    memset(many_columns, '\t', sizeof(many_columns));
    bad(TXT(empty), TXT(empty), TXT(empty),
        (d2r_d2s_txt){many_columns,sizeof(many_columns)}, D2R_D2S_ERR_SCHEMA);
}
static void test_limits(void)
{
    /* Unique, authored 4-byte hex codes exercise capacity growth and caps. */
    size_t cap = 1024*1024;
    char *text = malloc(cap);
    CHECK(text != NULL);
    if (!text) return;
    size_t n = (size_t)snprintf(text,cap,"code\tstackable\ttype\n");
    for (unsigned i = 0; i < 32768; ++i)
        n += (size_t)snprintf(text+n,cap-n,"%04x\t0\tnorm\n",i);
    d2r_d2s_itemdb *db = NULL;
    CHECK(d2r_d2s_itemdb_create((d2r_d2s_txt){text,n},TXT(empty),TXT(empty),TXT(types),&db) == 0);
    CHECK(d2r_d2s_itemdb_count(db) == 32768);
    traits(d2r_d2s_itemdb_view(db),"7fff",1,0,0,0,0);
    d2r_d2s_itemdb_free(db);
    n += (size_t)snprintf(text+n,cap-n,"8000\t0\tnorm\n");
    bad((d2r_d2s_txt){text,n},TXT(empty),TXT(empty),TXT(types),D2R_D2S_ERR_LIMIT);
    n = (size_t)snprintf(text,cap,"Code\tEquiv1\tEquiv2\n");
    for (unsigned i = 0; i < 4096; ++i)
        n += (size_t)snprintf(text+n,cap-n,"%04x\t\t\n",i);
    CHECK(d2r_d2s_itemdb_create(TXT(empty),TXT(empty),TXT(empty),(d2r_d2s_txt){text,n},&db) == 0);
    d2r_d2s_itemdb_free(db);
    n += (size_t)snprintf(text+n,cap-n,"1000\t\t\n");
    bad(TXT(empty),TXT(empty),TXT(empty),(d2r_d2s_txt){text,n},D2R_D2S_ERR_LIMIT);
    free(text);
}
#ifdef D2R_D2S_ITEMDB_INTEGRATION
static const char isc[] =
    "Stat\tID\tCSvBits\tCSvSigned\tValShift\tSave Bits\tSave Add\tSave Param Bits\n"
    "character\t0\t10\t0\t0\t8\t32\t0\n"
    "defense\t31\t0\t0\t0\t11\t10\t0\n"
    "durability\t72\t0\t0\t0\t9\t0\t0\n"
    "maximum\t73\t0\t0\t0\t8\t0\t0\n"
    "difficulty\t356\t0\t0\t0\t2\t0\t0\n";
static void roundtrip(const d2r_d2s_stat_schema *schema)
{
    d2r_d2s_itemdb *db = fixture();
    d2r_d2s_item_db view = d2r_d2s_itemdb_view(db);
    d2r_d2s_doc doc = {0}, parsed = {0};
    d2r_d2s_item items[7] = {0};
    const char *codes[] = {"a01", "w01", "w00", "tbk", "q01", "q02", "n001"};
    for (unsigned i = 0; i < 7; ++i) {
        memcpy(items[i].code, codes[i], strlen(codes[i])+1);
        items[i].socket_of = UINT32_MAX;
        items[i].version = 101;
        items[i].quality = D2R_D2S_Q_NORMAL;
        items[i].ilvl = 1;
    }
    /* Independent expected traits: never derive writer flags from the db. */
    items[0].has_defense = 1; items[0].defense = 137;
    items[0].has_durability = 1; items[0].max_durability = 27; items[0].durability = 19;
    items[1].has_durability = 1; items[1].max_durability = 32; items[1].durability = 11;
    items[1].has_quantity = 1; items[1].quantity = 177;
    items[2].has_durability = 1; /* zero max: current durability absent */
    items[3].has_tome = 1; items[3].tome_bits = 21;
    items[3].has_quantity = 1; items[3].quantity = 13;
    items[4].has_quest_diff = 1; items[4].quest_diff = 2; items[4].simple = 1;
    items[5].has_quest_diff = 1; items[5].quest_diff = 1;
    doc.hdr.magic = 0xaa55aa55u; doc.hdr.version = 96;
    memcpy(doc.hdr.npc_tag, "w4", 2);
    doc.item_count = 7; doc.items = items;
    size_t need = 0, written = 0;
    CHECK(d2r_d2s_measure(&doc, schema, &need) == 0);
    uint8_t *buf = malloc(need), *again = malloc(need);
    CHECK(buf && again);
    if (!buf || !again) { free(buf); free(again); d2r_d2s_itemdb_free(db); return; }
    CHECK(d2r_d2s_save(&doc, schema, buf, need, &written) == 0 && written == need);
    CHECK(d2r_d2s_fix_checksum(buf, need) == 0);
    int err = d2r_d2s_parse(buf, need, schema, &view, 1, &parsed);
    CHECK(err == 0);
    if (!err && parsed.item_count == 7) {
        CHECK(parsed.items[0].has_defense && parsed.items[0].defense == 137);
        CHECK(parsed.items[0].max_durability == 27 && parsed.items[0].durability == 19);
        CHECK(parsed.items[1].has_quantity && parsed.items[1].quantity == 177);
        CHECK(parsed.items[1].max_durability == 32 && parsed.items[1].durability == 11);
        CHECK(parsed.items[2].has_durability && !parsed.items[2].max_durability);
        CHECK(parsed.items[3].has_tome && parsed.items[3].tome_bits == 21 && parsed.items[3].quantity == 13);
        CHECK(parsed.items[4].has_quest_diff && parsed.items[4].quest_diff == 2);
        CHECK(parsed.items[5].has_quest_diff && parsed.items[5].quest_diff == 1);
        CHECK(!parsed.items[6].has_quantity && !parsed.items[6].has_defense);
        CHECK(d2r_d2s_save(&parsed, schema, again, need, &written) == 0 && written == need);
        CHECK(!memcmp(buf, again, need));
    } else CHECK(parsed.item_count == 7);
    d2r_d2s_free(&parsed);
    CHECK(d2r_d2s_parse(buf, need, schema, NULL, 1, &parsed) != 0);
    d2r_d2s_free(&parsed);
    free(buf); free(again); d2r_d2s_itemdb_free(db);
}
static void test_integration(void)
{
    d2r_d2s_stat_def *defs = NULL;
    uint32_t count = 0;
    int err = d2r_d2s_schema_from_isc(isc, sizeof(isc)-1, &defs, &count);
    CHECK(err == 0);
    if (!err) {
        d2r_d2s_stat_schema schema = {defs,count};
        CHECK(d2r_d2s_schema_find(&schema,31)->save_add == 10);
        roundtrip(&schema);
    }
    free(defs);
}
#endif
int main(void)
{
    test_lookup(); test_errors(); test_limits();
#ifdef D2R_D2S_ITEMDB_INTEGRATION
    test_integration();
#endif
    printf("d2s_itemdb_test: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
