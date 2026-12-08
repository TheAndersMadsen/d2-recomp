/* Authored harness; tables and independently generated expected.inc stay private.
 * See docs/reversing/D2S_BUNDLE_ACCEPTANCE.md for the frozen bundle/run recipe.
 * This is synthetic record coverage, not real game-save compatibility. */
#include "d2r/d2s_itemdb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct expected { char code[5]; d2r_d2s_item_traits traits; };
#include "expected.inc"
static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static d2r_d2s_txt load(const char *dir, const char *name)
{
    char path[4096];
    int n = snprintf(path, sizeof(path), "%s/%s.txt", dir, name);
    if (n < 0 || (size_t)n >= sizeof(path)) exit(2);
    FILE *f = fopen(path, "rb");
    if (!f || fseek(f, 0, SEEK_END)) exit(2);
    long size = ftell(f);
    if (size < 0 || size > 1024 * 1024 || fseek(f, 0, SEEK_SET)) exit(2);
    char *data = malloc((size_t)size + 1);
    if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) exit(2);
    if (fclose(f)) exit(2);
    return (d2r_d2s_txt){data, (size_t)size};
}

static void base_doc(d2r_d2s_doc *doc)
{
    memset(doc, 0, sizeof(*doc));
    doc->hdr.magic = 0xaa55aa55u;
    doc->hdr.version = D2R_D2S_VERSION;
    memcpy(doc->hdr.npc_tag, "w4", 2);
    doc->hdr.status = 0x20;
    doc->hdr.merc_seed = 1;
    doc->has_expansion_tail = 1;
}

static d2r_d2s_item make_item(const struct expected *e)
{
    d2r_d2s_item item = {0};
    const d2r_d2s_item_traits *t = &e->traits;
    memcpy(item.code, e->code, sizeof(item.code));
    item.socket_of = UINT32_MAX;
    item.version = 101;
    item.quality = D2R_D2S_Q_NORMAL;
    item.ilvl = 1;
    item.has_defense = t->armor; item.defense = t->armor ? 137 : 0;
    item.has_durability = t->armor || t->weapon;
    item.max_durability = item.has_durability ? 27 : 0;
    item.durability = item.has_durability ? 19 : 0;
    item.has_quantity = t->stackable; item.quantity = t->stackable ? 13 : 0;
    item.has_tome = t->tome; item.tome_bits = t->tome ? 21 : 0;
    item.has_quest_diff = t->quest; item.quest_diff = t->quest ? 2 : 0;
    return item;
}

/* Place the same record list in each supported container. */
static void place(d2r_d2s_doc *doc, d2r_d2s_item *items, unsigned n,
                  unsigned container)
{
    base_doc(doc);
    switch (container) {
    case 0: doc->items = items; doc->item_count = n; break;
    case 1: doc->corpse_count = 1; doc->corpse_items = items;
            doc->corpse_item_count = n; break;
    case 2: doc->merc_items = items; doc->merc_item_count = n; break;
    case 3: doc->has_golem = 1; doc->golem_items = items;
            doc->golem_item_count = n; break;
    default: exit(2);
    }
}

static d2r_d2s_item *get_items(d2r_d2s_doc *doc, unsigned container,
                              unsigned n)
{
    switch (container) {
    case 0: CHECK(doc->item_count == n); return doc->items;
    case 1: CHECK(doc->corpse_count == 1 && doc->corpse_item_count == n);
            return doc->corpse_items;
    case 2: CHECK(doc->merc_item_count == n); return doc->merc_items;
    case 3: CHECK(doc->has_golem && doc->golem_item_count == n);
            return doc->golem_items;
    default: exit(2);
    }
}

