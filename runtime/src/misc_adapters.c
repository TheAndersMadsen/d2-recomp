/* d2r/misc_adapters.c — IMM32, SHELL32, VERSION, ole32 and KERNEL32
 * module-handle adapters. See include/d2r/misc_adapters.h and
 * docs/reversing/adapters/MISC.md. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/misc_adapters.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "d2r/kernel32_rsrc_adapters.h"
#include "d2r/translated_module.h"
#include "d2r/user32shim.h"
#include "d2r/winshim.h"

/* ---- state ---------------------------------------------------------------- */

#define NAME_CAP 64u
#define PATH_CAP 260u /* MAX_PATH */

typedef struct module {
    char     name[NAME_CAP]; /* lowercase "kernel32.dll"            */
    uint32_t dyn_refs;       /* LoadLibrary refs not yet freed      */
} module;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static module          g_mod[D2R_MISC_MAX_MODULES];
static uint32_t        g_nmod;
static const d2r_pe_image *g_img[D2R_MISC_MAX_IMAGES];
static uint32_t        g_nimg;
static char            g_user_root[208] = "C:\\Users\\Player";
static d2r_misc_stats  g_stats;

/* ---- the translated-module seam (d2r/translated_module.h) -----------------
 * The one hook table the module-handle adapters below consult for a name
 * that is neither a present module nor the process image, or a handle that
 * is none of their kinds. The translated-module lane installs it when the
 * host binds a build and removes it when the host unbinds; NULL — that lane
 * not linked, or nothing bound — is exactly the behaviour before the lane
 * existed. It is host configuration like a shim registration (set while the
 * guest is quiescent, read by every guest thread), so d2r_misc_reset keeps
 * it. Nothing here loads a host library or maps a file itself. */
static _Atomic(const d2r_translated_module_hooks *) g_module_hooks;

int d2r_misc_set_module_hooks(const d2r_translated_module_hooks *hooks) {
    if (hooks && (!hooks->load_library || !hooks->module_handle ||
                  !hooks->module_file_name || !hooks->proc_address ||
                  !hooks->free_library))
        return -1;
    atomic_store(&g_module_hooks, hooks);
    return 0;
}

static const d2r_translated_module_hooks *module_hooks(void) {
    return atomic_load(&g_module_hooks);
}

/* Raw datafile mappings are separate from the executable module table.
 * The arena callback removes stale handles even when a shell destroys memory
 * without calling misc_reset first. Mapping changes require quiescent guest
 * execution, as do the PE loader and dispatcher setup APIs. */
typedef struct datafile {
    d2r_mem_owner owner;
    d2r_memory *mem;
    d2r_pe_image *image;
    uint32_t handle;
    struct datafile *next;
} datafile;
static datafile *g_datafiles;

static void datafile_release(d2r_mem_owner *owner) {
    datafile *d = (datafile *)owner;
    datafile **link = &g_datafiles;
    while (*link && *link != d) link = &(*link)->next;
    if (*link) *link = d->next;
    free(d);
}

static int datafile_destroy(datafile *d) {
    /* A flag-2 mapping is bound in the KERNEL32 resource-walker module
     * registry by load_datafile (its registry points at the mapping's
     * arena span); unbind BEFORE the bytes unmap. */
    d2r_rsrc_set_module(d->handle, NULL, 0);
    if (d2r_pe_destroy(d->image)) return -1;
    d2r_mem_detach_owner(d->mem, &d->owner);
    datafile_release(&d->owner);
    return 0;
}

/* ---- guest memory helpers (range validation + guarded accesses) ---------- */

static int guest_ok(d2r_memory *mem, uint32_t addr, uint32_t len) {
    if (!mem || !addr) return 0;
    if (len && addr + len - 1u < addr) return 0; /* wraps the address space */
    return d2r_mem_is_mapped(mem, addr, len ? len : 1u);
}

/* Copy the NUL-terminated guest string at `addr` into `out` (capacity
 * `cap`). Returns the length, or -1 for NULL/unmapped/unterminated/too
 * long. */
static int guest_cstr(d2r_memory *mem, uint32_t addr, char *out, size_t cap) {
    if (!addr) return -1;
    for (size_t i = 0; i < cap; i++) {
        if ((uint64_t)addr + i > UINT32_MAX) return -1;
        uint32_t at = addr + (uint32_t)i;
        if (!d2r_mem_host_ptr(mem, at, 1)) return -1;
        out[i] = (char)d2r_load8(mem, at, 0);
        if (!out[i]) return (int)i;
    }
    return -1;
}

