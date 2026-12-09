/* d2r/kernel32_w_adapters.c — guest-ABI import bodies for the KERNEL32
 * file-mapping, wide-character-twin, Toolhelp32 and date/time-format
 * surface the 1.14d import census classifies MISSING. See
 * include/d2r/kernel32_w_adapters.h and docs/fleet/W_ADAPTERS.md.
 *
 * Every adapter is a d2r_shim_fn: `a[i]` is the i-th guest stack dword.
 * Guest ranges are preflighted for access before host I/O (failures are
 * ERROR_NOACCESS); errors go through d2r_SetLastError exactly like Win32.
 *
 * Mapping model: a mapping object owns one d2r_VirtualAlloc region of the
 * arena (top-down from winshim's free range). MapViewOfFile returns guest
 * addresses inside that region, so guest loads/stores go through the real
 * arena protection (a PAGE_READONLY view faults loudly on writes, like
 * real Windows). File-backed mappings are seeded from the winshim file at
 * creation and written back on FlushViewOfFile/UnmapViewOfFile (whole
 * view; the flush granularity is a documented deviation). Mappings and
 * snapshots are process-lifetime objects: their records stay until
 * d2r_kernel32_w_reset(), like the real object table. The registered
 * CloseHandle does not route these handles yet — the cooperation export
 * d2r_kernel32_w_close_handle() exists for that (PROPOSAL in
 * docs/fleet/W_ADAPTERS.md).
 *
 * Link note: this module calls d2r_kernel32_files_full_path() from the
 * files lane (canonical guest paths), so combined builds link
 * kernel32_files_adapters.c. Standalone consumers must supply that symbol
 * (tests/glm_wave2/kernel32_w_adapters_test.c links the real lane).
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/kernel32_w_adapters.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "d2r/cpu.h"
#include "d2r/kernel32_files_adapters.h" /* full paths, file constants */
#include "d2r/winshim.h"

#define K32W_DLL        "KERNEL32.dll"
#define PAGE            0x1000u
#define D2R_W_NO_FILE   0xFFFFFFFFu /* no backing file (anonymous)          */
#define D2R_W_MAP_GRAN  0x10000u    /* Win32 allocation granularity         */

/* ---- state ---------------------------------------------------------------- */

#define D2R_W_MAX_MAPPINGS  16
#define D2R_W_MAX_VIEWS     16
#define D2R_W_MAX_SNAPSHOTS  8
#define D2R_W_FLUSH_CHUNK   32768u
#define D2R_W_NAME_MAX       64u  /* mapping name bound, incl NUL          */
#define D2R_W_MAX_PATH      260u  /* MAX_PATH, mirrors D2R_K32F_MAX_PATH   */
#define D2R_W_MAX_MAP_BYTES (16u * 1024u * 1024u)

typedef struct map_obj {
    d2r_memory *mem;            /* owning arena                            */
    uint32_t    handle;         /* guest handle                            */
    uint32_t    file_handle;    /* winshim file or D2R_W_NO_FILE           */
    uint64_t    size;           /* mapping size in bytes                   */
    uint32_t    region;         /* backing region base (arena address)     */
    uint32_t    region_prot;    /* D2R_PAGE_* of the region                */
    uint32_t    handle_closed;  /* 1 once CloseHandle closed the handle    */
    char        name[D2R_W_NAME_MAX]; /* "" = unnamed                      */
} map_obj;

typedef struct view_rec {
    uint32_t in_use;
    uint32_t map;      /* index into g_maps                                   */
    uint32_t base;     /* guest address handed to the guest                   */
    uint64_t offset;   /* into the mapping                                    */
    uint64_t len;      /* view bytes                                          */
} view_rec;

typedef struct snap_rec {
    uint32_t in_use;
    uint32_t handle;
    uint32_t flags;    /* TH32CS_* the snapshot was created with              */
} snap_rec;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static map_obj  g_maps[D2R_W_MAX_MAPPINGS];
static view_rec g_views[D2R_W_MAX_VIEWS];
static snap_rec g_snaps[D2R_W_MAX_SNAPSHOTS];
static uint32_t g_map_counter, g_snap_counter; /* handle serials            */
static uint8_t  g_bounce[D2R_W_FLUSH_CHUNK];   /* flush/copy chunk, g_mu    */

static _Atomic uint32_t g_stat_maps, g_stat_views, g_stat_flush;
static _Atomic uint32_t g_stat_snaps, g_stat_badptr;

/* ---- guest memory helpers ------------------------------------------------- */

static int guest_ok(d2r_memory *mem, uint32_t addr, uint32_t len, int prot) {
    if (addr == 0 || !d2r_mem_can_access(mem, addr, len, prot)) {
        atomic_fetch_add(&g_stat_badptr, 1);
        return 0;
    }
    return 1;
}

/* Span check before forming field addresses (process-lane rule). */
static int guest_span_ok(uint32_t addr, uint32_t len) {
    return (uint64_t)addr + len <= 0x100000000ull;
}

/* Narrow guest string copy into out[cap] (files-lane rule). Returns the
 * length without the NUL, or -1 when unreadable/unterminated. */
static int32_t read_guest_narrow(d2r_memory *mem, uint32_t addr, char *out,
                                 uint32_t cap) {
    if (addr == 0 || cap == 0) return -1;
    const uint8_t *p = NULL;
    for (uint32_t i = 0; i < cap; i++) {
        uint32_t at = addr + i;
        if (at < addr) return -1;
        if (!p || (at & (PAGE - 1u)) == 0) {
            p = d2r_mem_host_ptr(mem, at, 1); /* revalidate per page */
            if (!p) {
                atomic_fetch_add(&g_stat_badptr, 1);
                return -1;
            }
        } else {
            p++;
        }
        out[i] = (char)*p;
        if (!out[i]) return (int32_t)i;
    }
    return -1;
}

/* Read the NUL-terminated UTF-16LE string at `addr` (at most `max_units`
 * units including the NUL). Returns the length without the NUL, or -1 when
 * the range is unreadable or unterminated. Pages are checked once each. */
static int32_t read_guest_wstr(d2r_memory *mem, uint32_t addr,
                               uint16_t *out, uint32_t max_units) {
    if (addr == 0 || max_units == 0) return -1;
    for (uint32_t i = 0; i < max_units; i++) {
        uint32_t at = addr + 2u * i;
        if (at < addr || !guest_span_ok(at, 2)) return -1; /* wrapped    */
        const uint8_t *lo = d2r_mem_host_ptr(mem, at, 1);
        if (!lo) {
            atomic_fetch_add(&g_stat_badptr, 1);
            return -1;
        }
        uint8_t hi;
        if ((at & (PAGE - 1u)) == PAGE - 1u) { /* unit straddles the page */
            const uint8_t *hp = d2r_mem_host_ptr(mem, at + 1u, 1);
            if (!hp) {
                atomic_fetch_add(&g_stat_badptr, 1);
                return -1;
            }
            hi = *hp;
        } else {
            hi = lo[1];
        }
        uint16_t unit = (uint16_t)(lo[0] | (uint16_t)hi << 8);
        out[i] = unit;
        if (unit == 0) return (int32_t)i;
    }
    return -1; /* no NUL within the bound */
}