static uint8_t *save(const d2r_d2s_doc *doc,
                     const d2r_d2s_stat_schema *schema, size_t *len)
{
    CHECK(d2r_d2s_measure(doc, schema, len) == D2R_D2S_OK);
    if (!*len || *len > 65536) exit(2);
    uint8_t *buf = malloc(*len);
    size_t written = 0;
    if (!buf) exit(2);
    int err = d2r_d2s_save(doc, schema, buf, *len, &written);
    CHECK(err == D2R_D2S_OK && written == *len);
    if (err || written != *len) exit(2);
    CHECK(d2r_d2s_fix_checksum(buf, *len) == D2R_D2S_OK);
    return buf;
}

static void resave(const d2r_d2s_doc *doc,
                   const d2r_d2s_stat_schema *schema,
                   const uint8_t *buf, size_t len)
{
    uint8_t *again = malloc(len);
    size_t written = 0;
    if (!again) exit(2);
    int err = d2r_d2s_save(doc, schema, again, len, &written);
    CHECK(err == D2R_D2S_OK && written == len);
    CHECK(!err && written == len && !memcmp(buf, again, len));
    free(again);
}

static void traits_equal(const d2r_d2s_item *p, const d2r_d2s_item *item)
{
    CHECK(!strcmp(p->code, item->code));
    CHECK(p->has_defense == item->has_defense && p->defense == item->defense);
    CHECK(p->has_durability == item->has_durability &&
          p->max_durability == item->max_durability &&
          p->durability == item->durability);
    CHECK(p->has_quantity == item->has_quantity && p->quantity == item->quantity);
    CHECK(p->has_tome == item->has_tome && p->tome_bits == item->tome_bits);
    CHECK(p->has_quest_diff == item->has_quest_diff &&
          p->quest_diff == item->quest_diff);
}

struct counted_db { d2r_d2s_item_db inner; unsigned calls; };
static int counted_lookup(void *ud, const char code[5], d2r_d2s_item_traits *t)
{
    struct counted_db *c = ud;
    ++c->calls;
    return c->inner.lookup(c->inner.ud, code, t);
}

/* Unknown top-level, socket child, and socket parent in all four containers.
 * Strict policy rejects with either header-strictness setting. Legacy parsing
 * remains byte-exact. Call counts prove rejection stops at the unknown code. */