static void guest_put_cstr(d2r_memory *mem, uint32_t addr, const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++)
        d2r_store8(mem, addr + (uint32_t)i, (uint8_t)s[i], 0);
}

/* ---- module table ----------------------------------------------------------- */

/* Windows module-name rule: directory part is ignored, ".dll" is appended
 * when the name has no extension, a trailing '.' means "no extension".
 * Output is lowercase. Returns 0 on success, -1 for empty/over-long. */
static int normalize_module(const char *raw, char *out, size_t cap) {
    const char *base = raw;
    for (const char *p = raw; *p; p++)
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

static int find_module_locked(const char *norm) {
    for (uint32_t i = 0; i < g_nmod; i++)
        if (strcmp(g_mod[i].name, norm) == 0) return (int)i;
    return -1;
}

static int add_module_locked(const char *name) {
    char norm[NAME_CAP];
    if (normalize_module(name, norm, sizeof norm) != 0) return -1;
    int idx = find_module_locked(norm);
    if (idx >= 0) return idx;
    if (g_nmod == D2R_MISC_MAX_MODULES) return -1;
    memset(&g_mod[g_nmod], 0, sizeof g_mod[g_nmod]);
    snprintf(g_mod[g_nmod].name, sizeof g_mod[g_nmod].name, "%s", norm);
    return (int)g_nmod++;
}

static uint32_t module_handle(int idx) {
    return D2R_MISC_MODULE_BASE + (uint32_t)idx * D2R_MISC_MODULE_STRIDE;
}

/* handle -> module index, or -1 (also for the main image / NULL / garbage) */
static int module_of_handle_locked(uint32_t h) {
    if (h < D2R_MISC_MODULE_BASE) return -1;
    uint32_t off = h - D2R_MISC_MODULE_BASE;
    if (off % D2R_MISC_MODULE_STRIDE) return -1;
    uint32_t idx = off / D2R_MISC_MODULE_STRIDE;
    return idx < g_nmod ? (int)idx : -1;
}

/* seed: every Windows process has KERNEL32 (the CRT aborts on a NULL
 * handle) and NTDLL (the game looks it up by name) loaded */
static void ensure_baseline_locked(void) {
    if (g_nmod == 0) {
        add_module_locked("kernel32.dll");
        add_module_locked("ntdll.dll");
    }
}

void d2r_misc_reset(void) {
    pthread_mutex_lock(&g_mu);
    for (datafile *d = g_datafiles, *next; d; d = next) {
        next = d->next;
        (void)datafile_destroy(d); /* failed unmap stays arena-owned */
    }
    memset(g_mod, 0, sizeof g_mod);
    g_nmod = 0;
    memset(g_img, 0, sizeof g_img);
    g_nimg = 0;
    snprintf(g_user_root, sizeof g_user_root, "C:\\Users\\Player");
    memset(&g_stats, 0, sizeof g_stats);
    pthread_mutex_unlock(&g_mu);
}

int d2r_misc_add_image(const d2r_pe_image *img) {
    if (!img) return -1;
    int rc = 0;
    pthread_mutex_lock(&g_mu);
    ensure_baseline_locked();
    if (g_nimg == D2R_MISC_MAX_IMAGES) {
        rc = -1;
    } else {
        g_img[g_nimg++] = img;
        uint32_t n = d2r_pe_thunk_count(img);
        for (uint32_t i = 0; i < n; i++) {
            const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
            if (t && add_module_locked(t->dll) < 0) rc = -1;
        }
    }
    pthread_mutex_unlock(&g_mu);
    return rc;
}

int d2r_misc_set_user_root(const char *guest_path) {
    if (!guest_path || !guest_path[0] || strlen(guest_path) > 200u) return -1;
    pthread_mutex_lock(&g_mu);
    snprintf(g_user_root, sizeof g_user_root, "%s", guest_path);
    pthread_mutex_unlock(&g_mu);
    return 0;
}

d2r_misc_stats d2r_misc_get_stats(void) {
    pthread_mutex_lock(&g_mu);
    d2r_misc_stats s = g_stats;
    pthread_mutex_unlock(&g_mu);
    return s;
}

/* ---- KERNEL32: module handles ------------------------------------------------ */

static uint32_t module_fail(uint32_t err) {
    pthread_mutex_lock(&g_mu);
    g_stats.module_failed++;
    pthread_mutex_unlock(&g_mu);
    d2r_SetLastError(err);
    return 0;
}

/* GetModuleHandleA(lpModuleName) — 4 bytes */
static uint32_t k32_GetModuleHandleA(d2r_cpu *c, const uint32_t *a) {
    if (a[0] == 0) return d2r_GetModuleHandleA(c->mem, NULL);
    char raw[PATH_CAP], norm[NAME_CAP];
    if (guest_cstr(c->mem, a[0], raw, sizeof raw) < 0)
        return module_fail(D2R_ERROR_INVALID_PARAMETER);
    if (normalize_module(raw, norm, sizeof norm) == 0) {
        pthread_mutex_lock(&g_mu);
        ensure_baseline_locked();
        int idx = find_module_locked(norm);
        pthread_mutex_unlock(&g_mu);
        if (idx >= 0) return module_handle(idx);
    }
    /* the process image ("Game.exe" / its full path) is winshim's */
    uint32_t h = d2r_GetModuleHandleA(c->mem, raw);
    if (h) return h;
    /* a translated second image the guest loaded (d2r/translated_module.h) */
    const d2r_translated_module_hooks *tm = module_hooks();
    if (tm && (h = tm->module_handle(raw)) != 0) return h;
    return module_fail(D2R_ERROR_MOD_NOT_FOUND);
}

/* Full path of the process image, as winshim holds it. winshim only writes
 * into a guest buffer (and truncates), so it is read through a private
 * scratch arena; the truncation contract below is then applied here. */
static size_t image_path(char *out, size_t cap) {
    static d2r_memory *scratch;
    pthread_mutex_lock(&g_mu);
    if (!scratch) scratch = d2r_mem_create(0x1000u);
    out[0] = 0;
    if (!scratch) {
        pthread_mutex_unlock(&g_mu);
        return 0;
    }
    const uint32_t at = 0x100u, room = 0x800u;
    uint32_t n = d2r_GetModuleFileNameA(scratch, 0, at, room);
    if (n == 0 || n >= room || n >= cap) {
        pthread_mutex_unlock(&g_mu);
        return 0;
    }
    size_t i = 0;
    for (; i < n && i + 1 < cap; i++)
        out[i] = (char)d2r_load8(scratch, at + (uint32_t)i, 0);
    out[i] = 0;
    pthread_mutex_unlock(&g_mu);
    return i;
}

/* GetModuleFileNameA(hModule, lpFilename, nSize) — 12 bytes. Windows
 * contract: a path that does not fit is truncated to nSize-1 characters plus
 * a NUL, the return value is nSize and the last error is
 * ERROR_INSUFFICIENT_BUFFER; otherwise the length without the NUL.
 * (winshim's raw body now follows the same contract; this adapter applies
 * it itself to the path image_path reads back.) */
static uint32_t k32_GetModuleFileNameA(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = a[0], buf = a[1], size = a[2];
    /* winshim's configured image path can exceed MAX_PATH. Keep all of it
     * before applying the caller's nSize truncation contract. */
    char path[0x800] = "";
    size_t len = 0;
    if (h == 0 || h == D2R_MODULE_HANDLE) {
        len = image_path(path, sizeof path);
        if (len == 0) {
            d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
            return 0;
        }
    } else {
        pthread_mutex_lock(&g_mu);
        ensure_baseline_locked();
        int idx = module_of_handle_locked(h);
        if (idx >= 0)
            snprintf(path, sizeof path, "C:\\WINDOWS\\system32\\%s", g_mod[idx].name);
        pthread_mutex_unlock(&g_mu);
        if (idx < 0) {
            /* a translated second image the guest loaded by this handle
             * (d2r/translated_module.h): its path is the one it was named by */
            const d2r_translated_module_hooks *tm = module_hooks();
            int n = tm ? tm->module_file_name(h, path, sizeof path) : -1;
            if (n < 0) {
                d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
                return 0;
            }
            len = (size_t)n;
        } else {
            len = strlen(path);
        }
    }
    if (size == 0) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    int truncated = len > size - 1u;
    size_t copy = truncated ? size - 1u : len;
    if (!guest_ok(c->mem, buf, (uint32_t)copy + 1u)) {
        d2r_SetLastError(D2R_MISC_ERROR_NOACCESS);
        return 0;
    }
    path[copy] = 0;
    guest_put_cstr(c->mem, buf, path);
    if (truncated) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return size;
    }
    return (uint32_t)len;
}