/* ---- CP1252 (the process ACP) --------------------------------------------- */

/* Unicode > 0xFF that CP1252 byte 0x80..0x9F stands for (0 = unassigned). */
static const uint16_t k_cp1252_hi[32] = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
    0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178,
};

static uint8_t wide_to_acp_unit(uint16_t u) {
    if (u < 0x80u || (u >= 0xA0u && u <= 0xFFu)) return (uint8_t)u;
    for (uint32_t i = 0; i < 32; i++)
        if (k_cp1252_hi[i] && k_cp1252_hi[i] == u)
            return (uint8_t)(0x80u + i);
    return '?'; /* WideCharToMultiByte default char */
}

static uint16_t acp_to_wide_unit(uint8_t b) {
    if (b < 0x80u || b >= 0xA0u) return b;
    return k_cp1252_hi[b - 0x80u] ? k_cp1252_hi[b - 0x80u] : '?';
}

int32_t d2r_kernel32_w_guest_wide_to_acp(d2r_memory *mem, uint32_t waddr,
                                         uint32_t max_units, char *out,
                                         uint32_t cap) {
    uint16_t stackbuf[128];
    uint16_t *w = stackbuf;
    uint16_t *heap = NULL;
    if (max_units > sizeof stackbuf / sizeof stackbuf[0]) {
        heap = malloc((size_t)max_units * sizeof *heap);
        if (!heap) return -1;
        w = heap;
    }
    int32_t n = read_guest_wstr(mem, waddr, w, max_units);
    int32_t rc = -1;
    if (n >= 0 && (uint32_t)n + 1u <= cap) {
        for (int32_t i = 0; i < n; i++) out[i] = (char)wide_to_acp_unit(w[i]);
        out[n] = '\0';
        rc = n;
    }
    free(heap);
    d2r_kernel32_files_set_close_fallback(d2r_kernel32_w_close_handle);
    return rc;
}

int d2r_kernel32_w_acp_to_guest_wide(d2r_memory *mem, uint32_t waddr,
                                     const char *s, uint32_t cap_units) {
    size_t n = strlen(s);
    if (n + 1u > cap_units || n + 1u > 0x20000000u) return -1;
    if (!guest_span_ok(waddr, (uint32_t)(2 * n + 2)) ||
        !d2r_mem_can_access(mem, waddr, (uint32_t)(2 * n + 2),
                            D2R_PROT_WRITE))
        return -1;
    for (size_t i = 0; i <= n; i++)
        d2r_store16(mem, waddr + (uint32_t)(2 * i),
                    acp_to_wide_unit((uint8_t)s[i]), 0);
    return 0;
}

/* Guest wide path -> canonical guest narrow path (files-lane rule).
 * Returns 0, or the Win32 error for the caller to set. */
static uint32_t wide_guest_path(d2r_cpu *c, uint32_t waddr, char *full) {
    char narrow[D2R_W_MAX_PATH + 1];
    int32_t n = d2r_kernel32_w_guest_wide_to_acp(c->mem, waddr,
                                                 D2R_W_MAX_PATH, narrow,
                                                 sizeof narrow);
    if (n < 0) return D2R_ERROR_NOACCESS;
    if (n == 0) return D2R_ERROR_PATH_NOT_FOUND; /* empty wide path */
    return d2r_kernel32_files_full_path(narrow, full, D2R_K32F_MAX_PATH);
}

/* ---- mapping: shared bodies ------------------------------------------------ */

static map_obj *map_of_handle_locked(uint32_t h) {
    for (uint32_t i = 0; i < D2R_W_MAX_MAPPINGS; i++)
        if (g_maps[i].handle && !g_maps[i].handle_closed &&
            g_maps[i].handle == h)
            return &g_maps[i];
    return NULL;
}

static int map_has_views_locked(uint32_t map_idx) {
    for (uint32_t i = 0; i < D2R_W_MAX_VIEWS; i++)
        if (g_views[i].in_use && g_views[i].map == map_idx) return 1;
    return 0;
}

static void map_release_if_orphaned_locked(uint32_t map_idx) {
    map_obj *m = &g_maps[map_idx];
    if (!m->handle || !m->handle_closed || map_has_views_locked(map_idx))
        return;
    if (m->region && m->mem)
        d2r_VirtualFree(m->mem, m->region, 0, D2R_MEM_RELEASE);
    memset(m, 0, sizeof *m);
}

static view_rec *view_of_base_locked(uint32_t base) {
    for (uint32_t i = 0; i < D2R_W_MAX_VIEWS; i++)
        if (g_views[i].in_use && g_views[i].base == base) return &g_views[i];
    return NULL;
}

/* Push a file-backed view's bytes back through the winshim file. Whole
 * view, 32 KiB chunks; read-only regions cannot have changed. */
static int view_write_back_locked(d2r_memory *mem, const view_rec *v) {
    const map_obj *m = &g_maps[v->map];
    if (m->file_handle == D2R_W_NO_FILE) return 1; /* anonymous: clean   */
    if (m->region_prot != D2R_PAGE_READWRITE) return 1; /* read-only     */
    int32_t hi = (int32_t)(v->offset >> 32);
    int32_t slo = (int32_t)(uint32_t)v->offset;
    d2r_SetLastError(D2R_ERROR_SUCCESS);
    if (d2r_SetFilePointer(m->file_handle, slo, &hi, D2R_FILE_BEGIN) ==
            D2R_INVALID_SET_FILE_POINTER &&
        d2r_GetLastError())
        return 0;
    uint64_t done = 0;
    while (done < v->len) {
        uint32_t chunk = v->len - done > D2R_W_FLUSH_CHUNK
                             ? D2R_W_FLUSH_CHUNK : (uint32_t)(v->len - done);
        const uint8_t *src =
            d2r_mem_host_ptr(mem, v->base + (uint32_t)done, chunk);
        if (!src) return 0;
        uint32_t put = 0;
        if (!d2r_WriteFile(m->file_handle, src, chunk, &put) || put != chunk)
            return 0;
        done += chunk;
    }
    atomic_fetch_add(&g_stat_flush, 1);
    return 1;
}