static void unknown_cases(const d2r_d2s_stat_schema *schema,
                          const d2r_d2s_item_db *view)
{
    const struct expected unknown = {"zzzz", {0, 0, 0, 0, 0}};
    d2r_d2s_item_traits t;
    CHECK(view->lookup(view->ud, unknown.code, &t) == 0);
    for (unsigned container = 0; container < 4; ++container) {
        for (unsigned kind = 0; kind < 3; ++kind) {
            d2r_d2s_item items[2] = {make_item(&expected[0]),
                                   make_item(&expected[0])};
            unsigned n = kind ? 2 : 1;
            items[kind == 1 ? 1 : 0] = make_item(&unknown);
            if (kind) {
                items[0].socketed = 1;
                items[0].total_sockets = 1;
                items[0].sockets_filled = 1;
                items[1].loc = D2R_D2S_LOC_SOCKET;
                items[1].socket_of = 0;
            }
            d2r_d2s_doc doc, parsed = {0};
            place(&doc, items, n, container);
            size_t len = 0;
            uint8_t *buf = save(&doc, schema, &len);
            struct counted_db counted = {*view, 0};
            d2r_d2s_item_db db = {&counted, counted_lookup};
            for (int strict = 0; strict <= 1; ++strict) {
                counted.calls = 0;
                CHECK(d2r_d2s_parse_ex(buf, len, schema, &db, strict,
                      D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS, &parsed) ==
                      D2R_D2S_ERR_UNKNOWN_ITEM);
                CHECK(counted.calls == (kind == 1 ? 2u : 1u));
                d2r_d2s_free(&parsed);
                d2r_d2s_free(&parsed);
            }
            int err = d2r_d2s_parse_ex(buf, len, schema, view, 1, 0, &parsed);
            CHECK(err == D2R_D2S_OK);
            if (!err) {
                d2r_d2s_item *p = get_items(&parsed, container, n);
                CHECK(p != NULL);
                if (p) {
                    CHECK(!strcmp(p[kind == 1 ? 1 : 0].code, unknown.code));
                    if (kind) CHECK(p[1].socket_of == 0);
                }
                resave(&parsed, schema, buf, len);
            }
            d2r_d2s_free(&parsed);
            err = d2r_d2s_parse(buf, len, schema, view, 1, &parsed);
            CHECK(err == D2R_D2S_OK);
            if (!err) resave(&parsed, schema, buf, len);
            d2r_d2s_free(&parsed);
            free(buf);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    const char *names[] = {"Armor", "Weapons", "Misc", "ItemTypes", "ItemStatCost"};
    d2r_d2s_txt tables[5];
    for (unsigned i = 0; i < 5; ++i) tables[i] = load(argv[1], names[i]);
    d2r_d2s_itemdb *db = NULL;
    CHECK(d2r_d2s_itemdb_create(tables[0], tables[1], tables[2], tables[3], &db) == 0);
    if (!db) return 2;
    size_t n = sizeof(expected) / sizeof(expected[0]);
    CHECK(n == 659 && d2r_d2s_itemdb_count(db) == n);
    d2r_d2s_stat_def *defs = NULL;
    uint32_t count = 0;
    CHECK(d2r_d2s_schema_from_isc(tables[4].data, tables[4].size, &defs, &count) == 0);
    CHECK(defs != NULL && count == 359);
    if (!defs) return 2;
    d2r_d2s_stat_schema schema = {defs, count};
    d2r_d2s_item_db view = d2r_d2s_itemdb_view(db);
    for (size_t i = 0; i < n; ++i) {
        d2r_d2s_item_traits got;
        CHECK(d2r_d2s_itemdb_lookup(db, expected[i].code, &got) == 1);
        CHECK(!memcmp(&got, &expected[i].traits, sizeof(got)));
        char padded[5] = "    ";
        memcpy(padded, expected[i].code, strlen(expected[i].code));
        CHECK(d2r_d2s_itemdb_lookup(db, padded, &got) == 1);
        CHECK(!memcmp(&got, &expected[i].traits, sizeof(got)));
        for (unsigned position = 0; position < 8; ++position) {
            unsigned container = position % 4;
            unsigned child = position >= 4;
            d2r_d2s_item item = make_item(&expected[i]);
            d2r_d2s_doc doc, parsed = {0};
            d2r_d2s_item items[2] = {item, item};
            if (child) {
                items[0] = make_item(&expected[0]);
                items[0].socketed = 1; items[0].total_sockets = 1;
                items[0].sockets_filled = 1;
                items[1].loc = D2R_D2S_LOC_SOCKET; items[1].socket_of = 0;
            }
            place(&doc, items, 1 + child, container);
            size_t len = 0;
            uint8_t *buf = save(&doc, &schema, &len);
            int err = d2r_d2s_parse_ex(buf, len, &schema, &view, 1,
                          D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS, &parsed);
            CHECK(err == D2R_D2S_OK);
            if (!err) {
                d2r_d2s_item *p = get_items(&parsed, container, 1 + child);
                CHECK(p != NULL);
                if (p) {
                    traits_equal(p + child, &item);
                    CHECK(p[child].socket_of == (child ? 0 : UINT32_MAX));
                }
                resave(&parsed, &schema, buf, len);
            }
            d2r_d2s_free(&parsed);
            free(buf);
        }
    }
    unknown_cases(&schema, &view);
    d2r_d2s_itemdb_free(db);
    free(defs);
    for (unsigned i = 0; i < 5; ++i) free((void *)tables[i].data);
    printf("save_bundle: %zu items, %u checks, %u failures\n", n, checks, failures);
    return failures ? 1 : 0;
}
