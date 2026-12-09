/* d2r/dynamic_module.c — translated VirtualAlloc-relocated `.mod` modules.
 * See include/d2r/dynamic_module.h for contract and lifecycle. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "d2r/dynamic_module.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/address_space.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_diag_adapters.h"
#include "d2r/kernel32_memory_adapters.h"
#include "d2r/sha256.h"
#include "d2r/winshim.h"

/* ---- limits ---------------------------------------------------------------- */

#define NAME_CAP        64u
#define MAX_LIVE        16u
#define MAX_ARENAS      4u
#define MAX_MOD_BYTES   (4u * 1024u * 1024u)
#define MAX_SECTIONS    32u
#define MOD_HDR_BYTES   40u
#define WIN32_MEM_REL   0x8000u

typedef struct binding {
    d2r_dynamic_module_def def;
    uint8_t digest[32];
    char name[NAME_CAP];
} binding;

typedef struct live_slot {
    int            active;
    d2r_memory    *mem;
    uint32_t       live_base;
    uint32_t       mapped_size;
    const binding *b;
} live_slot;

typedef struct arena_owner {
    d2r_mem_owner owner;
    d2r_memory   *mem;
} arena_owner;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static binding  g_bind[D2R_DM_MAX_MODULES];
static uint32_t g_nbind;
static live_slot g_live[MAX_LIVE];
static arena_owner *g_arenas[MAX_ARENAS];
static d2r_dynamic_module_stats g_stats;
static char g_notice[640];
static int  g_have_notice;

/* ---- helpers --------------------------------------------------------------- */