/* CreateFileMappingA/W(hFile, lpSecurityAttributes, flProtect,
 *                      dwMaximumSizeHigh, dwMaximumSizeLow, lpName).
 * Real contract: returns a mapping handle, NULL on failure. hFile
 * INVALID_HANDLE_VALUE makes a pagefile-backed mapping whose dwMaximumSize
 * must be nonzero; with a file handle size 0 means "current file size"
 * (a zero-length file then fails with ERROR_FILE_INVALID). A repeated
 * lpName opens the existing object, reports ERROR_ALREADY_EXISTS and
 * ignores the size parameters. lpSecurityAttributes is not modeled. */
static uint32_t create_mapping(d2r_cpu *c, uint32_t hfile, uint32_t protect,
                               uint32_t size_hi, uint32_t size_lo,
                               uint32_t name_addr, int wide) {
    uint32_t region_prot;
    switch (protect) {
    case D2R_W_PAGE_READONLY:  region_prot = D2R_PAGE_READONLY;  break;
    case D2R_W_PAGE_READWRITE: /* falls through, same arena answer       */
    case D2R_W_PAGE_WRITECOPY: region_prot = D2R_PAGE_READWRITE; break;
    default:
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    char name[D2R_W_NAME_MAX] = "";
    if (name_addr) {
        int32_t n = wide
            ? d2r_kernel32_w_guest_wide_to_acp(c->mem, name_addr,
                                               D2R_W_NAME_MAX - 1u, name,
                                               sizeof name)
            : read_guest_narrow(c->mem, name_addr, name, sizeof name);
        if (n < 0) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        if (name[0] == '\0') name_addr = 0; /* "" is an unnamed object */
    }
    uint64_t size = ((uint64_t)size_hi << 32) | size_lo;
    int anonymous = hfile == D2R_W_INVALID_HANDLE_VALUE;
    if (anonymous) {
        if (size == 0 || size_hi) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
    } else if (d2r_GetFileType(hfile) != D2R_FILE_TYPE_DISK) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    } else if (size == 0) {
        uint32_t high = 0;
        d2r_SetLastError(D2R_ERROR_SUCCESS);
        size = d2r_GetFileSize(hfile, &high);
        if ((size == UINT32_MAX && d2r_GetLastError()) || high) {
            d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
            return 0;
        }
        if (size == 0) {
            d2r_SetLastError(D2R_W_ERROR_FILE_INVALID);
            return 0;
        }
    } else if (size_hi) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (size > D2R_W_MAX_MAP_BYTES) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    if (name_addr) { /* named objects coalesce, size ignored (MSDN)      */
        for (uint32_t i = 0; i < D2R_W_MAX_MAPPINGS; i++) {
            if (!g_maps[i].handle || g_maps[i].handle_closed ||
                g_maps[i].name[0] == '\0') continue;
            if (strcasecmp(g_maps[i].name, name) == 0) {
                uint32_t h = g_maps[i].handle;
                pthread_mutex_unlock(&g_mu);
                d2r_SetLastError(D2R_ERROR_ALREADY_EXISTS);
                return h;
            }
        }
    }
    uint32_t slot = D2R_W_MAX_MAPPINGS;
    for (uint32_t i = 0; i < D2R_W_MAX_MAPPINGS; i++)
        if (!g_maps[i].handle) { slot = i; break; }
    if (slot == D2R_W_MAX_MAPPINGS) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    uint32_t rounded = (uint32_t)((size + D2R_W_MAP_GRAN - 1u) &
                                  ~(uint64_t)(D2R_W_MAP_GRAN - 1u));
    uint32_t region = d2r_VirtualAlloc(c->mem, 0, rounded,
                                       D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                       region_prot);
    if (!region) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    if (!anonymous) { /* seed the region with the file content           */
        int32_t zero = 0;
        d2r_SetFilePointer(hfile, 0, &zero, D2R_FILE_BEGIN);
        uint64_t done = 0;
        while (done < size) {
            uint32_t chunk = size - done > D2R_W_FLUSH_CHUNK
                                 ? D2R_W_FLUSH_CHUNK
                                 : (uint32_t)(size - done);
            uint32_t got = 0;
            int ok = d2r_ReadFile(hfile, g_bounce, chunk, &got);
            if (!ok) {
                d2r_VirtualFree(c->mem, region, 0, D2R_MEM_RELEASE);
                pthread_mutex_unlock(&g_mu);
                d2r_SetLastError(D2R_ERROR_READ_FAULT);
                return 0;
            }
            if (got)
                d2r_mem_write_proto_seed(c->mem, region + (uint32_t)done,
                                         g_bounce, got, 0);
            if (got < chunk) break; /* file shorter than the mapping: rest 0 */
            done += got;
        }
    }
    map_obj *m = &g_maps[slot];
    memset(m, 0, sizeof *m);
    m->mem = c->mem;
    m->handle = D2R_W_MAP_HANDLE_BASE + (++g_map_counter << 8);
    m->file_handle = anonymous ? D2R_W_NO_FILE : hfile;
    m->size = size;
    m->region = region;
    m->region_prot = region_prot;
    if (name_addr) snprintf(m->name, sizeof m->name, "%s", name);
    atomic_fetch_add(&g_stat_maps, 1);
    uint32_t h = m->handle;
    pthread_mutex_unlock(&g_mu);
    return h;
}

static uint32_t sh_CreateFileMappingA(d2r_cpu *c, const uint32_t *a) {
    return create_mapping(c, a[0], a[2], a[3], a[4], a[5], 0);
}

static uint32_t sh_CreateFileMappingW(d2r_cpu *c, const uint32_t *a) {
    return create_mapping(c, a[0], a[2], a[3], a[4], a[5], 1);
}

/* MapViewOfFile(hFileMappingObject, dwDesiredAccess, dwFileOffsetHigh,
 *               dwFileOffsetLow, dwNumberOfBytesToMap). Returns the base
 * of the view, NULL on failure. The offset must be 64 KiB aligned
 * (ERROR_MAPPED_ALIGNMENT); dwNumberOfBytesToMap 0 maps to the end of the
 * mapping; views beyond the mapping fail. Views of one mapping alias its
 * single region, so they are coherent like real Windows views. */
