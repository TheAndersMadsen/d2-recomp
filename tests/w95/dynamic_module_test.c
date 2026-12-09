/* tests/w95/dynamic_module_test.c — tests for VirtualAlloc-relocated `.mod`
 * SHA-256 gating, dispatch, nested d2r_mod_base save/restore, MEM_DECOMMIT vs
 * MEM_RELEASE, and arena cleanup (runtime/include/d2r/dynamic_module.h).
 *
 * Uses only synthetic `.mod` images built in-memory (no Blizzard bytes). */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/dynamic_module.h"
#include "d2r/kernel32_diag_adapters.h"
#include "d2r/kernel32_memory_adapters.h"
#include "d2r/sha256.h"
#include "d2r/winshim.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond) do {                                                     \
    if (cond) {                                                              \
        g_pass++;                                                            \
    } else {                                                                 \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        g_fail++;                                                            \
    }                                                                        \
} while (0)

#define CANON_BASE 0x12000000u
#define MOD_SIZE   0x3000u

static void put16(uint8_t *b, uint32_t off, uint16_t v) {
    b[off + 0] = (uint8_t)(v & 0xFFu);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put32(uint8_t *b, uint32_t off, uint32_t v) {
    b[off + 0] = (uint8_t)(v & 0xFFu);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFFu);
    b[off + 2] = (uint8_t)((v >> 16) & 0xFFu);
    b[off + 3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t get32(const uint8_t *b, uint32_t off) {
    return (uint32_t)b[off] | ((uint32_t)b[off + 1] << 8) |
           ((uint32_t)b[off + 2] << 16) | ((uint32_t)b[off + 3] << 24);
}

/* Trap recovery helper */
static jmp_buf g_trap_jmp;
static int g_trap_armed = 0;
static int g_trap_count = 0;
static void test_trap_hook(const char *what, uint32_t pc, void *user) {
    (void)what;
    (void)pc;
    (void)user;
    g_trap_count++;
    if (g_trap_armed) longjmp(g_trap_jmp, 1);
}

/* Lifted synthetic functions */
static uint32_t g_nested_observed_base = 0;
static uint32_t g_static_observed_base = 0xDEADBEEFu;

static void fn_static_cb(d2r_cpu *c) {
    g_static_observed_base = d2r_mod_base(c);
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4u);
    uint32_t ret = (uint32_t)d2r_load(c->mem, esp, 4u, 0x00401000u);
    d2r_reg_put(c, D2R_REG_EAX, 4u, 0x11223344u);
    d2r_reg_put(c, D2R_REG_EIP, 4u, ret);
    d2r_reg_put(c, D2R_REG_ESP, 4u, esp + 4u);
}

static void fn_mod_helper(d2r_cpu *c) {
    g_nested_observed_base = d2r_mod_base(c);
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4u);
    uint32_t ret = (uint32_t)d2r_load(c->mem, esp, 4u, 0x12001050u);
    /* Write live_base + 0x2010 using d2r_mod_base */
    d2r_store(c->mem, d2r_mod_base(c) + 0x2010u, 4u, 0xCAFEBABEu, 0x12001054u);
    d2r_reg_put(c, D2R_REG_EAX, 4u, d2r_mod_base(c) + 0x2000u);
    d2r_reg_put(c, D2R_REG_EIP, 4u, ret);
    d2r_reg_put(c, D2R_REG_ESP, 4u, esp + 4u);
}

static void fn_mod_entry(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4u);
    uint32_t cb_va = (uint32_t)d2r_load(c->mem, esp + 4u, 4u, 0x12001000u);
    uint32_t base = d2r_mod_base(c);

    /* Call nested helper via d2r_dispatch at base + 0x1050 */
    uint32_t ret1 = base + 0x1020u;
    esp -= 4u;
    d2r_store(c->mem, esp, 4u, ret1, 0x12001010u);
    d2r_reg_put(c, D2R_REG_ESP, 4u, esp);
    d2r_dispatch(c, base + 0x1050u, 0x12001010u);
    esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4u);
    uint32_t helper_eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4u);

    /* Verify d2r_mod_base is STILL `base` after returning from helper */
    uint32_t base_after_helper = d2r_mod_base(c);

    /* Call optional guest callback in main image (0x00401000) */
    if (cb_va) {
        esp -= 4u;
        d2r_store(c->mem, esp, 4u, base + 0x1030u, 0x12001024u);
        d2r_reg_put(c, D2R_REG_ESP, 4u, esp);
        d2r_dispatch(c, cb_va, 0x12001024u);
        esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4u);
    }

    /* Check d2r_mod_base restored after callback returned */
    uint32_t base_after_cb = d2r_mod_base(c);
    d2r_store(c->mem, base + 0x2014u, 4u,
              (base_after_helper == base && base_after_cb == base) ? helper_eax : 0u,
              0x12001038u);

    /* Return (stdcall/1 arg) */
    uint32_t caller_ret = (uint32_t)d2r_load(c->mem, esp, 4u, 0x12001040u);
    d2r_reg_put(c, D2R_REG_EAX, 4u, d2r_mod_base(c));
    d2r_reg_put(c, D2R_REG_EIP, 4u, caller_ret);
    d2r_reg_put(c, D2R_REG_ESP, 4u, esp + 8u);
}

