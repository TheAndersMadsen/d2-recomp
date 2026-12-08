/* tests/claude_wave4/kernel32_memory_test.c — KERNEL32 memory adapters
 * driven through a synthetic PE's IAT and the real dispatcher.
 *
 * Links: this file + kernel32_memory_adapters.c + winshim.c + dispatch.c +
 * cpu.c + pe_image.c + address_space.c (see KERNEL32_MEMORY.md).
 *
 * The "guest" is an in-memory PE32 importing 19 KERNEL32.dll names; every
 * call pushes its Win32 stack arguments right-to-left plus a return
 * address and enters the IAT thunk through d2r_dispatch(), exactly as a
 * lifted `call [IAT]` does. The dispatcher runs with an installed contract
 * catalogue (stack_bytes copied from metadata/win32-import-contracts.json),
 * so every binding is checked against the fixed contract, and each call
 * verifies ESP/EIP afterwards (callee popped its arguments, returned to
 * the pushed address).
 *
 * `--list` prints the registered adapters as "dll name conv bytes" for a
 * cross-check against the JSON catalogue. */
#include "d2r/kernel32_memory_adapters.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"

static int failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static int  ncpu_traps, nmem_traps;
static char last_trap[512];
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    ncpu_traps++;
    snprintf(last_trap, sizeof last_trap, "%s", what);
}
static void mem_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    nmem_traps++;
    snprintf(last_trap, sizeof last_trap, "mem %s @0x%08x w%u", info->what,
             info->addr, info->is_write);
}

/* ---- imports (index = IAT slot) ----------------------------------------- */
enum {
    I_GetProcessHeap, I_HeapCreate, I_HeapDestroy, I_HeapAlloc,
    I_HeapReAlloc, I_HeapFree, I_HeapSize, I_GlobalAlloc, I_GlobalFree,
    I_GlobalLock, I_GlobalUnlock, I_GlobalMemoryStatus, I_GetSystemInfo,
    I_VirtualAlloc, I_VirtualFree, I_VirtualProtect, I_VirtualQuery,
    I_IsBadReadPtr, I_IsBadCodePtr, N_IMPORTS
};
/* name, x86 stack bytes (catalogue facts, status "verified", stdcall) */
static const struct { const char *name; int16_t bytes; } imports[N_IMPORTS] = {
    {"GetProcessHeap", 0},  {"HeapCreate", 12},     {"HeapDestroy", 4},
    {"HeapAlloc", 12},      {"HeapReAlloc", 16},    {"HeapFree", 12},
    {"HeapSize", 12},       {"GlobalAlloc", 8},     {"GlobalFree", 4},
    {"GlobalLock", 4},      {"GlobalUnlock", 4},    {"GlobalMemoryStatus", 4},
    {"GetSystemInfo", 4},   {"VirtualAlloc", 16},   {"VirtualFree", 12},
    {"VirtualProtect", 16}, {"VirtualQuery", 12},   {"IsBadReadPtr", 8},
    {"IsBadCodePtr", 4},
};
static d2r_import_contract contracts[N_IMPORTS];

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 ------------------------ */
#define BASE  0x00400000u
#define RDATA 0x2000u
#define OFT   0x040u   /* .rdata offsets */
#define IAT   0x0A0u
#define DLLNM 0x100u
#define NAMES 0x120u
#define IAT_VA(i) (BASE + RDATA + IAT + 4u * (uint32_t)(i))

static uint8_t pe[0xE00];
static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }

static uint32_t build_pe(void) {
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 40);             /* import dir */
    static const struct { const char *n; uint32_t va, raw, rsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0x800, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;
    p32(r + 0, RDATA + OFT); p32(r + 12, RDATA + DLLNM); p32(r + 16, RDATA + IAT);
    memcpy(pe + r + DLLNM, "KERNEL32.dll", 13);
    uint32_t at = NAMES;
    for (uint32_t i = 0; i < N_IMPORTS; i++) {
        p32(r + OFT + 4 * i, RDATA + at);
        p32(r + IAT + 4 * i, RDATA + at);
        size_t n = strlen(imports[i].name) + 1;
        memcpy(pe + r + at + 2, imports[i].name, n);
        at = (at + 2u + (uint32_t)n + 1u) & ~1u;
    }
    CHECK(at <= 0x800);
    return sizeof pe;
}

