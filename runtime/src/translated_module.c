/* d2r/translated_module.c — a translated second image behind LoadLibraryA.
 * See include/d2r/translated_module.h for the API and
 * docs/reversing/TRANSLATED_MODULE.md for the contract.
 *
 * One rule shapes everything here: the file the guest names is read, hashed
 * and mapped for its data, never executed. What runs is the translated C
 * the host bound, reached through the dispatcher's target table. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "d2r/translated_module.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "d2r/sha256.h"
#include "d2r/winshim.h"

/* ---- limits ---------------------------------------------------------------- */

#define NAME_CAP 64u
#define PATH_CAP 0x800u /* a guest path may exceed MAX_PATH */
#define MAX_LOADED 16u  /* instances, over every arena */
#define MAX_ARENAS 4u   /* arenas this lane attached a cleanup record to */
/* The most this lane reads of one file, as the datafile lane allows. */
#define MAX_FILE_BYTES (64u * 1024u * 1024u)

/* ---- state -----------------------------------------------------------------
 * g_mu guards every table below and every instance field; g_cv wakes threads
 * waiting for another thread's load or unload of the same module (Windows
 * serializes those under its loader lock). No guest code runs with g_mu
 * held, because that code may call straight back into this lane. This lane
 * takes the dispatcher's lock only inside its own, never the reverse. */

typedef struct binding {
    d2r_translated_module_def def; /* borrowed, as the host gave it */
    uint8_t digest[32];
    char name[NAME_CAP];           /* lower case, ".dll" made explicit */
} binding;

typedef enum {
    SLOT_FREE = 0,
    SLOT_LOADING,   /* reserved; one thread is reading, mapping, attaching */
    SLOT_LIVE,      /* mapped, attached, callable */
    SLOT_DETACHING  /* the last reference is being released */
} slot_state;

typedef struct instance {
    slot_state    state;
    binding      *b;
    d2r_memory   *mem;
    d2r_pe_image *image;    /* mapped at its preferred base; handle == base */
    char         *path;     /* the guest path it was loaded by (owned) */
    uint32_t      refs;     /* LoadLibrary minus FreeLibrary, Win32-style */
    int           attached; /* the entry point ran for process attach */
    pthread_t     owner;    /* the thread loading or unloading it */
} instance;

static void instance_clear(instance *in);

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cv = PTHREAD_COND_INITIALIZER;
static binding  g_bind[D2R_TM_MAX_MODULES];
static uint32_t g_nbind;
static instance g_inst[MAX_LOADED];
static d2r_translated_module_stats g_stats;
static char g_notice[600];
static int  g_have_notice;
static d2r_translated_module_notice_fn g_notice_fn;
static void *g_notice_user;
/* The merged dispatcher tables (d2r_translated_module_merge_tables). */
static d2r_target *g_merged_targets;
static d2r_import_contract *g_merged_contracts;

static void publish_hooks_locked(void);

/* An arena's records die with the arena, even if no FreeLibrary came: the
 * arena calls release() while it is destroyed (address_space.h). The image
 * record is the arena's to release too; only its name leaves the dispatcher. */
typedef struct arena_owner {
    d2r_mem_owner owner;
    d2r_memory   *mem;
} arena_owner;
static arena_owner *g_arenas[MAX_ARENAS];

static void arena_release(d2r_mem_owner *owner) {
    arena_owner *a = (arena_owner *)owner;
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < MAX_ARENAS; i++)
        if (g_arenas[i] == a) g_arenas[i] = NULL;
    for (uint32_t i = 0; i < MAX_LOADED; i++) {
        instance *in = &g_inst[i];
        if (in->state == SLOT_FREE || in->mem != a->mem) continue;
        if (in->image) d2r_dispatch_remove_live_image(in->image);
        instance_clear(in);
    }
    pthread_cond_broadcast(&g_cv);
    pthread_mutex_unlock(&g_mu);
    free(a);
}

/* ---- diagnostics ----------------------------------------------------------- */

static int fail(char *error, size_t size, const char *message) {
    if (error && size) snprintf(error, size, "%s", message);
    return -1;
}

/* One line, kept as the last notice and handed to the host's hook or
 * printed. Called without g_mu held. */
static void report(const char *fmt, ...) {
    char line[560];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&g_mu);
    snprintf(g_notice, sizeof g_notice, "%s", line);
    g_have_notice = 1;
    d2r_translated_module_notice_fn fn = g_notice_fn;
    void *user = g_notice_user;
    pthread_mutex_unlock(&g_mu);
    if (fn) fn(line, user);
    else fprintf(stderr, "d2r-translated-module: %s\n", line);
}

