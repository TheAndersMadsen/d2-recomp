/* d2r/address_space.c — production arena implementation of the flat memory
 * model. See include/d2r/address_space.h for the contract.
 *
 * 64-bit hosts (Linux/macOS/iOS-class): one 4 GiB PROT_NONE mmap reservation
 * with explicit commit via mprotect against a 4 KiB shadow page table; the
 * host page size may be larger (e.g. 16 KiB on Apple Silicon), in which case
 * a reference count per host page keeps partially-shared host pages
 * consistent. 32-bit hosts or failed reservations fall back to the original
 * calloc arena with bounds-only checks. Compile with -DD2R_SELFTEST to build
 * the in-file self-test main().
 */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "d2r/address_space.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define D2R_HAVE_MMAP 1
#include <sys/mman.h>
#include <unistd.h>
#endif

#if defined(D2R_HAVE_MMAP) && defined(UINTPTR_MAX) && \
    UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFull
#define D2R_ARENA_AVAILABLE 1
#endif

#define D2R_SPACE_BYTES   0x100000000ull   /* 4 GiB linear space          */
#define D2R_PAGE_SHIFT    12u              /* 4 KiB shadow granularity    */
#define D2R_PAGE_SIZE     4096u
#define D2R_PAGE_COUNT    (1u << 20)       /* 4 GiB / 4 KiB               */
#define D2R_FULL_SIZE     0xFFFFFFFFu      /* d2r_mem_size() for a reserve */

enum { D2R_BACKEND_FLAT = 0, D2R_BACKEND_ARENA = 1 };

struct d2r_memory {
    int          backend;
    int          failed;   /* host rollback failed: terminal until destroy */
    d2r_mem_owner *owners;
    uint8_t     *data;      /* flat buffer, or reservation base          */
    uint32_t     size;      /* flat: buffer size; arena: D2R_FULL_SIZE or
                             the legacy create(size) bound             */
    uint64_t     limit;     /* exact bound; a reservation includes byte UINT32_MAX */
    /* arena-only shadow state */
    uint8_t     *page_prot; /* D2R_PROT_* per 4 KiB page, 0 = guard      */
    uint16_t    *host_refs; /* mapped shadow pages per host page         */
    uint32_t     host_page; /* host page size (pow2, >= D2R_PAGE_SIZE)  */
    uint32_t     host_shift;
    uint32_t     host_pages;
    d2r_trap_fn  trap;
    void        *trap_user;
    uint64_t recovery_generation;
    int recovery_active, recovery_pending, recovery_rejected, recovery_busy;
    d2r_mem_recovery_fn recovery_participant;
    void *recovery_user;
};

static void default_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    fprintf(stderr, "d2r: TRAP %s addr=0x%08x pc=0x%08x width=%u %s\n",
            info->what, info->addr, info->pc, info->width,
            info->is_write ? "write" : "read");
    abort();
}

/* ------------------------------------------------------------------ */
/* Construction                                                        */
/* ------------------------------------------------------------------ */

static uint32_t norm_host_page(uint32_t ps) {
    if (ps < D2R_PAGE_SIZE) return D2R_PAGE_SIZE;
    uint32_t p = D2R_PAGE_SIZE;
    while (p < ps && p < 0x80000000u) p <<= 1; /* round up to a power of 2 */
    return p;
}

#ifdef D2R_ARENA_AVAILABLE
static d2r_memory *arena_new(void) {
    /* Allocate metadata before reserving: allocation failure must not leave
     * an unowned reservation when host munmap also fails. */
    d2r_memory *mem = calloc(1, sizeof *mem);
    if (!mem) return NULL;
    mem->backend    = D2R_BACKEND_ARENA;
    mem->size       = D2R_FULL_SIZE;
    mem->limit      = D2R_SPACE_BYTES;
    mem->page_prot  = calloc(D2R_PAGE_COUNT, 1);
    long hpsys      = sysconf(_SC_PAGESIZE);
    mem->host_page  = norm_host_page(hpsys > 0 ? (uint32_t)hpsys : D2R_PAGE_SIZE);
    mem->host_shift = 0;
    while ((1u << mem->host_shift) < mem->host_page) mem->host_shift++;
    mem->host_pages = (uint32_t)(D2R_SPACE_BYTES >> mem->host_shift);
    mem->host_refs  = calloc(mem->host_pages, sizeof *mem->host_refs);
    if (!mem->page_prot || !mem->host_refs) goto fail_struct;
    void *base = mmap(NULL, (size_t)D2R_SPACE_BYTES, PROT_NONE,
                      MAP_PRIVATE | MAP_ANONYMOUS
#ifdef MAP_NORESERVE
                      | MAP_NORESERVE
#endif
                      , -1, 0);
    if (base == MAP_FAILED) goto fail_struct;
    mem->data = base;
    mem->trap = default_trap;
    return mem;

fail_struct:
    free(mem->page_prot);
    free(mem->host_refs);
    free(mem);
    return NULL;
}
#endif