/* LoadLibraryA / LoadLibraryExA share one body: only present modules load —
 * and, when the host carries a translated build and the named file's bytes
 * hash to it, that image (d2r/translated_module.h). Nothing else ever maps. */
static uint32_t load_library(d2r_cpu *c, uint32_t name_addr) {
    char raw[PATH_CAP], norm[NAME_CAP];
    if (guest_cstr(c->mem, name_addr, raw, sizeof raw) < 0)
        return module_fail(D2R_ERROR_INVALID_PARAMETER);
    if (raw[0] == 0) return module_fail(D2R_ERROR_INVALID_PARAMETER);
    if (normalize_module(raw, norm, sizeof norm) != 0)
        return module_fail(D2R_ERROR_MOD_NOT_FOUND);
    pthread_mutex_lock(&g_mu);
    ensure_baseline_locked();
    int idx = find_module_locked(norm);
    if (idx >= 0) g_mod[idx].dyn_refs++;
    pthread_mutex_unlock(&g_mu);
    if (idx >= 0) return module_handle(idx);
    uint32_t main_h = d2r_GetModuleHandleA(c->mem, raw);
    if (main_h) return main_h; /* the process image: already loaded */
    /* A translated second image, when the host carries one. The lane sets
     * the last error: ERROR_MOD_NOT_FOUND when the file is not a build this
     * image carries, so the guest sees the failure it always saw. */
    const d2r_translated_module_hooks *tm = module_hooks();
    if (tm) {
        uint32_t h = tm->load_library(c, raw);
        if (h) return h;
        pthread_mutex_lock(&g_mu);
        g_stats.module_failed++;
        pthread_mutex_unlock(&g_mu);
        return 0;
    }
    return module_fail(D2R_ERROR_MOD_NOT_FOUND);
}