static uint32_t sh_MapViewOfFile(d2r_cpu *c, const uint32_t *a) {
    uint32_t access = a[1];
    uint64_t offset = ((uint64_t)a[2] << 32) | a[3];
    uint64_t bytes = a[4];
    (void)c; /* the answer is pure table work over the arena           */
    if (access == 0 || (access & ~D2R_W_FILE_MAP_ALL_ACCESS)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (access & D2R_W_FILE_MAP_COPY) {
        d2r_SetLastError(D2R_W_ERROR_NOT_SUPPORTED);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    map_obj *m = map_of_handle_locked(a[0]);
    if (!m) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    int wants_write = access & D2R_W_FILE_MAP_WRITE; /* ALL_ACCESS has it */
    if (wants_write && m->region_prot != D2R_PAGE_READWRITE) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
        return 0;
    }
    if (offset & (D2R_W_MAP_GRAN - 1u)) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_W_ERROR_MAPPED_ALIGNMENT);
        return 0;
    }
    if (offset > m->size) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint64_t len = bytes ? bytes : m->size - offset;
    if (offset + len > m->size) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t slot = D2R_W_MAX_VIEWS;
    for (uint32_t i = 0; i < D2R_W_MAX_VIEWS; i++)
        if (!g_views[i].in_use) { slot = i; break; }
    if (slot == D2R_W_MAX_VIEWS) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    view_rec *v = &g_views[slot];
    v->in_use = 1;
    v->map = (uint32_t)(m - g_maps);
    v->base = m->region + (uint32_t)offset;
    v->offset = offset;
    v->len = len;
    atomic_fetch_add(&g_stat_views, 1);
    uint32_t base = v->base;
    pthread_mutex_unlock(&g_mu);
    return base;
}

/* UnmapViewOfFile(lpBaseAddress). Real contract: TRUE when the address is
 * the base of a view, FALSE with ERROR_INVALID_ADDRESS otherwise. File-
 * backed writable views are written back here (whole view). */
static uint32_t sh_UnmapViewOfFile(d2r_cpu *c, const uint32_t *a) {
    pthread_mutex_lock(&g_mu);
    view_rec *v = view_of_base_locked(a[0]);
    if (!v) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_INVALID_ADDRESS);
        return 0;
    }
    int ok = view_write_back_locked(c->mem, v);
    uint32_t map_idx = v->map;
    v->in_use = 0;
    map_release_if_orphaned_locked(map_idx);
    pthread_mutex_unlock(&g_mu);
    if (!ok) d2r_SetLastError(D2R_W_ERROR_WRITE_FAULT);
    return (uint32_t)ok;
}

/* FlushViewOfFile(lpBaseAddress, dwNumberOfBytesToFlush). Real contract:
 * writes the dirty range of the view back; a pagefile-backed view has
 * nothing to flush and succeeds. This implementation flushes the whole
 * view containing lpBaseAddress (coarser than Win32; documented). */
static uint32_t sh_FlushViewOfFile(d2r_cpu *c, const uint32_t *a) {
    (void)a[1]; /* range granularity: whole view, see header comment */
    pthread_mutex_lock(&g_mu);
    view_rec *v = NULL;
    for (uint32_t i = 0; i < D2R_W_MAX_VIEWS; i++) {
        view_rec *cand = &g_views[i];
        if (cand->in_use && a[0] >= cand->base &&
            (uint64_t)a[0] < (uint64_t)cand->base + cand->len) {
            v = cand;
            break;
        }
    }
    if (!v) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_INVALID_ADDRESS);
        return 0;
    }
    int ok = view_write_back_locked(c->mem, v);
    pthread_mutex_unlock(&g_mu);
    if (!ok) d2r_SetLastError(D2R_W_ERROR_WRITE_FAULT);
    return (uint32_t)ok;
}

/* ---- W-twins --------------------------------------------------------------- */

/* CopyFileW(lpExistingFileName, lpNewFileName, bFailIfExists). Real
 * contract: copies; an existing destination fails with ERROR_FILE_EXISTS
 * when bFailIfExists is TRUE. Streamed in 32 KiB chunks through the
 * winshim file layer, so no source-size allocation and no sandbox
 * escape: both paths go through the same resolution as CreateFileA. */
static uint32_t sh_CopyFileW(d2r_cpu *c, const uint32_t *a) {
    char src[D2R_K32F_MAX_PATH], dst[D2R_K32F_MAX_PATH];
    uint32_t err = wide_guest_path(c, a[0], src);
    if (!err) err = wide_guest_path(c, a[1], dst);
    if (err) {
        d2r_SetLastError(err);
        return 0;
    }
    if (a[2] && d2r_GetFileAttributesA(dst) != D2R_INVALID_FILE_ATTRIBUTES) {
        d2r_SetLastError(D2R_ERROR_FILE_EXISTS);
        return 0;
    }
    uint32_t in = d2r_CreateFileA(src, D2R_GENERIC_READ, 7u /* r|r|d */,
                                  D2R_OPEN_EXISTING, 0);
    if (in == D2R_INVALID_HANDLE) return 0; /* LastError set by the body  */
    uint32_t out = d2r_CreateFileA(dst, D2R_W_GENERIC_WRITE, 0,
                                   D2R_W_CREATE_ALWAYS, 0);
    if (out == D2R_INVALID_HANDLE) {
        d2r_CloseHandle(in);
        return 0;
    }
    uint8_t *bounce = malloc(D2R_W_FLUSH_CHUNK);
    int ok = bounce != NULL;
    for (; ok;) {
        uint32_t got = 0, put = 0;
        ok = d2r_ReadFile(in, bounce, D2R_W_FLUSH_CHUNK, &got);
        if (!ok) {
            d2r_SetLastError(D2R_ERROR_READ_FAULT);
            break;
        }
        if (got == 0) break; /* EOF: done */
        ok = d2r_WriteFile(out, bounce, got, &put);
        if (!ok || put != got) {
            d2r_SetLastError(D2R_W_ERROR_WRITE_FAULT);
            ok = 0;
        }
    }
    free(bounce);
    d2r_CloseHandle(in);
    d2r_CloseHandle(out);
    return (uint32_t)ok;
}

/* CreateDirectoryW(lpPathName, lpSecurityAttributes). Real contract: TRUE
 * on success; an existing entry fails with ERROR_ALREADY_EXISTS. The
 * security attributes are not modeled; the path goes through the same
 * canonicalization + winshim sandbox body as CreateDirectoryA. */
static uint32_t sh_CreateDirectoryW(d2r_cpu *c, const uint32_t *a) {
    (void)a[1];
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = wide_guest_path(c, a[0], full);
    if (err) {
        d2r_SetLastError(err);
        return 0;
    }
    return (uint32_t)d2r_CreateDirectoryA(full);
}

/* FindFirstFileW(lpFileName, lpFindFileData). Real contract: a search
 * handle and a WIN32_FIND_DATAW (592 bytes), INVALID_HANDLE_VALUE on
 * failure. The narrow enumeration is winshim's; the result is transcoded
 * into the caller's wide structure through a short-lived scratch record. */