static d2r_memory *flat_new(uint32_t size) {
    d2r_memory *mem = calloc(1, sizeof *mem);
    if (!mem) return NULL;
    mem->backend = D2R_BACKEND_FLAT;
    mem->data    = calloc(1, size ? size : 1);
    if (!mem->data) {
        free(mem);
        return NULL;
    }
    mem->size = size;
    mem->limit = size;
    mem->trap = default_trap;
    return mem;
}

d2r_memory *d2r_mem_reserve(void) {
#ifdef D2R_ARENA_AVAILABLE
    return arena_new();
#else
    return NULL; /* no reservation possible on this host */
#endif
}

/* Internal: forces the calloc fallback backend (used by the self-test to
 * cover both code paths on any host). Declared in the header so tests and
 * tools can pin the fallback path; not part of the production surface. */
d2r_memory *d2r_mem_create_flat(uint32_t size) { return flat_new(size); }

d2r_memory *d2r_mem_create(uint32_t size) {
#ifdef D2R_ARENA_AVAILABLE
    d2r_memory *mem = arena_new();
    if (mem) {
        if (size && d2r_mem_map(mem, 0, size, D2R_PROT_READ | D2R_PROT_WRITE)) {
            d2r_mem_destroy(mem);
            return NULL;
        }
        mem->size = size; /* legacy contract: size bounds all accesses */
        mem->limit = size;
        return mem;
    }
    /* fall through to the flat backend */
#endif
    return flat_new(size);
}

int d2r_mem_destroy(d2r_memory *mem) {
    if (!mem) return 0;
    if (mem->recovery_active) return -1;
#ifdef D2R_ARENA_AVAILABLE
    if (mem->backend == D2R_BACKEND_ARENA) {
        if (munmap(mem->data, (size_t)D2R_SPACE_BYTES)) return -1;
        free(mem->page_prot);
        free(mem->host_refs);
    } else
#endif
        free(mem->data);
    while (mem->owners) {
        d2r_mem_owner *owner = mem->owners;
        mem->owners = owner->next;
        owner->release(owner);
    }
    free(mem);
    return 0;
}

void d2r_mem_attach_owner(d2r_memory *mem, d2r_mem_owner *owner) {
    owner->next = mem->owners;
    mem->owners = owner;
}

void d2r_mem_detach_owner(d2r_memory *mem, d2r_mem_owner *owner) {
    d2r_mem_owner **link = &mem->owners;
    while (*link && *link != owner) link = &(*link)->next;
    if (*link) *link = owner->next;
}

int d2r_mem_failed(const d2r_memory *mem) { return mem && mem->failed; }

int d2r_mem_is_arena(const d2r_memory *mem) {
    return mem && mem->backend == D2R_BACKEND_ARENA;
}

int d2r_mem_try_set_trap(d2r_memory *mem, d2r_trap_fn trap, void *user) {
    if (!mem) return -1;
    if (mem->recovery_active) {
        mem->recovery_rejected = 1;
        return -1;
    }
    mem->trap = trap ? trap : default_trap;
    mem->trap_user = user;
    return 0;
}

void d2r_mem_set_trap(d2r_memory *mem, d2r_trap_fn trap, void *user) {
    (void)d2r_mem_try_set_trap(mem, trap, user);
}

static int recovery_matches(d2r_memory *mem, d2r_mem_recovery_token token) {
    return mem && mem == token.memory && mem->recovery_active &&
        token.generation && token.generation == mem->recovery_generation &&
        !mem->recovery_busy;
}

static int recovery_participate(d2r_memory *mem, d2r_mem_recovery_action action) {
    mem->recovery_busy = 1;
    int result = mem->recovery_participant(mem->recovery_user, action);
    mem->recovery_busy = 0;
    return result;
}

static void recovery_release(d2r_memory *mem) {
    mem->recovery_active = mem->recovery_pending = mem->recovery_rejected = 0;
    mem->recovery_participant = NULL;
    mem->recovery_user = NULL;
}

int d2r_mem_recovery_begin(d2r_memory *mem, d2r_trap_fn expected,
    void *expected_user, d2r_mem_recovery_fn participant, void *catch_user,
    d2r_mem_recovery_token *out) {
    if (!mem || mem->failed || mem->recovery_active || !expected ||
        mem->trap != expected || mem->trap_user != expected_user ||
        !participant || !out || mem->recovery_generation == UINT64_MAX)
        return -1;
    mem->recovery_active = 1; /* freeze even during participant validation */
    mem->recovery_participant = participant;
    mem->recovery_user = catch_user;
    if (recovery_participate(mem, D2R_MEM_RECOVERY_PROBE) ||
        mem->recovery_rejected) {
        recovery_release(mem);
        return -1;
    }
    ++mem->recovery_generation;
    *out = (d2r_mem_recovery_token){mem, mem->recovery_generation};
    return 0;
}

int d2r_mem_recovery_ready(d2r_memory *mem, d2r_mem_recovery_token token) {
    if (!recovery_matches(mem, token) || mem->failed ||
        mem->recovery_pending || mem->recovery_rejected) return 0;
    if (recovery_participate(mem, D2R_MEM_RECOVERY_PROBE)) return 0;
    return !mem->recovery_rejected;
}