/* ---- guest-side call helpers (pcodelift shape) --------------------------- */
static d2r_cpu cpu;
static d2r_memory *mem;

static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store32(c->mem, esp, v, 0);
}

/* `call [IAT slot]` with n stack dwords; checks the stdcall return. */
static uint32_t imp(int idx, int n, ...) {
    uint32_t args[8];
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n; i++) args[i] = va_arg(ap, uint32_t);
    va_end(ap);
    CHECK(4 * n == imports[idx].bytes);
    uint32_t esp0 = esp_of(&cpu);
    for (int i = n; i-- > 0;) push(&cpu, args[i]);
    uint32_t ret = 0x00401800u + 8u * (uint32_t)idx;
    push(&cpu, ret);
    uint32_t calls0 = (uint32_t)d2r_dispatch_get_stats().shim_calls;
    d2r_dispatch(&cpu, d2r_load32(mem, IAT_VA(idx), 0), ret - 6u);
    CHECK((uint32_t)d2r_dispatch_get_stats().shim_calls == calls0 + 1u);
    if (esp_of(&cpu) != esp0 ||
        (uint32_t)d2r_reg_get(&cpu, D2R_REG_EIP, 4) != ret) {
        fprintf(stderr, "FAIL stack balance after %s: esp 0x%08x want 0x%08x\n",
                imports[idx].name, esp_of(&cpu), esp0);
        failures++;
        d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp0);
    }
    return (uint32_t)d2r_reg_get(&cpu, D2R_REG_EAX, 4);
}

static uint32_t last_error(void) {
    /* read through the guest TEB, as lifted fs:[0x34] code would */
    return d2r_load32(mem, D2R_MAIN_TEB + D2R_TEB_OFF_LAST_ERROR, 0);
}
static void set_last_error(uint32_t v) {
    d2r_store32(mem, D2R_MAIN_TEB + D2R_TEB_OFF_LAST_ERROR, v, 0);
}

/* 0x401000: lifted-shape guest function
 *   h = GetProcessHeap(); p = HeapAlloc(h, HEAP_ZERO_MEMORY, 40);
 *   *(DWORD*)p = arg; HeapFree(h, 0, p); return p;          (ret 4) */
static void call_slot(d2r_cpu *c, int idx, uint32_t pc) {
    push(c, pc + 6u);
    d2r_dispatch(c, d2r_load32(c->mem, IAT_VA(idx), pc), pc);
}
static void f_00401000(d2r_cpu *c) {
    uint32_t arg = d2r_load32(c->mem, esp_of(c) + 4u, 0);
    call_slot(c, I_GetProcessHeap, 0x401000);
    uint32_t h = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    push(c, 40); push(c, D2R_HEAP_ZERO_MEMORY); push(c, h);
    call_slot(c, I_HeapAlloc, 0x401010);
    uint32_t p = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    d2r_store32(c->mem, p, arg, 0x401020);
    push(c, p); push(c, 0); push(c, h);
    call_slot(c, I_HeapFree, 0x401030);
    d2r_reg_put(c, D2R_REG_EAX, 4, p);
    uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 8u);                /* ret 4 */
}
static const d2r_target targets[] = {{0x00401000u, f_00401000}};

/* ---- sections ---------------------------------------------------------------- */

static void test_registry(void) {
    uint32_t n = 0;
    const d2r_k32mem_adapter *t = d2r_kernel32_memory_table(&n);
    CHECK(n == N_IMPORTS);
    for (uint32_t i = 0; i < n; i++) {
        int found = 0;
        for (int k = 0; k < N_IMPORTS; k++)
            if (strcmp(t[i].name, imports[k].name) == 0) {
                found = 1;
                CHECK(t[i].conv == D2R_CONV_STDCALL);
                CHECK(4u * t[i].nargs == (uint32_t)imports[k].bytes);
            }
        CHECK(found);
    }
    for (int i = 0; i < N_IMPORTS; i++) {
        char buf[200];
        d2r_dispatch_describe(d2r_load32(mem, IAT_VA(i), 0), buf, sizeof buf);
        CHECK(strstr(buf, "[shim]") != NULL && strstr(buf, imports[i].name));
    }
}

