/* d2r/advapi_adapters.c — ADVAPI32 guest-import adapters (see the header and
 * docs/reversing/adapters/ADVAPI.md for the contract and the deviations).
 *
 * Layering: each adapter marshals the guest dwords (args[i] = stack dword
 * i+1 at the call), validates guest pointers against the address space,
 * then calls the host-side d2r_Reg* body in winshim.c. Nothing here keeps
 * registry data EXCEPT the tier-2 shadow index (below): a name mirror that
 * makes enumeration/info-key/delete possible over a winshim core that has
 * no enumeration primitive of its own. The only other state is the
 * open-key accounting that makes RegCloseKey / use-after-close return
 * ERROR_INVALID_HANDLE, which the winshim registry (handles are table
 * indices that never expire) does not model on its own.
 *
 * Two registration tiers share this file:
 *   - Tier 1 (d2r_register_advapi): the 19 catalogue rows; behavior is
 *     pinned by tests/claude_wave4/advapi_test.c (delete refuses with
 *     ERROR_ACCESS_DENIED, RegEnumValueA reports end-of-list). The shadow
 *     index is maintained here too — it changes no observable result.
 *   - Tier 2 (d2r_advapi_ext_register): the real registry surface (real
 *     enumeration, info-key, deletes, flush notifications, W parity and
 *     the SID pair). Registered AFTER tier 1 it replaces the shared names
 *     (d2r_register_shim is last-wins).
 */
#include "d2r/advapi_adapters.h"

#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#include <pthread.h>
#define ADV_HAVE_PTHREADS 1
#endif

#include "d2r/cpu.h"

#define ADV_DLL "ADVAPI32.dll"

/* Guest-fault attribution for the (rare) guarded-store trap: the same
 * "no original pc" marker dispatch.c uses for stack-argument reads. */
#define ADV_PC 0xFFFFFFFCu

/* winshim limits that the adapter must not let a guest exceed silently
 * (key components / value names are stored in 128-byte fields there). */
#define ADV_KEYPATH_CAP   256u /* 255 chars + NUL (Win32 key-name limit)  */
#define ADV_COMPONENT_MAX 127u
#define ADV_VALNAME_CAP   128u /* 127 chars + NUL                         */
#define ADV_VALUE_MAX     (1u << 20) /* largest value the shim will store */

/* Full dotted path buffer, mirroring winshim's own persistence format. */
#define ADV_PATH_CAP      520u

#define STATUS(e) ((uint32_t)(e))

/* ------------------------------------------------------------------ */
/* Guest memory helpers (never trap on unmapped input)                  */
/* ------------------------------------------------------------------ */

static int g_readable(d2r_memory *m, uint32_t addr, uint32_t n) {
    return d2r_mem_is_mapped(m, addr, n);
}

/* Copy a NUL-terminated guest string into out (cap bytes incl NUL).
 * Returns its length, -1 if unreadable, -2 if no NUL fits in cap. */
static int g_cstr(d2r_memory *m, uint32_t addr, char *out, uint32_t cap) {
    for (uint32_t i = 0; i < cap; i++) {
        if (!g_readable(m, addr + i, 1)) return -1;
        char ch = (char)d2r_load8(m, addr + i, ADV_PC);
        out[i] = ch;
        if (!ch) return (int)i;
    }
    out[cap - 1] = '\0';
    return -2;
}

/* Copy a NUL-terminated UTF-16LE guest string into out as chars
 * (Latin-1: code units < 256 map 1:1, anything else to '?'). Same return
 * convention as g_cstr, with cap counted in UTF-16 code units. */
static int g_wstr(d2r_memory *m, uint32_t addr, char *out, uint32_t cap) {
    for (uint32_t i = 0; i < cap; i++) {
        if (!g_readable(m, addr + 2u * i, 2)) return -1;
        uint16_t ch = (uint16_t)(d2r_load8(m, addr + 2u * i, ADV_PC) |
                                 (d2r_load8(m, addr + 2u * i + 1u, ADV_PC) << 8));
        out[i] = ch < 256 ? (char)ch : '?';
        if (!ch) return (int)i;
    }
    out[cap - 1] = '\0';
    return -2;
}

/* Store a char string as UTF-16LE (Latin-1 zero-extended) into the guest.
 * The caller guarantees capacity for strlen+1 code units. Returns 0 if
 * any destination byte is unmapped. */
static int g_wput(d2r_memory *m, uint32_t addr, const char *s) {
    for (uint32_t i = 0;; i++) {
        if (!g_readable(m, addr + 2u * i, 2)) return 0;
        d2r_store8(m, addr + 2u * i, (uint8_t)s[i], ADV_PC);
        d2r_store8(m, addr + 2u * i + 1u, 0, ADV_PC);
        if (!s[i]) return 1;
    }
}

static int g_get32(d2r_memory *m, uint32_t addr, uint32_t *v) {
    if (!g_readable(m, addr, 4)) return 0;
    *v = d2r_load32(m, addr, ADV_PC);
    return 1;
}

