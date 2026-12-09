/* d2r/kernel32_memory_adapters.c — KERNEL32 memory-family import adapters.
 * See include/d2r/kernel32_memory_adapters.h and
 * docs/reversing/adapters/KERNEL32_MEMORY.md.
 *
 * Each adapter is a d2r_shim_fn: args[i] is the i-th stack dword of the
 * Win32 prototype (all __stdcall, the dispatcher pops nargs*4 bytes). The
 * guest address space is the calling context's arena (c->mem). Adapters
 * only marshal and apply Win32 conventions the raw winshim body does not
 * already apply; allocation policy lives in winshim.c. */
#include "d2r/kernel32_memory_adapters.h"

#include <stdatomic.h>
#include <stddef.h>

#include "d2r/winshim.h"

#define K32 "KERNEL32.dll"

static _Atomic(d2r_vfree_release_hook_fn) g_vfree_release_hook;

/* 1 when [addr, addr+len) is mapped and readable (len 0: trivially). The
 * address space exposes no write-permission query, so write targets are
 * validated with the same check (see KERNEL32_MEMORY.md, gaps). */
static int guest_range_ok(d2r_memory *mem, uint32_t addr, uint32_t len) {
    if (!mem) return 0;
    if (len == 0) return 1;
    if ((uint64_t)addr + len > 0x100000000ull) return 0;
    return d2r_mem_host_ptr(mem, addr, len) != NULL;
}

static void put32(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store32(mem, addr, v, 0xFFFFFFFCu); /* winshim's shim marker pc */
}

/* ---- heaps ---------------------------------------------------------------- */

/* HANDLE GetProcessHeap(void) */
static uint32_t a_GetProcessHeap(d2r_cpu *c, const uint32_t *a) {
    (void)a;
    return d2r_GetProcessHeap(c->mem);
}

/* HANDLE HeapCreate(DWORD flOptions, SIZE_T dwInitialSize,
 *                   SIZE_T dwMaximumSize)
 * flOptions (HEAP_NO_SERIALIZE / HEAP_GENERATE_EXCEPTIONS /
 * HEAP_CREATE_ENABLE_EXECUTE) is accepted and ignored: every shim heap is
 * serialized by the shim lock and never raises. The raw shim carves a
 * growable 64 KiB-aligned span of max(initial, maximum) bytes (0 → its
 * 256 KiB default); a nonzero maximum is therefore not a hard cap. */
static uint32_t a_HeapCreate(d2r_cpu *c, const uint32_t *a) {
    uint32_t initial = a[1], maximum = a[2];
    uint32_t reserve = maximum > initial ? maximum : initial;
    return d2r_HeapCreate(c->mem, 0, reserve);
}

/* BOOL HeapDestroy(HANDLE hHeap) — the process heap is never destroyed. */
static uint32_t a_HeapDestroy(d2r_cpu *c, const uint32_t *a) {
    uint32_t heap = a[0];
    if (heap == 0 || heap == d2r_GetProcessHeap(c->mem)) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (!d2r_HeapDestroy(c->mem, heap)) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    return 1;
}

/* HeapAlloc does not set LastError. Preserve it across the raw shim, which
 * uses ERROR_NOT_ENOUGH_MEMORY internally for native callers. */
static uint32_t a_HeapAlloc(d2r_cpu *c, const uint32_t *a) {
    uint32_t saved_error = d2r_GetLastError();
    uint32_t rc = d2r_HeapAlloc(c->mem, a[0], a[1], a[2]);
    d2r_SetLastError(saved_error);
    return rc;
}

/* LPVOID HeapReAlloc(HANDLE hHeap, DWORD dwFlags, LPVOID lpMem,
 *                    SIZE_T dwBytes) */
static uint32_t a_HeapReAlloc(d2r_cpu *c, const uint32_t *a) {
    uint32_t saved_error = d2r_GetLastError();
    uint32_t heap = a[0], flags = a[1], ptr = a[2], bytes = a[3];
    uint32_t cap = ptr ? d2r_HeapSize(c->mem, heap, 0, ptr) : 0xFFFFFFFFu;
    d2r_SetLastError(saved_error);
    if (cap == 0xFFFFFFFFu) {            /* NULL / foreign / freed block */
        return 0;
    }
    if (flags & D2R_K32MEM_HEAP_REALLOC_IN_PLACE_ONLY) {
        if (bytes <= cap) return ptr;    /* fits the existing block */
        return 0;
    }
    uint32_t rc = d2r_HeapReAlloc(c->mem, heap, flags, ptr, bytes);
    d2r_SetLastError(saved_error);       /* HeapReAlloc also has no LastError */
    return rc;
}

/* BOOL HeapFree(HANDLE hHeap, DWORD dwFlags, LPVOID lpMem) — NULL is a
 * successful no-op, a bad block fails with ERROR_INVALID_PARAMETER. */
static uint32_t a_HeapFree(d2r_cpu *c, const uint32_t *a) {
    if (a[2] == 0) return 1;
    if (!d2r_HeapFree(c->mem, a[0], a[1], a[2])) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    return 1;
}