static void test_heaps(void) {
    uint32_t h = imp(I_GetProcessHeap, 0);
    CHECK(h == 0x00C00000u);
    CHECK(imp(I_GetProcessHeap, 0) == h);

    /* zeroed allocation, rounded capacity, write/read */
    uint32_t p = imp(I_HeapAlloc, 3, h, D2R_HEAP_ZERO_MEMORY, 100u);
    CHECK(p && (p & 15u) == 0);
    int zero = 1;
    for (uint32_t i = 0; i < 100; i++) zero &= d2r_load8(mem, p + i, 0) == 0;
    CHECK(zero);
    CHECK(imp(I_HeapSize, 3, h, 0u, p) == 112u);
    for (uint32_t i = 0; i < 100; i++) d2r_store8(mem, p + i, (uint8_t)(i * 7u), 0);

    /* grow (moves, preserves contents) */
    uint32_t q = imp(I_HeapReAlloc, 4, h, 0u, p, 5000u);
    CHECK(q && q != p);
    int same = 1;
    for (uint32_t i = 0; i < 100; i++) same &= d2r_load8(mem, q + i, 0) == (uint8_t)(i * 7u);
    CHECK(same);
    CHECK(imp(I_HeapSize, 3, h, 0u, q) == 5008u);
    CHECK(imp(I_HeapSize, 3, h, 0u, p) == 0xFFFFFFFFu);    /* old block freed */

    /* HEAP_REALLOC_IN_PLACE_ONLY */
    CHECK(imp(I_HeapReAlloc, 4, h, D2R_K32MEM_HEAP_REALLOC_IN_PLACE_ONLY, q,
              4000u) == q);
    set_last_error(0x1234);
    CHECK(imp(I_HeapReAlloc, 4, h, D2R_K32MEM_HEAP_REALLOC_IN_PLACE_ONLY, q,
              10000u) == 0);
    CHECK(last_error() == 0x1234);
    CHECK(imp(I_HeapSize, 3, h, 0u, q) == 5008u);          /* untouched */

    /* bad pointers */
    set_last_error(0x1234);
    CHECK(imp(I_HeapReAlloc, 4, h, 0u, 0u, 16u) == 0);
    CHECK(last_error() == 0x1234);
    /* Real allocator failure leaves both LastError and the live block. */
    CHECK(imp(I_HeapReAlloc, 4, h, 0u, q, UINT32_MAX) == 0);
    CHECK(last_error() == 0x1234);
    CHECK(imp(I_HeapSize, 3, h, 0u, q) == 5008u);
    CHECK(imp(I_HeapAlloc, 3, h, 0u, UINT32_MAX) == 0);
    CHECK(last_error() == 0x1234);
    CHECK(imp(I_HeapFree, 3, h, 0u, q) == 1);
    set_last_error(0);
    CHECK(imp(I_HeapFree, 3, h, 0u, q) == 0);               /* double free */
    CHECK(last_error() == D2R_ERROR_INVALID_PARAMETER);
    set_last_error(0x1234);
    CHECK(imp(I_HeapFree, 3, h, 0u, 0u) == 1);              /* NULL: no-op */
    CHECK(last_error() == 0x1234);

    /* private heap: create, grow past the initial span, destroy */
    uint32_t h2 = imp(I_HeapCreate, 3, 0u, 0x1000u, 0u);
    CHECK(h2 >= 0x01000000u && h2 < 0x10000000u && (h2 & 0xFFFFu) == 0);
    uint32_t blocks[40], nb = 0;
    for (uint32_t i = 0; i < 40; i++) {                 /* 40 x 16 KiB = 640 KiB */
        uint32_t b = imp(I_HeapAlloc, 3, h2, 0u, 0x4000u);
        CHECK(b != 0);
        if (!b) break;
        d2r_store32(mem, b + 0x3FFCu, 0xA5A50000u | i, 0);
        blocks[nb++] = b;
    }
    CHECK(nb == 40);
    CHECK(blocks[39] - h2 > 0x40000u);   /* grew beyond the 256 KiB default */
    int intact = 1;
    for (uint32_t i = 0; i < nb; i++)
        intact &= d2r_load32(mem, blocks[i] + 0x3FFCu, 0) == (0xA5A50000u | i);
    CHECK(intact);
    CHECK(nmem_traps == 0);
    CHECK(imp(I_HeapDestroy, 1, h2) == 1);
    CHECK(d2r_mem_is_free(mem, h2, 0x10000u));
    set_last_error(0x1234);
    CHECK(imp(I_HeapAlloc, 3, h2, 0u, 16u) == 0);           /* stale handle */
    CHECK(last_error() == 0x1234);
    set_last_error(0);
    CHECK(imp(I_HeapDestroy, 1, h2) == 0);
    CHECK(last_error() == D2R_ERROR_INVALID_HANDLE);
    set_last_error(0);
    CHECK(imp(I_HeapDestroy, 1, h) == 0);                   /* process heap */
    CHECK(last_error() == D2R_ERROR_INVALID_HANDLE);
    uint32_t r = imp(I_HeapAlloc, 3, h, 0u, 8u);
    CHECK(r != 0);
    CHECK(imp(I_HeapFree, 3, h, 0u, r) == 1);

    /* fixed-maximum heap request: reserve = max(initial, maximum) */
    uint32_t h3 = imp(I_HeapCreate, 3, D2R_HEAP_NO_SERIALIZE, 0x2000u, 0x30000u);
    CHECK(h3 != 0);
    uint32_t mbi = D2R_MAIN_ESP - 0x400u;
    CHECK(imp(I_VirtualQuery, 3, h3, mbi, 28u) == 28u);
    CHECK(d2r_load32(mem, mbi + 12, 0) == 0x30000u);        /* committed span */
    CHECK(imp(I_HeapAlloc, 3, h3, 0u, 0x20000u) != 0);
    CHECK(imp(I_HeapDestroy, 1, h3) == 1);
}

