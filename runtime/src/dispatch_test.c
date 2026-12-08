/* d2r/dispatch_test.c — self-test for the dispatcher: IAT thunk -> shim
 * marshaling (stdcall/cdecl/ordinal/vararg/tail-jump), unresolved-target
 * traps, guest entry, main-thread setup and the thread-entry hook.
 *
 * Auto-built by `make runtime` from dispatch_test.c + dispatch.c +
 * address_space.c. cpu.c and pe_image.c are compiled in as a unity build
 * below (so no DEPS_dispatch is needed — do not add one: the symbols would
 * be duplicated). The two TEB accessors winshim.c normally provides are
 * faked here, the mirror image of winshim_test faking the thread hook.
 *
 * The "guest" is a tiny synthetic PE (built in memory) importing
 * KERNEL32.dll!GetTickCount/MulDiv/Sleep, USER32.dll!wsprintfA and
 * WS2_32.dll!#9; the "lifted functions" are hand-written in exactly the
 * shape pcodelift emits (ESP arithmetic, return-address push, CALLIND
 * through the IAT slot, ret popping into EIP). */
#include "cpu.c"        /* first: carries _POSIX_C_SOURCE */
#include "pe_image.c"

#include "d2r/dispatch.h"
#include "d2r/teb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- fakes for winshim's TEB accessors ---------------------------------- */
static _Thread_local d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb) {
    d2r_teb *prev = fake_teb;
    fake_teb = teb;
    return prev;
}

static int failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static int  ntraps;
static char last_trap[512], first_trap[512];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
    snprintf(last_trap, sizeof last_trap, "%s", what);
}

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 (imports) -------------- */
#define BASE   0x00400000u
#define RDATA  0x2000u
/* IAT slots (VA) — FirstThunk arrays inside .rdata */
#define IAT_K32  (BASE + RDATA + 0x100u)  /* GetTickCount, MulDiv, Sleep */
#define IAT_U32  (BASE + RDATA + 0x120u)  /* wsprintfA                   */
#define IAT_WS2  (BASE + RDATA + 0x130u)  /* #9                          */

static uint8_t pe[0x800];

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
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x50);           /* import dir */
    static const struct { const char *n; uint32_t va, raw, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x60000020u}, {".rdata", RDATA, 0x600, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, 0x200);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                       /* file offset of .rdata */
    /* descriptors: {OFT, 0, 0, Name, FT} x3 + terminator */
    const uint32_t oft[3] = {0x0C0, 0x0E0, 0x0F0}, ft[3] = {0x100, 0x120, 0x130},
                   nm[3] = {0x150, 0x160, 0x170};
    for (uint32_t i = 0; i < 3; i++) {
        p32(r + 20 * i + 0, RDATA + oft[i]);
        p32(r + 20 * i + 12, RDATA + nm[i]);
        p32(r + 20 * i + 16, RDATA + ft[i]);
    }
    const uint32_t k32[3] = {RDATA + 0x180, RDATA + 0x190, RDATA + 0x1A0};
    for (uint32_t i = 0; i < 3; i++) {
        p32(r + 0x0C0 + 4 * i, k32[i]);
        p32(r + 0x100 + 4 * i, k32[i]);
    }
    p32(r + 0x0E0, RDATA + 0x1B0); p32(r + 0x120, RDATA + 0x1B0);
    p32(r + 0x0F0, 0x80000009u);   p32(r + 0x130, 0x80000009u);
    memcpy(pe + r + 0x150, "KERNEL32.dll", 13);
    memcpy(pe + r + 0x160, "USER32.dll", 11);
    memcpy(pe + r + 0x170, "WS2_32.dll", 11);
    memcpy(pe + r + 0x182, "GetTickCount", 13);
    memcpy(pe + r + 0x192, "MulDiv", 7);
    memcpy(pe + r + 0x1A2, "Sleep", 6);
    memcpy(pe + r + 0x1B2, "wsprintfA", 10);
    return 0x800;
}