static const d2r_target g_static_targets[] = {
    {0x00401000u, fn_static_cb},
};

static const d2r_target g_mod_targets[] = {
    {CANON_BASE + 0x1000u, fn_mod_entry},
    {CANON_BASE + 0x1050u, fn_mod_helper},
};

/* Build a synthetic un-relocated canonical `.mod` mapped image in out[MOD_SIZE].
 * Reloc 0 @ 0x1004 (+0x2000), reloc 1 @ 0x2004 (+0x1050, encoded with 4B high-bit
 * form if use_long_reloc != 0). Import 0: KERNEL32.dll -> IAT @ 0x2200 {0x2220, 0}. */
static void build_canon_mod(uint8_t out[MOD_SIZE], uint32_t iat_canon_val) {
    memset(out, 0, MOD_SIZE);
    put32(out, 0u, MOD_SIZE); /* mapped_size */
    put32(out, 4u, 0x1000u);  /* entry info */
    put32(out, 8u, 0x2800u);  /* reloc_rva */
    put32(out, 12u, 2u);      /* reloc_count */
    put32(out, 16u, 0x2100u); /* export_rva */
    put32(out, 20u, 1u);      /* export_count */
    put32(out, 24u, 1u);      /* export_base */
    put32(out, 28u, 0x2180u); /* import_rva */
    put32(out, 32u, 1u);      /* import_count */
    put32(out, 36u, 2u);      /* sec_count */

    /* reloc targets */
    put32(out, 0x1004u, 0x2000u);
    put32(out, 0x2004u, 0x1050u);

    /* reloc stream at 0x2800:
     * entry 0: 2-byte delta = 0x1004
     * entry 1: 4-byte high-bit = 0x80002004 */
    out[0x2800u] = 0x10u;
    out[0x2801u] = 0x04u;
    out[0x2802u] = 0x80u;
    out[0x2803u] = 0x00u;
    out[0x2804u] = 0x20u;
    out[0x2805u] = 0x04u;

    /* import directory at 0x2180: dll @ 0x2190, iat @ 0x2200 */
    put32(out, 0x2180u, 0x2190u);
    put32(out, 0x2184u, 0x2200u);
    memcpy(out + 0x2190u, "KERNEL32.dll", 13u);
    put32(out, 0x2200u, iat_canon_val);
    put32(out, 0x2204u, 0u);
}

static void map_and_flush_mod(d2r_cpu *c, d2r_memory *mem, uint32_t live_base,
                              const uint8_t canon[MOD_SIZE],
                              uint32_t live_iat_val, int flip_bit) {
    uint8_t buf[MOD_SIZE];
    memcpy(buf, canon, MOD_SIZE);
    /* Simulate Game.exe applying relocations + writing resolved IAT thunk +
     * optional 1-bit tamper. */
    put32(buf, 0x1004u, get32(buf, 0x1004u) + live_base);
    put32(buf, 0x2004u, get32(buf, 0x2004u) + live_base);
    put32(buf, 0x2200u, live_iat_val);
    if (flip_bit) buf[0x1234u] ^= 0x01u;

    d2r_storebuf(mem, live_base, buf, MOD_SIZE, 0u);
    /* Guest calls FlushInstructionCache(GetCurrentProcess(), live_base + 0x1000, 0x800) */
    uint32_t args[3] = {0xFFFFFFFFu, live_base + 0x1000u, 0x800u};
    /* Look up FlushInstructionCache shim via Virtual/winshim -> call via guest stack */
    /* Simpler: call the FlushInstructionCache thunk through d2r_call_guest_ex is tested
     * when thunk is resolved; here we invoke through d2r_dispatch on an IAT thunk or
     * directly test kernel32_diag thunk in real PE. Let's call via IAT thunk 0xFFF00000! */
    (void)args;
    (void)c;
}