static void test_global(void) {
    uint32_t g = imp(I_GlobalAlloc, 2, D2R_GPTR, 64u);
    CHECK(g != 0);
    int zero = 1;
    for (uint32_t i = 0; i < 64; i += 4) zero &= d2r_load32(mem, g + i, 0) == 0;
    CHECK(zero);
    CHECK(imp(I_GlobalLock, 1, g) == g);
    d2r_store32(mem, g, 0xCAFEF00Du, 0);
    CHECK(imp(I_GlobalUnlock, 1, g) == 1);
    CHECK(imp(I_GlobalFree, 1, g) == 0);
    set_last_error(0);
    CHECK(imp(I_GlobalFree, 1, g) == g);                    /* already freed */
    CHECK(last_error() == D2R_ERROR_INVALID_HANDLE);
    CHECK(imp(I_GlobalFree, 1, 0u) == 0);
    uint32_t m = imp(I_GlobalAlloc, 2, D2R_GHND, 32u);      /* moveable = fixed */
    CHECK(m != 0 && imp(I_GlobalLock, 1, m) == m);
    CHECK(imp(I_GlobalFree, 1, m) == 0);
}

static void test_status(void) {
    uint32_t buf = D2R_MAIN_ESP - 0x800u;                   /* guest stack */
    for (uint32_t i = 0; i < 64; i += 4) d2r_store32(mem, buf + i, 0xEEEEEEEEu, 0);
    CHECK(imp(I_GlobalMemoryStatus, 1, buf) == 0);
    CHECK(d2r_load32(mem, buf + 0, 0) == 32u);
    CHECK(d2r_load32(mem, buf + 4, 0) == D2R_K32MEM_MEMORY_LOAD);
    CHECK(d2r_load32(mem, buf + 8, 0) == D2R_K32MEM_TOTAL_PHYS);
    CHECK(d2r_load32(mem, buf + 24, 0) == D2R_K32MEM_TOTAL_VIRTUAL);
    CHECK(d2r_load32(mem, buf + 28, 0) == D2R_K32MEM_AVAIL_VIRTUAL);
    CHECK(d2r_load32(mem, buf + 32, 0) == 0xEEEEEEEEu);     /* no overrun */

    CHECK(imp(I_GetSystemInfo, 1, buf) == 0);
    CHECK(d2r_load32(mem, buf + 4, 0) == 4096u);            /* dwPageSize */
    CHECK(d2r_load32(mem, buf + 28, 0) == 65536u);          /* granularity */
    CHECK(d2r_load32(mem, buf + 36, 0) == 0xEEEEEEEEu);
}