static uint32_t k32_LoadLibraryA(d2r_cpu *c, const uint32_t *a) {
    return load_library(c, a[0]);
}

/* LOAD_LIBRARY_AS_DATAFILE: preserve raw file offsets and tag bit zero.
 * File access uses the same case-folding sandbox resolver as CreateFileA.
 * Deliberately bounded to 64 MiB and a private free arena range; no DLL code
 * executes and no imports/relocations/TLS callbacks are processed. */
static uint32_t load_datafile(d2r_cpu *c, uint32_t name_addr) {
    char raw[PATH_CAP];
    if (guest_cstr(c->mem, name_addr, raw, sizeof raw) <= 0)
        return module_fail(D2R_ERROR_INVALID_PARAMETER);
    /* Preserve the path; append the default extension only to its basename. */
    const char *name = raw;
    for (const char *p = raw; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':') name = p + 1;
    size_t n = strlen(raw);
    if (!strchr(name, '.')) {
        if (n + 4 >= sizeof raw) return module_fail(D2R_ERROR_INVALID_PARAMETER);
        memcpy(raw + n, ".dll", 5);
    } else if (n && raw[n - 1] == '.') raw[n - 1] = 0;
    uint32_t f = D2R_INVALID_HANDLE;
    /* Bare names search the executable directory before the working directory.
     * Both candidates remain inside the configured guest filesystem sandbox. */
    if (name == raw) {
        char path[0x800];
        if (image_path(path, sizeof path)) {
            char *base = path;
            for (char *p = path; *p; p++)
                if (*p == '/' || *p == '\\' || *p == ':') base = p + 1;
            size_t prefix = (size_t)(base - path);
            if (prefix && prefix + strlen(raw) < sizeof path) {
                strcpy(base, raw);
                f = d2r_CreateFileA(path, 0x80000000u, 3, 3, 0);
            }
        }
    }
    if (f == D2R_INVALID_HANDLE)
        f = d2r_CreateFileA(raw, 0x80000000u, 3, 3, 0);
    if (f == D2R_INVALID_HANDLE) return module_fail(D2R_ERROR_MOD_NOT_FOUND);
    uint32_t high = 0, len = d2r_GetFileSize(f, &high), got = 0;
    if (high || !len || len > 64u * 1024u * 1024u) {
        d2r_CloseHandle(f);
        return module_fail(193u); /* ERROR_BAD_EXE_FORMAT */
    }
    void *bytes = malloc(len);
    if (!bytes) { d2r_CloseHandle(f); return module_fail(8u); }
    int read_ok = d2r_ReadFile(f, bytes, len, &got);
    d2r_CloseHandle(f);
    if (!read_ok || got != len) { free(bytes); return module_fail(193u); }
    datafile *d = calloc(1, sizeof *d);
    if (!d) { free(bytes); return module_fail(8u); }
    pthread_mutex_lock(&g_mu);
    uint32_t base;
    for (base = 0x50000000u; base < 0x60000000u; base += 0x10000u)
        if ((uint64_t)base + len <= 0x60000000u &&
            d2r_mem_is_free(c->mem, base, len)) break;
    int rc = base < 0x60000000u
        ? d2r_pe_load_datafile(c->mem, bytes, len, base, &d->image) : -1;
    free(bytes);
    if (rc) {
        pthread_mutex_unlock(&g_mu);
        free(d);
        return module_fail(base < 0x60000000u ? 193u : 8u);
    }
    d->mem = c->mem;
    d->handle = base | 1u;
    d->owner.release = datafile_release;
    d2r_mem_attach_owner(c->mem, &d->owner);
    /* The mapping is the raw file verbatim at [base, base+len): bind it
     * for the KERNEL32 resource family (FindResource, LoadResource,
     * SizeofResource, LockResource) on this pseudo-handle; those
     * adapters walk these bytes (docs/fleet/RSRC_LOCALALLOC.md).
     * datafile_destroy unbinds.
     * An exhausted registry (8 bound datafiles) fails the load: the
     * datafile's one purpose is resource access. */
    if (d2r_rsrc_set_module(d->handle, d2r_mem_host_ptr(c->mem, base, len),
                            len) != 0) {
        datafile_destroy(d); /* rollback: unmap + detach owner + free */
        pthread_mutex_unlock(&g_mu);
        return module_fail(8u); /* ERROR_NOT_ENOUGH_MEMORY */
    }
    d->next = g_datafiles;
    g_datafiles = d;
    uint32_t h = d->handle;
    pthread_mutex_unlock(&g_mu);
    return h;
}