static int recovery_finish(d2r_memory *mem, d2r_mem_recovery_token token,
                           d2r_mem_recovery_action action) {
    if (!recovery_matches(mem, token) ||
        (action == D2R_MEM_RECOVERY_CLOSE && mem->recovery_pending)) return -1;
    if (recovery_participate(mem, action)) return -1;
    recovery_release(mem);
    return 0;
}

int d2r_mem_recovery_close(d2r_memory *mem, d2r_mem_recovery_token token) {
    return recovery_finish(mem, token, D2R_MEM_RECOVERY_CLOSE);
}

int d2r_mem_recovery_recover(d2r_memory *mem, d2r_mem_recovery_token token) {
    return recovery_finish(mem, token, D2R_MEM_RECOVERY_RETIRE);
}

/* Only opted-in callbacks acquire a pending latch. Returning callbacks keep
 * owners live. An escaping callback leaves the latch for the declared catch.
 * Invalid/reentrant scopes fail closed, never invoke an unadmitted callback. */
static void deliver_trap(d2r_memory *mem, const d2r_trap_info *info) {
    if (!mem->recovery_active) {
        mem->trap(info, mem->trap_user);
        return;
    }
    d2r_mem_recovery_token token = {mem, mem->recovery_generation};
    /* A failed backend still needs to reach its admitted recovery callback. */
    if (!recovery_matches(mem, token) || mem->recovery_pending ||
        mem->recovery_rejected ||
        recovery_participate(mem, D2R_MEM_RECOVERY_PROBE) ||
        mem->recovery_rejected) default_trap(info, NULL);
    mem->recovery_pending = 1;
    mem->trap(info, mem->trap_user);
    mem->recovery_pending = 0;
}

/* ------------------------------------------------------------------ */
/* Host-page commit (arena backend)                                    */
/* ------------------------------------------------------------------ */

/* OR of the D2R_PROT_* bits of all shadow pages inside one host page. */
static int host_prot_of(d2r_memory *mem, uint32_t hidx) {
    int prot = 0;
    uint32_t first = hidx << (mem->host_shift - D2R_PAGE_SHIFT);
    uint32_t npages = mem->host_page >> D2R_PAGE_SHIFT;
    for (uint32_t i = 0; i < npages; i++) prot |= mem->page_prot[first + i];
    return prot;
}

/* Recompute the host protection of one host page from the D2R_PROT_* bits of
 * its member shadow pages and apply it. Must run after every shadow mutation
 * so the host protection always equals the union of member permissions.
 * D2R_PROT_EXEC is intentionally never passed to the host: the arena is
 * data-only (see header). */
static int host_recommit(d2r_memory *mem, uint32_t hidx, int extra) {
#ifdef D2R_ARENA_AVAILABLE
    int prot = (host_prot_of(mem, hidx) | extra) &
               (int)(D2R_PROT_READ | D2R_PROT_WRITE);
    int hostprot = 0;
    if (prot & D2R_PROT_READ)  hostprot |= PROT_READ;
    if (prot & D2R_PROT_WRITE) hostprot |= PROT_WRITE;
    if (mprotect(mem->data + ((size_t)hidx << mem->host_shift),
                 mem->host_page, hostprot) != 0)
        return -1;
#else
    (void)mem; (void)hidx; (void)extra;
#endif
    return 0;
}

static int page_range_ok(const d2r_memory *mem, uint32_t addr, uint32_t size,
                         uint32_t *first_page,
                         uint32_t *npages) {
    if ((uint64_t)addr + size > mem->limit) return 0;
    uint32_t a = addr & ~(D2R_PAGE_SIZE - 1u);
    uint64_t end = ((uint64_t)addr + size + D2R_PAGE_SIZE - 1) &
                   ~(uint64_t)(D2R_PAGE_SIZE - 1);
    *first_page = a >> D2R_PAGE_SHIFT;
    *npages     = (uint32_t)((end - a) >> D2R_PAGE_SHIFT);
    return 1;
}

/* Restore a failed mapping/protection operation, including the host-page
 * union. Existing committed bytes are never changed by map rollback. */
static int restore_pages(d2r_memory *mem, uint32_t first, uint32_t n,
                           const uint8_t *old) {
    uint32_t shift = mem->host_shift - D2R_PAGE_SHIFT;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t p = first + i, h = p >> shift;
        if (!mem->page_prot[p] && old[i]) mem->host_refs[h]++;
        if (mem->page_prot[p] && !old[i]) mem->host_refs[h]--;
        mem->page_prot[p] = old[i];
    }
    for (uint32_t h = first >> shift; h <= (first + n - 1) >> shift; h++)
        if (host_recommit(mem, h, 0)) mem->failed = 1;
    return mem->failed ? D2R_MEM_FAILED : -1;
}