static int fail(char *error, size_t size, const char *msg) {
    if (error && size) snprintf(error, size, "%s", msg);
    return -1;
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void report(const char *fmt, ...) {
    char line[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&g_mu);
    snprintf(g_notice, sizeof g_notice, "%s", line);
    g_have_notice = 1;
    pthread_mutex_unlock(&g_mu);
    fprintf(stderr, "d2r-dynamic-module: %s\n", line);
}

static int hex_val(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static int parse_digest(const char *hex, uint8_t out[32]) {
    if (!hex || strlen(hex) != 64) return -1;
    for (uint32_t i = 0; i < 32; i++) {
        int hi = hex_val(hex[2u * i]);
        int lo = hex_val(hex[2u * i + 1u]);
        if (hi < 0 || lo < 0) return -1;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return 0;
}

static void format_digest(const uint8_t digest[32], char out[65]) {
    static const char hex[] = "0123456789abcdef";
    for (uint32_t i = 0; i < 32; i++) {
        out[2u * i] = hex[(digest[i] >> 4) & 0xFu];
        out[2u * i + 1u] = hex[digest[i] & 0xFu];
    }
    out[64] = '\0';
}

static uint32_t loaded_locked(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < MAX_LIVE; i++)
        if (g_live[i].active) n++;
    return n;
}

static void arena_release(d2r_mem_owner *owner) {
    arena_owner *a = (arena_owner *)owner;
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < MAX_ARENAS; i++)
        if (g_arenas[i] == a) g_arenas[i] = NULL;
    for (uint32_t i = 0; i < MAX_LIVE; i++) {
        if (g_live[i].active && g_live[i].mem == a->mem) {
            memset(&g_live[i], 0, sizeof g_live[i]);
        }
    }
    pthread_mutex_unlock(&g_mu);
    free(a);
}

static int arena_attach_locked(d2r_memory *mem) {
    uint32_t slot = MAX_ARENAS;
    for (uint32_t i = 0; i < MAX_ARENAS; i++) {
        if (g_arenas[i] && g_arenas[i]->mem == mem) return 0;
        if (!g_arenas[i] && slot == MAX_ARENAS) slot = i;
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

static int copy_guest_bytes(d2r_memory *mem, uint32_t addr, uint8_t *out,
                            uint32_t len) {
    uint32_t done = 0;
    while (done < len) {
        uint32_t chunk = 0x1000u - ((addr + done) & 0xFFFu);
        if (chunk > len - done) chunk = len - done;
        const uint8_t *p = d2r_mem_host_ptr(mem, addr + done, chunk);
        if (!p) return -1;
        memcpy(out + done, p, chunk);
        done += chunk;
    }
    return 0;
}

static const d2r_target *find_target_in(const d2r_target *t, uint32_t n,
                                        uint32_t addr) {
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (t[mid].addr < addr)
            lo = mid + 1u;
        else if (t[mid].addr > addr)
            hi = mid;
        else
            return &t[mid];
    }
    return NULL;
}

/* ---- runtime hooks --------------------------------------------------------- */

static void dyn_on_icache_flush(d2r_cpu *c, uint32_t base_addr, uint32_t size) {
    (void)size;
    if (!c || !c->mem) return;
    uint32_t live_base = 0, alloc_size = 0;
    if (d2r_vm_allocation_bounds(c->mem, base_addr, &live_base, &alloc_size) != 0)
        return;

    pthread_mutex_lock(&g_mu);
    if (g_nbind == 0) {
        pthread_mutex_unlock(&g_mu);
        return;
    }
    for (uint32_t i = 0; i < MAX_LIVE; i++) {
        if (g_live[i].active && g_live[i].mem == c->mem &&
            g_live[i].live_base == live_base) {
            pthread_mutex_unlock(&g_mu);
            return;
        }
    }
    pthread_mutex_unlock(&g_mu);

    uint8_t hdr[MOD_HDR_BYTES];
    if (alloc_size < MOD_HDR_BYTES ||
        copy_guest_bytes(c->mem, live_base, hdr, MOD_HDR_BYTES) != 0)
        return;

    uint32_t mapped_size  = rd32(hdr + 0u);
    uint32_t reloc_rva    = rd32(hdr + 8u);
    uint32_t reloc_count  = rd32(hdr + 12u);
    uint32_t import_rva   = rd32(hdr + 28u);
    uint32_t import_count = rd32(hdr + 32u);
    uint32_t sec_count    = rd32(hdr + 36u);

    if (mapped_size < MOD_HDR_BYTES || mapped_size > alloc_size ||
        mapped_size > MAX_MOD_BYTES)
        return;
    if (sec_count == 0 || sec_count > MAX_SECTIONS ||
        MOD_HDR_BYTES + sec_count * 12u > mapped_size)
        return;
    if (reloc_count > 0 && reloc_rva >= mapped_size) return;
    if (import_count > 0 &&
        (import_rva >= mapped_size || import_count > (mapped_size - import_rva) / 8u))
        return;

    uint8_t *canon = malloc(mapped_size);
    if (!canon) return;
    if (copy_guest_bytes(c->mem, live_base, canon, mapped_size) != 0) {
        free(canon);
        return;
    }

    /* Inverse of Game.exe's reloc loop (0x004e0730). */
    uint32_t rva = 0, pos = reloc_rva;
    for (uint32_t i = 0; i < reloc_count; i++) {
        if (pos >= mapped_size) {
            free(canon);
            return;
        }
        uint8_t b = canon[pos];
        if (b & 0x80u) {
            if (pos + 4u > mapped_size) {
                free(canon);
                return;
            }
            rva = ((uint32_t)(b & 0x7Fu) << 24) |
                  ((uint32_t)canon[pos + 1u] << 16) |
                  ((uint32_t)canon[pos + 2u] << 8) |
                  (uint32_t)canon[pos + 3u];
            pos += 4u;
        } else {
            if (pos + 2u > mapped_size) {
                free(canon);
                return;
            }
            rva += ((uint32_t)b << 8) | (uint32_t)canon[pos + 1u];
            pos += 2u;
        }
        if (rva > mapped_size - 4u) {
            free(canon);
            return;
        }
        wr32(canon + rva, rd32(canon + rva) - live_base);
    }

    /* Canonicalize IAT slots to zero so digest ignores runtime thunk VAs. */
    char dll_list[160] = "";
    for (uint32_t ii = 0; ii < import_count; ii++) {
        uint32_t desc_off = import_rva + ii * 8u;
        uint32_t dll_rva = rd32(canon + desc_off);
        uint32_t iat_rva = rd32(canon + desc_off + 4u);
        if (dll_rva < mapped_size) {
            size_t maxlen = mapped_size - dll_rva;
            size_t dlen = 0;
            while (dlen < maxlen && dlen < 48u && canon[dll_rva + dlen] != '\0')
                dlen++;
            if (dlen > 0 && dlen < maxlen) {
                size_t cur = strlen(dll_list);
                if (cur + dlen + 3u < sizeof dll_list) {
                    if (cur) strcat(dll_list, ",");
                    strncat(dll_list, (const char *)(canon + dll_rva), dlen);
                }
            }
        }
        uint32_t p = iat_rva;
        while (p <= mapped_size - 4u) {
            uint32_t val = rd32(canon + p);
            if (val == 0) break;
            wr32(canon + p, 0);
            p += 4u;
        }
    }

    uint8_t digest[32];
    d2r_sha256(canon, mapped_size, digest);
    free(canon);

    char hex[65];
    format_digest(digest, hex);

    pthread_mutex_lock(&g_mu);
    const binding *matched = NULL;
    for (uint32_t i = 0; i < g_nbind; i++) {
        if (g_bind[i].def.mapped_size == mapped_size &&
            memcmp(g_bind[i].digest, digest, 32) == 0) {
            matched = &g_bind[i];
            break;
        }
    }
    if (!matched) {
        g_stats.refused++;
        pthread_mutex_unlock(&g_mu);
        if (dll_list[0]) {
            report("untranslated module flushed at 0x%08x (size=0x%x, relocs=%u, "
                   "imports=%u [%s], sha256=%s)",
                   live_base, mapped_size, reloc_count, import_count, dll_list,
                   hex);
        } else {
            report("untranslated module flushed at 0x%08x (size=0x%x, relocs=%u, "
                   "imports=%u, sha256=%s)",
                   live_base, mapped_size, reloc_count, import_count, hex);
        }
        return;
    }

    /* Check again under lock in case two threads flushed concurrently. */
    for (uint32_t i = 0; i < MAX_LIVE; i++) {
        if (g_live[i].active && g_live[i].mem == c->mem &&
            g_live[i].live_base == live_base) {
            pthread_mutex_unlock(&g_mu);
            return;
        }
    }
    live_slot *slot = NULL;
    for (uint32_t i = 0; i < MAX_LIVE; i++) {
        if (!g_live[i].active) {
            slot = &g_live[i];
            break;
        }
    }
    if (!slot) {
        g_stats.refused++;
        pthread_mutex_unlock(&g_mu);
        report("no free live dynamic-module slot for %s at 0x%08x",
               matched->name, live_base);
        return;
    }
    (void)arena_attach_locked(c->mem);
    slot->active = 1;
    slot->mem = c->mem;
    slot->live_base = live_base;
    slot->mapped_size = mapped_size;
    slot->b = matched;
    g_stats.registered++;
    const char *mname = matched->name;
    pthread_mutex_unlock(&g_mu);

    report("registered %s at 0x%08x (size=0x%x, sha256=%.16s...)",
           mname, live_base, mapped_size, hex);
}

static void dyn_on_vfree_release(d2r_memory *mem, uint32_t addr) {
    if (!mem) return;
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < MAX_LIVE; i++) {
        if (g_live[i].active && g_live[i].mem == mem &&
            g_live[i].live_base == addr) {
            memset(&g_live[i], 0, sizeof g_live[i]);
            g_stats.unregistered++;
        }
    }
    pthread_mutex_unlock(&g_mu);
}

static int dyn_dispatch(d2r_cpu *c, uint32_t target, uint32_t pc) {
    (void)pc;
    if (!c || !c->mem) return 0;

    uint32_t live_base = 0;
    uint32_t canonical_base = 0;
    const d2r_target *targets = NULL;
    uint32_t target_count = 0;

    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < MAX_LIVE; i++) {
        live_slot *s = &g_live[i];
        if (!s->active || s->mem != c->mem) continue;
        if (target >= s->live_base && (target - s->live_base) < s->mapped_size) {
            live_base = s->live_base;
            canonical_base = s->b->def.canonical_base;
            targets = s->b->def.targets;
            target_count = s->b->def.target_count;
            break;
        }
    }
    pthread_mutex_unlock(&g_mu);

    if (!targets) return 0;
    uint32_t canonical_va = canonical_base + (target - live_base);
    const d2r_target *found = find_target_in(targets, target_count, canonical_va);
    if (!found) return 0;

    if (!d2r_guest_admit(c, found->fn)) return 1;
    uint32_t prev_base = d2r_mod_base(c);
    d2r_mod_base_set(c, live_base);
    found->fn(c);
    d2r_mod_base_set(c, prev_base);
    return 1;
}