static uint32_t k32_LoadLibraryExA(d2r_cpu *c, const uint32_t *a) {
    if (a[1] != 0) return module_fail(D2R_ERROR_INVALID_PARAMETER);
    if (a[2] == 2u) return load_datafile(c, a[0]);
    /* Keep the existing ordinary/altered-search registered-module behavior.
     * Other flags must not silently pretend to implement a different map. */
    if (a[2] != 0 && a[2] != 8u)
        return module_fail(D2R_ERROR_INVALID_PARAMETER);
    return load_library(c, a[0]);
}

/* FreeLibrary(hLibModule) — 4 bytes */
static uint32_t k32_FreeLibrary(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = a[0];
    if (h == D2R_MODULE_HANDLE) return 1; /* the process image never unloads */
    /* A translated second image goes first: its handle is an image base, so
     * it could in principle land in the pseudo-module range (the lane says
     * -1 for a handle that is not one of its). */
    const d2r_translated_module_hooks *tm = module_hooks();
    if (tm) {
        int rc = tm->free_library(c, h);
        if (rc >= 0) return (uint32_t)rc;
    }
    pthread_mutex_lock(&g_mu);
    for (datafile *d = g_datafiles; d; d = d->next) {
        if (d->mem != c->mem || d->handle != h) continue;
        int rc = datafile_destroy(d);
        pthread_mutex_unlock(&g_mu);
        if (rc) d2r_SetLastError(8u);
        return rc == 0;
    }
    ensure_baseline_locked();
    int idx = module_of_handle_locked(h);
    if (idx >= 0 && g_mod[idx].dyn_refs) g_mod[idx].dyn_refs--;
    pthread_mutex_unlock(&g_mu);
    /* statically imported modules stay resident however often they are freed */
    if (idx >= 0) return 1;
    d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
    return 0;
}