/* ---- shims -------------------------------------------------------------- */
static uint32_t shim_ticks(d2r_cpu *c, const uint32_t *a) {
    (void)a;
    CHECK(d2r_current_cpu() == c);
    return 1234u;
}
static uint32_t shim_ticks2(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return 5678u;
}
static uint32_t shim_muldiv(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)(((int64_t)(int32_t)a[0] * (int32_t)a[1]) / (int32_t)a[2]);
}
static uint32_t shim_wsprintf(d2r_cpu *c, const uint32_t *a) {
    /* cdecl vararg: a[0] = "format" (here: a count), extras via shim_arg */
    uint32_t sum = 0;
    for (uint32_t i = 1; i <= a[0]; i++) sum += d2r_shim_arg(c, i);
    return sum;
}
static uint32_t shim_htons(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return ((a[0] & 0xFF) << 8) | ((a[0] >> 8) & 0xFF);
}

/* ---- hand-written "lifted" guest functions (pcodelift shape) ------------ */
static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}
static void call_iat(d2r_cpu *c, uint32_t slot, uint32_t pc) {
    push(c, pc + 6u);                                       /* call [slot] */
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, slot, 4, pc), pc);
}
static void ret_n(d2r_cpu *c, uint32_t n) {                 /* ret imm16 */
    uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + n);
}

/* 0x401000: return MulDiv(GetTickCount(), 3, 2)      (stdcall imports) */
static void f_00401000(d2r_cpu *c) {
    call_iat(c, IAT_K32 + 0, 0x401000);
    uint32_t t = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    push(c, 2); push(c, 3); push(c, t);
    call_iat(c, IAT_K32 + 4, 0x401010);
    ret_n(c, 0);
}
/* 0x401100: wsprintfA(3, 10, 20, 30); add esp, 16   (cdecl vararg) */
static void f_00401100(d2r_cpu *c) {
    push(c, 30); push(c, 20); push(c, 10); push(c, 3);
    call_iat(c, IAT_U32, 0x401100);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp_of(c) + 16u);
    ret_n(c, 0);
}
/* 0x401200: jmp [IAT GetTickCount]     (import thunk: tail jump) */
static void f_00401200(d2r_cpu *c) {
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, IAT_K32, 4, 0x401200), 0x401200);
}
/* 0x401300: DWORD WINAPI ThreadProc(p) { return htons(p) + 1; }  ret 4 */
static void f_00401300(d2r_cpu *c) {
    uint32_t p = (uint32_t)d2r_load(c->mem, esp_of(c) + 4u, 4, 0);
    push(c, p);
    call_iat(c, IAT_WS2, 0x401300);
    d2r_reg_put(c, D2R_REG_EAX, 4, d2r_reg_get(c, D2R_REG_EAX, 4) + 1u);
    ret_n(c, 4);
}
/* 0x401400: Sleep(1) — no shim registered */
static void f_00401400(d2r_cpu *c) {
    push(c, 1);
    call_iat(c, IAT_K32 + 8, 0x401400);
    ret_n(c, 0);
}
/* 0x401500: forgets to pop its stdcall argument (ret instead of ret 4) */
static void f_00401500(d2r_cpu *c) {
    d2r_reg_put(c, D2R_REG_ESP, 4, esp_of(c) + 4u);        /* pops too much */
    ret_n(c, 0);
}

static const d2r_target targets[] = {
    {0x00401000u, f_00401000}, {0x00401100u, f_00401100},
    {0x00401200u, f_00401200}, {0x00401300u, f_00401300},
    {0x00401400u, f_00401400}, {0x00401500u, f_00401500},
};