static void publish_hooks(uint32_t nbind) {
    if (nbind) {
        d2r_dispatch_set_dynamic_hook(dyn_dispatch);
        d2r_kernel32_diag_set_icache_hook(dyn_on_icache_flush);
        d2r_kernel32_memory_set_release_hook(dyn_on_vfree_release);
    } else {
        d2r_dispatch_set_dynamic_hook(NULL);
        d2r_kernel32_diag_set_icache_hook(NULL);
        d2r_kernel32_memory_set_release_hook(NULL);
    }
}

/* ---- public API ------------------------------------------------------------ */

int d2r_dynamic_module_bind(const d2r_dynamic_module_def *defs, uint32_t count,
                            char *error, size_t error_size) {
    if (error && error_size) error[0] = '\0';
    if (count > D2R_DM_MAX_MODULES)
        return fail(error, error_size, "too many dynamic modules");
    if (count && !defs)
        return fail(error, error_size, "missing dynamic module definitions");

    binding next[D2R_DM_MAX_MODULES];
    memset(next, 0, sizeof next);
    for (uint32_t i = 0; i < count; i++) {
        const d2r_dynamic_module_def *m = &defs[i];
        if (!m->name || !m->name[0] || strlen(m->name) >= NAME_CAP)
            return fail(error, error_size, "dynamic module name invalid");
        if (parse_digest(m->sha256_hex, next[i].digest) != 0)
            return fail(error, error_size, "dynamic module digest is not 64 hex chars");
        if (m->mapped_size < MOD_HDR_BYTES || m->mapped_size > MAX_MOD_BYTES)
            return fail(error, error_size, "dynamic module mapped_size invalid");
        if (!m->targets || m->target_count == 0)
            return fail(error, error_size, "dynamic module target table is empty");
        for (uint32_t k = 0; k < m->target_count; k++) {
            const d2r_target *t = &m->targets[k];
            if (!t->fn || t->addr < m->canonical_base ||
                (t->addr - m->canonical_base) >= m->mapped_size ||
                (k > 0 && m->targets[k - 1u].addr >= t->addr))
                return fail(error, error_size, "dynamic module target table invalid");
        }
        for (uint32_t j = 0; j < i; j++) {
            if (strcmp(next[j].name, m->name) == 0)
                return fail(error, error_size, "duplicate dynamic module name");
            if (memcmp(next[j].digest, next[i].digest, 32) == 0)
                return fail(error, error_size, "duplicate dynamic module digest");
        }
        next[i].def = *m;
        snprintf(next[i].name, NAME_CAP, "%s", m->name);
    }

    pthread_mutex_lock(&g_mu);
    if (loaded_locked()) {
        pthread_mutex_unlock(&g_mu);
        return fail(error, error_size,
                    "a dynamic translated module is still loaded; unbind first");
    }
    memcpy(g_bind, next, sizeof g_bind);
    g_nbind = count;
    pthread_mutex_unlock(&g_mu);

    publish_hooks(count);
    return 0;
}

void d2r_dynamic_module_unbind(void) {
    publish_hooks(0);
    pthread_mutex_lock(&g_mu);
    g_nbind = 0;
    memset(g_bind, 0, sizeof g_bind);
    memset(g_live, 0, sizeof g_live);
    pthread_mutex_unlock(&g_mu);
}

uint32_t d2r_dynamic_module_bound(void) {
    pthread_mutex_lock(&g_mu);
    uint32_t n = g_nbind;
    pthread_mutex_unlock(&g_mu);
    return n;
}

uint32_t d2r_dynamic_module_loaded(void) {
    pthread_mutex_lock(&g_mu);
    uint32_t n = loaded_locked();
    pthread_mutex_unlock(&g_mu);
    return n;
}

d2r_dynamic_module_stats d2r_dynamic_module_get_stats(void) {
    pthread_mutex_lock(&g_mu);
    d2r_dynamic_module_stats s = g_stats;
    s.bound = g_nbind;
    s.loaded = loaded_locked();
    pthread_mutex_unlock(&g_mu);
    return s;
}

int d2r_dynamic_module_last_notice(char *buf, size_t cap) {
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