/* Dynamic lookups the CRT/Fog make and the boot contract answers with NULL
 * so the game takes its documented fallback (BOOT.md §4): fiber-local
 * storage, EncodePointer family, spin-count critical sections. */
static int policy_denied(const char *module, const char *name) {
    static const char *const deny[] = {
        "FlsAlloc", "FlsFree", "FlsGetValue", "FlsSetValue", "EncodePointer",
        "DecodePointer", "InitializeCriticalSectionAndSpinCount"};
    if (strcmp(module, "kernel32.dll") != 0) return 0;
    for (size_t i = 0; i < sizeof deny / sizeof deny[0]; i++)
        if (strcmp(deny[i], name) == 0) return 1;
    return 0;
}

static uint32_t proc_result(uint32_t addr, uint32_t err) {
    pthread_mutex_lock(&g_mu);
    if (addr) g_stats.proc_resolved++;
    else g_stats.proc_failed++;
    pthread_mutex_unlock(&g_mu);
    if (!addr) d2r_SetLastError(err);
    return addr;
}

/* IAT thunk of DLL!name / DLL!#ordinal in any added image (mutex held). */
static uint32_t find_thunk_locked(const char *mod, const char *name,
                                  uint32_t ordinal, int by_ordinal) {
    for (uint32_t k = 0; k < g_nimg; k++) {
        uint32_t n = d2r_pe_thunk_count(g_img[k]);
        for (uint32_t i = 0; i < n; i++) {
            const d2r_pe_thunk *t = d2r_pe_thunk_at(g_img[k], i);
            if (!t || strcasecmp(t->dll, mod) != 0) continue;
            if (by_ordinal ? (t->by_ordinal && t->ordinal == ordinal)
                           : (!t->by_ordinal && strcmp(t->name, name) == 0))
                return t->thunk_addr;
        }
    }
    return 0;
}

/* GetProcAddress(hModule, lpProcName) — 8 bytes. lpProcName is a string
 * pointer or, when < 0x10000, an ordinal. Returns a guest-callable address
 * (IAT thunk or main-image export VA) or 0; never a host pointer. */
static uint32_t k32_GetProcAddress(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = a[0], np = a[1];
    char name[NAME_CAP] = "";
    uint32_t ordinal = 0;
    int by_ordinal = np < 0x10000u;
    if (by_ordinal) {
        ordinal = np;
        if (ordinal == 0) return proc_result(0, D2R_MISC_ERROR_PROC_NOT_FOUND);
    } else if (guest_cstr(c->mem, np, name, sizeof name) <= 0) {
        return proc_result(0, D2R_MISC_ERROR_PROC_NOT_FOUND);
    }

    uint32_t result = 0, err = D2R_MISC_ERROR_PROC_NOT_FOUND;
    /* A translated second image's handle is an image base, none of the
     * kinds below; the lane answers for its own and disowns the rest. */
    const d2r_translated_module_hooks *tm = module_hooks();
    if (tm) {
        int not_ours = 0;
        uint32_t r = tm->proc_address(h, name, ordinal, by_ordinal, &not_ours);
        if (!not_ours) return proc_result(r, D2R_MISC_ERROR_PROC_NOT_FOUND);
    }
    pthread_mutex_lock(&g_mu);
    ensure_baseline_locked();
    int idx = module_of_handle_locked(h);
    if (idx >= 0) {
        if (by_ordinal || !policy_denied(g_mod[idx].name, name))
            result = find_thunk_locked(g_mod[idx].name, name, ordinal,
                                       by_ordinal);
    } else {
        err = D2R_ERROR_MOD_NOT_FOUND; /* not a module handle */
        for (uint32_t k = 0; k < g_nimg; k++) {
            if (d2r_pe_base(g_img[k]) != h) continue;
            const d2r_pe_export *e = by_ordinal
                ? d2r_pe_export_by_ordinal(g_img[k], ordinal)
                : d2r_pe_export_by_name(g_img[k], name);
            if (e && !e->forwarder[0]) result = e->va;
            err = D2R_MISC_ERROR_PROC_NOT_FOUND;
            break;
        }
    }
    pthread_mutex_unlock(&g_mu);
    return proc_result(result, err);
}

/* ---- IMM32: "no IME" — behaviour comes from user32shim ------------------------ */