int d2r_mem_map(d2r_memory *mem, uint32_t addr, uint32_t size, int prot) {
    if (!mem || mem->backend != D2R_BACKEND_ARENA) return -1;
    if (mem->failed) return D2R_MEM_FAILED;
    if (size == 0) return 0;
    prot &= (int)D2R_PROT_MASK;
    if (!(prot & D2R_PROT_READ)) return -1; /* mapped implies readable */

    uint32_t first, n;
    if (!page_range_ok(mem, addr, size, &first, &n)) return -1;

    /* validate before mutating: mapping over a differently-protected page
     * is rejected so real overlaps fail loudly */
    for (uint32_t i = 0; i < n; i++) {
        uint8_t cur = mem->page_prot[first + i];
        if (cur && cur != (uint8_t)prot) return -1;
    }
    uint8_t *old = malloc(n);
    if (!old) return -1;
    memcpy(old, mem->page_prot + first, n);
    uint32_t shift = mem->host_shift - D2R_PAGE_SHIFT;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t p = first + i;
        if (mem->page_prot[p]) continue;
        mem->page_prot[p] = (uint8_t)prot;
        uint32_t h = p >> shift;
        mem->host_refs[h]++;
    }
    for (uint32_t h = first >> shift; h <= (first + n - 1) >> shift; h++) {
        uint32_t start = h << shift;
        uint32_t stop = start + (mem->host_page >> D2R_PAGE_SHIFT);
        if (start < first) start = first;
        if (stop > first + n) stop = first + n;
        int fresh = 0;
        for (uint32_t p = start; p < stop; p++)
            if (!old[p - first]) fresh = 1;
        if (!fresh) continue; /* identical mappings preserve their contents */
        /* Even a read-only remap must start at zero. Temporary host write
         * access never grants guest write permission to neighboring pages. */
        if (host_recommit(mem, h, D2R_PROT_READ | D2R_PROT_WRITE)) goto fail;
        for (uint32_t p = start; p < stop; p++)
            if (!old[p - first])
                memset(mem->data + ((size_t)p << D2R_PAGE_SHIFT), 0,
                       D2R_PAGE_SIZE);
        if (host_recommit(mem, h, 0)) goto fail;
    }
    free(old);
    return 0;
fail:
    {
        int rc = restore_pages(mem, first, n, old);
        free(old);
        return rc;
    }
}

int d2r_mem_protect(d2r_memory *mem, uint32_t addr, uint32_t size, int prot) {
    if (!mem || mem->backend != D2R_BACKEND_ARENA) return -1;
    if (mem->failed) return D2R_MEM_FAILED;
    if (size == 0) return 0;
    prot &= (int)D2R_PROT_MASK;
    if (!prot) return -1;

    uint32_t first, n;
    if (!page_range_ok(mem, addr, size, &first, &n)) return -1;
    for (uint32_t i = 0; i < n; i++)
        if (!mem->page_prot[first + i]) return -1;
    uint8_t *old = malloc(n);
    if (!old) return -1;
    memcpy(old, mem->page_prot + first, n);
    for (uint32_t i = 0; i < n; i++) mem->page_prot[first + i] = (uint8_t)prot;

    /* recommit each touched host page (pages iterate in order) */
    uint32_t last_h = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t h = (first + i) >> (mem->host_shift - D2R_PAGE_SHIFT);
        if (h != last_h) {
            if (host_recommit(mem, h, 0)) {
                int rc = restore_pages(mem, first, n, old);
                free(old);
                return rc;
            }
            last_h = h;
        }
    }
    free(old);
    return 0;
}

int d2r_mem_unmap(d2r_memory *mem, uint32_t addr, uint32_t size) {
    if (!mem || mem->backend != D2R_BACKEND_ARENA) return -1;
    if (mem->failed) return D2R_MEM_FAILED;
    if (size == 0) return 0;

    uint32_t first, n;
    if (!page_range_ok(mem, addr, size, &first, &n)) return -1;
    for (uint32_t i = 0; i < n; i++)
        if (!mem->page_prot[first + i]) return -1;
    uint8_t *old = malloc(n);
    if (!old) return -1;
    memcpy(old, mem->page_prot + first, n);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t p = first + i;
        uint32_t h = p >> (mem->host_shift - D2R_PAGE_SHIFT);
        mem->page_prot[p] = 0;
        mem->host_refs[h]--;
    }
    uint32_t shift = mem->host_shift - D2R_PAGE_SHIFT;
    for (uint32_t h = first >> shift; h <= (first + n - 1) >> shift; h++) {
        if (host_recommit(mem, h, 0)) {
            int rc = restore_pages(mem, first, n, old);
            free(old);
            return rc;
        }
    }
    /* Advice is best effort, after rollback is no longer possible. Never
     * discard a host page containing even one live guest neighbor. */
#if defined(D2R_ARENA_AVAILABLE) && defined(MADV_DONTNEED)
    for (uint32_t h = first >> shift; h <= (first + n - 1) >> shift; h++)
        if (!mem->host_refs[h])
            (void)madvise(mem->data + ((size_t)h << mem->host_shift),
                          mem->host_page, MADV_DONTNEED);
#endif
    free(old);
    return 0;
}

int d2r_mem_is_mapped(const d2r_memory *mem, uint32_t addr, uint32_t len) {
    if (!mem || mem->failed) return 0;
    if ((uint64_t)addr + len > mem->limit) return 0;
    if (len == 0) return 1;
    if (mem->backend == D2R_BACKEND_FLAT)
        return (uint64_t)addr + len <= mem->size;
    uint32_t first, n;
    if (!page_range_ok(mem, addr, len, &first, &n)) return 0;
    for (uint32_t i = 0; i < n; i++)
        if (!mem->page_prot[first + i]) return 0;
    return 1;
}