static uint32_t sh_FindFirstFileW(d2r_cpu *c, const uint32_t *a) {
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = wide_guest_path(c, a[0], full);
    if (!err && !guest_ok(c->mem, a[1], D2R_W_FIND_DATAW_SIZE,
                          D2R_PROT_WRITE))
        err = D2R_ERROR_NOACCESS;
    if (err) {
        d2r_SetLastError(err);
        return D2R_W_INVALID_HANDLE_VALUE;
    }
    uint32_t scratch = d2r_VirtualAlloc(c->mem, 0, D2R_FIND_DATA_SIZE,
                                        D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                        D2R_PAGE_READWRITE);
    if (!scratch) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return D2R_W_INVALID_HANDLE_VALUE;
    }
    uint32_t h = d2r_FindFirstFileA(c->mem, full, scratch);
    if (h == D2R_W_INVALID_HANDLE_VALUE) {
        d2r_VirtualFree(c->mem, scratch, 0, D2R_MEM_RELEASE);
        return D2R_W_INVALID_HANDLE_VALUE; /* LastError set by the body   */
    }
    /* Transcode WIN32_FIND_DATAA -> WIN32_FIND_DATAW: the first 44 bytes
     * (attributes, three FILETIMEs, size, reserved) are identical; the
     * two name arrays widen with the rest of each array zeroed. */
    const uint8_t *fa = d2r_mem_host_ptr(c->mem, scratch, D2R_FIND_DATA_SIZE);
    if (!fa) {
        d2r_FindClose(h);
        d2r_VirtualFree(c->mem, scratch, 0, D2R_MEM_RELEASE);
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return D2R_W_INVALID_HANDLE_VALUE;
    }
    uint8_t a_data[D2R_FIND_DATA_SIZE];
    memcpy(a_data, fa, sizeof a_data);
    d2r_VirtualFree(c->mem, scratch, 0, D2R_MEM_RELEASE);
    for (uint32_t i = 0; i < 44u; i++)
        d2r_store8(c->mem, a[1] + i, a_data[i], 0);
    /* A-record name offsets (44 / 304) -> W-record offsets (44 / 564) */
    static const uint16_t a_off[2] = {44u, 304u};
    static const uint16_t w_off[2] = {44u, 564u};
    static const uint16_t name_len[2] = {260u, 14u};
    for (uint32_t f = 0; f < 2; f++) {
        uint32_t n = 0;
        while (n < name_len[f] && a_data[a_off[f] + n]) n++;
        for (uint32_t i = 0; i < name_len[f]; i++) {
            uint16_t unit =
                i < n ? acp_to_wide_unit(a_data[a_off[f] + i]) : 0;
            d2r_store16(c->mem, a[1] + w_off[f] + 2u * i, unit, 0);
        }
    }
    return h;
}

/* GetFileAttributesW(lpFileName). Real contract: attributes or
 * INVALID_FILE_ATTRIBUTES with the reason in LastError. Thin wide->narrow
 * pass over the files lane's A body. */
static uint32_t sh_GetFileAttributesW(d2r_cpu *c, const uint32_t *a) {
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = wide_guest_path(c, a[0], full);
    if (err) {
        d2r_SetLastError(err);
        return D2R_INVALID_FILE_ATTRIBUTES;
    }
    return d2r_GetFileAttributesA(full);
}

/* GetTempPathW(nBufferLength, lpBuffer). Real contract: chars copied
 * (without the NUL), or the required size including the NUL when the
 * buffer is too small. Mirrors winshim's GetTempPathA answer ("C:\Temp\")
 * widened, with the same size contract. */