static uint32_t imm_GetContext(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_ImmGetContext(a[0]);
}
static uint32_t imm_ReleaseContext(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_ImmReleaseContext(a[0], a[1]);
}
static uint32_t imm_GetOpenStatus(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_ImmGetOpenStatus(a[0]);
}
static uint32_t imm_SetOpenStatus(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_ImmSetOpenStatus(a[0], (int)a[1]);
}
static uint32_t imm_GetConversionStatus(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_ImmGetConversionStatus(a[0], a[1], a[2]);
}
static uint32_t imm_SetConversionStatus(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_ImmSetConversionStatus(a[0], a[1], a[2]);
}
static uint32_t imm_GetCompositionStringA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_ImmGetCompositionStringA(a[0], a[1], a[2],
                                                  (int32_t)a[3]);
}
static uint32_t imm_IsIME(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_ImmIsIME(a[0]);
}
static uint32_t imm_SimulateHotKey(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_ImmSimulateHotKey(a[0], a[1]);
}
static uint32_t imm_GetCandidateListCountA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_ImmGetCandidateListCountA(a[0], a[1]);
}
static uint32_t imm_GetCandidateListA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_ImmGetCandidateListA(a[0], a[1], a[2], (int32_t)a[3]);
}

/* ---- SHELL32 ------------------------------------------------------------------ */

#define CSIDL_FLAG_MASK 0xFF00u

/* CSIDL -> folder below the configured user root. The synthesised paths
 * only exist in the guest namespace (winshim's sandbox maps them). */
static const char *csidl_suffix(uint32_t csidl, int *known) {
    *known = 1;
    switch (csidl & ~CSIDL_FLAG_MASK) {
    case 0x00: return "\\Desktop";                    /* CSIDL_DESKTOP          */
    case 0x05: return "\\My Documents";               /* CSIDL_PERSONAL         */
    case 0x10: return "\\Desktop";                    /* DESKTOPDIRECTORY       */
    case 0x1A: return "\\Application Data";           /* CSIDL_APPDATA          */
    case 0x1C: return "\\Local Settings\\Application Data"; /* LOCAL_APPDATA   */
    case 0x23: return "\\All Users\\Application Data";/* COMMON_APPDATA         */
    case 0x28: return "";                             /* CSIDL_PROFILE          */
    default:   *known = 0; return "";
    }
}

/* SHGetFolderPathA(hwnd, csidl, hToken, dwFlags, pszPath) — 20 bytes.
 * pszPath is a MAX_PATH (260) buffer. hToken must be NULL (current user)
 * and dwFlags must be 0 (SHGFP_TYPE_CURRENT) or 1 (DEFAULT); anything else
 * is E_INVALIDARG with an empty string, as is an unknown CSIDL. */
static uint32_t shell_SHGetFolderPathA(d2r_cpu *c, const uint32_t *a) {
    uint32_t csidl = a[1], token = a[2], type = a[3], out = a[4];
    if (!guest_ok(c->mem, out, PATH_CAP)) return D2R_MISC_E_INVALIDARG;
    int known;
    const char *suffix = csidl_suffix(csidl, &known);
    if (!known || token != 0 || type > 1u) {
        d2r_store8(c->mem, out, 0, 0);
        return D2R_MISC_E_INVALIDARG;
    }
    char path[PATH_CAP];
    pthread_mutex_lock(&g_mu);
    snprintf(path, sizeof path, "%s%s", g_user_root, suffix);
    pthread_mutex_unlock(&g_mu);
    guest_put_cstr(c->mem, out, path);
    return D2R_MISC_S_OK;
}

/* SHAppBarMessage(dwMessage, pData) — 8 bytes. There is no shell taskbar:
 * every message reports "no appbar" (0). The game sends ABM_GETAUTOHIDEBAR
 * (7), for which 0 means "no auto-hide bar on that edge"; ABM_GETSTATE
 * reads 0 (neither auto-hide nor always-on-top) and ABM_GETTASKBARPOS fails
 * without touching *pData. */
static uint32_t shell_SHAppBarMessage(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return 0;
}

/* ---- VERSION and ole32 ----------------------------------------------------------- */