int d2r_mem_can_access(const d2r_memory *mem, uint32_t addr, uint32_t len,
                       int prot) {
    if (!mem || mem->failed || ((unsigned)prot & ~D2R_PROT_MASK)) return 0;
    if ((uint64_t)addr + len > mem->limit) return 0;
    if (len == 0) return 1;
    /* Flat storage has read/write permission, but no guest execute bit. */
    if (mem->backend == D2R_BACKEND_FLAT)
        return !(prot & D2R_PROT_EXEC);
    uint32_t first, n;
    if (!page_range_ok(mem, addr, len, &first, &n)) return 0;
    for (uint32_t i = 0; i < n; i++) {
        unsigned have = mem->page_prot[first + i];
        if (!have || (have & (unsigned)prot) != (unsigned)prot) return 0;
    }
    return 1;
}

int d2r_mem_is_free(const d2r_memory *mem, uint32_t addr, uint32_t len) {
    if (!mem || mem->failed) return 0;
    if ((uint64_t)addr + len > mem->limit) return 0;
    if (len == 0) return 1;
    if (mem->backend != D2R_BACKEND_ARENA)
        return (uint64_t)addr + len <= mem->size;
    uint32_t first, n;
    if (!page_range_ok(mem, addr, len, &first, &n)) return 0;
    for (uint32_t i = 0; i < n; i++)
        if (mem->page_prot[first + i]) return 0;
    return 1;
}

void *d2r_mem_host_ptr(d2r_memory *mem, uint32_t addr, uint32_t len) {
    if (!mem || mem->failed) return NULL;
    if (len == 0) len = 1; /* a zero-length request still wants a pointer */
    if ((uint64_t)addr + len > mem->limit) return NULL;
    if (mem->backend == D2R_BACKEND_FLAT) {
        if ((uint64_t)addr + len > mem->size) return NULL;
        return mem->data + addr;
    }
    uint32_t first, n;
    if (!page_range_ok(mem, addr, len, &first, &n)) return NULL;
    for (uint32_t i = 0; i < n; i++)
        if (!(mem->page_prot[first + i] & D2R_PROT_READ)) return NULL;
    return mem->data + addr;
}

/* ------------------------------------------------------------------ */
/* Guarded accessors                                                   */
/* ------------------------------------------------------------------ */

static int check(d2r_memory *mem, uint32_t addr, uint32_t width,
                 uint32_t pc, int is_write) {
    if (mem->failed) {
        d2r_trap_info info = {addr, pc, width, is_write,
                             "memory backend rollback failed"};
        deliver_trap(mem, &info);
        return 0;
    }
    if (width == 0) return 1;
    const char *what;
    int ok;

    if ((uint64_t)addr + width > D2R_SPACE_BYTES) {
        what = is_write ? "store wraps past 4 GiB" : "load wraps past 4 GiB";
        ok = 0;
    } else if (mem->backend == D2R_BACKEND_FLAT) {
        ok = (uint64_t)addr + width <= mem->size;
        what = is_write ? "store out of bounds" : "load out of bounds";
    } else {
        ok = 1;
        what = "";
        if ((uint64_t)addr + width > mem->limit) {
            ok = 0;
            what = is_write ? "store out of bounds" : "load out of bounds";
        } else {
            uint32_t p0 = addr >> D2R_PAGE_SHIFT;
            uint32_t p1 = (uint32_t)(((uint64_t)addr + width - 1) >>
                                     D2R_PAGE_SHIFT);
            uint8_t need = is_write ? D2R_PROT_WRITE : D2R_PROT_READ;
            for (uint32_t p = p0; p <= p1; p++) {
                uint8_t have = mem->page_prot[p];
                if (!(have & need)) {
                    ok = 0;
                    what = have ? (is_write ? "store to read-only page"
                                            : "load from page without read "
                                              "permission")
                                : (is_write ? "store to unmapped page"
                                            : "load from unmapped page");
                    break;
                }
            }
        }
    }

    if (!ok) {
        d2r_trap_info info = {addr, pc, width, is_write, what};
        deliver_trap(mem, &info);
        return 0; /* safe to continue: callers skip the access */
    }
    return 1;
}

uint8_t d2r_load8(d2r_memory *mem, uint32_t a, uint32_t pc) {
    if (!check(mem, a, 1, pc, 0)) return 0;
    return mem->data[a];
}
uint16_t d2r_load16(d2r_memory *mem, uint32_t a, uint32_t pc) {
    if (!check(mem, a, 2, pc, 0)) return 0;
    uint16_t v;
    memcpy(&v, &mem->data[a], 2);
    return v;
}
uint32_t d2r_load32(d2r_memory *mem, uint32_t a, uint32_t pc) {
    if (!check(mem, a, 4, pc, 0)) return 0;
    uint32_t v;
    memcpy(&v, &mem->data[a], 4);
    return v;
}