/* SIZE_T HeapSize(HANDLE hHeap, DWORD dwFlags, LPCVOID lpMem) — (SIZE_T)-1
 * on failure; the size is the block's 16-byte-rounded capacity. */
static uint32_t a_HeapSize(d2r_cpu *c, const uint32_t *a) {
    uint32_t rc = d2r_HeapSize(c->mem, a[0], a[1], a[2]);
    if (rc == 0xFFFFFFFFu) d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    return rc;
}

/* ---- Global* (GMEM_FIXED semantics on the process heap) ------------------- */

/* HGLOBAL GlobalAlloc(UINT uFlags, SIZE_T dwBytes) */
static uint32_t a_GlobalAlloc(d2r_cpu *c, const uint32_t *a) {
    uint32_t rc = d2r_GlobalAlloc(c->mem, a[0], a[1]);
    if (!rc) d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
    return rc;
}

/* HGLOBAL GlobalFree(HGLOBAL hMem) — NULL on success, hMem on failure. */
static uint32_t a_GlobalFree(d2r_cpu *c, const uint32_t *a) {
    if (a[0] == 0) return 0;
    uint32_t rc = d2r_GlobalFree(c->mem, a[0]);
    if (rc) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return rc;
}

/* LPVOID GlobalLock(HGLOBAL hMem) — identity for fixed blocks. */
static uint32_t a_GlobalLock(d2r_cpu *c, const uint32_t *a) {
    return d2r_GlobalLock(c->mem, a[0]);
}

/* BOOL GlobalUnlock(HGLOBAL hMem) */
static uint32_t a_GlobalUnlock(d2r_cpu *c, const uint32_t *a) {
    return (uint32_t)d2r_GlobalUnlock(c->mem, a[0]);
}

/* VOID GlobalMemoryStatus(LPMEMORYSTATUS lpBuffer) — fills the 32-byte x86
 * MEMORYSTATUS (dwLength included) with fixed synthetic values. A bad
 * pointer faults through the guarded stores, like the Win32 access
 * violation would. */
static uint32_t a_GlobalMemoryStatus(d2r_cpu *c, const uint32_t *a) {
    uint32_t p = a[0];
    if ((uint64_t)p + D2R_K32MEM_STATUS_SIZE > 0x100000000ull) {
        d2r_trap("GlobalMemoryStatus buffer crosses the guest address boundary", 0xFFFFFFFCu);
        return 0;
    }
    static const uint32_t v[8] = {
        D2R_K32MEM_STATUS_SIZE,    D2R_K32MEM_MEMORY_LOAD,
        D2R_K32MEM_TOTAL_PHYS,     D2R_K32MEM_AVAIL_PHYS,
        D2R_K32MEM_TOTAL_PAGEFILE, D2R_K32MEM_AVAIL_PAGEFILE,
        D2R_K32MEM_TOTAL_VIRTUAL,  D2R_K32MEM_AVAIL_VIRTUAL,
    };
    for (uint32_t i = 0; i < 8; i++) put32(c->mem, p + 4u * i, v[i]);
    return 0;
}

/* VOID GetSystemInfo(LPSYSTEM_INFO lpSystemInfo) — 36-byte x86 layout,
 * 4 KiB pages, 64 KiB allocation granularity (raw shim). */
static uint32_t a_GetSystemInfo(d2r_cpu *c, const uint32_t *a) {
    if ((uint64_t)a[0] + 36u > 0x100000000ull) {
        d2r_trap("GetSystemInfo buffer crosses the guest address boundary", 0xFFFFFFFCu);
        return 0;
    }
    d2r_GetSystemInfo(c->mem, a[0]);
    return 0;
}

/* ---- Virtual* ------------------------------------------------------------- */

/* LPVOID VirtualAlloc(LPVOID lpAddress, SIZE_T dwSize,
 *                     DWORD flAllocationType, DWORD flProtect) */
static uint32_t a_VirtualAlloc(d2r_cpu *c, const uint32_t *a) {
    return d2r_VirtualAlloc(c->mem, a[0], a[1], a[2], a[3]);
}

/* BOOL VirtualFree(LPVOID lpAddress, SIZE_T dwSize, DWORD dwFreeType) */
static uint32_t a_VirtualFree(d2r_cpu *c, const uint32_t *a) {
    int ok = d2r_VirtualFree(c->mem, a[0], a[1], a[2]);
    if (ok && (a[2] & 0x8000u)) {
        d2r_vfree_release_hook_fn fn =
            atomic_load_explicit(&g_vfree_release_hook, memory_order_acquire);
        if (fn) fn(c->mem, a[0]);
    }
    return (uint32_t)ok;
}

/* BOOL VirtualProtect(LPVOID lpAddress, SIZE_T dwSize, DWORD flNewProtect,
 *                     PDWORD lpflOldProtect) — lpflOldProtect must be a
 * valid DWORD: NULL/unmapped fails with ERROR_NOACCESS before any change. */