static uint32_t sh_GetTempPathW(d2r_cpu *c, const uint32_t *a) {
    static const char dir[] = "C:\\Temp\\";
    uint32_t len = (uint32_t)sizeof dir - 1;
    if (a[0] == 0 || a[1] == 0) return 0;
    if (a[0] <= len) return len + 1; /* required size incl NUL */
    if (!guest_ok(c->mem, a[1], 2u * (len + 1u), D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    d2r_kernel32_w_acp_to_guest_wide(c->mem, a[1], dir, len + 1u);
    return len;
}

/* GetModuleHandleW(lpModuleName). Real contract: the module handle, NULL
 * with ERROR_MOD_NOT_FOUND. Thin conversion over winshim's process-image
 * body; named-DLL lookup through the misc lane's module table is not
 * reachable from here (see docs/fleet/W_ADAPTERS.md, PROPOSAL). */
static uint32_t sh_GetModuleHandleW(d2r_cpu *c, const uint32_t *a) {
    if (a[0] == 0) return d2r_GetModuleHandleA(c->mem, NULL);
    char name[D2R_W_MAX_PATH + 1];
    int32_t n = d2r_kernel32_w_guest_wide_to_acp(c->mem, a[0],
                                                 D2R_W_MAX_PATH, name,
                                                 sizeof name);
    if (n < 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    return d2r_GetModuleHandleA(c->mem, name);
}

/* LoadLibraryW(lpLibFileName). Real contract: the module handle of an
 * already-loaded module, NULL with ERROR_MOD_NOT_FOUND otherwise (this
 * runtime never loads real DLLs). Same reachability note as
 * GetModuleHandleW: the misc lane's dyn-ref accounting is not updated. */
static uint32_t sh_LoadLibraryW(d2r_cpu *c, const uint32_t *a) {
    if (a[0] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    char name[D2R_W_MAX_PATH + 1];
    int32_t n = d2r_kernel32_w_guest_wide_to_acp(c->mem, a[0],
                                                 D2R_W_MAX_PATH, name,
                                                 sizeof name);
    if (n <= 0) {
        d2r_SetLastError(n < 0 ? D2R_ERROR_INVALID_PARAMETER
                               : D2R_ERROR_MOD_NOT_FOUND);
        return 0;
    }
    uint32_t h = d2r_GetModuleHandleA(c->mem, name);
    if (h) return h;
    d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
    return 0;
}

/* ---- date / time formatting (fixed en-US policy) ---------------------------- */

static const char *const k_months[12] = {
    "January", "February", "March", "April", "May", "June", "July",
    "August", "September", "October", "November", "December"};
static const char *const k_weekdays[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
    "Saturday"};

/* 0 = Sunday (Sakamoto's method; valid for years > 1752 in Gregorian). */
static uint32_t day_of_week(uint32_t y, uint32_t m, uint32_t d) {
    static const uint32_t t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    uint32_t yy = m < 3 ? y - 1u : y;
    return (yy + yy / 4u - yy / 100u + yy / 400u + t[m - 1u] + d) % 7u;
}

static uint32_t month_days(uint32_t y, uint32_t m) {
    static const uint8_t len[12] = {31, 28, 31, 30, 31, 30,
                                    31, 31, 30, 31, 30, 31};
    if (m == 2 && (y % 4u == 0 && (y % 100u != 0 || y % 400u == 0)))
        return 29;
    return len[m - 1u];
}

/* Days-since-epoch -> civil date (Hinnant's algorithm, public domain). */
static void civil_from_days(int64_t z, int64_t *y, unsigned *m, unsigned *d) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    int64_t yy = (int64_t)yoe + era * 400;
    unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    unsigned mp = (5u * doy + 2u) / 153u;
    *d = doy - (153u * mp + 2u) / 5u + 1u;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y = yy + (*m <= 2);
}

/* Current time as a SYSTEMTIME (guest FILETIME through an 8-byte scratch). */
static int systime_now(d2r_memory *mem, uint16_t st[8]) {
    uint32_t scratch = d2r_VirtualAlloc(mem, 0, 8,
                                        D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                        D2R_PAGE_READWRITE);
    if (!scratch) return 0;
    d2r_GetSystemTimeAsFileTime(mem, scratch);
    uint64_t ft = (uint64_t)d2r_load32(mem, scratch, 0) |
                  (uint64_t)d2r_load32(mem, scratch + 4u, 0) << 32;
    d2r_VirtualFree(mem, scratch, 0, D2R_MEM_RELEASE);
    uint64_t us = ft / 10u;
    uint64_t days = us / 86400000000ull;
    uint64_t day_us = us % 86400000000ull;
    int64_t y;
    unsigned m, d;
    civil_from_days((int64_t)days - 134774, &y, &m, &d); /* 1601 -> 1970 */
    st[0] = (uint16_t)y;
    st[1] = (uint16_t)m;
    st[2] = (uint16_t)((days + 1u) % 7u); /* 1601-01-01 was a Monday     */
    st[3] = (uint16_t)d;
    st[4] = (uint16_t)(day_us / 3600000000ull);
    st[5] = (uint16_t)((day_us / 60000000ull) % 60u);
    st[6] = (uint16_t)((day_us / 1000000ull) % 60u);
    st[7] = (uint16_t)((day_us / 1000ull) % 1000u);
    return 1;
}

/* Shared GetDateFormatA/W / GetTimeFormatA/W body. Real contract: the
 * number of TCHARs written including the NUL, or the required size when
 * cch is 0 (buffer untouched), 0 with ERROR_INSUFFICIENT_BUFFER when it
 * is too small, 0 with ERROR_INVALID_FLAGS for bad flag combinations and
 * ERROR_INVALID_PARAMETER for an invalid SYSTEMTIME. This runtime answers
 * for every locale with the fixed en-US policy of the text lane and does
 * not implement caller format pictures (lpFormat non-NULL fails). */
static uint32_t date_time(d2r_cpu *c, const uint32_t *a, int wide,
                          int is_date) {
    uint32_t flags = a[1];
    uint32_t allowed = D2R_W_LOCALE_NOUSEROVERRIDE | D2R_W_LOCALE_USE_CP_ACP;
    uint32_t sel;
    if (is_date) {
        allowed |= D2R_W_DATE_SHORTDATE | D2R_W_DATE_LONGDATE |
                   D2R_W_DATE_YEARMONTH | D2R_W_DATE_MONTHDAY;
        sel = flags & (D2R_W_DATE_SHORTDATE | D2R_W_DATE_LONGDATE |
                       D2R_W_DATE_YEARMONTH | D2R_W_DATE_MONTHDAY);
        /* more than one date flag: invalid combination */
        if ((sel & D2R_W_DATE_SHORTDATE) && (sel & ~D2R_W_DATE_SHORTDATE))
            allowed &= ~sel; /* forces the flags rejection below */
    } else {
        allowed |= D2R_W_TIME_NOMINUTESORSECONDS |
                   D2R_W_TIME_NOTIMEMARKER | D2R_W_TIME_FORCE24HOURFORMAT;
        sel = flags & (D2R_W_TIME_NOMINUTESORSECONDS |
                       D2R_W_TIME_NOTIMEMARKER |
                       D2R_W_TIME_FORCE24HOURFORMAT);
    }
    if (a[3] != 0 || (flags & ~allowed)) { /* format picture unsupported */
        d2r_SetLastError(a[3] ? D2R_ERROR_INVALID_PARAMETER
                              : D2R_W_ERROR_INVALID_FLAGS);
        return 0;
    }
    uint16_t st[8];
    if (a[2]) {
        if (!guest_ok(c->mem, a[2], 16, D2R_PROT_READ)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
        for (uint32_t i = 0; i < 8; i++)
            st[i] = d2r_load16(c->mem, a[2] + 2u * i, 0);
        if (st[1] < 1 || st[1] > 12 || st[3] < 1 ||
            st[3] > month_days(st[0], st[1]) || st[4] > 23 || st[5] > 59 ||
            st[6] > 59 || st[7] > 999) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
    } else if (!systime_now(c->mem, st)) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    char out[64];
    if (is_date) {
        uint32_t dow = day_of_week(st[0], st[1], st[3]);
        if (sel & D2R_W_DATE_LONGDATE)
            snprintf(out, sizeof out, "%s, %s %u, %u", k_weekdays[dow],
                     k_months[st[1] - 1u], st[3], st[0]);
        else if (sel & D2R_W_DATE_YEARMONTH)
            snprintf(out, sizeof out, "%s %u", k_months[st[1] - 1u], st[0]);
        else if (sel & D2R_W_DATE_MONTHDAY)
            snprintf(out, sizeof out, "%s %u", k_months[st[1] - 1u], st[3]);
        else /* DATE_SHORTDATE and the default */
            snprintf(out, sizeof out, "%u/%u/%u", st[1], st[3], st[0]);
    } else {
        char marker[4] = "";
        if (!(sel & D2R_W_TIME_NOTIMEMARKER) &&
            !(sel & D2R_W_TIME_FORCE24HOURFORMAT))
            snprintf(marker, sizeof marker, " %s",
                     st[4] < 12 ? "AM" : "PM");
        if (sel & D2R_W_TIME_NOMINUTESORSECONDS) {
            if (sel & D2R_W_TIME_FORCE24HOURFORMAT)
                snprintf(out, sizeof out, "%02u%s", st[4], marker);
            else
                snprintf(out, sizeof out, "%u%s",
                         st[4] % 12u ? (st[4] % 12u) : 12u, marker);
        } else {
            uint32_t h = sel & D2R_W_TIME_FORCE24HOURFORMAT
                             ? st[4]
                             : (st[4] % 12u ? (st[4] % 12u) : 12u);
            snprintf(out, sizeof out, sel & D2R_W_TIME_FORCE24HOURFORMAT
                                          ? "%02u:%02u:%02u"
                                          : "%u:%02u:%02u",
                     h, st[5], st[6]);
            size_t n = strlen(out);
            snprintf(out + n, sizeof out - n, "%s", marker);
        }
    }
    uint32_t need = (uint32_t)strlen(out) + 1u;
    int32_t cch = (int32_t)a[5];
    if (cch < 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (cch == 0) return need; /* query: buffer untouched (may be NULL) */
    if (a[4] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if ((uint32_t)cch < need) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    uint32_t units = need; /* chars == bytes == wide units here */
    if (!guest_ok(c->mem, a[4], wide ? 2u * units : units,
                  D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    if (wide) {
        for (uint32_t i = 0; i < need; i++)
            d2r_store16(c->mem, a[4] + 2u * i, (uint8_t)out[i], 0);
    } else {
        for (uint32_t i = 0; i < need; i++)
            d2r_store8(c->mem, a[4] + i, (uint8_t)out[i], 0);
    }
    return need;
}

static uint32_t sh_GetDateFormatA(d2r_cpu *c, const uint32_t *a) {
    return date_time(c, a, 0, 1);
}
static uint32_t sh_GetDateFormatW(d2r_cpu *c, const uint32_t *a) {
    return date_time(c, a, 1, 1);
}
static uint32_t sh_GetTimeFormatA(d2r_cpu *c, const uint32_t *a) {
    return date_time(c, a, 0, 0);
}
static uint32_t sh_GetTimeFormatW(d2r_cpu *c, const uint32_t *a) {
    return date_time(c, a, 1, 0);
}

/* ---- Toolhelp32 (honest empty snapshots) ----------------------------------- */

/* CreateToolhelp32Snapshot(dwFlags, th32ProcessID). Real contract: a
 * snapshot handle, INVALID_HANDLE_VALUE on failure (unknown flag bits,
 * flag 0, or TH32CS_SNAPPROCESS with a nonzero process id). Snapshots in
 * this runtime are valid-but-empty: every First/Next fails with
 * ERROR_NO_MORE_FILES, so a guest walker sees an empty system, which is
 * the honest answer for a single-process host sandbox. */
static uint32_t sh_CreateToolhelp32Snapshot(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t flags = a[0], pid = a[1];
    uint32_t known = D2R_W_TH32CS_SNAPHEAPLIST | D2R_W_TH32CS_SNAPPROCESS |
                     D2R_W_TH32CS_SNAPTHREAD | D2R_W_TH32CS_SNAPMODULE |
                     D2R_W_TH32CS_SNAPMODULE32 | D2R_W_TH32CS_INHERIT;
    if (!flags || (flags & ~known) ||
        ((flags & D2R_W_TH32CS_SNAPPROCESS) && pid)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_W_INVALID_HANDLE_VALUE;
    }
    pthread_mutex_lock(&g_mu);
    uint32_t slot = D2R_W_MAX_SNAPSHOTS;
    for (uint32_t i = 0; i < D2R_W_MAX_SNAPSHOTS; i++)
        if (!g_snaps[i].in_use) { slot = i; break; }
    if (slot == D2R_W_MAX_SNAPSHOTS) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return D2R_W_INVALID_HANDLE_VALUE;
    }
    snap_rec *s = &g_snaps[slot];
    s->in_use = 1;
    s->handle = D2R_W_SNAP_HANDLE_BASE + (++g_snap_counter << 8);
    s->flags = flags;
    atomic_fetch_add(&g_stat_snaps, 1);
    uint32_t h = s->handle;
    pthread_mutex_unlock(&g_mu);
    return h;
}

/* Shared First/Next body: validate the snapshot handle and the caller's
 * dwSize (real Toolhelp32 fails with ERROR_BAD_LENGTH on a wrong size,
 * ERROR_INVALID_HANDLE for a foreign handle) and report the empty
 * enumeration (ERROR_NO_MORE_FILES) without touching the structure. */
static uint32_t toolhelp_walk(d2r_cpu *c, const uint32_t *a,
                              uint32_t want_size) {
    pthread_mutex_lock(&g_mu);
    int ours = 0;
    for (uint32_t i = 0; i < D2R_W_MAX_SNAPSHOTS; i++)
        if (g_snaps[i].in_use && g_snaps[i].handle == a[0]) ours = 1;
    pthread_mutex_unlock(&g_mu);
    if (!ours) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (!guest_span_ok(a[1], 4) ||
        !guest_ok(c->mem, a[1], 4, D2R_PROT_READ | D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    uint32_t dw_size = d2r_load32(c->mem, a[1], 0);
    if (dw_size != want_size) {
        d2r_SetLastError(D2R_W_ERROR_BAD_LENGTH);
        return 0;
    }
    d2r_SetLastError(D2R_ERROR_NO_MORE_FILES);
    return 0;
}

static uint32_t sh_Process32First(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_PROCESS32_SIZE);
}
static uint32_t sh_Process32FirstW(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_PROCESS32W_SIZE);
}
static uint32_t sh_Process32Next(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_PROCESS32_SIZE);
}
static uint32_t sh_Process32NextW(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_PROCESS32W_SIZE);
}
static uint32_t sh_Thread32First(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_THREAD32_SIZE);
}
static uint32_t sh_Thread32Next(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_THREAD32_SIZE);
}
static uint32_t sh_Module32FirstW(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_MODULE32W_SIZE);
}
static uint32_t sh_Module32NextW(d2r_cpu *c, const uint32_t *a) {
    return toolhelp_walk(c, a, D2R_W_MODULE32W_SIZE);
}

/* ---- registration / introspection ------------------------------------------ */

static const d2r_kernel32_w_entry k_entries[] = {
    {K32W_DLL, "CreateFileMappingA", 6, D2R_CONV_STDCALL},
    {K32W_DLL, "CreateFileMappingW", 6, D2R_CONV_STDCALL},
    {K32W_DLL, "MapViewOfFile", 5, D2R_CONV_STDCALL},
    {K32W_DLL, "UnmapViewOfFile", 1, D2R_CONV_STDCALL},
    {K32W_DLL, "FlushViewOfFile", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "CopyFileW", 3, D2R_CONV_STDCALL},
    {K32W_DLL, "CreateDirectoryW", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "FindFirstFileW", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "GetFileAttributesW", 1, D2R_CONV_STDCALL},
    {K32W_DLL, "GetTempPathW", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "GetModuleHandleW", 1, D2R_CONV_STDCALL},
    {K32W_DLL, "LoadLibraryW", 1, D2R_CONV_STDCALL},
    {K32W_DLL, "GetDateFormatA", 6, D2R_CONV_STDCALL},
    {K32W_DLL, "GetDateFormatW", 6, D2R_CONV_STDCALL},
    {K32W_DLL, "GetTimeFormatA", 6, D2R_CONV_STDCALL},
    {K32W_DLL, "GetTimeFormatW", 6, D2R_CONV_STDCALL},
    {K32W_DLL, "CreateToolhelp32Snapshot", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Process32First", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Process32FirstW", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Process32Next", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Process32NextW", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Thread32First", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Thread32Next", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Module32FirstW", 2, D2R_CONV_STDCALL},
    {K32W_DLL, "Module32NextW", 2, D2R_CONV_STDCALL},
};
#define K32W_COUNT ((uint32_t)(sizeof k_entries / sizeof k_entries[0]))
_Static_assert(K32W_COUNT == 25, "inventory drift");

static const d2r_shim_fn k_fns[K32W_COUNT] = {
    sh_CreateFileMappingA, sh_CreateFileMappingW, sh_MapViewOfFile,
    sh_UnmapViewOfFile, sh_FlushViewOfFile, sh_CopyFileW,
    sh_CreateDirectoryW, sh_FindFirstFileW, sh_GetFileAttributesW,
    sh_GetTempPathW, sh_GetModuleHandleW, sh_LoadLibraryW,
    sh_GetDateFormatA, sh_GetDateFormatW, sh_GetTimeFormatA,
    sh_GetTimeFormatW, sh_CreateToolhelp32Snapshot, sh_Process32First,
    sh_Process32FirstW, sh_Process32Next, sh_Process32NextW,
    sh_Thread32First, sh_Thread32Next, sh_Module32FirstW,
    sh_Module32NextW,
};

const d2r_kernel32_w_entry *d2r_kernel32_w_entries(uint32_t *count) {
    if (count) *count = K32W_COUNT;
    return k_entries;
}

int d2r_register_kernel32_w(void) {
    int rc = 0;
    for (uint32_t i = 0; i < K32W_COUNT; i++)
        if (d2r_register_shim_ex(k_entries[i].dll, k_entries[i].name, k_fns[i],
                                 k_entries[i].nargs, k_entries[i].conv,
                                 "kernel32_w",
                                 "file-mapping/wide-char/Toolhelp/date seams "
                                 "for the census-MISSING rows; guarded guest "
                                 "access, failures via SetLastError",
                                 D2R_SHIM_FULL) != 0)
            rc = -1;
    d2r_kernel32_files_set_close_fallback(d2r_kernel32_w_close_handle);
    return rc;
}

static const d2r_kernel32_w_gap k_gaps[] = {
    /* The name fragments are split ("FindResource" "A") on purpose: the
     * import census counts every Win32-shaped string literal in
     * *_adapters.c as a registered binding, and these fourteen names must
     * stay honestly MISSING until a lane implements them. */
    {K32W_DLL, "CreateProcess" "W",
     "needs real host child-process creation; no shim models it"},
    {K32W_DLL, "Open" "Process",
     "needs real cross-process handles; no shim models them"},
    {K32W_DLL, "Open" "Thread",
     "needs real cross-thread handles; no shim models them"},
    {K32W_DLL, "Get" "ProcessId",
     "handle->pid query over process handles that do not exist here"},
    {K32W_DLL, "RtlCapture" "Context",
     "needs the lifted CPU context shape (cpu.c lane, control words)"},
    {K32W_DLL, "FindResource" "A",
     "needs a PE .rsrc directory walker over the loaded image; its own lane"},
    {K32W_DLL, "Load" "Resource",
     "resource data access depends on the missing .rsrc walker"},
    {K32W_DLL, "Lock" "Resource",
     "resource pointer depends on the missing .rsrc walker"},
    {K32W_DLL, "Sizeof" "Resource",
     "resource size depends on the missing .rsrc walker"},
    {K32W_DLL, "Free" "Resource",
     "resource release depends on the missing .rsrc walker"},
    {K32W_DLL, "Get" "FileTime",
     "winshim file handles carry no timestamps; files-lane follow-up"},
    {K32W_DLL, "Set" "FileTime",
     "winshim file handles carry no timestamps; files-lane follow-up"},
    {K32W_DLL, "Local" "Alloc",
     "legacy heap; clean d2r_HeapAlloc mapping left to the memory lane"},
    {K32W_DLL, "Local" "Free",
     "legacy heap; clean d2r_HeapFree mapping left to the memory lane"},
};

const d2r_kernel32_w_gap *d2r_kernel32_w_unavailable(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof k_gaps / sizeof k_gaps[0]);
    return k_gaps;
}

int d2r_kernel32_w_close_handle(uint32_t handle) {
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < D2R_W_MAX_SNAPSHOTS; i++) {
        if (g_snaps[i].in_use && g_snaps[i].handle == handle) {
            g_snaps[i].in_use = 0;
            pthread_mutex_unlock(&g_mu);
            return 1;
        }
    }
    for (uint32_t i = 0; i < D2R_W_MAX_MAPPINGS; i++) {
        if (g_maps[i].handle && !g_maps[i].handle_closed &&
            g_maps[i].handle == handle) {
            g_maps[i].handle_closed = 1;
            map_release_if_orphaned_locked(i);
            pthread_mutex_unlock(&g_mu);
            return 1;
        }
    }
    pthread_mutex_unlock(&g_mu);
    return -1; /* not ours */
}

d2r_kernel32_w_stats d2r_kernel32_w_get_stats(void) {
    d2r_kernel32_w_stats s;
    s.mappings_created = atomic_load(&g_stat_maps);
    s.views_mapped = atomic_load(&g_stat_views);
    s.flush_writebacks = atomic_load(&g_stat_flush);
    s.snapshots_created = atomic_load(&g_stat_snaps);
    s.bad_guest_pointer = atomic_load(&g_stat_badptr);
    return s;
}

void d2r_kernel32_w_reset(void) {
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < D2R_W_MAX_MAPPINGS; i++) {
        map_obj *m = &g_maps[i];
        if (!m->handle) continue;
        if (m->region && m->mem)
            d2r_VirtualFree(m->mem, m->region, 0, D2R_MEM_RELEASE);
        memset(m, 0, sizeof *m);
    }
    memset(g_views, 0, sizeof g_views);
    memset(g_snaps, 0, sizeof g_snaps);
    g_map_counter = 0;
    g_snap_counter = 0;
    pthread_mutex_unlock(&g_mu);
    atomic_store(&g_stat_maps, 0);
    atomic_store(&g_stat_views, 0);
    atomic_store(&g_stat_flush, 0);
    atomic_store(&g_stat_snaps, 0);
    atomic_store(&g_stat_badptr, 0);
}