void d2r_store8(d2r_memory *mem, uint32_t a, uint8_t v, uint32_t pc) {
    if (!check(mem, a, 1, pc, 1)) return;
    mem->data[a] = v;
}
void d2r_store16(d2r_memory *mem, uint32_t a, uint16_t v, uint32_t pc) {
    if (!check(mem, a, 2, pc, 1)) return;
    memcpy(&mem->data[a], &v, 2);
}
void d2r_store32(d2r_memory *mem, uint32_t a, uint32_t v, uint32_t pc) {
    if (!check(mem, a, 4, pc, 1)) return;
    memcpy(&mem->data[a], &v, 4);
}

void d2r_copy(d2r_memory *mem, uint32_t dst, uint32_t src, uint32_t n,
              uint32_t pc) {
    if (n == 0) return;
    if (!check(mem, dst, n, pc, 1)) return;
    if (!check(mem, src, n, pc, 0)) return;
    /* both ranges are validated and host-committed; bulk via host pointers */
    uint8_t *d = d2r_mem_host_ptr(mem, dst, n);
    uint8_t *s = d2r_mem_host_ptr(mem, src, n);
    if (d && s) memmove(d, s, n);
    else memmove(&mem->data[dst], &mem->data[src], n);
}

void d2r_mem_write_proto_seed(d2r_memory *mem, uint32_t addr,
                              const void *data, uint32_t n, uint32_t pc) {
    if (n == 0) return;
    if (!check(mem, addr, n, pc, 1)) return;
    uint8_t *d = d2r_mem_host_ptr(mem, addr, n);
    if (d) memcpy(d, data, n);
    else memcpy(&mem->data[addr], data, n);
}

uint32_t d2r_mem_size(const d2r_memory *mem) { return mem->size; }

/* ------------------------------------------------------------------ */
/* Self-test (built with -DD2R_SELFTEST)                               */
/* ------------------------------------------------------------------ */
#ifdef D2R_SELFTEST
#include <assert.h>

static int trapped;

static void counting_trap(const d2r_trap_info *info, void *user) {
    (void)info;
    (void)user;
    trapped++;
    /* recover like a longjmp-free harness: just return; callers must not
     * proceed meaningfully after a trap in real use. */
}

static void expect_trap_begin(void) { trapped = 0; }
static void expect_traps(int n) { assert(trapped == n); }

/* The original M0 suite — must pass byte-identically on every backend. */
static void suite_legacy(d2r_memory *mem) {
    d2r_mem_set_trap(mem, counting_trap, NULL);

    d2r_store32(mem, 0x00040000u, 0xDEADBEEFu, 0);
    assert(d2r_load32(mem, 0x00040000u, 0) == 0xDEADBEEFu);
    d2r_store16(mem, 0x2000u, 0xBEEFu, 0);
    assert(d2r_load16(mem, 0x2000u, 0) == 0xBEEFu);
    d2r_store8(mem, 0x2FFFu, 0x5Au, 0);
    assert(d2r_load8(mem, 0x2FFFu, 0) == 0x5Au);

    /* overlapping copy upward (memmove semantics) */
    d2r_store32(mem, 0x1000u, 0x11223344u, 0);
    d2r_copy(mem, 0x1002u, 0x1000u, 4u, 0);
    assert(d2r_load32(mem, 0x1002u, 0) == 0x11223344u);

    /* out-of-bounds traps: 0xFFFFFE+4 and 0xFFFFFD+4 exceed the 1 MiB arena,
     * while 0xFFFFC+4 (0x100000) is exactly the last valid word. */
    expect_trap_begin();
    (void)d2r_load32(mem, 0xFFFFFEu, 0x42);
    expect_traps(1);
    (void)d2r_store32(mem, 0x000FFFFCu, 1, 0x43);
    expect_traps(1);
    (void)d2r_store32(mem, 0x000FFFFDu, 1, 0x44);
    expect_traps(2);

    assert(d2r_mem_size(mem) == 0x00100000u);
}