static uint32_t guest_FlushInstructionCache(d2r_cpu *c, uint32_t thunk_va,
                                            uint32_t addr, uint32_t size) {
    const uint32_t args[3] = {0xFFFFFFFFu, addr, size};
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(c, thunk_va, args, 3u, &eax) == D2R_GUEST_RETURNED);
    return eax;
}

static uint32_t guest_VirtualAlloc(d2r_cpu *c, uint32_t thunk_va,
                                   uint32_t size) {
    const uint32_t args[4] = {0u, size, 0x3000u /*MEM_COMMIT|RESERVE*/, 0x04u};
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(c, thunk_va, args, 4u, &eax) == D2R_GUEST_RETURNED);
    return eax;
}

static uint32_t guest_VirtualFree(d2r_cpu *c, uint32_t thunk_va,
                                  uint32_t addr, uint32_t size, uint32_t type) {
    const uint32_t args[3] = {addr, size, type};
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(c, thunk_va, args, 3u, &eax) == D2R_GUEST_RETURNED);
    return eax;
}

/* Minimal PE32 image with VirtualAlloc, VirtualFree, FlushInstructionCache IAT */
static uint32_t build_host_pe(uint8_t *buf, size_t cap) {
    const uint32_t total = 0x1600u;
    if (cap < total) return 0;
    memset(buf, 0, total);
    buf[0] = 'M'; buf[1] = 'Z';
    put32(buf, 0x3Cu, 0x40u);
    memcpy(buf + 0x40u, "PE\0\0", 4u);
    uint32_t coff = 0x44u, opt = coff + 20u, sect = opt + 224u;
    put16(buf, coff + 0u, 0x014Cu); /* i386 */
    put16(buf, coff + 2u, 2u);      /* NumberOfSections */
    put16(buf, coff + 16u, 224u);   /* SizeOfOptionalHeader */
    put16(buf, coff + 18u, 0x0102u); /* EXECUTABLE_IMAGE */

    put16(buf, opt + 0u, 0x010Bu);  /* PE32 */
    put32(buf, opt + 16u, 0x1000u); /* AddressOfEntryPoint */
    put32(buf, opt + 28u, 0x00400000u); /* ImageBase */
    put32(buf, opt + 32u, 0x1000u);
    put32(buf, opt + 36u, 0x200u);
    put16(buf, opt + 40u, 4u);
    put16(buf, opt + 48u, 4u);
    put32(buf, opt + 56u, 0x3000u); /* SizeOfImage */
    put32(buf, opt + 60u, 0x400u);
    put16(buf, opt + 68u, 3u);      /* Subsystem: CUI */
    put32(buf, opt + 92u, 16u);
    put32(buf, opt + 96u + 8u, 0x2000u); /* Import dir RVA */
    put32(buf, opt + 96u + 12u, 40u);

    memcpy(buf + sect, ".text\0\0\0", 8u);
    put32(buf, sect + 8u, 0x1000u); put32(buf, sect + 12u, 0x1000u);
    put32(buf, sect + 16u, 0x200u); put32(buf, sect + 20u, 0x400u);
    put32(buf, sect + 36u, 0x60000020u);
    buf[0x400u] = 0xC3u;

    uint32_t s1 = sect + 40u;
    memcpy(buf + s1, ".rdata\0\0", 8u);
    put32(buf, s1 + 8u, 0x1000u); put32(buf, s1 + 12u, 0x2000u);
    put32(buf, s1 + 16u, 0x1000u); put32(buf, s1 + 20u, 0x600u);
    put32(buf, s1 + 36u, 0x40000040u);

    uint32_t r = 0x600u; /* RVA 0x2000 */
    put32(buf, r + 0u, 0x2100u); /* OriginalFirstThunk */
    put32(buf, r + 12u, 0x2200u); /* Name RVA */
    put32(buf, r + 16u, 0x2180u); /* FirstThunk */
    memcpy(buf + r + 0x200u, "KERNEL32.dll", 13u);

    static const char *const k_imps[] = {
        "VirtualAlloc", "VirtualFree", "FlushInstructionCache"
    };
    for (uint32_t i = 0; i < 3u; i++) {
        uint32_t h_rva = 0x2220u + i * 0x20u;
        put32(buf, r + 0x100u + i * 4u, h_rva);
        put32(buf, r + 0x180u + i * 4u, h_rva);
        memcpy(buf + r + (h_rva - 0x2000u) + 2u, k_imps[i], strlen(k_imps[i]) + 1u);
    }
    return total;
}