/* A LoadLibraryA the lane refused. */
static void refuse(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char line[560];
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&g_mu);
    g_stats.refused++;
    pthread_mutex_unlock(&g_mu);
    report("%s", line);
}

void d2r_translated_module_set_notice_hook(d2r_translated_module_notice_fn fn,
                                           void *user) {
    pthread_mutex_lock(&g_mu);
    g_notice_fn = fn;
    g_notice_user = fn ? user : NULL;
    pthread_mutex_unlock(&g_mu);
}

int d2r_translated_module_last_notice(char *buf, size_t cap) {
    if (!buf || !cap) return -1;
    pthread_mutex_lock(&g_mu);
    int n = -1;
    if (g_have_notice) {
        n = (int)strlen(g_notice);
        snprintf(buf, cap, "%s", g_notice);
    }
    pthread_mutex_unlock(&g_mu);
    return n;
}

static uint32_t loaded_locked(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < MAX_LOADED; i++)
        n += g_inst[i].state != SLOT_FREE;
    return n;
}

d2r_translated_module_stats d2r_translated_module_get_stats(void) {
    pthread_mutex_lock(&g_mu);
    d2r_translated_module_stats s = g_stats;
    s.bound = g_nbind;
    s.loaded = loaded_locked();
    pthread_mutex_unlock(&g_mu);
    return s;
}

/* ---- names and digests ----------------------------------------------------- */

/* The Windows module-name rule on the base name of `path`: case folded,
 * ".dll" appended when there is no extension, a trailing "." meaning none.
 * Returns 0, or -1 for an empty or over-long name. */
static int module_name_of(const char *path, char *out, size_t cap) {
    const char *base = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':') base = p + 1;
    size_t n = strlen(base);
    if (n == 0 || n >= cap) return -1;
    int has_dot = 0;
    for (size_t i = 0; i < n; i++) {
        char ch = base[i];
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
        out[i] = ch;
        if (ch == '.') has_dot = 1;
    }
    out[n] = 0;
    if (!has_dot) {
        if (n + 4u >= cap) return -1;
        memcpy(out + n, ".dll", 5);
    } else if (out[n - 1] == '.') {
        out[n - 1] = 0;
        if (n == 1) return -1;
    }
    return 0;
}