/* VerQueryValueA(pBlock, lpSubBlock, lplpBuffer, puLen) — 16 bytes. No
 * version resources are exposed (the caller is the optional sound-driver
 * probe), so every query fails: mapped outputs receive guarded zero stores and
 * ERROR_RESOURCE_DATA_NOT_FOUND is set. */
static uint32_t ver_VerQueryValueA(d2r_cpu *c, const uint32_t *a) {
    uint32_t pp = a[2], plen = a[3];
    if (guest_ok(c->mem, pp, 4)) d2r_store32(c->mem, pp, 0, 0);
    if (guest_ok(c->mem, plen, 4)) d2r_store32(c->mem, plen, 0, 0);
    d2r_SetLastError(D2R_MISC_ERROR_RESOURCE_DATA_NOT_FOUND);
    return 0;
}

/* CoTaskMemFree(pv) — 4 bytes, void. The COM task allocator is not emulated
 * (nothing hands out CoTaskMemAlloc blocks), so a free is a deliberate
 * no-op for NULL and for any pointer. */
static uint32_t ole_CoTaskMemFree(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return 0;
}

/* ---- registration ------------------------------------------------------------------ */

static const d2r_misc_shim_info g_info[] = {
    {"KERNEL32.dll", "GetModuleHandleA", 1},
    {"KERNEL32.dll", "GetModuleFileNameA", 3},
    {"KERNEL32.dll", "LoadLibraryA", 1},
    {"KERNEL32.dll", "LoadLibraryExA", 3},
    {"KERNEL32.dll", "FreeLibrary", 1},
    {"KERNEL32.dll", "GetProcAddress", 2},
    {"IMM32.dll", "ImmGetContext", 1},
    {"IMM32.dll", "ImmReleaseContext", 2},
    {"IMM32.dll", "ImmGetOpenStatus", 1},
    {"IMM32.dll", "ImmSetOpenStatus", 2},
    {"IMM32.dll", "ImmGetConversionStatus", 3},
    {"IMM32.dll", "ImmSetConversionStatus", 3},
    {"IMM32.dll", "ImmGetCompositionStringA", 4},
    {"IMM32.dll", "ImmIsIME", 1},
    {"IMM32.dll", "ImmSimulateHotKey", 2},
    {"IMM32.dll", "ImmGetCandidateListCountA", 2},
    {"IMM32.dll", "ImmGetCandidateListA", 4},
    {"SHELL32.dll", "SHGetFolderPathA", 5},
    {"SHELL32.dll", "SHAppBarMessage", 2},
    {"VERSION.dll", "VerQueryValueA", 4},
    {"ole32.dll", "CoTaskMemFree", 1},
};
/* parallel to g_info[] */
static const d2r_shim_fn g_fn[] = {
    k32_GetModuleHandleA, k32_GetModuleFileNameA, k32_LoadLibraryA,
    k32_LoadLibraryExA, k32_FreeLibrary, k32_GetProcAddress,
    imm_GetContext, imm_ReleaseContext, imm_GetOpenStatus,
    imm_SetOpenStatus, imm_GetConversionStatus, imm_SetConversionStatus,
    imm_GetCompositionStringA, imm_IsIME, imm_SimulateHotKey,
    imm_GetCandidateListCountA, imm_GetCandidateListA,
    shell_SHGetFolderPathA, shell_SHAppBarMessage,
    ver_VerQueryValueA, ole_CoTaskMemFree,
};
#define N_ENTRIES (sizeof g_info / sizeof g_info[0])
_Static_assert(sizeof g_fn / sizeof g_fn[0] == N_ENTRIES,
               "adapter table and inventory must stay parallel");

int d2r_register_misc(void) {
    int rc = 0;
    for (size_t i = 0; i < N_ENTRIES; i++)
        if (d2r_register_shim_ex(g_info[i].dll, g_info[i].name, g_fn[i],
                                 g_info[i].nargs, D2R_CONV_STDCALL, "misc",
                                 "IMM32/SHELL32/VERSION/ole32 and the "
                                 "module-handle/GetProcAddress seams over "
                                 "the synthetic module table (no host DLLs "
                                 "are ever loaded)",
                                 D2R_SHIM_FULL) != 0)
            rc = -1;
    return rc;
}

const d2r_misc_shim_info *d2r_misc_inventory(size_t *count) {
    if (count) *count = N_ENTRIES;
    return g_info;
}