static void suite_arena(void) {
    d2r_memory *mem = d2r_mem_reserve();
    assert(mem);
    assert(d2r_mem_is_arena(mem));
    assert(d2r_mem_size(mem) == D2R_FULL_SIZE);
    d2r_mem_set_trap(mem, counting_trap, NULL);

    /* nothing is committed: page 0 and friends trap */
    expect_trap_begin();
    (void)d2r_load32(mem, 0x00000000u, 1);
    (void)d2r_store32(mem, 0x00001000u, 1, 2);
    (void)d2r_load32(mem, 0x7FFDE000u, 3);
    expect_traps(3);
    assert(!d2r_mem_is_mapped(mem, 0x00000000u, 4));

    /* explicit commit + permission enforcement */
    assert(d2r_mem_map(mem, 0x00100000u, 0x2000u,
                       D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    assert(d2r_mem_is_mapped(mem, 0x00100000u, 0x2000u));
    assert(d2r_mem_is_mapped(mem, 0x00100FFCu, 4));
    assert(!d2r_mem_is_mapped(mem, 0x00101FFDu, 4)); /* straddles the end  */
    d2r_store32(mem, 0x00100000u, 0xCAFEBABEu, 0);
    assert(d2r_load32(mem, 0x00100000u, 0) == 0xCAFEBABEu);

    expect_trap_begin();
    (void)d2r_load32(mem, 0x00102000u, 4);   /* page past the commit      */
    (void)d2r_store8(mem, 0x000FFFFFu, 1, 5); /* never-mapped guard       */
    expect_traps(2);

    /* cross-page straddle: [0x2000,0x3000) mapped, page 3 not */
    assert(d2r_mem_map(mem, 0x00002000u, 0x1000u, D2R_PROT_READ) == 0);
    expect_trap_begin();
    assert(d2r_load16(mem, 0x00002FFEu, 0) == 0);
    expect_traps(0);
    (void)d2r_load32(mem, 0x00002FFEu, 6);   /* spills into unmapped page */
    expect_traps(1);

    /* read-only page: loads fine, stores trap */
    assert(d2r_mem_protect(mem, 0x00100000u, 0x1000u, D2R_PROT_READ) == 0);
    expect_trap_begin();
    assert(d2r_load32(mem, 0x00100000u, 0) == 0xCAFEBABEu);
    expect_traps(0);
    (void)d2r_store32(mem, 0x00100000u, 1, 7);
    expect_traps(1);

    /* host pointer: valid inside, NULL across unmapped/missing pages */
    uint8_t *hp = d2r_mem_host_ptr(mem, 0x00100000u, 0x1000u);
    assert(hp && hp[0] == 0xBE && hp[1] == 0xBA);
    assert(d2r_mem_host_ptr(mem, 0x00101FFEu, 4) == NULL); /* past the end */
    assert(d2r_mem_host_ptr(mem, 0x00900000u, 4) == NULL);

    /* map idempotence and overlap rejection */
    assert(d2r_mem_map(mem, 0x00200000u, 0x1000u, D2R_PROT_READ) == 0);
    assert(d2r_mem_map(mem, 0x00200000u, 0x1000u, D2R_PROT_READ) == 0);
    assert(d2r_mem_map(mem, 0x00200800u, 0x1000u, D2R_PROT_READ) == 0);
    assert(d2r_mem_map(mem, 0x00200000u, 0x1000u,
                       D2R_PROT_READ | D2R_PROT_WRITE) == -1);
    assert(d2r_mem_protect(mem, 0x00300000u, 0x1000u, D2R_PROT_READ) == -1);
    assert(d2r_mem_unmap(mem, 0x00300000u, 0x1000u) == -1);
    assert(d2r_mem_map(mem, 0xFF000000u, 0x10000000u, D2R_PROT_READ) == -1);

    /* unmap returns pages to the guard state */
    assert(d2r_mem_unmap(mem, 0x00200000u, 0x2000u) == 0);
    expect_trap_begin();
    (void)d2r_load8(mem, 0x00200000u, 8);
    expect_traps(1);
    assert(!d2r_mem_is_mapped(mem, 0x00200000u, 1));
    assert(d2r_mem_is_free(mem, 0x00200000u, 0x2000u));
    assert(!d2r_mem_is_free(mem, 0x00100000u, 0x2000u)); /* still committed */
    assert(d2r_mem_is_mapped(mem, 0x00100000u, 0x2000u)); /* neighbors fine */

    /* 32-bit wraparound traps, never aliases */
    assert(d2r_mem_map(mem, 0xFFFFF000u, 0x1000u, D2R_PROT_READ) == 0);
    expect_trap_begin();
    (void)d2r_load32(mem, 0xFFFFFFFEu, 9);
    (void)d2r_load32(mem, 0xFFFFFFFFu, 10);
    /* the last valid word halves read fine; wider accesses wrap and trap */
    assert(d2r_load16(mem, 0xFFFFFFFEu, 0) == 0);
    (void)d2r_store32(mem, 0xFFFFFFFEu, 1, 11);
    expect_traps(3);

    d2r_mem_destroy(mem);
    puts("runtime address_space: arena suite PASS");
}

static void suite_flat_forced(void) {
    d2r_memory *mem = d2r_mem_create_flat(0x00100000u);
    assert(mem);
    assert(!d2r_mem_is_arena(mem));
    suite_legacy(mem);
    /* region ops unsupported on the flat backend */
    assert(d2r_mem_map(mem, 0, 0x1000u, D2R_PROT_READ) == -1);
    assert(d2r_mem_protect(mem, 0, 0x1000u, D2R_PROT_READ) == -1);
    assert(d2r_mem_unmap(mem, 0, 0x1000u) == -1);
    assert(d2r_mem_host_ptr(mem, 0x1000u, 4) == mem->data + 0x1000);
    assert(d2r_mem_host_ptr(mem, 0xFFFF0u, 0x10000u) == NULL);
    d2r_mem_destroy(mem);
}

static void suite_create_legacy(void) {
    /* d2r_mem_create keeps its size contract on whichever backend wins */
    d2r_memory *mem = d2r_mem_create(0x00100000u);
    assert(mem);
    suite_legacy(mem);
    if (d2r_mem_is_arena(mem)) {
        d2r_mem_set_trap(mem, counting_trap, NULL);
        assert(d2r_mem_is_mapped(mem, 0x00000000u, 0x00100000u));
        assert(!d2r_mem_is_mapped(mem, 0x00100000u, 1));
    }
    d2r_mem_destroy(mem);

    d2r_memory *z = d2r_mem_create(0);
    assert(z);
    d2r_mem_set_trap(z, counting_trap, NULL);
    expect_trap_begin();
    (void)d2r_load8(z, 0, 11);
    expect_traps(1);
    assert(d2r_mem_size(z) == 0);
    d2r_mem_destroy(z);
}

static void suite_boundaries(void) {
    d2r_memory *mem = d2r_mem_reserve();
    assert(mem);
    d2r_mem_set_trap(mem, counting_trap, NULL);
    const uint32_t a = 0x00500000u;
    assert(d2r_mem_map(mem, a, 0x4000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store32(mem, a, 0xDEADBEEFu, 0);
    d2r_store32(mem, a + 0x1000, 0x12345678u, 0);
    assert(d2r_mem_unmap(mem, a, 0x1000) == 0);
    assert(d2r_mem_protect(mem, a + 0x1000, 0x1000, D2R_PROT_READ) == 0);
    assert(d2r_mem_map(mem, a, 0x1000, D2R_PROT_READ) == 0);
    assert(d2r_load32(mem, a, 0) == 0); /* read-only remaps erase old bytes */
    assert(d2r_load32(mem, a + 0x1000, 0) == 0x12345678u);
    assert(d2r_mem_map(mem, a, 0x2000, D2R_PROT_READ) == 0);
    assert(d2r_load32(mem, a + 0x1000, 0) == 0x12345678u);
    expect_trap_begin();
    d2r_store32(mem, a, 1, 0);
    expect_traps(1);

    /* Invalid multi-page operations preserve mapped neighbors and guards. */
    assert(d2r_mem_unmap(mem, a + 0x3000, 0x1000) == 0);
    assert(d2r_mem_map(mem, a + 0x3000, 0x2000, D2R_PROT_READ) == 0);
    assert(d2r_mem_map(mem, a + 0x2000, 0x4000, D2R_PROT_READ) == -1);
    assert(d2r_mem_is_free(mem, a + 0x5000, 0x1000));
    assert(d2r_mem_protect(mem, a + 0x4000, 0x2000, D2R_PROT_WRITE) == -1);
    assert(d2r_mem_unmap(mem, a + 0x4000, 0x2000) == -1);
    assert(d2r_load32(mem, a + 0x4000, 0) == 0);

    assert(d2r_mem_map(mem, 0xFFFFF000u, 0x1000,
                       D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store8(mem, UINT32_MAX, 0xA5, 0);
    assert(d2r_load8(mem, UINT32_MAX, 0) == 0xA5);
    assert(d2r_mem_host_ptr(mem, UINT32_MAX, 1) != NULL);
    assert(d2r_mem_host_ptr(mem, UINT32_MAX, 2) == NULL);
    assert(d2r_mem_protect(mem, UINT32_MAX, 2, D2R_PROT_READ) == -1);
    assert(d2r_mem_unmap(mem, UINT32_MAX, 2) == -1);
    expect_trap_begin();
    d2r_store16(mem, UINT32_MAX, 1, 0);
    expect_traps(1);
    assert(d2r_load8(mem, UINT32_MAX, 0) == 0xA5);
    d2r_mem_destroy(mem);

    /* Queries and bulk pointers share byte-exact legacy accessor limits. */
    mem = d2r_mem_create(0x1001);
    assert(mem);
    assert(d2r_mem_host_ptr(mem, 0x1000, 1) != NULL);
    assert(d2r_mem_host_ptr(mem, 0x1001, 1) == NULL);
    assert(!d2r_mem_is_mapped(mem, 0x1001, 1));
    assert(!d2r_mem_is_free(mem, 0x2000, 1));
    if (d2r_mem_is_arena(mem)) {
        assert(d2r_mem_map(mem, 0x1000, 2, D2R_PROT_READ | D2R_PROT_WRITE) == -1);
        assert(d2r_mem_protect(mem, 0x1000, 2, D2R_PROT_READ) == -1);
        assert(d2r_mem_unmap(mem, 0x1000, 2) == -1);
    }
    d2r_mem_destroy(mem);
    puts("runtime address_space: boundary suite PASS");
}

int main(void) {
    suite_create_legacy();
    suite_flat_forced();
    suite_arena();
    suite_boundaries();
    d2r_memory *failed = d2r_mem_create_flat(16);
    assert(failed);
    failed->failed = 1;
    d2r_mem_set_trap(failed, counting_trap, NULL);
    expect_trap_begin();
    assert(!d2r_mem_can_access(failed, 0, 1, D2R_PROT_READ));
    assert(!d2r_mem_can_access(failed, 0, 0, D2R_PROT_NONE));
    expect_traps(0);
    assert(d2r_mem_destroy(failed) == 0);
    puts("runtime address_space: PASS");
    return 0;
}
#endif /* D2R_SELFTEST */