static uint32_t a_VirtualProtect(d2r_cpu *c, const uint32_t *a) {
    uint32_t old = a[3];
    if (old == 0 || !guest_range_ok(c->mem, old, 4)) {
        d2r_SetLastError(D2R_K32MEM_ERROR_NOACCESS);
        return 0;
    }
    return (uint32_t)d2r_VirtualProtect(c->mem, a[0], a[1], a[2], old);
}

/* SIZE_T VirtualQuery(LPCVOID lpAddress, PMEMORY_BASIC_INFORMATION lpBuffer,
 *                     SIZE_T dwLength) — 28 or 0. */
static uint32_t a_VirtualQuery(d2r_cpu *c, const uint32_t *a) {
    uint32_t addr = a[0], buf = a[1], len = a[2];
    if (addr > D2R_K32MEM_MAX_APP_ADDRESS) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (len >= D2R_MBI_SIZE && !guest_range_ok(c->mem, buf, D2R_MBI_SIZE)) {
        d2r_SetLastError(D2R_K32MEM_ERROR_NOACCESS);
        return 0;
    }
    return (uint32_t)d2r_VirtualQuery(c->mem, addr, buf, len);
}

/* ---- IsBad*Ptr --------------------------------------------------------------- */

/* BOOL IsBadReadPtr(const VOID *lp, UINT_PTR ucb) — ucb 0 is never bad;
 * otherwise bad unless every byte is mapped readable in the arena. */
static uint32_t a_IsBadReadPtr(d2r_cpu *c, const uint32_t *a) {
    if (a[1] == 0) return 0;
    return guest_range_ok(c->mem, a[0], a[1]) ? 0u : 1u;
}

/* BOOL IsBadCodePtr(FARPROC lpfn) — readable byte at lpfn. */
static uint32_t a_IsBadCodePtr(d2r_cpu *c, const uint32_t *a) {
    return guest_range_ok(c->mem, a[0], 1) ? 0u : 1u;
}

/* ---- table / registration ------------------------------------------------ */

static const d2r_k32mem_adapter g_table[] = {
    {K32, "GetProcessHeap",     a_GetProcessHeap,     0, D2R_CONV_STDCALL},
    {K32, "HeapCreate",         a_HeapCreate,         3, D2R_CONV_STDCALL},
    {K32, "HeapDestroy",        a_HeapDestroy,        1, D2R_CONV_STDCALL},
    {K32, "HeapAlloc",          a_HeapAlloc,          3, D2R_CONV_STDCALL},
    {K32, "HeapReAlloc",        a_HeapReAlloc,        4, D2R_CONV_STDCALL},
    {K32, "HeapFree",           a_HeapFree,           3, D2R_CONV_STDCALL},
    {K32, "HeapSize",           a_HeapSize,           3, D2R_CONV_STDCALL},
    {K32, "GlobalAlloc",        a_GlobalAlloc,        2, D2R_CONV_STDCALL},
    {K32, "GlobalFree",         a_GlobalFree,         1, D2R_CONV_STDCALL},
    {K32, "GlobalLock",         a_GlobalLock,         1, D2R_CONV_STDCALL},
    {K32, "GlobalUnlock",       a_GlobalUnlock,       1, D2R_CONV_STDCALL},
    {K32, "GlobalMemoryStatus", a_GlobalMemoryStatus, 1, D2R_CONV_STDCALL},
    {K32, "GetSystemInfo",      a_GetSystemInfo,      1, D2R_CONV_STDCALL},
    {K32, "VirtualAlloc",       a_VirtualAlloc,       4, D2R_CONV_STDCALL},
    {K32, "VirtualFree",        a_VirtualFree,        3, D2R_CONV_STDCALL},
    {K32, "VirtualProtect",     a_VirtualProtect,     4, D2R_CONV_STDCALL},
    {K32, "VirtualQuery",       a_VirtualQuery,       3, D2R_CONV_STDCALL},
    {K32, "IsBadReadPtr",       a_IsBadReadPtr,       2, D2R_CONV_STDCALL},
    {K32, "IsBadCodePtr",       a_IsBadCodePtr,       1, D2R_CONV_STDCALL},
};

const d2r_k32mem_adapter *d2r_kernel32_memory_table(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof g_table / sizeof g_table[0]);
    return g_table;
}

int d2r_register_kernel32_memory(void) {
    for (size_t i = 0; i < sizeof g_table / sizeof g_table[0]; i++) {
        const d2r_k32mem_adapter *e = &g_table[i];
        if (d2r_register_shim_ex(e->dll, e->name, e->fn, e->nargs, e->conv,
                                 "kernel32_memory",
                                 "guest-ABI marshaling over the winshim "
                                 "heap/VirtualAlloc state; Win32 return/"
                                 "LastError conventions per "
                                 "KERNEL32_MEMORY.md",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    }
    return 0;
}

void d2r_kernel32_memory_set_release_hook(d2r_vfree_release_hook_fn fn) {
    atomic_store_explicit(&g_vfree_release_hook, fn, memory_order_release);
}