static int g_put32(d2r_memory *m, uint32_t addr, uint32_t v) {
    if (!g_readable(m, addr, 4)) return 0;
    d2r_store32(m, addr, v, ADV_PC);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Key handles: predefined roots + open-count accounting                */
/* ------------------------------------------------------------------ */

#define KEY_TAG    0x40000000u /* winshim: subkey handle = tag | table index */
#define KEY_SLOTS  256u        /* >= winshim's table                          */

static atomic_uint g_open_count[KEY_SLOTS];

static int is_predefined(uint32_t h) {
    return (h >= D2R_HKEY_CLASSES_ROOT && h <= D2R_HKEY_USERS) ||
           h == D2R_HKEY_CURRENT_CONFIG;
}

static int key_slot(uint32_t h, uint32_t *slot) {
    if ((h & 0xC0000000u) != KEY_TAG) return 0;
    uint32_t idx = h & 0x3FFFFFFFu;
    if (idx >= KEY_SLOTS) return 0;
    *slot = idx;
    return 1;
}

/* ERROR_SUCCESS for a predefined root or a key this adapter handed out and
 * the guest has not closed; ERROR_INVALID_HANDLE otherwise. */
static uint32_t key_check(uint32_t h) {
    uint32_t s;
    if (is_predefined(h)) return D2R_ERROR_SUCCESS;
    if (key_slot(h, &s) && atomic_load(&g_open_count[s]) > 0)
        return D2R_ERROR_SUCCESS;
    return D2R_ERROR_INVALID_HANDLE;
}

static void key_acquire(uint32_t h) {
    uint32_t s;
    if (key_slot(h, &s)) atomic_fetch_add(&g_open_count[s], 1u);
}

static uint32_t key_release(uint32_t h) {
    uint32_t s;
    if (is_predefined(h)) return D2R_ERROR_SUCCESS;
    if (!key_slot(h, &s)) return D2R_ERROR_INVALID_HANDLE;
    unsigned cur = atomic_load(&g_open_count[s]);
    while (cur > 0) {
        if (atomic_compare_exchange_weak(&g_open_count[s], &cur, cur - 1u))
            return D2R_ERROR_SUCCESS;
    }
    return D2R_ERROR_INVALID_HANDLE;
}

/* A key path is representable by the shim when every component fits. */
static int path_representable(const char *s) {
    size_t run = 0;
    for (; *s; s++) {
        if (*s == '\\') run = 0;
        else if (++run > ADV_COMPONENT_MAX) return 0;
    }
    return 1;
}

/* Read the optional lpSubKey (NULL = the key itself). Returns ERROR_SUCCESS
 * with buf filled, or the status to report. *too_long distinguishes a path
 * the shim cannot represent (such a key cannot exist). */
static uint32_t read_subkey(d2r_memory *m, uint32_t addr, char *buf,
                            int *too_long) {
    *too_long = 0;
    if (!addr) { buf[0] = '\0'; return D2R_ERROR_SUCCESS; }
    int n = g_cstr(m, addr, buf, ADV_KEYPATH_CAP);
    if (n == -1) return D2R_ERROR_NOACCESS;
    if (n == -2 || !path_representable(buf)) { *too_long = 1; buf[0] = '\0'; }
    return D2R_ERROR_SUCCESS;
}

/* Wide (UTF-16LE) twin of read_subkey. */
static uint32_t read_subkey_w(d2r_memory *m, uint32_t addr, char *buf,
                              int *too_long) {
    *too_long = 0;
    if (!addr) { buf[0] = '\0'; return D2R_ERROR_SUCCESS; }
    int n = g_wstr(m, addr, buf, ADV_KEYPATH_CAP);
    if (n == -1) return D2R_ERROR_NOACCESS;
    if (n == -2 || !path_representable(buf)) { *too_long = 1; buf[0] = '\0'; }
    return D2R_ERROR_SUCCESS;
}

/* ------------------------------------------------------------------ */
/* Read the optional lpValueName (NULL = the unnamed default value).    */
/* ------------------------------------------------------------------ */

static uint32_t read_valname(d2r_memory *m, uint32_t addr, char *buf,
                             int *too_long) {
    *too_long = 0;
    if (!addr) { buf[0] = '\0'; return D2R_ERROR_SUCCESS; }
    int n = g_cstr(m, addr, buf, ADV_VALNAME_CAP);
    if (n == -1) return D2R_ERROR_NOACCESS;
    if (n == -2) { *too_long = 1; buf[0] = '\0'; }
    return D2R_ERROR_SUCCESS;
}

static uint32_t read_valname_w(d2r_memory *m, uint32_t addr, char *buf,
                               int *too_long) {
    *too_long = 0;
    if (!addr) { buf[0] = '\0'; return D2R_ERROR_SUCCESS; }
    int n = g_wstr(m, addr, buf, ADV_VALNAME_CAP);
    if (n == -1) return D2R_ERROR_NOACCESS;
    if (n == -2) { *too_long = 1; buf[0] = '\0'; }
    return D2R_ERROR_SUCCESS;
}

/* ------------------------------------------------------------------ */
/* Shadow index: a name mirror of the winshim tree                      */
/*                                                                      */
/* The winshim registry has no enumeration primitive, so the tier-2     */
/* surface keeps its own index of every name that flows through this    */
/* module (guest opens/creates/sets, tracked imports, and — when routed */
/* through d2r_advapi_set_persist — the persistence save hook). Nodes   */
/* are keyed by the winshim handle (indices that never expire), carry a */
/* generation for delete/recreate tombstoning, and live in fixed        */
/* tables with winshim's capacities. Index maintenance is best-effort:  */
/* on table exhaustion the registry keeps working, enumeration simply   */
/* under-reports (documented).                                          */
/*                                                                      */
/* Locking: mutations take mir_lock; winshim calls happen OUTSIDE it   */
/* (the winshim lock may already be held by a save-hook caller and is   */
/* recursive, but the index lock must never nest the other way round).  */
/* ------------------------------------------------------------------ */

#define ADV_MIR_KEYS 128u /* == winshim REG_MAX_KEYS                     */
#define ADV_MIR_VALS 512u /* == winshim REG_MAX_VALUES                   */
#define ADV_MIR_TOMB 256u /* value tombstone ring                        */

typedef struct {
    int      used;
    uint32_t handle;     /* winshim handle (root or KEY_TAG|idx)        */
    uint32_t parent;     /* parent handle (root handle at top level)    */
    char     name[128];  /* this node's component name ("" for shells)  */
    uint32_t generation; /* bumped on (re)creation                      */
    uint32_t deleted_gen;/* nonzero while hidden (deleted via adapter)  */
} adv_mir_key;

typedef struct {
    int      used;
    uint32_t key;        /* owning key handle (roots included)          */
    char     name[128];
    uint32_t type;
    uint8_t *data;
    uint32_t len;
} adv_mir_value;

typedef struct {
    int      used;
    uint32_t key;        /* owning key handle                           */
    char     name[128];
} adv_tomb;

static adv_mir_key   g_mir_keys[ADV_MIR_KEYS];
static adv_mir_value g_mir_vals[ADV_MIR_VALS];
static adv_tomb      g_mir_tomb[ADV_MIR_TOMB];
static uint32_t      g_mir_gen = 1;
static d2r_reg_save_fn g_adv_save; /* host persistence, routed         */
static d2r_reg_load_fn g_adv_load;
static void           *g_adv_user;

#ifdef ADV_HAVE_PTHREADS
static pthread_mutex_t g_mir_mu = PTHREAD_MUTEX_INITIALIZER;
#define MIR_LOCK()   pthread_mutex_lock(&g_mir_mu)
#define MIR_UNLOCK() pthread_mutex_unlock(&g_mir_mu)
#else
#define MIR_LOCK()   ((void)0)
#define MIR_UNLOCK() ((void)0)
#endif

/* Root-name mapping (winshim keeps its own private copy). */
static const char *adv_root_name(uint32_t h) {
    switch (h) {
    case D2R_HKEY_CLASSES_ROOT:   return "HKCR";
    case D2R_HKEY_CURRENT_USER:   return "HKCU";
    case D2R_HKEY_LOCAL_MACHINE:  return "HKLM";
    case D2R_HKEY_USERS:          return "HKU";
    case D2R_HKEY_CURRENT_CONFIG: return "HKCC";
    default:                      return NULL;
    }
}

static uint32_t adv_root_from_name(const char *s) {
    if (!strcmp(s, "HKCR")) return D2R_HKEY_CLASSES_ROOT;
    if (!strcmp(s, "HKCU")) return D2R_HKEY_CURRENT_USER;
    if (!strcmp(s, "HKLM")) return D2R_HKEY_LOCAL_MACHINE;
    if (!strcmp(s, "HKU"))  return D2R_HKEY_USERS;
    if (!strcmp(s, "HKCC")) return D2R_HKEY_CURRENT_CONFIG;
    return 0;
}

static adv_mir_key *mir_by_handle(uint32_t h) {
    for (uint32_t i = 0; i < ADV_MIR_KEYS; i++)
        if (g_mir_keys[i].used && g_mir_keys[i].handle == h)
            return &g_mir_keys[i];
    return NULL;
}

/* Deleted = a known node carrying a delete marker. Unknown/untracked
 * handles are never "deleted" (nothing to hide). */
static int mir_deleted(uint32_t h) {
    const adv_mir_key *k = mir_by_handle(h);
    return k && k->deleted_gen;
}

/* Find-or-create the index node for `handle`; a shell node (no name,
 * no parent) is created for handles whose path this module never saw,
 * so value tombstones and deletes still anchor to a generation. */
static adv_mir_key *mir_ensure(uint32_t handle) {
    adv_mir_key *k = mir_by_handle(handle);
    if (k) return k;
    for (uint32_t i = 0; i < ADV_MIR_KEYS; i++) {
        if (!g_mir_keys[i].used) {
            k = &g_mir_keys[i];
            memset(k, 0, sizeof *k);
            k->used = 1;
            k->handle = handle;
            k->generation = g_mir_gen++;
            return k;
        }
    }
    return NULL;
}

/* Find-or-create the child node `name` under `parent` with winshim
 * handle `handle`; `resurrect` clears a delete marker and bumps the
 * generation (a Win32 create re-creates the key fresh). */
static adv_mir_key *mir_touch(uint32_t parent, const char *name,
                              uint32_t handle, int resurrect) {
    adv_mir_key *k = mir_by_handle(handle);
    if (!k) {
        for (uint32_t i = 0; i < ADV_MIR_KEYS; i++) {
            if (!g_mir_keys[i].used) {
                k = &g_mir_keys[i];
                memset(k, 0, sizeof *k);
                k->used = 1;
                k->handle = handle;
                k->parent = parent;
                snprintf(k->name, sizeof k->name, "%s", name);
                k->generation = g_mir_gen++;
                break;
            }
        }
        if (!k) return NULL;
    } else if (resurrect && k->deleted_gen) {
        k->deleted_gen = 0;
        k->generation = g_mir_gen++;
    }
    return k;
}

/* Hide `name` on `key`: later reads treat the value as absent until it
 * is set/imported again (only an explicit re-set clears a tombstone, so
 * a deleted key's values stay dead when the key itself is re-created). */
static void mir_tomb_add(uint32_t key, const char *name) {
    for (uint32_t i = 0; i < ADV_MIR_TOMB; i++) {
        adv_tomb *t = &g_mir_tomb[i];
        if (t->used && t->key == key && !strcasecmp(t->name, name)) return;
    }
    for (uint32_t i = 0; i < ADV_MIR_TOMB; i++) {
        adv_tomb *t = &g_mir_tomb[i];
        if (!t->used) {
            t->used = 1;
            t->key = key;
            snprintf(t->name, sizeof t->name, "%s", name);
            return;
        }
    }
    /* ring full: overwrite slot 0 (documented cap — 256 live tombstones
     * is far beyond the boot-path traffic this module models) */
    adv_tomb *t = &g_mir_tomb[0];
    t->used = 1;
    t->key = key;
    snprintf(t->name, sizeof t->name, "%s", name);
}

static void mir_tomb_clear(uint32_t key, const char *name) {
    for (uint32_t i = 0; i < ADV_MIR_TOMB; i++) {
        adv_tomb *t = &g_mir_tomb[i];
        if (t->used && t->key == key && !strcasecmp(t->name, name))
            t->used = 0;
    }
}

static int mir_tomb_active(uint32_t key, const char *name) {
    for (uint32_t i = 0; i < ADV_MIR_TOMB; i++) {
        const adv_tomb *t = &g_mir_tomb[i];
        if (t->used && t->key == key && !strcasecmp(t->name, name))
            return 1;
    }
    return 0;
}

static adv_mir_value *mir_val_find(uint32_t key, const char *name) {
    for (uint32_t i = 0; i < ADV_MIR_VALS; i++) {
        adv_mir_value *v = &g_mir_vals[i];
        if (v->used && v->key == key && !strcasecmp(v->name, name))
            return v;
    }
    return NULL;
}

/* Create-or-update an indexed value (copies the bytes). */
static void mir_val_set(uint32_t key, const char *name, uint32_t type,
                        const uint8_t *data, uint32_t len) {
    adv_mir_value *v = mir_val_find(key, name);
    if (!v) {
        for (uint32_t i = 0; i < ADV_MIR_VALS; i++) {
            if (!g_mir_vals[i].used) { v = &g_mir_vals[i]; break; }
        }
        if (!v) return; /* index full: enumeration under-reports */
        memset(v, 0, sizeof *v);
        v->used = 1;
        v->key = key;
        snprintf(v->name, sizeof v->name, "%s", name);
    }
    uint8_t *fresh = realloc(v->data, len ? len : 1u);
    if (!fresh) return;
    if (len) memcpy(fresh, data, len);
    v->data = fresh;
    v->len = len;
    v->type = type;
}

static void mir_val_remove(adv_mir_value *v) {
    free(v->data);
    memset(v, 0, sizeof *v);
}

/* Track an open/create that succeeded in winshim: every path component
 * becomes an index node. `created` resurrects components (a Win32 create
 * re-creates the missing tail fresh, including any deleted middle). */
static void adv_track_path(uint32_t root, const char *subkey, int created) {
    if (!subkey || !*subkey) return;
    char buf[ADV_KEYPATH_CAP];
    if (strlen(subkey) >= sizeof buf) return;
    memcpy(buf, subkey, strlen(subkey) + 1);
    uint32_t cur = root;
    char *p = buf;
    while (*p) {
        char *comp = p;
        char *end = strchr(p, '\\');
        if (end) *end = '\0';
        uint32_t h = 0;
        if (d2r_RegOpenKeyExA(cur, comp, 0, 0, &h) !=
            (int32_t)D2R_ERROR_SUCCESS)
            return; /* best effort: winshim disagrees, stop tracking */
        MIR_LOCK();
        (void)mir_touch(cur, comp, h, created);
        MIR_UNLOCK();
        cur = h;
        p = end ? end + 1 : p + strlen(p);
    }
}

/* Track a value set/import (copies type + bytes into the index). */
static void adv_track_value(uint32_t key, const char *name, uint32_t type,
                            const uint8_t *data, uint32_t len) {
    MIR_LOCK();
    mir_val_set(key, name, type, data, len);
    mir_tomb_clear(key, name);
    MIR_UNLOCK();
}

/* Apply a full-path notification ("ROOT\sub\key\Value") to the index:
 * the save-hook wrapper and d2r_advapi_import share this. Components
 * resurrect (host-side seeding is authoritative boot state). */
static void adv_track_full_path(const char *path, uint32_t type,
                                const uint8_t *data, uint32_t len) {
    char buf[ADV_PATH_CAP];
    if (!path || strlen(path) >= sizeof buf) return;
    memcpy(buf, path, strlen(path) + 1);
    char *sep = strchr(buf, '\\');
    if (!sep) return;
    *sep = '\0';
    uint32_t root = adv_root_from_name(buf);
    if (!root) return;
    char *rest = sep + 1;
    char *last = strrchr(rest, '\\');
    const char *valname = last ? last + 1 : rest;
    if (last) *last = '\0'; /* rest is now the subkey path (maybe empty) */
    uint32_t cur = root;
    if (last && *rest) {
        char *p = rest;
        while (*p) {
            char *comp = p;
            char *end = strchr(p, '\\');
            if (end) *end = '\0';
            uint32_t h = 0;
            if (d2r_RegOpenKeyExA(cur, comp, 0, 0, &h) !=
                (int32_t)D2R_ERROR_SUCCESS)
                return;
            MIR_LOCK();
            (void)mir_touch(cur, comp, h, 1);
            MIR_UNLOCK();
            cur = h;
            p = end ? end + 1 : p + strlen(p);
        }
    }
    adv_track_value(cur, valname, type, data, len);
}

/* Wrapped hooks installed by d2r_advapi_set_persist: feed the index,
 * then forward to the host callbacks. The save hook runs under the
 * winshim lock, which is recursive, so the index walk's own
 * d2r_RegOpenKeyExA calls are legal here. */
static void adv_shim_save(const char *path, uint32_t type,
                          const uint8_t *data, uint32_t len, void *user) {
    (void)user;
    adv_track_full_path(path, type, data, len);
    if (g_adv_save) g_adv_save(path, type, data, len, g_adv_user);
}

static void adv_shim_load(void *user) {
    if (g_adv_load) g_adv_load(user);
}

void d2r_advapi_set_persist(d2r_reg_save_fn save, d2r_reg_load_fn load,
                            void *user) {
    g_adv_save = save;
    g_adv_load = load;
    g_adv_user = user;
    d2r_registry_set_persist(save ? adv_shim_save : NULL,
                             load ? adv_shim_load : NULL, user);
}

int d2r_advapi_import(const char *path, uint32_t type, const uint8_t *data,
                      uint32_t len) {
    if (!d2r_registry_import(path, type, data, len)) return 0;
    adv_track_full_path(path, type, data, len);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Open / create (tier-1 bodies)                                        */
/* ------------------------------------------------------------------ */

/* Shared body of RegOpenKeyA/Ex and RegCreateKeyA/Ex. */
static uint32_t reg_open_or_create(d2r_memory *m, uint32_t hkey,
                                   uint32_t subkey_addr, uint32_t phk_addr,
                                   uint32_t disp_addr, int create) {
    if (!phk_addr) return D2R_ERROR_INVALID_PARAMETER;
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    rc = read_subkey(m, subkey_addr, sub, &too_long);
    if (rc) return rc;
    if (!g_readable(m, phk_addr, 4) ||
        (disp_addr && !g_readable(m, disp_addr, 4)))
        return D2R_ERROR_NOACCESS;
    if (too_long)
        return create ? D2R_ERROR_INVALID_PARAMETER : D2R_ERROR_FILE_NOT_FOUND;

    uint32_t out = 0;
    uint32_t disp = D2R_REG_OPENED_EXISTING_KEY;
    int32_t src = d2r_RegOpenKeyExA(hkey, sub, 0, 0, &out);
    if (src == (int32_t)D2R_ERROR_FILE_NOT_FOUND && create) {
        /* The adapter derives the disposition itself (existence probe above)
         * instead of trusting the shim's disposition value. */
        src = d2r_RegCreateKeyExA(hkey, sub, 0, NULL, 0, 0, NULL, &out, NULL);
        if (src == (int32_t)D2R_ERROR_FILE_NOT_FOUND)
            return D2R_ERROR_NOT_ENOUGH_MEMORY; /* key table exhausted */
        disp = D2R_REG_CREATED_NEW_KEY;
    }
    if (src != (int32_t)D2R_ERROR_SUCCESS)
        return src == (int32_t)D2R_ERROR_INVALID_PARAMETER
                   ? D2R_ERROR_INVALID_HANDLE
                   : STATUS(src);
    key_acquire(out);
    adv_track_path(hkey, sub, create);
    (void)g_put32(m, phk_addr, out);
    if (create && disp_addr) (void)g_put32(m, disp_addr, disp);
    return D2R_ERROR_SUCCESS;
}

/* RegOpenKeyA(hKey, lpSubKey, phkResult) */
static uint32_t shim_RegOpenKeyA(d2r_cpu *c, const uint32_t *a) {
    return reg_open_or_create(c->mem, a[0], a[1], a[2], 0, 0);
}

/* RegOpenKeyExA(hKey, lpSubKey, ulOptions, samDesired, phkResult) */
static uint32_t shim_RegOpenKeyExA(d2r_cpu *c, const uint32_t *a) {
    return reg_open_or_create(c->mem, a[0], a[1], a[4], 0, 0);
}

/* RegCreateKeyA(hKey, lpSubKey, phkResult) */
static uint32_t shim_RegCreateKeyA(d2r_cpu *c, const uint32_t *a) {
    return reg_open_or_create(c->mem, a[0], a[1], a[2], 0, 1);
}

/* RegCreateKeyExA(hKey, lpSubKey, Reserved, lpClass, dwOptions, samDesired,
 *                 lpSecurityAttributes, phkResult, lpdwDisposition) */
static uint32_t shim_RegCreateKeyExA(d2r_cpu *c, const uint32_t *a) {
    return reg_open_or_create(c->mem, a[0], a[1], a[7], a[8], 1);
}

/* RegCloseKey(hKey) */
static uint32_t shim_RegCloseKey(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return key_release(a[0]);
}

/* RegFlushKey(hKey): every mutation already went through the persistence
 * hook (if any), so a valid key flushes trivially. */
static uint32_t shim_RegFlushKey(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return key_check(a[0]);
}

/* ------------------------------------------------------------------ */
/* Values (tier 1)                                                      */
/* ------------------------------------------------------------------ */

/* Shared query core: size query via NULL buffer, ERROR_MORE_DATA with the
 * needed size on a too-small buffer, retry loop while the value grows. */
static uint32_t reg_query_core(d2r_memory *m, uint32_t hkey,
                               const char *name, uint32_t type_addr,
                               uint32_t data_addr, uint32_t cb_addr) {
    uint32_t cap = 0;
    if (cb_addr && !g_get32(m, cb_addr, &cap)) return D2R_ERROR_NOACCESS;

    uint8_t *tmp = NULL;
    uint32_t type = 0, need = 0;
    int32_t src = (int32_t)D2R_ERROR_SUCCESS;
    int settled = 0;
    for (int attempt = 0; attempt < 4 && !settled; attempt++) {
        need = 0;
        src = d2r_RegQueryValueExA(hkey, name, NULL, &type, NULL, &need);
        if (src != (int32_t)D2R_ERROR_SUCCESS) goto fail;
        if (!data_addr || cap < need) { settled = 1; break; }
        free(tmp);
        tmp = malloc(need ? need : 1u);
        if (!tmp) return D2R_ERROR_NOT_ENOUGH_MEMORY;
        uint32_t got = need;
        src = d2r_RegQueryValueExA(hkey, name, NULL, &type, tmp, &got);
        if (src == (int32_t)D2R_ERROR_SUCCESS) { need = got; settled = 1; break; }
        if (src != (int32_t)D2R_ERROR_MORE_DATA) goto fail; /* value grew: retry */
    }
    if (!settled) { /* kept growing under us: report the latest size */
        free(tmp);
        (void)g_put32(m, cb_addr, need);
        return D2R_ERROR_MORE_DATA;
    }
    /* Validate the data range before writing any success outputs. This
     * is shim fault hygiene, not a Windows failed-output guarantee. */
    if (data_addr && cap >= need && !g_readable(m, data_addr, need)) {
        free(tmp);
        return D2R_ERROR_NOACCESS;
    }
    if (type_addr) (void)g_put32(m, type_addr, type);
    if (!data_addr) {
        if (cb_addr && !g_put32(m, cb_addr, need)) return D2R_ERROR_NOACCESS;
        free(tmp);
        return D2R_ERROR_SUCCESS;
    }
    if (cap < need) {
        (void)g_put32(m, cb_addr, need);
        free(tmp);
        return D2R_ERROR_MORE_DATA;
    }
    d2r_storebuf(m, data_addr, tmp, need, ADV_PC);
    free(tmp);
    (void)g_put32(m, cb_addr, need);
    return D2R_ERROR_SUCCESS;

fail:
    free(tmp);
    /* a valid-looking key the shim no longer knows (registry reset under
     * the adapter) is a dead handle, not a bad parameter */
    return src == (int32_t)D2R_ERROR_INVALID_PARAMETER ? D2R_ERROR_INVALID_HANDLE
                                                       : STATUS(src);
}

/* RegQueryValueExA(hKey, lpValueName, lpReserved, lpType, lpData, lpcbData)
 *   lpData NULL + lpcbData: size query. lpData without lpcbData: invalid.
 *   Too-small buffer: ERROR_MORE_DATA, *lpcbData = bytes needed, lpType
 *   still reported, no data copied. */
static uint32_t shim_RegQueryValueExA(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *m = c->mem;
    uint32_t hkey = a[0], name_addr = a[1], type_addr = a[3];
    uint32_t data_addr = a[4], cb_addr = a[5];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    char name[ADV_VALNAME_CAP];
    int too_long;
    rc = read_valname(m, name_addr, name, &too_long);
    if (rc) return rc;
    if (data_addr && !cb_addr) return D2R_ERROR_INVALID_PARAMETER;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND; /* cannot have been set */
    if (type_addr && !g_readable(m, type_addr, 4)) return D2R_ERROR_NOACCESS;
    return reg_query_core(m, hkey, name, type_addr, data_addr, cb_addr);
}

/* Shared set core (validation + guarded copy + winshim set + index). */
static uint32_t reg_set_core(d2r_memory *m, uint32_t hkey, const char *name,
                             uint32_t type, uint32_t data_addr, uint32_t cb) {
    if (cb && !data_addr) return D2R_ERROR_INVALID_PARAMETER;
    if (cb > ADV_VALUE_MAX) return D2R_ERROR_NOT_ENOUGH_MEMORY;
    if (cb && !g_readable(m, data_addr, cb)) return D2R_ERROR_NOACCESS;
    uint8_t *tmp = malloc(cb ? cb : 1u);
    if (!tmp) return D2R_ERROR_NOT_ENOUGH_MEMORY;
    if (cb) d2r_loadbuf(m, data_addr, tmp, cb, ADV_PC);
    int32_t src = d2r_RegSetValueExA(hkey, name, 0, type, tmp, cb);
    if (src == (int32_t)D2R_ERROR_SUCCESS)
        adv_track_value(hkey, name, type, tmp, cb);
    free(tmp);
    if (src == (int32_t)D2R_ERROR_MORE_DATA) /* shim value table full */
        return D2R_ERROR_NOT_ENOUGH_MEMORY;
    return src == (int32_t)D2R_ERROR_INVALID_PARAMETER ? D2R_ERROR_INVALID_HANDLE
                                                       : STATUS(src);
}

/* RegSetValueExA(hKey, lpValueName, Reserved, dwType, lpData, cbData) */
static uint32_t shim_RegSetValueExA(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *m = c->mem;
    uint32_t hkey = a[0], name_addr = a[1], type = a[3];
    uint32_t data_addr = a[4], cb = a[5];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    char name[ADV_VALNAME_CAP];
    int too_long;
    rc = read_valname(m, name_addr, name, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_INVALID_PARAMETER;
    return reg_set_core(m, hkey, name, type, data_addr, cb);
}

/* RegDeleteValueA(hKey, lpValueName): the winshim registry has no delete
 * primitive. A missing value reports ERROR_FILE_NOT_FOUND like Win32; an
 * existing one is refused with ERROR_ACCESS_DENIED (documented deviation —
 * the value is left in place). The tier-2 surface implements real deletes
 * (below); this body is pinned by tests/claude_wave4/advapi_test.c. */
static uint32_t shim_RegDeleteValueA(d2r_cpu *c, const uint32_t *a) {
    uint32_t rc = key_check(a[0]);
    if (rc) return rc;
    char name[ADV_VALNAME_CAP];
    int too_long;
    rc = read_valname(c->mem, a[1], name, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    uint32_t need = 0;
    int32_t src = d2r_RegQueryValueExA(a[0], name, NULL, NULL, NULL, &need);
    if (src == (int32_t)D2R_ERROR_SUCCESS) return D2R_ERROR_ACCESS_DENIED;
    return src == (int32_t)D2R_ERROR_INVALID_PARAMETER ? D2R_ERROR_INVALID_HANDLE
                                                       : STATUS(src);
}

/* RegDeleteKeyA(hKey, lpSubKey): same story as RegDeleteValueA. lpSubKey
 * may not be NULL (Win32: ERROR_INVALID_PARAMETER). */
static uint32_t shim_RegDeleteKeyA(d2r_cpu *c, const uint32_t *a) {
    if (!a[1]) return D2R_ERROR_INVALID_PARAMETER;
    uint32_t rc = key_check(a[0]);
    if (rc) return rc;
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    rc = read_subkey(c->mem, a[1], sub, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    if (!sub[0]) return D2R_ERROR_INVALID_PARAMETER;
    uint32_t out = 0;
    int32_t src = d2r_RegOpenKeyExA(a[0], sub, 0, 0, &out);
    if (src == (int32_t)D2R_ERROR_SUCCESS) return D2R_ERROR_ACCESS_DENIED;
    return src == (int32_t)D2R_ERROR_INVALID_PARAMETER ? D2R_ERROR_INVALID_HANDLE
                                                       : STATUS(src);
}

/* RegEnumValueA(hKey, dwIndex, lpValueName, lpcchValueName, lpReserved,
 *               lpType, lpData, lpcbData): the winshim registry cannot
 * enumerate. The call validates like Win32 and then reports the end of the
 * list (ERROR_NO_MORE_ITEMS) for every index — see ADVAPI.md. The tier-2
 * surface implements real enumeration (below). */
static uint32_t shim_RegEnumValueA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t rc = key_check(a[0]);
    if (rc) return rc;
    if (!a[3] || a[4]) return D2R_ERROR_INVALID_PARAMETER;
    return D2R_ERROR_NO_MORE_ITEMS;
}

/* ------------------------------------------------------------------ */
/* User / SID                                                           */
/* ------------------------------------------------------------------ */

/* GetUserNameA(lpBuffer, pcbBuffer): *pcbBuffer is in characters including
 * the NUL. Too small: FALSE, ERROR_INSUFFICIENT_BUFFER, *pcbBuffer = need. */
static uint32_t shim_GetUserNameA(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *m = c->mem;
    uint32_t cap;
    if (!a[1] || !g_get32(m, a[1], &cap)) {
        d2r_SetLastError(a[1] ? D2R_ERROR_NOACCESS : D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    static const char user[] = D2R_ADVAPI_USER_NAME;
    uint32_t need = (uint32_t)sizeof user; /* includes the NUL */
    if (cap < need || !a[0]) {
        (void)g_put32(m, a[1], need);
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    if (!g_readable(m, a[0], need)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    d2r_storebuf(m, a[0], user, need, ADV_PC);
    (void)g_put32(m, a[1], need);
    return 1;
}

/* FreeSid(pSid) → NULL on success. The adapter never hands out SIDs, so
 * there is nothing to release. */
static uint32_t shim_FreeSid(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Services: this process is never a service and has no SCM              */
/*                                                                      */
/* Game.exe's service probe (OpenSCManagerA → OpenServiceA("DIABLO2SRV")) */
/* treats a NULL manager handle as "not a service" and skips the whole    */
/* dispatcher path. Every body therefore fails with a status a real,      */
/* non-service, non-elevated process would see, and sets LastError.       */
/* ------------------------------------------------------------------ */

static uint32_t svc_fail(uint32_t error) {
    d2r_SetLastError(error);
    return 0;
}

/* OpenSCManagerA(lpMachineName, lpDatabaseName, dwDesiredAccess): the boot
 * request is SC_MANAGER_ALL_ACCESS, which a standard user is denied. */
static uint32_t shim_OpenSCManagerA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return svc_fail(D2R_ERROR_ACCESS_DENIED);
}

/* OpenServiceA(hSCManager, lpServiceName, dwDesiredAccess): no manager
 * handle exists, so any handle passed in is invalid. */
static uint32_t shim_OpenServiceA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return svc_fail(D2R_ERROR_INVALID_HANDLE);
}

/* CloseServiceHandle(hSCObject) → BOOL: nothing was ever opened. */
static uint32_t shim_CloseServiceHandle(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return svc_fail(D2R_ERROR_INVALID_HANDLE);
}

/* StartServiceCtrlDispatcherA(lpServiceStartTable) → BOOL: documented
 * failure for a process the SCM did not start. */
static uint32_t shim_StartServiceCtrlDispatcherA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return svc_fail(D2R_ERROR_FAILED_SERVICE_CONTROLLER_CONNECT);
}

/* RegisterServiceCtrlHandlerA(lpServiceName, lpHandlerProc) → NULL. */
static uint32_t shim_RegisterServiceCtrlHandlerA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return svc_fail(D2R_ERROR_SERVICE_DOES_NOT_EXIST);
}

/* SetServiceStatus(hServiceStatus, lpServiceStatus) → BOOL. */
static uint32_t shim_SetServiceStatus(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return svc_fail(D2R_ERROR_INVALID_HANDLE);
}

/* ================================================================== */
/* Tier 2: the real registry surface                                    */
/*                                                                      */
/* Everything below re-registers the registry family with real          */
/* semantics over the same winshim tree + the shadow index, and adds    */
/* the names the tier-1 table does not carry. Reg* bodies never touch   */
/* LastError (header discipline).                                       */
/* ================================================================== */

/* Does any path component of `subkey` (resolved against the live tree)
 * carry a delete marker? Only opens refuse here; creates resurrect. */
static int adv_path_hidden(uint32_t root, const char *subkey) {
    if (!subkey || !*subkey) return 0;
    char buf[ADV_KEYPATH_CAP];
    if (strlen(subkey) >= sizeof buf) return 0;
    memcpy(buf, subkey, strlen(subkey) + 1);
    uint32_t cur = root;
    char *p = buf;
    while (*p) {
        char *comp = p;
        char *end = strchr(p, '\\');
        if (end) *end = '\0';
        uint32_t h = 0;
        if (d2r_RegOpenKeyExA(cur, comp, 0, 0, &h) !=
            (int32_t)D2R_ERROR_SUCCESS)
            return 0; /* missing component: not hidden, just absent */
        if (mir_deleted(h)) return 1;
        cur = h;
        p = end ? end + 1 : p + strlen(p);
    }
    return 0;
}

/* Shared tier-2 open/create body (wide names already converted). */
static uint32_t adv_open_or_create(d2r_memory *m, uint32_t hkey,
                                   const char *sub, uint32_t phk_addr,
                                   uint32_t disp_addr, int create) {
    if (!phk_addr) return D2R_ERROR_INVALID_PARAMETER;
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    if (!g_readable(m, phk_addr, 4) ||
        (disp_addr && !g_readable(m, disp_addr, 4)))
        return D2R_ERROR_NOACCESS;

    uint32_t out = 0;
    uint32_t disp = 0;
    if (create) {
        uint32_t probe = 0;
        int existed = !adv_path_hidden(hkey, sub) &&
                      d2r_RegOpenKeyExA(hkey, sub, 0, 0, &probe) ==
                          (int32_t)D2R_ERROR_SUCCESS;
        disp = existed ? D2R_REG_OPENED_EXISTING_KEY : D2R_REG_CREATED_NEW_KEY;
    } else if (adv_path_hidden(hkey, sub)) {
        return D2R_ERROR_FILE_NOT_FOUND;
    }
    int32_t src = d2r_RegOpenKeyExA(hkey, sub, 0, 0, &out);
    if (src == (int32_t)D2R_ERROR_FILE_NOT_FOUND && create) {
        src = d2r_RegCreateKeyExA(hkey, sub, 0, NULL, 0, 0, NULL, &out, NULL);
        if (src == (int32_t)D2R_ERROR_FILE_NOT_FOUND)
            return D2R_ERROR_NOT_ENOUGH_MEMORY; /* key table exhausted */
    }
    if (src != (int32_t)D2R_ERROR_SUCCESS)
        return src == (int32_t)D2R_ERROR_INVALID_PARAMETER
                   ? D2R_ERROR_INVALID_HANDLE
                   : STATUS(src);
    key_acquire(out);
    adv_track_path(hkey, sub, create);
    (void)g_put32(m, phk_addr, out);
    if (create && disp_addr) (void)g_put32(m, disp_addr, disp);
    return D2R_ERROR_SUCCESS;
}

/* RegOpenKeyA(hKey, lpSubKey, phkResult) */
static uint32_t shim_RegOpenKeyA_ext(d2r_cpu *c, const uint32_t *a) {
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    uint32_t rc = read_subkey(c->mem, a[1], sub, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    return adv_open_or_create(c->mem, a[0], sub, a[2], 0, 0);
}

/* RegOpenKeyExA(hKey, lpSubKey, ulOptions, samDesired, phkResult) */
static uint32_t shim_RegOpenKeyExA_ext(d2r_cpu *c, const uint32_t *a) {
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    uint32_t rc = read_subkey(c->mem, a[1], sub, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    return adv_open_or_create(c->mem, a[0], sub, a[4], 0, 0);
}

/* RegOpenKeyExW(hKey, lpSubKey UTF-16LE, ulOptions, samDesired, phkResult):
 * UTF-16LE parity with the A variant (names are Latin-1-mappable). */
static uint32_t shim_RegOpenKeyExW(d2r_cpu *c, const uint32_t *a) {
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    uint32_t rc = read_subkey_w(c->mem, a[1], sub, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    return adv_open_or_create(c->mem, a[0], sub, a[4], 0, 0);
}

/* RegCreateKeyA(hKey, lpSubKey, phkResult) */
static uint32_t shim_RegCreateKeyA_ext(d2r_cpu *c, const uint32_t *a) {
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    uint32_t rc = read_subkey(c->mem, a[1], sub, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_INVALID_PARAMETER;
    return adv_open_or_create(c->mem, a[0], sub, a[2], 0, 1);
}

/* RegCreateKeyExA(hKey, lpSubKey, Reserved, lpClass, dwOptions, samDesired,
 *                 lpSecurityAttributes, phkResult, lpdwDisposition) */
static uint32_t shim_RegCreateKeyExA_ext(d2r_cpu *c, const uint32_t *a) {
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    uint32_t rc = read_subkey(c->mem, a[1], sub, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_INVALID_PARAMETER;
    return adv_open_or_create(c->mem, a[0], sub, a[7], a[8], 1);
}

/* RegQueryValueExA over a tombstone-aware index; the query core is the
 * tier-1 body. */
static uint32_t shim_RegQueryValueExA_ext(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *m = c->mem;
    uint32_t hkey = a[0], name_addr = a[1], type_addr = a[3];
    uint32_t data_addr = a[4], cb_addr = a[5];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    char name[ADV_VALNAME_CAP];
    int too_long;
    rc = read_valname(m, name_addr, name, &too_long);
    if (rc) return rc;
    if (data_addr && !cb_addr) return D2R_ERROR_INVALID_PARAMETER;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    if (type_addr && !g_readable(m, type_addr, 4)) return D2R_ERROR_NOACCESS;
    if (mir_deleted(hkey)) return D2R_ERROR_FILE_NOT_FOUND;
    MIR_LOCK();
    int hidden = mir_tomb_active(hkey, name);
    MIR_UNLOCK();
    if (hidden) return D2R_ERROR_FILE_NOT_FOUND;
    return reg_query_core(m, hkey, name, type_addr, data_addr, cb_addr);
}

/* RegSetValueExA with tombstone clearing. */
static uint32_t shim_RegSetValueExA_ext(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *m = c->mem;
    uint32_t hkey = a[0], name_addr = a[1], type = a[3];
    uint32_t data_addr = a[4], cb = a[5];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    char name[ADV_VALNAME_CAP];
    int too_long;
    rc = read_valname(m, name_addr, name, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_INVALID_PARAMETER;
    if (mir_deleted(hkey)) return D2R_ERROR_FILE_NOT_FOUND;
    return reg_set_core(m, hkey, name, type, data_addr, cb);
}

/* The index child list entry `idx` for one key: children in creation
 * order (mirror table order), skipping deleted nodes. */
static uint32_t adv_enum_child(uint32_t hkey, uint32_t idx,
                               adv_mir_key **out) {
    uint32_t seen = 0;
    for (uint32_t i = 0; i < ADV_MIR_KEYS; i++) {
        adv_mir_key *k = &g_mir_keys[i];
        if (!k->used || k->parent != hkey || k->deleted_gen) continue;
        if (seen++ == idx) { *out = k; return D2R_ERROR_SUCCESS; }
    }
    return D2R_ERROR_NO_MORE_ITEMS;
}

/* The index value list entry `idx` for one key (creation order). */
static uint32_t adv_enum_value(uint32_t hkey, uint32_t idx,
                               adv_mir_value **out) {
    uint32_t seen = 0;
    for (uint32_t i = 0; i < ADV_MIR_VALS; i++) {
        adv_mir_value *v = &g_mir_vals[i];
        if (!v->used || v->key != hkey) continue;
        if (seen++ == idx) { *out = v; return D2R_ERROR_SUCCESS; }
    }
    return D2R_ERROR_NO_MORE_ITEMS;
}

/* RegEnumKeyExA/W(hKey, dwIndex, lpName, lpcchName, lpReserved, lpClass,
 *                 lpcchClass, lpftLastWriteTime)
 *   *lpcchName is the buffer capacity in characters INCLUDING the NUL on
 *   input; on success it receives the name length EXCLUDING the NUL, on
 *   ERROR_MORE_DATA the required capacity INCLUDING the NUL. W counts
 *   UTF-16 code units. Keys have no class: *lpcchClass = 0. The write
 *   time is not tracked: zeros. */
static uint32_t adv_enum_key_body(d2r_memory *m, const uint32_t *a, int wide) {
    uint32_t hkey = a[0], idx = a[1], name_addr = a[2], cch_addr = a[3];
    uint32_t class_addr = a[5], cchclass_addr = a[6], ft_addr = a[7];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    if (a[4]) return D2R_ERROR_INVALID_PARAMETER;   /* lpReserved          */
    if (!name_addr || !cch_addr) return D2R_ERROR_INVALID_PARAMETER;
    if (class_addr && !cchclass_addr) return D2R_ERROR_INVALID_PARAMETER;
    uint32_t cap = 0;
    if (!g_get32(m, cch_addr, &cap)) return D2R_ERROR_NOACCESS;
    if (class_addr && !g_readable(m, class_addr, 4)) return D2R_ERROR_NOACCESS;
    if (cchclass_addr && !g_readable(m, cchclass_addr, 4))
        return D2R_ERROR_NOACCESS;
    if (ft_addr && !g_readable(m, ft_addr, 8)) return D2R_ERROR_NOACCESS;
    if (mir_deleted(hkey)) return D2R_ERROR_FILE_NOT_FOUND;

    char name[128];
    MIR_LOCK();
    adv_mir_key *k = NULL;
    rc = adv_enum_child(hkey, idx, &k);
    if (rc == D2R_ERROR_SUCCESS) memcpy(name, k->name, sizeof name);
    MIR_UNLOCK();
    if (rc != D2R_ERROR_SUCCESS) return rc;

    uint32_t nlen = (uint32_t)strlen(name);
    if (cap < nlen + 1u) {
        (void)g_put32(m, cch_addr, nlen + 1u);
        return D2R_ERROR_MORE_DATA;
    }
    if (wide) {
        if (!g_wput(m, name_addr, name)) return D2R_ERROR_NOACCESS;
    } else {
        if (!g_readable(m, name_addr, nlen + 1u)) return D2R_ERROR_NOACCESS;
        d2r_storebuf(m, name_addr, name, nlen + 1u, ADV_PC);
    }
    (void)g_put32(m, cch_addr, nlen);
    if (cchclass_addr) (void)g_put32(m, cchclass_addr, 0);
    if (ft_addr) {
        static const uint8_t zero_ft[8] = {0};
        d2r_storebuf(m, ft_addr, zero_ft, 8, ADV_PC);
    }
    return D2R_ERROR_SUCCESS;
}

static uint32_t shim_RegEnumKeyExA(d2r_cpu *c, const uint32_t *a) {
    return adv_enum_key_body(c->mem, a, 0);
}

static uint32_t shim_RegEnumKeyExW(d2r_cpu *c, const uint32_t *a) {
    return adv_enum_key_body(c->mem, a, 1);
}

/* RegEnumValueA/W(hKey, dwIndex, lpValueName, lpcchValueName, lpReserved,
 *                 lpType, lpData, lpcbData): real enumeration over the
 * index. Name size discipline as RegEnumKeyExA (characters / code units,
 * NUL on input, without NUL on success); the data output is bytes with
 * the Win32 ERROR_MORE_DATA contract (name and type are still delivered
 * when the data buffer is too small). */
static uint32_t adv_enum_value_body(d2r_memory *m, const uint32_t *a,
                                    int wide) {
    uint32_t hkey = a[0], idx = a[1], name_addr = a[2], cch_addr = a[3];
    uint32_t type_addr = a[5], data_addr = a[6], cb_addr = a[7];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    if (a[4]) return D2R_ERROR_INVALID_PARAMETER;   /* lpReserved          */
    if (!name_addr || !cch_addr) return D2R_ERROR_INVALID_PARAMETER;
    uint32_t cap = 0;
    if (!g_get32(m, cch_addr, &cap)) return D2R_ERROR_NOACCESS;
    if (type_addr && !g_readable(m, type_addr, 4)) return D2R_ERROR_NOACCESS;
    if (mir_deleted(hkey)) return D2R_ERROR_FILE_NOT_FOUND;

    char name[128];
    uint32_t type = 0, len = 0;
    uint8_t stack_data[256];
    uint8_t *data = NULL;
    MIR_LOCK();
    adv_mir_value *v = NULL;
    rc = adv_enum_value(hkey, idx, &v);
    if (rc == D2R_ERROR_SUCCESS) {
        memcpy(name, v->name, sizeof name);
        type = v->type;
        len = v->len;
        if (len <= sizeof stack_data) {
            data = stack_data;
            if (len) memcpy(data, v->data, len);
        } else {
            data = malloc(len);
            if (!data) {
                MIR_UNLOCK();
                return D2R_ERROR_NOT_ENOUGH_MEMORY;
            }
            memcpy(data, v->data, len);
        }
    }
    MIR_UNLOCK();
    if (rc != D2R_ERROR_SUCCESS) return rc;

    uint32_t nlen = (uint32_t)strlen(name);
    if (cap < nlen + 1u) {
        (void)g_put32(m, cch_addr, nlen + 1u);
        if (data != stack_data) free(data);
        return D2R_ERROR_MORE_DATA;
    }
    if (wide) {
        if (!g_wput(m, name_addr, name)) {
            if (data != stack_data) free(data);
            return D2R_ERROR_NOACCESS;
        }
    } else {
        if (!g_readable(m, name_addr, nlen + 1u)) {
            if (data != stack_data) free(data);
            return D2R_ERROR_NOACCESS;
        }
        d2r_storebuf(m, name_addr, name, nlen + 1u, ADV_PC);
    }
    (void)g_put32(m, cch_addr, nlen);
    if (type_addr) (void)g_put32(m, type_addr, type);
    if (!data_addr) {
        if (cb_addr) (void)g_put32(m, cb_addr, len);
        if (data != stack_data) free(data);
        return D2R_ERROR_SUCCESS;
    }
    uint32_t dcap = 0;
    if (!cb_addr || !g_get32(m, cb_addr, &dcap)) {
        if (data != stack_data) free(data);
        return cb_addr ? D2R_ERROR_NOACCESS : D2R_ERROR_INVALID_PARAMETER;
    }
    if (dcap < len) {
        (void)g_put32(m, cb_addr, len);
        if (data != stack_data) free(data);
        return D2R_ERROR_MORE_DATA;
    }
    if (len && !g_readable(m, data_addr, len)) {
        if (data != stack_data) free(data);
        return D2R_ERROR_NOACCESS;
    }
    if (len) d2r_storebuf(m, data_addr, data, len, ADV_PC);
    (void)g_put32(m, cb_addr, len);
    if (data != stack_data) free(data);
    return D2R_ERROR_SUCCESS;
}

static uint32_t shim_RegEnumValueA_ext(d2r_cpu *c, const uint32_t *a) {
    return adv_enum_value_body(c->mem, a, 0);
}

static uint32_t shim_RegEnumValueW(d2r_cpu *c, const uint32_t *a) {
    return adv_enum_value_body(c->mem, a, 1);
}

/* Counters + maxima for RegQueryInfoKey over the index. */
static void adv_info_counts(uint32_t hkey, uint32_t *subkeys,
                            uint32_t *max_subkey, uint32_t *values,
                            uint32_t *max_valname, uint32_t *max_valdata) {
    *subkeys = 0;
    *max_subkey = 0;
    *values = 0;
    *max_valname = 0;
    *max_valdata = 0;
    for (uint32_t i = 0; i < ADV_MIR_KEYS; i++) {
        const adv_mir_key *k = &g_mir_keys[i];
        if (!k->used || k->parent != hkey || k->deleted_gen) continue;
        uint32_t n = (uint32_t)strlen(k->name);
        if (++*subkeys == 1u || n > *max_subkey) *max_subkey = n;
    }
    for (uint32_t i = 0; i < ADV_MIR_VALS; i++) {
        const adv_mir_value *v = &g_mir_vals[i];
        if (!v->used || v->key != hkey) continue;
        /* Win32 quirk: the longest value-name size INCLUDES the NUL
         * (unlike the subkey length above, which excludes it). */
        uint32_t n = (uint32_t)strlen(v->name) + 1u;
        if (++*values == 1u || n > *max_valname) *max_valname = n;
        if (v->len > *max_valdata) *max_valdata = v->len;
    }
}

/* RegQueryInfoKeyA/W(hKey, lpClass, lpcchClass, lpReserved, lpcSubKeys,
 *                    lpcbMaxSubKeyLen, lpcbMaxClassLen, lpcValues,
 *                    lpcbMaxValueNameLen, lpcbMaxValueLen,
 *                    lpcbSecurityDescriptor, lpftLastWriteTime)
 *   Keys have no class (*lpcchClass = 0), no security descriptor (0) and
 *   no tracked write time (zeros). All output pointers are optional.
 *   Lengths are in characters (A) / UTF-16 code units (W); Latin-1 names
 *   are 1:1, so ASCII answers are identical for both. */
static uint32_t adv_query_info_body(d2r_memory *m, const uint32_t *a) {
    uint32_t hkey = a[0], class_addr = a[1], cchclass_addr = a[2];
    uint32_t subkeys_addr = a[4], maxsub_addr = a[5], maxclass_addr = a[6];
    uint32_t values_addr = a[7], maxvalname_addr = a[8], maxvaldata_addr = a[9];
    uint32_t secdesc_addr = a[10], ft_addr = a[11];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    if (a[3]) return D2R_ERROR_INVALID_PARAMETER;   /* lpReserved          */
    if (class_addr && !cchclass_addr) return D2R_ERROR_INVALID_PARAMETER;
    /* validate every provided output buffer before writing any */
    if (class_addr && !g_readable(m, class_addr, 4)) return D2R_ERROR_NOACCESS;
    if (cchclass_addr && !g_readable(m, cchclass_addr, 4))
        return D2R_ERROR_NOACCESS;
    if (subkeys_addr && !g_readable(m, subkeys_addr, 4))
        return D2R_ERROR_NOACCESS;
    if (maxsub_addr && !g_readable(m, maxsub_addr, 4)) return D2R_ERROR_NOACCESS;
    if (maxclass_addr && !g_readable(m, maxclass_addr, 4))
        return D2R_ERROR_NOACCESS;
    if (values_addr && !g_readable(m, values_addr, 4)) return D2R_ERROR_NOACCESS;
    if (maxvalname_addr && !g_readable(m, maxvalname_addr, 4))
        return D2R_ERROR_NOACCESS;
    if (maxvaldata_addr && !g_readable(m, maxvaldata_addr, 4))
        return D2R_ERROR_NOACCESS;
    if (secdesc_addr && !g_readable(m, secdesc_addr, 4))
        return D2R_ERROR_NOACCESS;
    if (ft_addr && !g_readable(m, ft_addr, 8)) return D2R_ERROR_NOACCESS;
    if (mir_deleted(hkey)) return D2R_ERROR_FILE_NOT_FOUND;

    uint32_t subkeys = 0, maxsub = 0, values = 0, maxvalname = 0, maxvaldata = 0;
    MIR_LOCK();
    adv_info_counts(hkey, &subkeys, &maxsub, &values, &maxvalname, &maxvaldata);
    MIR_UNLOCK();
    if (cchclass_addr) (void)g_put32(m, cchclass_addr, 0);
    if (subkeys_addr) (void)g_put32(m, subkeys_addr, subkeys);
    if (maxsub_addr) (void)g_put32(m, maxsub_addr, maxsub);
    if (maxclass_addr) (void)g_put32(m, maxclass_addr, 0);
    if (values_addr) (void)g_put32(m, values_addr, values);
    if (maxvalname_addr) (void)g_put32(m, maxvalname_addr, maxvalname);
    if (maxvaldata_addr) (void)g_put32(m, maxvaldata_addr, maxvaldata);
    if (secdesc_addr) (void)g_put32(m, secdesc_addr, 0);
    if (ft_addr) {
        static const uint8_t zero_ft[8] = {0};
        d2r_storebuf(m, ft_addr, zero_ft, 8, ADV_PC);
    }
    return D2R_ERROR_SUCCESS;
}

static uint32_t shim_RegQueryInfoKeyA(d2r_cpu *c, const uint32_t *a) {
    return adv_query_info_body(c->mem, a);
}

static uint32_t shim_RegQueryInfoKeyW(d2r_cpu *c, const uint32_t *a) {
    return adv_query_info_body(c->mem, a);
}

/* RegDeleteValueA/W(hKey, lpValueName): real delete. Missing (including
 * already-deleted / tombstoned) → ERROR_FILE_NOT_FOUND; success hides the
 * value from every adapter-visible operation until it is set again. */
static uint32_t adv_delete_value_body(d2r_memory *m, const uint32_t *a,
                                      int wide) {
    uint32_t hkey = a[0], name_addr = a[1];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    char name[ADV_VALNAME_CAP];
    int too_long;
    rc = wide ? read_valname_w(m, name_addr, name, &too_long)
              : read_valname(m, name_addr, name, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    if (mir_deleted(hkey)) return D2R_ERROR_FILE_NOT_FOUND;

    MIR_LOCK();
    int hidden = mir_tomb_active(hkey, name);
    adv_mir_value *v = hidden ? NULL : mir_val_find(hkey, name);
    if (v) mir_val_remove(v);
    MIR_UNLOCK();
    if (hidden) return D2R_ERROR_FILE_NOT_FOUND;
    if (!v) {
        /* not indexed: fall through to the winshim core (values seeded by
         * raw host calls are still deletable — they were just not named) */
        uint32_t need = 0;
        int32_t src = d2r_RegQueryValueExA(hkey, name, NULL, NULL, NULL, &need);
        if (src != (int32_t)D2R_ERROR_SUCCESS)
            return src == (int32_t)D2R_ERROR_INVALID_PARAMETER
                       ? D2R_ERROR_INVALID_HANDLE
                       : STATUS(src);
    }
    MIR_LOCK();
    (void)mir_ensure(hkey); /* anchor the tombstone to an index node */
    mir_tomb_add(hkey, name);
    MIR_UNLOCK();
    return D2R_ERROR_SUCCESS;
}

static uint32_t shim_RegDeleteValueA_ext(d2r_cpu *c, const uint32_t *a) {
    return adv_delete_value_body(c->mem, a, 0);
}

static uint32_t shim_RegDeleteValueW(d2r_cpu *c, const uint32_t *a) {
    return adv_delete_value_body(c->mem, a, 1);
}

/* RegDeleteKeyA/W(hKey, lpSubKey): real delete with legacy semantics —
 * only a childless key can go. Mirror-known subkeys refuse with
 * ERROR_KEY_HAS_CHILDREN (1010); subkeys the index never saw cannot be
 * checked (documented fidelity limit). The deleted name (and everything
 * below it) is hidden from every adapter-visible operation; re-creating
 * the path resurrects a FRESH key whose old values stay deleted. */
static uint32_t adv_delete_key_body(d2r_memory *m, const uint32_t *a,
                                    int wide) {
    uint32_t hkey = a[0], subkey_addr = a[1];
    if (!subkey_addr) return D2R_ERROR_INVALID_PARAMETER;
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    char sub[ADV_KEYPATH_CAP];
    int too_long;
    rc = wide ? read_subkey_w(m, subkey_addr, sub, &too_long)
              : read_subkey(m, subkey_addr, sub, &too_long);
    if (rc) return rc;
    if (too_long) return D2R_ERROR_FILE_NOT_FOUND;
    if (!sub[0]) return D2R_ERROR_INVALID_PARAMETER;

    uint32_t child = 0;
    int32_t src = d2r_RegOpenKeyExA(hkey, sub, 0, 0, &child);
    if (src == (int32_t)D2R_ERROR_FILE_NOT_FOUND) return D2R_ERROR_FILE_NOT_FOUND;
    if (src != (int32_t)D2R_ERROR_SUCCESS)
        return src == (int32_t)D2R_ERROR_INVALID_PARAMETER
                   ? D2R_ERROR_INVALID_HANDLE
                   : STATUS(src);

    MIR_LOCK();
    adv_mir_key *node = mir_ensure(child);
    if (!node) {
        MIR_UNLOCK();
        return D2R_ERROR_NOT_ENOUGH_MEMORY;
    }
    for (uint32_t i = 0; i < ADV_MIR_KEYS; i++) {
        const adv_mir_key *k = &g_mir_keys[i];
        if (k->used && k->parent == child && !k->deleted_gen) {
            MIR_UNLOCK();
            return D2R_ERROR_KEY_HAS_CHILDREN;
        }
    }
    uint32_t epoch = g_mir_gen++;
    for (uint32_t i = 0; i < ADV_MIR_VALS; i++) {
        adv_mir_value *v = &g_mir_vals[i];
        if (v->used && v->key == child) {
            mir_tomb_add(child, v->name);
            mir_val_remove(v);
        }
    }
    node->deleted_gen = epoch;
    MIR_UNLOCK();
    return D2R_ERROR_SUCCESS;
}

static uint32_t shim_RegDeleteKeyA_ext(d2r_cpu *c, const uint32_t *a) {
    return adv_delete_key_body(c->mem, a, 0);
}

static uint32_t shim_RegDeleteKeyW(d2r_cpu *c, const uint32_t *a) {
    return adv_delete_key_body(c->mem, a, 1);
}

/* Flush helper: build "<ROOT>\<subkey path>\<value>" from the parent
 * chain (pure index walk; caller holds mir_lock). Returns 0 on overflow
 * or an unrooted chain. */
static int adv_build_path(uint32_t hkey, const char *valname, char *path,
                          size_t cap) {
    uint32_t chain[ADV_MIR_KEYS];
    uint32_t depth = 0;
    uint32_t cur = hkey;
    while (!adv_root_name(cur)) {
        const adv_mir_key *k = mir_by_handle(cur);
        if (!k || depth == ADV_MIR_KEYS) return 0;
        chain[depth++] = cur;
        cur = k->parent;
    }
    const char *rname = adv_root_name(cur);
    size_t plen = strlen(rname);
    if (plen + 1u >= cap) return 0;
    memcpy(path, rname, plen);
    while (depth) {
        const adv_mir_key *k = mir_by_handle(chain[--depth]);
        if (plen + 1u >= cap) return 0;
        path[plen++] = '\\';
        size_t n = strlen(k->name);
        if (plen + n >= cap) return 0;
        memcpy(path + plen, k->name, n);
        plen += n;
    }
    size_t vn = strlen(valname);
    if (plen + vn + 2u > cap) return 0;
    path[plen++] = '\\';
    memcpy(path + plen, valname, vn + 1u);
    return 1;
}

/* Flush: re-issue the persistence notification for every value in the
 * flushed subtree (the key's own values first, then child subtrees in
 * index order). Snapshots are taken under the index lock; host callbacks
 * run OUTSIDE it (they may re-enter the index via the save wrapper). */
static void adv_flush_walk(uint32_t hkey, uint32_t *count) {
    for (uint32_t i = 0; i < ADV_MIR_VALS; i++) {
        char path[ADV_PATH_CAP];
        uint8_t *data = NULL;
        uint32_t type = 0, len = 0;
        int ok;
        MIR_LOCK();
        /* i-th live value of hkey (re-scanned: the index may shift) */
        adv_mir_value *v = NULL;
        uint32_t seen = 0;
        for (uint32_t j = 0; j < ADV_MIR_VALS; j++) {
            adv_mir_value *c = &g_mir_vals[j];
            if (c->used && c->key == hkey) {
                if (seen++ == i) { v = c; break; }
            }
        }
        ok = v != NULL && adv_build_path(hkey, v->name, path, sizeof path);
        if (ok) {
            type = v->type;
            len = v->len;
            if (len) {
                data = malloc(len);
                if (data) memcpy(data, v->data, len);
                else ok = 0;
            }
        }
        MIR_UNLOCK();
        if (ok && g_adv_save) {
            g_adv_save(path, type, data, len, g_adv_user);
            (*count)++;
        }
        free(data);
    }
    MIR_LOCK();
    uint32_t kids[ADV_MIR_KEYS];
    uint32_t nk = 0;
    for (uint32_t i = 0; i < ADV_MIR_KEYS && nk < ADV_MIR_KEYS; i++) {
        adv_mir_key *k = &g_mir_keys[i];
        if (k->used && k->parent == hkey && !k->deleted_gen)
            kids[nk++] = k->handle;
    }
    MIR_UNLOCK();
    for (uint32_t i = 0; i < nk; i++) adv_flush_walk(kids[i], count);
}

/* RegFlushKey(hKey) — persistence-hook trigger. */
static uint32_t shim_RegFlushKey_ext(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t hkey = a[0];
    uint32_t rc = key_check(hkey);
    if (rc) return rc;
    if (mir_deleted(hkey)) return D2R_ERROR_FILE_NOT_FOUND;
    uint32_t count = 0;
    if (g_adv_save) adv_flush_walk(hkey, &count);
    return D2R_ERROR_SUCCESS;
}

/* ------------------------------------------------------------------ */
/* Tier-2 SID pair: deterministic standard-user answers                 */
/*                                                                      */
/* The guest's admin probe allocates a SID and asks for group           */
/* membership; the honest answer for this runtime is the unprivileged   */
/* path: allocation succeeds with a fixed non-address token, membership */
/* is always FALSE. FreeSid (tier 1) is a no-op, so the token needs no  */
/* bookkeeping.                                                         */
/* ------------------------------------------------------------------ */

/* AllocateAndInitializeSid(pIdentifierAuthority, nSubAuthorityCount,
 *                          dwSubAuthority0..7) → PSID or NULL. */
static uint32_t shim_AllocateAndInitializeSid(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a[0]; /* the authority bytes are not interpreted */
    if (a[1] > 8u) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    return D2R_ADVAPI_FAKE_SID;
}

/* CheckTokenMembership(TokenHandle, SidToCheck, PBOOL IsMember) → BOOL.
 * Never a member of anything: *IsMember = FALSE, return TRUE. */
static uint32_t shim_CheckTokenMembership(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *m = c->mem;
    if (!a[2]) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!g_readable(m, a[2], 4)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    (void)g_put32(m, a[2], 0);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Registration                                                         */
/* ------------------------------------------------------------------ */

/* Registration rows: ("Name", stdcall stack bytes, body). The names are
 * string literals (not token pastes) so tools that scan the registration
 * tables — tools/import_census.py — see exactly what is registered.
 *
 * Tier-1 stack_bytes are the catalogue values
 * (metadata/win32-import-contracts.json, status verified, stdcall);
 * tests/claude_wave4/advapi_test.c cross-checks them against the
 * catalogue file. */
#define ADV_ROWS(R)                                                           \
    R("RegOpenKeyA", 12, shim_RegOpenKeyA)                                    \
    R("RegOpenKeyExA", 20, shim_RegOpenKeyExA)                                \
    R("RegCreateKeyA", 12, shim_RegCreateKeyA)                                \
    R("RegCreateKeyExA", 36, shim_RegCreateKeyExA)                            \
    R("RegQueryValueExA", 24, shim_RegQueryValueExA)                          \
    R("RegSetValueExA", 24, shim_RegSetValueExA)                              \
    R("RegEnumValueA", 32, shim_RegEnumValueA)                                \
    R("RegDeleteKeyA", 8, shim_RegDeleteKeyA)                                 \
    R("RegDeleteValueA", 8, shim_RegDeleteValueA)                             \
    R("RegFlushKey", 4, shim_RegFlushKey)                                     \
    R("RegCloseKey", 4, shim_RegCloseKey)                                     \
    R("GetUserNameA", 8, shim_GetUserNameA)                                   \
    R("FreeSid", 4, shim_FreeSid)                                             \
    R("OpenSCManagerA", 12, shim_OpenSCManagerA)                              \
    R("OpenServiceA", 12, shim_OpenServiceA)                                  \
    R("CloseServiceHandle", 4, shim_CloseServiceHandle)                       \
    R("StartServiceCtrlDispatcherA", 4, shim_StartServiceCtrlDispatcherA)     \
    R("RegisterServiceCtrlHandlerA", 8, shim_RegisterServiceCtrlHandlerA)     \
    R("SetServiceStatus", 8, shim_SetServiceStatus)

/* Tier-2 rows: catalogue values for the shared names; Win32-prototype
 * values for the names the catalogue lacks (they are not 1.14d imports):
 * RegOpenKeyExW 5 args, RegEnumKeyExA/W 8, RegEnumValueW 8,
 * RegQueryInfoKeyA/W 12, RegDeleteKeyW/RegDeleteValueW 2,
 * AllocateAndInitializeSid 10, CheckTokenMembership 3. The function
 * operand is explicit because the real-semantics bodies sit beside the
 * pinned tier-1 bodies of the same names. */
#define ADV_EXT_ROWS(R)                                                       \
    R("RegOpenKeyA", 12, shim_RegOpenKeyA_ext)                                \
    R("RegOpenKeyExA", 20, shim_RegOpenKeyExA_ext)                            \
    R("RegOpenKeyExW", 20, shim_RegOpenKeyExW)                                \
    R("RegCreateKeyA", 12, shim_RegCreateKeyA_ext)                            \
    R("RegCreateKeyExA", 36, shim_RegCreateKeyExA_ext)                        \
    R("RegQueryValueExA", 24, shim_RegQueryValueExA_ext)                      \
    R("RegSetValueExA", 24, shim_RegSetValueExA_ext)                          \
    R("RegEnumKeyExA", 32, shim_RegEnumKeyExA)                                \
    R("RegEnumKeyExW", 32, shim_RegEnumKeyExW)                                \
    R("RegEnumValueA", 32, shim_RegEnumValueA_ext)                            \
    R("RegEnumValueW", 32, shim_RegEnumValueW)                                \
    R("RegQueryInfoKeyA", 48, shim_RegQueryInfoKeyA)                          \
    R("RegQueryInfoKeyW", 48, shim_RegQueryInfoKeyW)                          \
    R("RegDeleteKeyA", 8, shim_RegDeleteKeyA_ext)                             \
    R("RegDeleteKeyW", 8, shim_RegDeleteKeyW)                                 \
    R("RegDeleteValueA", 8, shim_RegDeleteValueA_ext)                         \
    R("RegDeleteValueW", 8, shim_RegDeleteValueW)                             \
    R("RegFlushKey", 4, shim_RegFlushKey_ext)                                 \
    R("AllocateAndInitializeSid", 40, shim_AllocateAndInitializeSid)          \
    R("CheckTokenMembership", 12, shim_CheckTokenMembership)

#define ADV_PUB(n, bytes, fn) {n, bytes, D2R_CONV_STDCALL},
#define ADV_FN(n, bytes, fn)  fn,
static const d2r_advapi_entry g_pub[D2R_ADVAPI_SHIM_COUNT] = {ADV_ROWS(ADV_PUB)};
static const d2r_shim_fn g_fn[D2R_ADVAPI_SHIM_COUNT] = {ADV_ROWS(ADV_FN)};

static const d2r_advapi_entry g_ext_pub[D2R_ADVAPI_EXT_SHIM_COUNT] = {
    ADV_EXT_ROWS(ADV_PUB)};
static const d2r_shim_fn g_ext_fn[D2R_ADVAPI_EXT_SHIM_COUNT] = {
    ADV_EXT_ROWS(ADV_FN)};

int d2r_register_advapi(void) {
    for (size_t i = 0; i < D2R_ADVAPI_SHIM_COUNT; i++) {
        if (d2r_register_shim_ex(ADV_DLL, g_pub[i].name, g_fn[i],
                                 g_pub[i].stack_bytes / 4u, g_pub[i].conv,
                                 "advapi",
                                 "registry/service/user seams on the "
                                 "arena-backed registry shadow (tier 1 "
                                 "catalogue rows; LSTATUS results never "
                                 "touch LastError)",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    }
    return 0;
}

const d2r_advapi_entry *d2r_advapi_entries(size_t *count) {
    if (count) *count = D2R_ADVAPI_SHIM_COUNT;
    return g_pub;
}

int d2r_advapi_ext_register(void) {
    for (size_t i = 0; i < D2R_ADVAPI_EXT_SHIM_COUNT; i++) {
        if (d2r_register_shim_ex(ADV_DLL, g_ext_pub[i].name, g_ext_fn[i],
                                 g_ext_pub[i].stack_bytes / 4u,
                                 g_ext_pub[i].conv, "advapi",
                                 "real registry surface (enumeration, info "
                                 "key, deletes, flush notifications, W "
                                 "parity, SID pair); registered after tier 1 "
                                 "and replaces its rows last-wins",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    }
    return 0;
}

const d2r_advapi_entry *d2r_advapi_ext_entries(size_t *count) {
    if (count) *count = D2R_ADVAPI_EXT_SHIM_COUNT;
    return g_ext_pub;
}

void d2r_advapi_reset(void) {
    for (uint32_t i = 0; i < KEY_SLOTS; i++) atomic_store(&g_open_count[i], 0u);
    MIR_LOCK();
    for (uint32_t i = 0; i < ADV_MIR_KEYS; i++)
        memset(&g_mir_keys[i], 0, sizeof g_mir_keys[i]);
    for (uint32_t i = 0; i < ADV_MIR_VALS; i++) mir_val_remove(&g_mir_vals[i]);
    for (uint32_t i = 0; i < ADV_MIR_TOMB; i++)
        memset(&g_mir_tomb[i], 0, sizeof g_mir_tomb[i]);
    g_mir_gen = 1;
    MIR_UNLOCK();
    g_adv_save = NULL;
    g_adv_load = NULL;
    g_adv_user = NULL;
}