int main(void) {
    d2r_cpu_set_trap(count_trap, NULL);
    d2r_pe_reset_thunk_region();
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_pe_image *img = NULL;
    uint32_t len = build_pe();
    int lrc = d2r_pe_load(mem, pe, len, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == 5);

    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    CHECK(d2r_dispatch_memory() == mem);
    CHECK(d2r_dispatch_add_image(img) == 0);
    CHECK(d2r_register_shim("kernel32.DLL", "GetTickCount", shim_ticks, 0,
                            D2R_CONV_STDCALL) == 0);       /* DLL case-folded */
    CHECK(d2r_register_shim("KERNEL32.dll", "MulDiv", shim_muldiv, 3,
                            D2R_CONV_STDCALL) == 0);
    CHECK(d2r_register_shim("USER32.dll", "wsprintfA", shim_wsprintf, 1,
                            D2R_CONV_CDECL) == 0);
    CHECK(d2r_register_shim_ordinal("WS2_32.dll", 9, shim_htons, 1,
                                    D2R_CONV_STDCALL) == 0);
    CHECK(d2r_register_shim("X.dll", "y", shim_ticks, 17, D2R_CONV_CDECL) == -1);
    CHECK(d2r_register_shim("X.dll", NULL, shim_ticks, 0, D2R_CONV_CDECL) == -1);

    /* rule 1 provenance: the _ex forms carry lane/reason/level into the
     * registry and read back; over-long fields are refused, not truncated */
    CHECK(d2r_register_shim_ex("KERNEL32.dll", "MulDiv", shim_muldiv, 3,
                               D2R_CONV_STDCALL, "kernel32_sync",
                               "owned by the kernel32_sync lane; "
                               "catalogue-verified stdcall",
                               D2R_SHIM_FULL) == 0);
    CHECK(d2r_register_shim_ordinal_ex("WS2_32.dll", 9, shim_htons, 1,
                                       D2R_CONV_STDCALL, "socket_stub",
                                       "ordinal import served by the "
                                       "socket stub",
                                       D2R_SHIM_STUB) == 0);
    {
        char big_reason[200];
        memset(big_reason, 'x', sizeof big_reason - 1);
        big_reason[sizeof big_reason - 1] = 0;
        CHECK(d2r_register_shim_ex("X.dll", "long", shim_ticks, 0,
                                   D2R_CONV_STDCALL, "l", big_reason,
                                   D2R_SHIM_FULL) == -1);
        CHECK(d2r_register_shim_ex("X.dll", "long", shim_ticks, 0,
                                   D2R_CONV_STDCALL, big_reason, "r",
                                   D2R_SHIM_FULL) == -1);
        CHECK(d2r_register_shim_ex("X.dll", "badlevel", shim_ticks, 0,
                                   D2R_CONV_STDCALL, "l", "r",
                                   (d2r_shim_level)7) == -1);
    }
    {
        d2r_shim_view v;
        uint32_t found_name = 0, found_ord = 0;
        for (uint32_t i = 0; i < d2r_dispatch_shim_count(); i++) {
            CHECK(d2r_dispatch_shim_view(i, &v) == 0);
            if (!strcmp(v.dll, "KERNEL32.dll") && !strcmp(v.name, "MulDiv")) {
                found_name = 1;
                CHECK(!strcmp(v.lane, "kernel32_sync"));
                CHECK(!strcmp(v.reason, "owned by the kernel32_sync lane; "
                                        "catalogue-verified stdcall"));
                CHECK(v.level == D2R_SHIM_FULL);
            }
            if (!strcmp(v.dll, "WS2_32.dll") && v.ordinal == 9) {
                found_ord = 1;
                CHECK(!strcmp(v.lane, "socket_stub"));
                CHECK(v.level == D2R_SHIM_STUB);   /* stub level read back */
            }
            if (!strcmp(v.dll, "kernel32.dll") && !strcmp(v.name, "GetTickCount"))
                CHECK(v.lane[0] == 0 && v.reason[0] == 0 &&   /* plain form */
                      v.level == D2R_SHIM_FULL);
        }
        CHECK(found_name && found_ord);
        CHECK(d2r_dispatch_shim_view(d2r_dispatch_shim_count(), &v) == -1);
        CHECK(d2r_dispatch_shim_view(0, NULL) == -1);
    }

    d2r_cpu c;
    CHECK(d2r_thread_setup_main(&c, mem) == 0);
    CHECK(d2r_reg_get(&c, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    CHECK(d2r_reg_get(&c, D2R_REG_FS_OFFSET, 4) == D2R_MAIN_TEB);
    CHECK(d2r_teb_current() && d2r_teb_current()->self == D2R_MAIN_TEB);
    CHECK(d2r_load32(mem, D2R_MAIN_TEB + D2R_TEB_OFF_STACK_BASE, 0) ==
          D2R_MAIN_STACK_BASE);
    CHECK(d2r_reg_get(&c, D2R_REG_FPUCW, 2) == 0x027F);

    /* 1. stdcall chain through two imports */
    ntraps = 0;
    CHECK(d2r_call_guest(&c, 0x00401000u, NULL, 0) == 1851u);   /* 1234*3/2 */
    CHECK(d2r_reg_get(&c, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    CHECK(ntraps == 0);
    CHECK(d2r_current_cpu() == NULL);

    /* 2. cdecl vararg import, caller cleans */
    CHECK(d2r_call_guest(&c, 0x00401100u, NULL, 0) == 60u);
    CHECK(ntraps == 0);

    /* 3. import thunk reached by a tail jump returns straight to our caller */
    CHECK(d2r_call_guest(&c, 0x00401200u, NULL, 0) == 1234u);
    CHECK(d2r_reg_get(&c, D2R_REG_EIP, 4) == D2R_GUEST_RET_SENTINEL);

    /* 4. re-registration replaces an already-bound import */
    CHECK(d2r_register_shim("KERNEL32.dll", "GetTickCount", shim_ticks2, 0,
                            D2R_CONV_STDCALL) == 0);
    CHECK(d2r_call_guest(&c, 0x00401200u, NULL, 0) == 5678u);

    /* 5. ordinal import + stdcall ThreadProc via the thread-entry hook on a
     *    second "thread" (own TEB + stack) */
    {
        uint32_t stk = 0x10000000u, teb_va = 0x7FFD4000u;
        CHECK(d2r_mem_map(mem, stk, 0x10000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
        CHECK(d2r_mem_map(mem, teb_va, 0x1000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
        d2r_teb *t = d2r_mem_host_ptr(mem, teb_va, sizeof *t);
        memset(t, 0, sizeof *t);
        t->self = teb_va;
        t->stack_limit = stk;
        t->stack_base = stk + 0x10000u;
        d2r_teb *main_teb = d2r_teb_install(t);
        CHECK(d2r_thread_entry_hook(0x00401300u, 0x1234u) == 0x3413u);
        CHECK(d2r_load32(mem, stk + 0x10000u - 0x14u, 0) == 0x1234u); /* arg on its stack */
        /* no arena TEB -> loud trap, not a crash */
        d2r_teb_install(NULL);
        ntraps = 0;
        CHECK(d2r_thread_entry_hook(0x00401300u, 1) == 0);
        CHECK(ntraps == 1 && strstr(last_trap, "without an arena TEB"));
        d2r_teb_install(main_teb);
    }

    /* 6. import without a shim: trap names the import and the caller */
    ntraps = 0;
    (void)d2r_call_guest(&c, 0x00401400u, NULL, 0);
    CHECK(ntraps == 2);          /* missing shim, then the unbalanced return */
    CHECK(strstr(first_trap, "import KERNEL32.dll!Sleep (thunk 0xfff") &&
          strstr(first_trap, "no registered shim; called from f_00401400"));
    CHECK(strstr(last_trap, "stack imbalance") != NULL);
    fprintf(stderr, "  (expected) trap: %s\n", first_trap);
    {
        char buf[200];
        uint32_t sleep_thunk = d2r_load32(mem, IAT_K32 + 8, 0);
        d2r_dispatch_describe(sleep_thunk, buf, sizeof buf);
        CHECK(strstr(buf, "KERNEL32.dll!Sleep [NO SHIM]") != NULL);
        d2r_dispatch_describe(0x00401010u, buf, sizeof buf);
        CHECK(strstr(buf, "f_00401000+0x10, not an entry") != NULL);
    }

    /* 7. unknown non-thunk target: trap names the nearest function */
    ntraps = 0;
    d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    d2r_dispatch(&c, 0x00401234u, 0x00401004u);
    CHECK(ntraps == 1 && strstr(last_trap, "f_00401200+0x34") &&
          strstr(last_trap, "from 0x00401004 (f_00401000+0x4"));
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);

    /* 8. stack imbalance is detected at the guest-call boundary */
    ntraps = 0;
    uint32_t one = 1;
    (void)d2r_call_guest(&c, 0x00401500u, &one, 1);
    CHECK(ntraps == 1 && strstr(last_trap, "returned with EIP 0x00000001"));
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);
    d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);

    d2r_dispatch_stats st = d2r_dispatch_get_stats();
    CHECK(st.shim_calls == 6);   /* before section 9 */
    CHECK(st.unresolved >= 2);

    /* 9. contract catalogue: pop bytes come from stack_bytes; unknown
     *    conventions and disagreeing registrations trap at bind time */
    {
        static const d2r_import_contract k[] = {
            {"kernel32.dll", "GetTickCount", 0, D2R_CONTRACT_STDCALL, 0},
            {"kernel32.dll", "MulDiv", 0, D2R_CONTRACT_STDCALL, 12},
            {"user32.dll", "wsprintfA", 0, D2R_CONTRACT_CDECL, -1},
            {"ws2_32.dll", NULL, 9, D2R_CONTRACT_UNKNOWN, -1},
        };
        d2r_dispatch_set_contracts(k, 4);
        ntraps = 0;
        d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
        CHECK(d2r_call_guest(&c, 0x00401000u, NULL, 0) == 8517u); /* 5678*3/2 */
        CHECK(d2r_call_guest(&c, 0x00401100u, NULL, 0) == 60u);
        CHECK(ntraps == 0);
        uint32_t p = 0x0102;
        (void)d2r_call_guest(&c, 0x00401300u, &p, 1);           /* #9 unknown */
        CHECK(ntraps >= 1 && strstr(first_trap, "WS2_32.dll!#9") &&
              strstr(first_trap, "unverified calling convention"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);
        /* a registration that disagrees with stack_bytes is refused */
        CHECK(d2r_register_shim("KERNEL32.dll", "MulDiv", shim_muldiv, 2,
                                D2R_CONV_STDCALL) == 0);
        ntraps = 0;
        d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
        (void)d2r_call_guest(&c, 0x00401000u, NULL, 0);
        CHECK(ntraps >= 1 && strstr(first_trap, "contract is stdcall/12 bytes "
                                    "but the shim is registered stdcall/2"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);
        d2r_dispatch_set_contracts(NULL, 0);
        d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    }

    /* 10. An invalid enum must not fall through to stdcall, even when the
     *     shim was cached under a valid contract before replacement. */
    {
        d2r_import_contract k = {
            "kernel32.dll", "GetTickCount", 0, D2R_CONTRACT_STDCALL, 0
        };
        d2r_dispatch_set_contracts(&k, 1);
        ntraps = 0;
        CHECK(d2r_call_guest(&c, 0x00401200u, NULL, 0) == 5678u);
        CHECK(ntraps == 0);
        k.conv = 255;
        d2r_dispatch_set_contracts(&k, 1);
        uint32_t sp = D2R_MAIN_ESP - 64u;
        d2r_store32(mem, sp - 4u, 0xcafe1234u, 0);
        d2r_store32(mem, sp, 0x00401234u, 0);
        d2r_store32(mem, sp + 4u, 0xfeed5678u, 0);
        d2r_reg_put(&c, D2R_REG_ESP, 4, sp);
        d2r_reg_put(&c, D2R_REG_EIP, 4, 0x00409999u);
        uint64_t calls = d2r_dispatch_get_stats().shim_calls;
        ntraps = 0;
        d2r_dispatch(&c, d2r_load32(mem, IAT_K32, 0), 0x00401200u);
        CHECK(ntraps == 1);
        CHECK(strstr(last_trap, "invalid calling convention (contract 255)"));
        CHECK(d2r_dispatch_get_stats().shim_calls == calls);
        CHECK(esp_of(&c) == sp);
        CHECK(d2r_reg_get(&c, D2R_REG_EIP, 4) == 0x00409999u);
        CHECK(d2r_load32(mem, sp - 4u, 0) == 0xcafe1234u);
        CHECK(d2r_load32(mem, sp, 0) == 0x00401234u);
        CHECK(d2r_load32(mem, sp + 4u, 0) == 0xfeed5678u);
        d2r_dispatch_set_contracts(NULL, 0);
        d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    }

    d2r_shim_reset();
    ntraps = 0;
    (void)d2r_call_guest(&c, 0x00401200u, NULL, 0);
    CHECK(ntraps >= 1);          /* registry wiped -> GetTickCount unbound */

    d2r_pe_destroy(img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_mem_destroy(mem);
    if (failures) {
        fprintf(stderr, "runtime dispatch: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("runtime dispatch: PASS");
    return 0;
}