static int hex_value(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

/* 64 hex digits -> 32 bytes. Returns 0, or -1 for any other shape. */
static int digest_of(const char *hex, uint8_t out[32]) {
    if (!hex || strlen(hex) != 64) return -1;
    for (uint32_t i = 0; i < 32; i++) {
        int hi = hex_value(hex[2 * i]), lo = hex_value(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return -1;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return 0;
}

/* ---- validation (one rule for a game table and for a module's) ------------ */

static int targets_ok(const d2r_target *t, uint32_t n, char *error, size_t size,
                      const char *what) {
    if (!t || !n) return fail(error, size, "a target table is empty");
    for (uint32_t i = 0; i < n; i++) {
        if (!t[i].fn || !t[i].addr || (i && t[i - 1].addr >= t[i].addr)) {
            if (error && size)
                snprintf(error, size, "%s target 0x%08x has no body, or its table "
                         "is not strictly increasing", what, t[i].addr);
            return -1;
        }
    }
    return 0;
}

static int contract_ok(const d2r_import_contract *c) {
    if (!c->dll || !c->dll[0] || strlen(c->dll) >= 24) return 0;
    if (c->name && (!c->name[0] || strlen(c->name) >= 64)) return 0;
    if ((!c->name && !c->ordinal) || (c->name && c->ordinal)) return 0;
    if (c->conv > D2R_CONTRACT_CDECL) return 0;
    if (c->stack_bytes < -1 || (c->stack_bytes >= 0 && c->stack_bytes % 4)) return 0;
    return 1;
}

static int contracts_ok(const d2r_import_contract *c, uint32_t n, char *error,
                        size_t size, const char *what) {
    if (!c || !n) return fail(error, size, "an import contract table is empty");
    for (uint32_t i = 0; i < n; i++)
        if (!contract_ok(&c[i])) {
            if (error && size)
                snprintf(error, size, "%s import contract %u (%s!%s) is malformed",
                         what, i, c[i].dll ? c[i].dll : "?",
                         c[i].name ? c[i].name : "#ordinal");
            return -1;
        }
    return 0;
}

/* Same import: DLL without regard to case, then the exact name or ordinal. */
static int same_import(const d2r_import_contract *k, const char *dll,
                       const char *name, uint32_t ordinal) {
    if (strcasecmp(k->dll, dll) != 0) return 0;
    return name ? (k->name && strcmp(k->name, name) == 0)
                : (!k->name && k->ordinal == ordinal);
}

/* ---- instances -------------------------------------------------------------
 * An instance's handle is its base, as on Windows. */

static void instance_clear(instance *in) {
    free(in->path);
    memset(in, 0, sizeof *in);
}

/* The live instance at `base` (in `mem` when given, else in any arena). */
static instance *find_by_base_locked(uint32_t base, d2r_memory *mem) {
    instance *any = NULL;
    for (uint32_t i = 0; i < MAX_LOADED; i++) {
        instance *in = &g_inst[i];
        if (in->state != SLOT_LIVE || !in->image || d2r_pe_base(in->image) != base)
            continue;
        if (!mem || in->mem == mem) return in;
        if (!any) any = in;
    }
    return any;
}

static instance *find_by_module_locked(const binding *b, d2r_memory *mem) {
    for (uint32_t i = 0; i < MAX_LOADED; i++) {
        instance *in = &g_inst[i];
        if (in->state != SLOT_FREE && in->b == b && in->mem == mem) return in;
    }
    return NULL;
}

/* Unmap an instance's image and take it out of the dispatcher. Returns
 * d2r_pe_destroy's result: a failed unmap leaves the image to its arena. */
static int unload_image(instance *in) {
    d2r_pe_image *img = in->image;
    if (!img) return 0;
    in->image = NULL;
    d2r_dispatch_remove_live_image(img);
    return d2r_pe_destroy(img);
}

/* Makes sure the arena drops this lane's records when it dies. Returns 0, or
 * -1 when no record could be made (they then wait for FreeLibrary). */
static int arena_attach_locked(d2r_memory *mem) {
    uint32_t slot = MAX_ARENAS;
    for (uint32_t i = 0; i < MAX_ARENAS; i++) {
        if (g_arenas[i] && g_arenas[i]->mem == mem) return 0;
        if (g_arenas[i] == NULL && slot == MAX_ARENAS) slot = i;
    }
    if (slot == MAX_ARENAS) return -1;
    arena_owner *a = calloc(1, sizeof *a);
    if (!a) return -1;
    a->mem = mem;
    a->owner.release = arena_release;
    g_arenas[slot] = a;
    d2r_mem_attach_owner(mem, &a->owner);
    return 0;
}

/* ---- binding --------------------------------------------------------------- */

static binding *find_binding_by_digest_locked(const uint8_t digest[32]) {
    for (uint32_t i = 0; i < g_nbind; i++)
        if (memcmp(g_bind[i].digest, digest, 32) == 0) return &g_bind[i];
    return NULL;
}

static binding *find_binding_locked(const char *name) {
    for (uint32_t i = 0; i < g_nbind; i++)
        if (strcmp(g_bind[i].name, name) == 0) return &g_bind[i];
    return NULL;
}

static void free_merged_locked(void) {
    free(g_merged_targets);
    free(g_merged_contracts);
    g_merged_targets = NULL;
    g_merged_contracts = NULL;
}

static void forget_bindings_locked(void) {
    g_nbind = 0;
    memset(g_bind, 0, sizeof g_bind);
    free_merged_locked();
}

int d2r_translated_module_bind(const d2r_translated_module_def *modules,
                               uint32_t count, char *error, size_t error_size) {
    if (error && error_size) error[0] = 0;
    if (count > D2R_TM_MAX_MODULES)
        return fail(error, error_size, "more translated modules than this runtime carries");
    if (count && !modules)
        return fail(error, error_size, "no translated module was given");
    binding next[D2R_TM_MAX_MODULES];
    memset(next, 0, sizeof next);
    for (uint32_t i = 0; i < count; i++) {
        const d2r_translated_module_def *m = &modules[i];
        char name[NAME_CAP];
        if (!m->name || module_name_of(m->name, name, sizeof name) != 0 ||
            strchr(m->name, '\\') || strchr(m->name, '/') || strchr(m->name, ':'))
            return fail(error, error_size, "a module name is missing or not a plain base name");
        if (digest_of(m->sha256_hex, next[i].digest) != 0)
            return fail(error, error_size, "a module digest is not 64 hex digits");
        if (targets_ok(m->targets, m->target_count, error, error_size, "a module's"))
            return -1;
        if (contracts_ok(m->contracts, m->contract_count, error, error_size, "a module's"))
            return -1;
        for (uint32_t j = 0; j < i; j++) {
            if (strcmp(next[j].name, name) == 0)
                return fail(error, error_size, "two translated modules have one name");
            if (memcmp(next[j].digest, next[i].digest, 32) == 0)
                return fail(error, error_size, "two translated modules have one digest");
        }
        next[i].def = *m;
        memcpy(next[i].name, name, NAME_CAP);
    }
    pthread_mutex_lock(&g_mu);
    if (loaded_locked()) {
        /* A live instance points at its binding's slot. */
        pthread_mutex_unlock(&g_mu);
        return fail(error, error_size, "a translated module is still loaded; free it first");
    }
    memcpy(g_bind, next, sizeof g_bind);
    g_nbind = count;
    free_merged_locked();
    publish_hooks_locked();
    pthread_mutex_unlock(&g_mu);
    return 0;
}

void d2r_translated_module_unbind(void) {
    pthread_mutex_lock(&g_mu);
    forget_bindings_locked();
    publish_hooks_locked();
    /* Quiescent by contract: no entry point runs for what is still mapped. */
    for (uint32_t i = 0; i < MAX_LOADED; i++) {
        instance *in = &g_inst[i];
        if (in->state == SLOT_FREE) continue;
        (void)unload_image(in);
        instance_clear(in);
    }
    pthread_cond_broadcast(&g_cv);
    pthread_mutex_unlock(&g_mu);
}

uint32_t d2r_translated_module_bound(void) {
    pthread_mutex_lock(&g_mu);
    uint32_t n = g_nbind;
    pthread_mutex_unlock(&g_mu);
    return n;
}

uint32_t d2r_translated_module_loaded(void) {
    pthread_mutex_lock(&g_mu);
    uint32_t n = loaded_locked();
    pthread_mutex_unlock(&g_mu);
    return n;
}

/* ---- the dispatcher's single tables ---------------------------------------- */

/* Merges `ntables` sorted tables into `out`, strictly increasing. Returns 0,
 * or -1 when two tables claim one address, naming it. */
static int merge_targets(const d2r_target *const *tables, const uint32_t *counts,
                         uint32_t ntables, d2r_target *out, char *error,
                         size_t size) {
    uint32_t at[D2R_TM_MAX_MODULES + 1u] = {0};
    uint32_t k = 0;
    for (;;) {
        uint32_t best = ntables;
        for (uint32_t t = 0; t < ntables; t++) {
            if (at[t] == counts[t] || !tables[t]) continue;
            if (best == ntables) { best = t; continue; }
            uint32_t a = tables[t][at[t]].addr, b = tables[best][at[best]].addr;
            if (a < b) {
                best = t;
            } else if (a == b) {
                if (error && size)
                    snprintf(error, size, "two translated tables claim address 0x%08x "
                             "(tables %u and %u)", a, best, t);
                return -1;
            }
        }
        if (best == ntables) break;
        out[k++] = tables[best][at[best]++];
    }
    return 0;
}

/* The row for this import already in `table`, or NULL. */
static const d2r_import_contract *import_in(const d2r_import_contract *table,
                                            uint32_t n, const d2r_import_contract *c) {
    for (uint32_t i = 0; i < n; i++)
        if (same_import(&table[i], c->dll, c->name, c->ordinal)) return &table[i];
    return NULL;
}

int d2r_translated_module_merge_tables(const d2r_target *game_targets,
                                       uint32_t game_target_count,
                                       const d2r_import_contract *game_contracts,
                                       uint32_t game_contract_count,
                                       d2r_translated_module_tables *out,
                                       char *error, size_t error_size) {
    if (error && error_size) error[0] = 0;
    if (!out) return fail(error, error_size, "no output given");
    memset(out, 0, sizeof *out);
    if (targets_ok(game_targets, game_target_count, error, error_size, "the game's"))
        return -1;
    if (game_contract_count &&
        contracts_ok(game_contracts, game_contract_count, error, error_size, "the game's"))
        return -1;
    pthread_mutex_lock(&g_mu);
    uint32_t nm = g_nbind;
    if (!nm) {
        /* Nothing bound: the game's own tables, pointer for pointer. */
        out->targets = game_targets;
        out->target_count = game_target_count;
        out->contracts = game_contracts;
        out->contract_count = game_contract_count;
        pthread_mutex_unlock(&g_mu);
        return 0;
    }
    const d2r_target *tables[D2R_TM_MAX_MODULES + 1u];
    uint32_t counts[D2R_TM_MAX_MODULES + 1u];
    uint32_t ntargets = game_target_count;
    size_t contract_room = game_contract_count;
    tables[0] = game_targets;
    counts[0] = game_target_count;
    for (uint32_t i = 0; i < nm; i++) {
        tables[i + 1u] = g_bind[i].def.targets;
        counts[i + 1u] = g_bind[i].def.target_count;
        ntargets += counts[i + 1u];
        contract_room += g_bind[i].def.contract_count;
    }
    d2r_target *targets = malloc((size_t)ntargets * sizeof *targets);
    d2r_import_contract *contracts =
        malloc(contract_room * sizeof *contracts);
    int rc = -1;
    if (!targets || !contracts) {
        fail(error, error_size, "out of memory for the merged tables");
        goto out;
    }
    rc = merge_targets(tables, counts, nm + 1u, targets, error, error_size);
    if (rc) goto out;
    /* The game's contracts first, untouched; then every module row for an
     * import nothing held yet. A row that is held already must agree with
     * the new one, or one of the two tables is wrong for that import. */
    if (game_contract_count)
        memcpy(contracts, game_contracts, (size_t)game_contract_count * sizeof *contracts);
    uint32_t n = game_contract_count;
    for (uint32_t i = 0; i < nm && !rc; i++) {
        const d2r_import_contract *rows = g_bind[i].def.contracts;
        for (uint32_t j = 0; j < g_bind[i].def.contract_count; j++) {
            const d2r_import_contract *held = import_in(contracts, n, &rows[j]);
            if (!held) {
                contracts[n++] = rows[j];
                continue;
            }
            if (held->conv == rows[j].conv &&
                held->stack_bytes == rows[j].stack_bytes)
                continue;
            if (error && error_size)
                snprintf(error, error_size, "two translated tables disagree on import %s!%s "
                         "(convention or stack bytes)", rows[j].dll,
                         rows[j].name ? rows[j].name : "#ordinal");
            rc = -1;
            break;
        }
    }
out:
    if (rc) {
        free(targets);
        free(contracts);
        pthread_mutex_unlock(&g_mu);
        return -1;
    }
    free_merged_locked();
    g_merged_targets = targets;
    g_merged_contracts = contracts;
    out->targets = targets;
    out->target_count = ntargets;
    out->contracts = contracts;
    out->contract_count = n;
    pthread_mutex_unlock(&g_mu);
    return 0;
}

/* ---- the file the guest names ---------------------------------------------- */

/* The folder of the process image as the guest names it. winshim writes
 * that path into guest memory only, so it is read back through a private
 * scratch arena, as the datafile lane does. */
static int image_folder(char *dir, size_t cap) {
    static d2r_memory *scratch; /* guarded by g_mu, made once */
    pthread_mutex_lock(&g_mu);
    if (!scratch) scratch = d2r_mem_create(0x1000u);
    d2r_memory *m = scratch;
    pthread_mutex_unlock(&g_mu);
    dir[0] = 0;
    if (!m) return -1;
    const uint32_t at = 0x100u, room = 0x400u;
    uint32_t n = d2r_GetModuleFileNameA(m, 0, at, room);
    if (n == 0 || n >= room || (size_t)n >= cap) return -1;
    for (uint32_t i = 0; i < n; i++)
        dir[i] = (char)d2r_load8(m, at + i, 0);
    dir[n] = 0;
    char *base = dir;
    for (char *p = dir; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':') base = p + 1;
    if (base == dir) return -1;
    *base = 0;
    return 0;
}

/* Opens the guest file for reading the way CreateFileA resolves a path
 * (winshim's sandbox). A bare name is tried beside the executable, then as
 * given; any other name as given. Returns the handle and, in `used`, the
 * path that opened it, or D2R_INVALID_HANDLE. */
static uint32_t open_module_file(const char *raw, char *used, size_t cap) {
    const char *base = raw;
    for (const char *p = raw; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':') base = p + 1;
    uint32_t f = D2R_INVALID_HANDLE;
    if (base == raw) {
        char dir[PATH_CAP];
        if (image_folder(dir, sizeof dir) == 0) {
            int n = snprintf(used, cap, "%s%s", dir, raw);
            if (n > 0 && (size_t)n < cap)
                f = d2r_CreateFileA(used, 0x80000000u, 3u, 3u, 0u);
        }
    }
    if (f == D2R_INVALID_HANDLE) {
        if (strlen(raw) >= cap) return D2R_INVALID_HANDLE;
        memcpy(used, raw, strlen(raw) + 1u);
        f = d2r_CreateFileA(used, 0x80000000u, 3u, 3u, 0u);
    }
    return f;
}

/* ---- loading --------------------------------------------------------------- */

/* "KERNEL32.dll!GetTickCount", or "WS2_32.dll!#3" for an ordinal import. */
static void import_name(const d2r_pe_thunk *t, char *out, size_t cap) {
    if (t->by_ordinal)
        snprintf(out, cap, "%s!#%u", t->dll, (unsigned)t->ordinal);
    else
        snprintf(out, cap, "%s!%s", t->dll, t->name);
}

/* Would every import of the image bind: a registered shim whose convention
 * agrees with its contract? That must hold before any of its code runs. On
 * a miss it reports which imports, and why as far as this side knows. */
static int imports_bound(const d2r_pe_image *img, const binding *b,
                         const char *path) {
    uint32_t n = d2r_pe_thunk_count(img), missing = 0;
    char list[420] = "";
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        char desc[200], imp[100];
        const d2r_import_contract *held = import_in(
            b->def.contracts, b->def.contract_count,
            &(d2r_import_contract){t->dll, t->by_ordinal ? NULL : t->name,
                                   t->ordinal, 0, 0});
        const char *why = NULL;
        if (!held) {
            why = "no import contract in the build's table";
        } else if (held->conv == D2R_CONTRACT_UNKNOWN) {
            why = "an import contract with an unknown convention";
        } else {
            d2r_dispatch_describe(t->thunk_addr, desc, sizeof desc);
            if (strstr(desc, "[shim]")) continue;
            why = "no registered shim, or one that disagrees with the contract";
        }
        import_name(t, imp, sizeof imp);
        if (missing++ == 0)
            snprintf(list, sizeof list, "%s (%s)", imp, why);
        else if (strlen(list) + strlen(imp) + 3u < sizeof list) {
            size_t used = strlen(list);
            snprintf(list + used, sizeof list - used, ", %s", imp);
        }
    }
    if (!missing) return 1;
    refuse("the translated build of %s was not loaded from %s: %u of its %u imports "
           "are not callable: %s", b->name, path, missing, n, list);
    return 0;
}

/* Calls the image's entry point on the guest thread that asked, nested the
 * way a callback enters guest code: the arguments go on the guest stack
 * under the caller's frame, the sentinel return address brings control
 * back, and ESP and the thread's current CPU are restored afterwards. */
static int run_entry(d2r_cpu *c, uint32_t entry, uint32_t base,
                     uint32_t reason, uint32_t *eax) {
    const uint32_t args[3] = {base, reason, 0u};
    return d2r_call_guest_ex(c, entry, args, 3u, eax) == D2R_GUEST_RETURNED;
}

/* Map verified bytes, verify imports, and run DllMain(ATTACH), without g_mu
 * held. Consumes `bytes` (frees it). Returns the handle, or 0 with the last
 * error set and nothing left mapped or registered; the instance stays
 * reserved for the caller to finish. */
static uint32_t load_instance(d2r_cpu *c, instance *in, const char *used,
                              uint8_t *bytes, size_t len) {
    const binding *b = in->b;
    /* The bytes are verified by full-file SHA-256: map them at the base the
     * translation was made for. A base in use is a failed load; this runtime
     * never rebases a translated image, since its code is written for that base. */
    d2r_pe_image *img = NULL;
    if (d2r_pe_load(c->mem, bytes, (uint32_t)len, 0u, &img) != 0 || !img) {
        refuse("cannot load %s as the translated build of %s: %s", used, b->name,
               d2r_pe_last_error());
        free(bytes);
        d2r_SetLastError(D2R_TM_ERROR_BAD_EXE_FORMAT);
        return 0;
    }
    free(bytes);
    in->image = img;
    uint32_t base = d2r_pe_base(img), entry = d2r_pe_entry(img);
    d2r_pe_tls tls;
    uint32_t err = 0;
    const char *why = NULL;
    if (d2r_pe_tls_info(img, &tls)) {
        why = "it has a TLS directory, which no loaded module runs here";
        err = D2R_TM_ERROR_BAD_EXE_FORMAT;
    } else if (d2r_dispatch_add_live_image(img) != 0) {
        why = "the dispatcher cannot take another image";
        err = D2R_TM_ERROR_GEN_FAILURE;
    } else if (entry && !d2r_find_target(entry)) {
        why = "its entry point has no translated function in the dispatcher's table";
        err = D2R_TM_ERROR_BAD_EXE_FORMAT;
    } else if (!imports_bound(img, b, used)) {
        err = D2R_TM_ERROR_PROC_NOT_FOUND;
    }
    if (err) {
        if (why) refuse("cannot load %s as the translated build of %s: %s", used,
                        b->name, why);
        (void)unload_image(in);
        d2r_SetLastError(err);
        return 0;
    }
    if (entry) {
        uint32_t eax = 0;
        if (!run_entry(c, entry, base, D2R_TM_DLL_PROCESS_ATTACH, &eax) || eax == 0) {
            /* Windows marks a module attached only when its entry point
             * took the attach, so the detach is not run for one that
             * refused. Nothing of it stays. */
            refuse("the translated build of %s was not loaded from %s: its entry "
                   "point returned 0 for process attach", b->name, used);
            (void)unload_image(in);
            d2r_SetLastError(D2R_TM_ERROR_DLL_INIT_FAILED);
            return 0;
        }
        in->attached = 1;
    }
    in->path = malloc(strlen(used) + 1u);
    if (!in->path) {
        uint32_t eax = 0;
        if (in->attached)
            (void)run_entry(c, entry, base, D2R_TM_DLL_PROCESS_DETACH, &eax);
        (void)unload_image(in);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    memcpy(in->path, used, strlen(used) + 1u);
    return base;
}

/* ---- the hooks the module-handle adapters call ------------------------------ */

static uint32_t tm_load_library(d2r_cpu *c, const char *path) {
    if (!c || !c->mem || !path) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    char name[NAME_CAP];
    if (module_name_of(path, name, sizeof name) != 0) {
        d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
        return 0;
    }
    /* Read and hash the whole file first: the gate is strictly the full-file
     * SHA-256 digest, with no name-based or size-based shortcut. */
    char used[PATH_CAP];
    uint32_t f = open_module_file(path, used, sizeof used);
    if (f == D2R_INVALID_HANDLE) {
        pthread_mutex_lock(&g_mu);
        binding *named = find_binding_locked(name);
        char bname[NAME_CAP] = "";
        if (named) memcpy(bname, named->name, sizeof bname);
        pthread_mutex_unlock(&g_mu);
        if (bname[0])
            refuse("a module was requested that this build does not carry: %s, asked "
                   "for as the translated build of %s, was not found", path, bname);
        d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
        return 0;
    }
    uint8_t *bytes = NULL;
    size_t len = 0;
    int whole = d2r_file_copy_borrowed_tail(f, MAX_FILE_BYTES, &bytes, &len);
    d2r_CloseHandle(f);
    if (!whole) {
        refuse("cannot load %s as a translated build: the file could not be "
               "read whole (at most %u MiB)", used, MAX_FILE_BYTES >> 20);
        d2r_SetLastError(D2R_TM_ERROR_BAD_EXE_FORMAT);
        return 0;
    }
    uint8_t digest[32];
    d2r_sha256(bytes, len, digest);

    pthread_mutex_lock(&g_mu);
    binding *b = find_binding_by_digest_locked(digest);
    if (!b) {
        pthread_mutex_unlock(&g_mu);
        free(bytes);
        refuse("a module was requested that this build does not carry: %s is not "
               "a translated build carried here", used);
        d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
        return 0;
    }
    for (;;) {
        instance *in = find_by_module_locked(b, c->mem);
        if (!in) break;
        /* Loaded already, or being attached by this very thread (a module
         * that asks for itself): one more reference to the same image. */
        if (in->state == SLOT_LIVE ||
            (in->image && pthread_equal(in->owner, pthread_self()))) {
            in->refs++;
            uint32_t base = d2r_pe_base(in->image);
            pthread_mutex_unlock(&g_mu);
            free(bytes);
            return base;
        }
        /* Another thread is loading or unloading it: wait for the outcome. */
        pthread_cond_wait(&g_cv, &g_mu);
    }
    instance *in = NULL;
    for (uint32_t i = 0; i < MAX_LOADED && !in; i++)
        if (g_inst[i].state == SLOT_FREE) in = &g_inst[i];
    if (!in) {
        pthread_mutex_unlock(&g_mu);
        free(bytes);
        refuse("cannot load the translated build of %s: %u translated modules are "
               "loaded already", b->name, MAX_LOADED);
        d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
        return 0;
    }
    memset(in, 0, sizeof *in);
    in->state = SLOT_LOADING;
    in->b = b;
    in->mem = c->mem;
    in->owner = pthread_self();
    pthread_mutex_unlock(&g_mu);

    uint32_t base = load_instance(c, in, used, bytes, len);

    pthread_mutex_lock(&g_mu);
    if (base) {
        (void)arena_attach_locked(c->mem);
        in->state = SLOT_LIVE;
        in->refs++; /* a load that asked for itself while attaching counted too */
        g_stats.loads++;
    } else {
        instance_clear(in);
    }
    pthread_cond_broadcast(&g_cv);
    pthread_mutex_unlock(&g_mu);
    return base;
}

static uint32_t tm_module_handle(const char *path) {
    char name[NAME_CAP];
    if (!path || module_name_of(path, name, sizeof name) != 0) return 0;
    pthread_mutex_lock(&g_mu);
    uint32_t base = 0;
    for (uint32_t i = 0; i < MAX_LOADED && !base; i++) {
        instance *in = &g_inst[i];
        if (in->state != SLOT_LIVE || !in->image) continue;
        char in_name[NAME_CAP];
        if ((in->path && module_name_of(in->path, in_name, sizeof in_name) == 0 &&
             strcmp(in_name, name) == 0) ||
            (in->b && strcmp(in->b->name, name) == 0))
            base = d2r_pe_base(in->image);
    }
    pthread_mutex_unlock(&g_mu);
    return base;
}

static int tm_module_file_name(uint32_t handle, char *out, size_t cap) {
    pthread_mutex_lock(&g_mu);
    instance *in = find_by_base_locked(handle, NULL);
    int n = -1;
    if (in && in->path && cap) {
        n = (int)strlen(in->path);
        snprintf(out, cap, "%s", in->path);
    }
    pthread_mutex_unlock(&g_mu);
    return n;
}

static uint32_t tm_proc_address(uint32_t handle, const char *name,
                                uint32_t ordinal, int by_ordinal, int *not_ours) {
    if (!not_ours) return 0;
    pthread_mutex_lock(&g_mu);
    instance *in = find_by_base_locked(handle, NULL);
    uint32_t r = 0;
    if (in) {
        const d2r_pe_export *e = by_ordinal
            ? d2r_pe_export_by_ordinal(in->image, ordinal)
            : d2r_pe_export_by_name(in->image, name);
        /* A forwarder names another module's export; nothing follows it. */
        r = (e && !e->forwarder[0]) ? e->va : 0u;
    }
    pthread_mutex_unlock(&g_mu);
    *not_ours = in == NULL;
    return r;
}

static int tm_free_library(d2r_cpu *c, uint32_t handle) {
    if (!c) return -1;
    pthread_mutex_lock(&g_mu);
    instance *in = find_by_base_locked(handle, c->mem);
    if (!in || in->refs == 0) {
        pthread_mutex_unlock(&g_mu);
        return -1;
    }
    if (in->refs > 1) {
        in->refs--;
        pthread_mutex_unlock(&g_mu);
        return 1;
    }
    in->state = SLOT_DETACHING;
    in->owner = pthread_self();
    int attached = in->attached;
    uint32_t entry = d2r_pe_entry(in->image);
    const binding *b = in->b;
    pthread_mutex_unlock(&g_mu);

    /* No lock while guest code runs: the detach may call back into here. */
    if (attached && entry) {
        uint32_t eax = 0;
        (void)run_entry(c, entry, handle, D2R_TM_DLL_PROCESS_DETACH, &eax);
    }

    pthread_mutex_lock(&g_mu);
    int unmapped = unload_image(in);
    instance_clear(in);
    if (unmapped)
        report("the translated build of %s could not be unmapped; it stays mapped "
               "until its arena is destroyed", b->name);
    else
        g_stats.frees++;
    pthread_cond_broadcast(&g_cv);
    pthread_mutex_unlock(&g_mu);
    if (unmapped) {
        d2r_SetLastError(D2R_TM_ERROR_GEN_FAILURE);
        return 0;
    }
    return 1;
}

static const d2r_translated_module_hooks g_hooks = {
    tm_load_library, tm_module_handle, tm_module_file_name,
    tm_proc_address, tm_free_library
};

/* Installs the hooks for a non-empty binding and removes them otherwise, so
 * that the module-handle adapters run the code they ran before this lane. */
static void publish_hooks_locked(void) {
    (void)d2r_misc_set_module_hooks(g_nbind ? &g_hooks : NULL);
}