static void sha256_hex(const uint8_t *buf, size_t len, char out[65]) {
    uint8_t d[32];
    static const char hex[] = "0123456789abcdef";
    d2r_sha256(buf, len, d);
    for (int i = 0; i < 32; i++) {
        out[2 * i] = hex[(d[i] >> 4) & 0xFu];
        out[2 * i + 1] = hex[d[i] & 0xFu];
    }
    out[64] = '\0';
}

int main(void) {
    uint8_t canon[MOD_SIZE];
    build_canon_mod(canon, 0u); /* zeroed IAT -> canonical digest */
    char sha_hex[65];
    sha256_hex(canon, MOD_SIZE, sha_hex);

    uint8_t pe_bytes[0x1600];
    uint32_t pe_len = build_host_pe(pe_bytes, sizeof pe_bytes);
    CHECK(pe_len == sizeof pe_bytes);

    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_pe_image *img = NULL;
    CHECK(d2r_pe_load(mem, pe_bytes, pe_len, 0u, &img) == 0 && img != NULL);
    if (!img) {
        fprintf(stderr, "pe_load failed: %s\n", d2r_pe_last_error());
        return 1;
    }
    CHECK(d2r_pe_thunk_count(img) == 3u);
    uint32_t va_alloc = d2r_pe_thunk_at(img, 0u)->thunk_addr;
    uint32_t va_free  = d2r_pe_thunk_at(img, 1u)->thunk_addr;
    uint32_t va_flush = d2r_pe_thunk_at(img, 2u)->thunk_addr;

    d2r_dispatch_init(mem, g_static_targets, 1u);
    CHECK(d2r_dispatch_add_image(img) == 0);
    CHECK(d2r_register_kernel32_memory() == 0);
    CHECK(d2r_register_kernel32_diag() == 0);

    d2r_cpu cpu;
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);
    d2r_cpu_set_trap(test_trap_hook, NULL);

    /* Reject bad bind args */
    char err[256] = "";
    d2r_dynamic_module_def bad_def = {
        .name = "bad", .sha256_hex = "nothex", .canonical_base = CANON_BASE,
        .mapped_size = MOD_SIZE, .targets = g_mod_targets, .target_count = 2u
    };
    CHECK(d2r_dynamic_module_bind(&bad_def, 1u, err, sizeof err) != 0);
    CHECK(d2r_dynamic_module_bound() == 0u);

    /* Bind valid canonical definition */
    d2r_dynamic_module_def def = {
        .name = "synth-mod",
        .sha256_hex = sha_hex,
        .canonical_base = CANON_BASE,
        .mapped_size = MOD_SIZE,
        .targets = g_mod_targets,
        .target_count = 2u,
    };
    CHECK(d2r_dynamic_module_bind(&def, 1u, err, sizeof err) == 0);
    CHECK(d2r_dynamic_module_bound() == 1u);
    CHECK(d2r_dynamic_module_loaded() == 0u);

    /* Instance 1 at dynamically chosen VirtualAlloc address */
    uint32_t base1 = guest_VirtualAlloc(&cpu, va_alloc, MOD_SIZE);
    CHECK(base1 != 0u);
    map_and_flush_mod(&cpu, mem, base1, canon, 0xFFF00001u, 0);
    CHECK(guest_FlushInstructionCache(&cpu, va_flush, base1 + 0x1000u, 0x800u) == 1u);
    CHECK(d2r_dynamic_module_loaded() == 1u);
    CHECK(d2r_dynamic_module_get_stats().registered == 1u);

    /* Second flush of same region is idempotent */
    CHECK(guest_FlushInstructionCache(&cpu, va_flush, base1 + 0x1400u, 0x200u) == 1u);
    CHECK(d2r_dynamic_module_loaded() == 1u);
    CHECK(d2r_dynamic_module_get_stats().registered == 1u);

    /* MEM_DECOMMIT of tail must NOT unregister */
    CHECK(guest_VirtualFree(&cpu, va_free, base1 + 0x2000u, 0x1000u, 0x4000u) == 1u);
    CHECK(d2r_dynamic_module_loaded() == 1u);

    /* Wait: restore page if fn_mod_entry writes at base1 + 0x2010: re-commit 0x2000 for test! */
    CHECK(d2r_VirtualAlloc(mem, base1 + 0x2000u, 0x1000u, 0x1000u, 0x04u) == base1 + 0x2000u);

    /* Dispatch entry at base1 + 0x1000 with nested callback to 0x00401000 */
    d2r_mod_base_set(&cpu, 0x77777777u);
    uint32_t cb_arg = 0x00401000u;
    uint32_t eax1 = 0;
    CHECK(d2r_call_guest_ex(&cpu, base1 + 0x1000u, &cb_arg, 1u, &eax1) == D2R_GUEST_RETURNED);
    CHECK(eax1 == base1);
    CHECK(g_nested_observed_base == base1);
    CHECK(g_static_observed_base == base1);
    CHECK(d2r_mod_base(&cpu) == 0x77777777u);
    CHECK(d2r_load32(mem, base1 + 0x2010u, 0u) == 0xCAFEBABEu);
    CHECK(d2r_load32(mem, base1 + 0x2014u, 0u) == base1 + 0x2000u);

    /* Instance 2 of SAME module at different VirtualAlloc address + different IAT thunk */
    uint32_t base2 = guest_VirtualAlloc(&cpu, va_alloc, MOD_SIZE);
    CHECK(base2 != 0u && base2 != base1);
    map_and_flush_mod(&cpu, mem, base2, canon, 0xFFF00099u, 0);
    CHECK(guest_FlushInstructionCache(&cpu, va_flush, base2 + 0x1000u, 0x800u) == 1u);
    CHECK(d2r_dynamic_module_loaded() == 2u);
    CHECK(d2r_dynamic_module_get_stats().registered == 2u);

    uint32_t eax2 = 0;
    uint32_t zero_arg = 0u;
    CHECK(d2r_call_guest_ex(&cpu, base2 + 0x1000u, &zero_arg, 1u, &eax2) == D2R_GUEST_RETURNED);
    CHECK(eax2 == base2);
    CHECK(g_nested_observed_base == base2);
    CHECK(d2r_load32(mem, base2 + 0x2010u, 0u) == 0xCAFEBABEu);
    CHECK(d2r_load32(mem, base2 + 0x2014u, 0u) == base2 + 0x2000u);

    /* Release base1 -> unregisters cleanly and traps on dispatch */
    CHECK(guest_VirtualFree(&cpu, va_free, base1, 0u, 0x8000u) == 1u);
    CHECK(d2r_dynamic_module_loaded() == 1u);
    CHECK(d2r_dynamic_module_get_stats().unregistered == 1u);
    int traps_before = g_trap_count;
    g_trap_armed = 1;
    if (setjmp(g_trap_jmp) == 0) {
        (void)d2r_call_guest(&cpu, base1 + 0x1000u, &zero_arg, 1u);
    }
    g_trap_armed = 0;
    CHECK(g_trap_count == traps_before + 1);

    /* Tampered module in VirtualAlloc -> refused on FlushInstructionCache and traps */
    uint32_t base3 = guest_VirtualAlloc(&cpu, va_alloc, MOD_SIZE);
    CHECK(base3 != 0u);
    map_and_flush_mod(&cpu, mem, base3, canon, 0xFFF00001u, 1);
    CHECK(guest_FlushInstructionCache(&cpu, va_flush, base3 + 0x1000u, 0x800u) == 1u);
    CHECK(d2r_dynamic_module_loaded() == 1u);
    CHECK(d2r_dynamic_module_get_stats().refused == 1u);
    char notice[512] = "";
    CHECK(d2r_dynamic_module_last_notice(notice, sizeof notice) > 0);
    CHECK(strstr(notice, "untranslated module flushed") != NULL);
    traps_before = g_trap_count;
    g_trap_armed = 1;
    if (setjmp(g_trap_jmp) == 0) {
        (void)d2r_call_guest(&cpu, base3 + 0x1000u, &zero_arg, 1u);
    }
    g_trap_armed = 0;
    CHECK(g_trap_count == traps_before + 1);

    /* Destroy arena BEFORE unbind -> arena_release clears remaining live slot */
    d2r_dispatch_shutdown();
    d2r_pe_destroy(img);
    d2r_mem_destroy(mem);
    CHECK(d2r_dynamic_module_loaded() == 0u);
    d2r_dynamic_module_unbind();
    CHECK(d2r_dynamic_module_bound() == 0u);

    printf("dynamic_module_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
