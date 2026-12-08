#include "d2r/d2s_itemdb.h"
#include <stdlib.h>
#include <string.h>

#define MAX_TYPES 4096u
#define MAX_ITEMS 32768u
#define MAX_COLS 1024u
#define MAX_TEXT (64u * 1024u * 1024u)

typedef struct field { const char *p; size_t n; } field;
typedef struct table {
    const char *p, *end;
    field header[MAX_COLS];
    size_t columns;
} table;
typedef struct type_row {
    char code[5], parent[2][5];
    int link[2];
    unsigned char quest;
} type_row;
typedef struct item_row {
    char code[5];
    d2r_d2s_item_traits traits;
} item_row;
struct d2r_d2s_itemdb { item_row *items; size_t count, capacity; };

static field trim(field f)
{
    while (f.n && f.p[0] == ' ') { ++f.p; --f.n; }
    while (f.n && f.p[f.n - 1] == ' ') --f.n;
    return f;
}
static int equals(field f, const char *s)
{
    return f.n == strlen(s) && !memcmp(f.p, s, f.n);
}
/* One physical line, preserving empty trailing fields; 0 means EOF. */
static int row(table *t, field *fields, size_t *count)
{
    if (t->p == t->end) return 0;
    const char *end = memchr(t->p, '\n', (size_t)(t->end - t->p));
    if (!end) end = t->end;
    const char *le = end;
    if (le > t->p && le[-1] == '\r') --le;
    const char *p = t->p;
    t->p = end == t->end ? end : end + 1;
    *count = 0;
    for (;;) {
        if (*count == MAX_COLS) return -1;
        const char *tab = memchr(p, '\t', (size_t)(le - p));
        const char *fe = tab ? tab : le;
        fields[(*count)++] = trim((field){p, (size_t)(fe - p)});
        if (!tab) break;
        p = tab + 1;
    }
    return 1;
}
static int open_table(table *t, d2r_d2s_txt txt)
{
    if (!txt.data) return D2R_D2S_ERR_ARG;
    if (txt.size > MAX_TEXT) return D2R_D2S_ERR_LIMIT;
    if (memchr(txt.data, 0, txt.size)) return D2R_D2S_ERR_SCHEMA;
    t->p = txt.data; t->end = txt.data + txt.size;
    if (txt.size >= 3 && !memcmp(t->p, "\xef\xbb\xbf", 3)) t->p += 3;
    return row(t, t->header, &t->columns) == 1 ?
        D2R_D2S_OK : D2R_D2S_ERR_SCHEMA;
}
static int column(const table *t, const char *name)
{
    int result = -1;
    for (size_t i = 0; i < t->columns; ++i)
        if (equals(t->header[i], name)) {
            if (result >= 0) return -2;
            result = (int)i;
        }
    return result;
}
static field cell(const field *fields, size_t count, int col)
{
    return col >= 0 && (size_t)col < count ? fields[col] : (field){"", 0};
}
static int code_field(field f, char code[5])
{
    if (!f.n || f.n > 4) return 0;
    for (size_t i = 0; i < f.n; ++i)
        if ((unsigned char)f.p[i] <= 32 || (unsigned char)f.p[i] > 126)
            return 0;
    memcpy(code, f.p, f.n); code[f.n] = 0;
    return 1;
}
static int skip_row(const field *f, size_t n, int key)
{
    /* TXT divider and non-record (empty key) rows have no save code. */
    return equals(f[0], "Expansion") || !cell(f, n, key).n;
}
static int compare_types(const void *a, const void *b)
{
    return strcmp(((const type_row *)a)->code, ((const type_row *)b)->code);
}
static int compare_items(const void *a, const void *b)
{
    return strcmp(((const item_row *)a)->code, ((const item_row *)b)->code);
}
static const type_row *find_type(const type_row *types, size_t n, const char *code)
{
    type_row key = {0};
    memcpy(key.code, code, strlen(code) + 1);
    return n ? bsearch(&key, types, n, sizeof(*types), compare_types) : NULL;
}
static int read_types(d2r_d2s_txt txt, type_row **out, size_t *count)
{
    table t;
    int err = open_table(&t, txt);
    if (err) return err;
    int code = column(&t, "Code"), p1 = column(&t, "Equiv1"),
        p2 = column(&t, "Equiv2");
    if (code < 0 || p1 < 0 || p2 < 0) return D2R_D2S_ERR_SCHEMA;
    type_row *types = calloc(MAX_TYPES, sizeof(*types));
    if (!types) return D2R_D2S_ERR_NOMEM;
    field fields[MAX_COLS];
    size_t n, used = 0;
    int more;
    while ((more = row(&t, fields, &n)) > 0) {
        if (skip_row(fields, n, code)) continue;
        if ((size_t)p1 >= n || (size_t)p2 >= n) goto schema;
        if (used == MAX_TYPES) { err = D2R_D2S_ERR_LIMIT; goto fail; }
        type_row *v = &types[used++];
        if (!code_field(cell(fields, n, code), v->code)) goto schema;
        for (unsigned j = 0; j < 2; ++j) {
            field f = cell(fields, n, j ? p2 : p1);
            if (f.n && !code_field(f, v->parent[j])) goto schema;
        }
        v->quest = !strcmp(v->code, "ques");
    }
    if (more < 0 || !used) goto schema;
    qsort(types, used, sizeof(*types), compare_types);
    for (size_t i = 0; i < used; ++i) {
        if (i && !strcmp(types[i - 1].code, types[i].code)) goto schema;
        for (unsigned j = 0; j < 2; ++j) {
            const type_row *parent = find_type(types, used, types[i].parent[j]);
            if (types[i].parent[j][0] && !parent) goto schema;
            types[i].link[j] = parent ? (int)(parent - types) : -1;
        }
    }
    /* Monotone reachability handles diamonds and cycles without recursion.
     * Each changing pass marks at least one additional type (<=4096). */
    int changed;
    do {
        changed = 0;
        for (size_t i = 0; i < used; ++i) {
            for (unsigned j = 0; j < 2 && !types[i].quest; ++j) {
                int k = types[i].link[j];
                if (k >= 0 && types[k].quest) {
                    types[i].quest = 1; changed = 1;
                }
            }
        }
    } while (changed);
    *out = types; *count = used;
    return D2R_D2S_OK;
schema:
    err = D2R_D2S_ERR_SCHEMA;
fail:
    free(types);
    return err;
}
static int read_items(d2r_d2s_itemdb *db, d2r_d2s_txt txt,
                       const type_row *types, size_t type_count, int kind)
{
    table t;
    int err = open_table(&t, txt);
    if (err) return err;
    int code = column(&t, "code"), type = column(&t, "type"),
        type2 = column(&t, "type2"), stack = column(&t, "stackable");
    if (code < 0 || type < 0 || stack < 0 || type2 == -2)
        return D2R_D2S_ERR_SCHEMA;
    field fields[MAX_COLS];
    size_t n;
    int more;
    while ((more = row(&t, fields, &n)) > 0) {
        if (skip_row(fields, n, code)) continue;
        if ((size_t)type >= n || (size_t)stack >= n)
            return D2R_D2S_ERR_SCHEMA;
        if (db->count == MAX_ITEMS) return D2R_D2S_ERR_LIMIT;
        item_row item = {0};
        if (!code_field(cell(fields, n, code), item.code))
            return D2R_D2S_ERR_SCHEMA;
        field f = cell(fields, n, stack);
        /* Blank numeric cells in game TXT tables mean zero. */
        if (f.n && !equals(f, "0") && !equals(f, "1"))
            return D2R_D2S_ERR_SCHEMA;
        item.traits.stackable = equals(f, "1");
        item.traits.armor = kind == 0;
        item.traits.weapon = kind == 1;
        item.traits.tome = !strcmp(item.code, "tbk") || !strcmp(item.code, "ibk");
        for (unsigned j = 0; j < 2; ++j) {
            char type_code[5];
            f = cell(fields, n, j ? type2 : type);
            if (j && !f.n) continue;
            if (!code_field(f, type_code)) return D2R_D2S_ERR_SCHEMA;
            const type_row *tr = find_type(types, type_count, type_code);
            if (!tr) return D2R_D2S_ERR_SCHEMA;
            item.traits.quest |= tr->quest;
        }
        if (db->count == db->capacity) {
            size_t cap = db->capacity ? db->capacity * 2 : 128;
            item_row *p = realloc(db->items, cap * sizeof(*p));
            if (!p) return D2R_D2S_ERR_NOMEM;
            db->items = p; db->capacity = cap;
        }
        db->items[db->count++] = item;
    }
    return more < 0 ? D2R_D2S_ERR_SCHEMA : D2R_D2S_OK;
}
int d2r_d2s_itemdb_create(d2r_d2s_txt armor, d2r_d2s_txt weapons,
                         d2r_d2s_txt misc, d2r_d2s_txt types,
                         d2r_d2s_itemdb **out)
{
    if (!out) return D2R_D2S_ERR_ARG;
    *out = NULL;
    d2r_d2s_itemdb *db = calloc(1, sizeof(*db));
    if (!db) return D2R_D2S_ERR_NOMEM;
    type_row *tr = NULL;
    size_t type_count = 0;
    int err = read_types(types, &tr, &type_count);
    d2r_d2s_txt inputs[] = {armor, weapons, misc};
    for (int i = 0; !err && i < 3; ++i)
        err = read_items(db, inputs[i], tr, type_count, i);
    free(tr);
    if (!err && db->count) {
        qsort(db->items, db->count, sizeof(*db->items), compare_items);
        for (size_t i = 1; i < db->count; ++i)
            if (!strcmp(db->items[i - 1].code, db->items[i].code)) {
                err = D2R_D2S_ERR_SCHEMA; break;
            }
    }
    if (err) { d2r_d2s_itemdb_free(db); return err; }
    *out = db;
    return D2R_D2S_OK;
}
void d2r_d2s_itemdb_free(d2r_d2s_itemdb *db)
{
    if (db) { free(db->items); free(db); }
}
size_t d2r_d2s_itemdb_count(const d2r_d2s_itemdb *db)
{
    return db ? db->count : 0;
}
int d2r_d2s_itemdb_lookup(void *ud, const char code[5], d2r_d2s_item_traits *out)
{
    const d2r_d2s_itemdb *db = ud;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!db || !code) return 0;
    size_t n = 0;
    while (n < 4 && code[n]) ++n;
    if (n == 4 && code[4]) return 0;
    item_row key = {0};
    if (!code_field(trim((field){code, n}), key.code)) return 0;
    const item_row *item = db->count ?
        bsearch(&key, db->items, db->count, sizeof(*db->items), compare_items) : NULL;
    if (!item) return 0;
    *out = item->traits;
    return 1;
}
d2r_d2s_item_db d2r_d2s_itemdb_view(d2r_d2s_itemdb *db)
{
    return (d2r_d2s_item_db){db, d2r_d2s_itemdb_lookup};
}