static void test_virtual(void) {
    const uint32_t RW = D2R_PAGE_READWRITE, RO = D2R_PAGE_READONLY;
    uint32_t mbi = D2R_MAIN_ESP - 0x400u, oldp = D2R_MAIN_ESP - 0x300u;

    uint32_t base = imp(I_VirtualAlloc, 4, 0u, 0x20000u, D2R_MEM_RESERVE, RW);
    CHECK(base && (base & 0xFFFFu) == 0);
    CHECK(!d2r_mem_is_mapped(mem, base, 0x1000u));          /* reserved only */
    CHECK(imp(I_VirtualQuery, 3, base, mbi, 28u) == 28u);
    CHECK(d2r_load32(mem, mbi + 4, 0) == base);             /* AllocationBase */
    CHECK(d2r_load32(mem, mbi + 16, 0) == D2R_MEM_RESERVE);

    CHECK(imp(I_VirtualAlloc, 4, base + 0x1000u, 0x2000u, D2R_MEM_COMMIT, RW) ==
          base + 0x1000u);
    d2r_store32(mem, base + 0x2FFCu, 0x11223344u, 0);
    CHECK(d2r_load32(mem, base + 0x2FFCu, 0) == 0x11223344u);
    CHECK(imp(I_VirtualQuery, 3, base + 0x1800u, mbi, 28u) == 28u);
    CHECK(d2r_load32(mem, mbi + 0, 0) == base + 0x1000u);   /* BaseAddress */
    CHECK(d2r_load32(mem, mbi + 12, 0) == 0x2000u);         /* RegionSize */
    CHECK(d2r_load32(mem, mbi + 16, 0) == D2R_MEM_COMMIT);
    CHECK(d2r_load32(mem, mbi + 20, 0) == RW);

    /* protection change, old value returned through the guest DWORD */
    d2r_store32(mem, oldp, 0xFFFFFFFFu, 0);
    CHECK(imp(I_VirtualProtect, 4, base + 0x1000u, 0x1000u, RO, oldp) == 1);
    CHECK(d2r_load32(mem, oldp, 0) == RW);
    CHECK(imp(I_VirtualQuery, 3, base + 0x1000u, mbi, 28u) == 28u);
    CHECK(d2r_load32(mem, mbi + 20, 0) == RO);
    CHECK(d2r_load32(mem, base + 0x1000u, 0) == 0);         /* still readable */
    nmem_traps = 0;
    d2r_store32(mem, base + 0x1000u, 1u, 0x401234u);        /* now read-only */
    CHECK(nmem_traps == 1);
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);
    nmem_traps = 0;

    /* lpflOldProtect NULL / unmapped: ERROR_NOACCESS, nothing changed */
    set_last_error(0);
    CHECK(imp(I_VirtualProtect, 4, base + 0x1000u, 0x1000u, RW, 0u) == 0);
    CHECK(last_error() == D2R_K32MEM_ERROR_NOACCESS);
    set_last_error(0);
    CHECK(imp(I_VirtualProtect, 4, base + 0x1000u, 0x1000u, RW, base) == 0);
    CHECK(last_error() == D2R_K32MEM_ERROR_NOACCESS);
    CHECK(imp(I_VirtualQuery, 3, base + 0x1000u, mbi, 28u) == 28u);
    CHECK(d2r_load32(mem, mbi + 20, 0) == RO);
    /* protecting reserved (uncommitted) pages fails */
    set_last_error(0);
    CHECK(imp(I_VirtualProtect, 4, base + 0x8000u, 0x1000u, RW, oldp) == 0);
    CHECK(last_error() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(imp(I_VirtualProtect, 4, base + 0x1000u, 0x1000u, RW, oldp) == 1);
    CHECK(d2r_load32(mem, oldp, 0) == RO);

    /* VirtualQuery argument errors */
    set_last_error(0);
    CHECK(imp(I_VirtualQuery, 3, 0x80000000u, mbi, 28u) == 0);
    CHECK(last_error() == D2R_ERROR_INVALID_PARAMETER);
    set_last_error(0);
    CHECK(imp(I_VirtualQuery, 3, base, base + 0x8000u, 28u) == 0); /* reserved buf */
    CHECK(last_error() == D2R_K32MEM_ERROR_NOACCESS);
    set_last_error(0);
    CHECK(imp(I_VirtualQuery, 3, base, mbi, 27u) == 0);
    CHECK(last_error() == D2R_ERROR_INVALID_PARAMETER);

    /* decommit + release */
    CHECK(imp(I_VirtualFree, 3, base + 0x2000u, 0x1000u, D2R_MEM_DECOMMIT) == 1);
    CHECK(!d2r_mem_is_mapped(mem, base + 0x2000u, 0x1000u));
    CHECK(imp(I_VirtualFree, 3, base, 0u, D2R_MEM_RELEASE) == 1);
    CHECK(imp(I_VirtualQuery, 3, base, mbi, 28u) == 28u);
    CHECK(d2r_load32(mem, mbi + 16, 0) == D2R_MEM_FREE);
    set_last_error(0);
    CHECK(imp(I_VirtualFree, 3, base, 0u, D2R_MEM_RELEASE) == 0);
    CHECK(last_error() == D2R_ERROR_INVALID_PARAMETER);

    /* reserve+commit in one call; bad requests */
    uint32_t b2 = imp(I_VirtualAlloc, 4, 0u, 0x10000u,
                      D2R_MEM_RESERVE | D2R_MEM_COMMIT, RW);
    CHECK(b2 && d2r_mem_is_mapped(mem, b2, 0x10000u));
    CHECK(imp(I_VirtualFree, 3, b2, 0u, D2R_MEM_RELEASE) == 1);
    /* NULL + MEM_COMMIT alone reserves implicitly (Fog pool, 0x404DD2) */
    uint32_t b3 = imp(I_VirtualAlloc, 4, 0u, 0x10000u, D2R_MEM_COMMIT, RW);
    CHECK(b3 && (b3 & 0xFFFFu) == 0 && d2r_mem_is_mapped(mem, b3, 0x10000u));
    CHECK(imp(I_VirtualFree, 3, b3, 0u, D2R_MEM_RELEASE) == 1);
    set_last_error(0);
    CHECK(imp(I_VirtualAlloc, 4, 0u, 0u, D2R_MEM_COMMIT, RW) == 0);
    CHECK(last_error() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(nmem_traps == 0);
}

static void test_isbad(void) {
    uint32_t h = imp(I_GetProcessHeap, 0);
    uint32_t p = imp(I_HeapAlloc, 3, h, 0u, 32u);
    CHECK(imp(I_IsBadReadPtr, 2, p, 32u) == 0);
    CHECK(imp(I_IsBadReadPtr, 2, 0u, 4u) == 1);
    CHECK(imp(I_IsBadReadPtr, 2, 0u, 0u) == 0);             /* ucb 0: never bad */
    CHECK(imp(I_IsBadReadPtr, 2, 0x0F000000u, 4u) == 1);    /* unmapped */
    CHECK(imp(I_IsBadReadPtr, 2, 0xFFFFFFF0u, 0x20u) == 1); /* wraps */
    CHECK(imp(I_IsBadCodePtr, 1, 0x00401000u) == 0);        /* image .text */
    CHECK(imp(I_IsBadCodePtr, 1, 0u) == 1);
    CHECK(imp(I_HeapFree, 3, h, 0u, p) == 1);
    CHECK(nmem_traps == 0);
}

static void test_wrapping_status(void) {
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    CHECK(d2r_mem_map(mem, 0, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(mem, 0xFFFFF000u, 0x1000, rw) == 0);
    for (uint32_t i = 0; i < 64; i++) d2r_store8(mem, i, 0xA5, 0);
    for (uint32_t i = 0; i < 16; i++) d2r_store8(mem, 0xFFFFFFF0u + i, 0xAA, 0);
    int before = ncpu_traps;
    imp(I_GlobalMemoryStatus, 1, 0xFFFFFFF0u);
    imp(I_GetSystemInfo, 1, 0xFFFFFFF0u);
    CHECK(ncpu_traps == before + 2);
    for (uint32_t i = 0; i < 64; i++) CHECK(d2r_load8(mem, i, 0) == 0xA5);
    for (uint32_t i = 0; i < 16; i++) CHECK(d2r_load8(mem, 0xFFFFFFF0u + i, 0) == 0xAA);
    CHECK(d2r_mem_unmap(mem, 0, 0x1000) == 0);
    CHECK(d2r_mem_unmap(mem, 0xFFFFF000u, 0x1000) == 0);
    ncpu_traps = 0;
}

static void test_contract_enforced(void) {
    /* a disagreeing registration is refused at bind time by the catalogue */
    uint32_t n;
    const d2r_k32mem_adapter *t = d2r_kernel32_memory_table(&n);
    const d2r_k32mem_adapter *ha = NULL;
    for (uint32_t i = 0; i < n; i++)
        if (strcmp(t[i].name, "HeapAlloc") == 0) ha = &t[i];
    CHECK(ha != NULL);
    if (!ha) return;
    CHECK(d2r_register_shim("KERNEL32.dll", "HeapAlloc", ha->fn, 2,
                            D2R_CONV_STDCALL) == 0);
    ncpu_traps = 0;
    uint32_t esp0 = esp_of(&cpu);
    push(&cpu, 16); push(&cpu, 0); push(&cpu, 0x00C00000u); push(&cpu, 0x401900u);
    d2r_dispatch(&cpu, d2r_load32(mem, IAT_VA(I_HeapAlloc), 0), 0x4018FAu);
    CHECK(ncpu_traps == 1 &&
          strstr(last_trap, "contract is stdcall/12 bytes but the shim is "
                            "registered stdcall/2"));
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp0);
    CHECK(d2r_register_kernel32_memory() == 0);              /* restore */
    ncpu_traps = 0;
    CHECK(imp(I_GetProcessHeap, 0) == 0x00C00000u);
    uint32_t p = imp(I_HeapAlloc, 3, 0x00C00000u, 0u, 16u);
    CHECK(p != 0 && imp(I_HeapFree, 3, 0x00C00000u, 0u, p) == 1);
    CHECK(ncpu_traps == 0);
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--list") == 0) {
        uint32_t n;
        const d2r_k32mem_adapter *t = d2r_kernel32_memory_table(&n);
        for (uint32_t i = 0; i < n; i++)
            printf("%s %s %s %u\n", t[i].dll, t[i].name,
                   t[i].conv == D2R_CONV_STDCALL ? "stdcall" : "cdecl",
                   4u * t[i].nargs);
        return 0;
    }

    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_mem_set_trap(mem, mem_trap, NULL);
    uint32_t len = build_pe();
    d2r_pe_image *img = NULL;
    int lrc = d2r_pe_load(mem, pe, len, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == N_IMPORTS);

    /* process setup, in the documented order, before guest execution */
    d2r_dispatch_init(mem, targets, 1);
    CHECK(d2r_dispatch_add_image(img) == 0);
    for (int i = 0; i < N_IMPORTS; i++) {
        contracts[i].dll = "kernel32.dll";
        contracts[i].name = imports[i].name;
        contracts[i].conv = D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = imports[i].bytes;
    }
    d2r_dispatch_set_contracts(contracts, N_IMPORTS);
    CHECK(d2r_register_kernel32_memory() == 0);
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);
    CHECK(d2r_teb_current()->self == D2R_MAIN_TEB);

    test_registry();
    test_heaps();
    test_global();
    test_status();
    test_virtual();
    test_isbad();

    /* a lifted-shape guest function chaining three imports, entered through
     * d2r_call_guest (traps on any stack imbalance) */
    ncpu_traps = 0;
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    uint32_t arg = 0x5EED5EEDu;
    uint32_t p = d2r_call_guest(&cpu, 0x00401000u, &arg, 1);
    CHECK(p >= 0x00C00000u && p < 0x01000000u);
    CHECK(esp_of(&cpu) == D2R_MAIN_ESP);
    CHECK(ncpu_traps == 0);

    test_wrapping_status();
    test_contract_enforced();

    CHECK(ncpu_traps == 0 && nmem_traps == 0);
    d2r_dispatch_stats st = d2r_dispatch_get_stats();
    d2r_registry_reset();
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    d2r_pe_destroy(img);
    cpu.mem = NULL;
    CHECK(d2r_mem_destroy(mem) == 0);
    if (failures) {
        fprintf(stderr, "kernel32_memory adapters: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("kernel32_memory adapters: PASS (%llu shim calls, %u imports)\n",
           (unsigned long long)st.shim_calls, (unsigned)N_IMPORTS);
    return 0;
}
