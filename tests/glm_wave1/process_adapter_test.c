/* tests/glm_wave1/process_adapter_test.c — single-ownership acceptance for
 * the kernel32_process lane after its duplicate registrations were removed.
 *
 * kernel32_process no longer registers GetCurrentThread,
 * GetCurrentThreadId, Sleep (kernel32_sync owns them) or GetSystemInfo
 * (kernel32_memory owns them): d2r_register_shim() is last-wins, so a second
 * body for the same import would silently shadow the owner and registration
 * order would decide behavior. This test proves, from the production
 * dispatcher and the production sibling lanes (no test doubles):
 *
 *   1. the process lane's remaining inventory: 20 stdcall entries, no
 *      internal duplicates, none of the four moved names;
 *   2. the inventories of the three lanes are disjoint, and each moved name
 *      is declared by exactly one owning lane;
 *   3. with all three lanes registered, every moved import is bound and
 *      answers with its OWNER's semantics, identically in both registration
 *      orders (process-first and process-last);
 *   4. the process lane's own imports still answer through the same
 *      dispatcher with real stdcall stack discipline (ESP/EIP checked);
 *   5. an import no lane owns still traps "no registered shim";
 *   6. the winshim thread-id policy survives the move: GetCurrentThreadId
 *      inside a real d2r_CreateThread guest worker equals the id CreateThread
 *      reported (through the sync lane's dispatcher binding).
 *
 * Build/run: see docs/reversing/adapters/KERNEL32_PROCESS.md. */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_memory_adapters.h"
#include "d2r/kernel32_process_adapters.h"
#include "d2r/kernel32_sync_adapters.h"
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

/* ---- trap capture ---------------------------------------------------------- */
static int  ncpu_traps;
static char first_cpu_trap[512];
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    if (ncpu_traps++ == 0) snprintf(first_cpu_trap, sizeof first_cpu_trap, "%s", what);
}

/* ---- the synthetic guest PE ------------------------------------------------ */
typedef struct { const char *dll, *name; uint32_t stack_bytes; } imp_t;

/* Stack widths written by hand from the documented x86 ABIs (the same facts
 * the auditor's ANCHORS use), not read from the adapter sources. */
static const imp_t IMPORTS[] = {
    {"KERNEL32.dll", "GetCurrentProcess", 0},
    {"KERNEL32.dll", "GetCurrentProcessId", 0},
    {"KERNEL32.dll", "GetCurrentThread", 0},
    {"KERNEL32.dll", "GetCurrentThreadId", 0},
    {"KERNEL32.dll", "GetSystemInfo", 4},
    {"KERNEL32.dll", "Sleep", 4},
    {"KERNEL32.dll", "GetVersion", 0},
    {"KERNEL32.dll", "GetStartupInfoA", 4},
    {"KERNEL32.dll", "GetTickCount", 0},
    {"KERNEL32.dll", "QueryPerformanceCounter", 4},
    {"KERNEL32.dll", "QueryPerformanceFrequency", 4},
    /* deliberately registered by no lane: must trap "no registered shim" */
    {"KERNEL32.dll", "CreateProcessA", 40},
    {"WINMM.dll", "timeGetTime", 0},
};
#define NIMP (sizeof IMPORTS / sizeof IMPORTS[0])

#define BASE  0x00400000u
#define RDATA 0x2000u
#define K32_OFT 0x100u
#define K32_IAT 0x200u
#define MM_OFT  0x300u
#define MM_IAT  0x310u
#define NAMES   0x400u

static uint8_t pe[0x1800];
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
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x3C);          /* import dir */
    static const struct { const char *n; uint32_t va, raw, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x60000020u}, {".rdata", RDATA, 0x600, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, i ? 0x1000 : 0x200);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                                 /* .rdata file offset */
    memcpy(pe + r + 0x40, "KERNEL32.dll", 13);
    memcpy(pe + r + 0x50, "WINMM.dll", 10);
    /* descriptors {OFT, 0, 0, Name, FT} x2 + terminator */
    p32(r + 0, RDATA + K32_OFT); p32(r + 12, RDATA + 0x40); p32(r + 16, RDATA + K32_IAT);
    p32(r + 20, RDATA + MM_OFT); p32(r + 32, RDATA + 0x50); p32(r + 36, RDATA + MM_IAT);
    uint32_t np = NAMES, k = 0, m = 0;
    for (size_t i = 0; i < NIMP; i++) {
        uint32_t hn = RDATA + np;                       /* hint(2) + name */
        memcpy(pe + r + np + 2, IMPORTS[i].name, strlen(IMPORTS[i].name) + 1);
        np += 2 + (uint32_t)strlen(IMPORTS[i].name) + 1;
        np = (np + 1) & ~1u;
        if (strcmp(IMPORTS[i].dll, "KERNEL32.dll") == 0) {
            p32(r + K32_OFT + 4 * k, hn); p32(r + K32_IAT + 4 * k, hn); k++;
        } else {
            p32(r + MM_OFT + 4 * m, hn); p32(r + MM_IAT + 4 * m, hn); m++;
        }
    }
    return 0x600 + 0x1000;
}

static d2r_pe_image *g_img;
static uint32_t thunk_of(const char *name) {
    uint32_t n = d2r_pe_thunk_count(g_img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(g_img, i);
        if (strcmp(t->name, name) == 0) return t->thunk_addr;
    }
    fprintf(stderr, "test bug: no import %s\n", name);
    exit(2);
}
static uint32_t iat_slot_of(const char *name) {
    uint32_t n = d2r_pe_thunk_count(g_img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(g_img, i);
        if (strcmp(t->name, name) == 0) return t->iat_slot;
    }
    exit(2);
}

/* ---- guest-call plumbing --------------------------------------------------- */
static d2r_memory *g_mem;
static d2r_cpu     g_cpu;
#define BUF   0x00600000u /* RW scratch, 64 KiB                              */
#define RET_ADDR 0x00401006u

static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store32(c->mem, esp, v, 0);
}

/* Call import `name` like an x86 caller: returns EAX; verifies the callee
 * popped exactly stack_bytes (ESP back to its pre-push value) and EIP. */
static int g_expect_unbound;
static uint32_t callk(const char *name, const uint32_t *args, uint32_t nargs) {
    uint32_t esp0 = esp_of(&g_cpu);
    for (uint32_t i = nargs; i-- > 0;) push(&g_cpu, args[i]);
    push(&g_cpu, RET_ADDR);
    d2r_dispatch(&g_cpu, thunk_of(name), 0x00401000u);
    uint32_t eip = (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EIP, 4);
    uint32_t esp = esp_of(&g_cpu);
    if (g_expect_unbound) {
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
        return 0;
    }
    if (eip != RET_ADDR || esp != esp0) {
        fprintf(stderr, "FAIL %s: after call EIP=%08x ESP=%08x (want %08x/%08x)\n",
                name, eip, esp, RET_ADDR, esp0);
        failures++;
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
    }
    return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EAX, 4);
}
static uint32_t call0(const char *n) { return callk(n, NULL, 0); }
static uint32_t call1(const char *n, uint32_t a) { return callk(n, &a, 1); }

static uint32_t ld(uint32_t a) { return d2r_load32(g_mem, a, 0); }
static uint16_t ld16(uint32_t a) { return d2r_load16(g_mem, a, 0); }
static void fill(uint32_t a, uint8_t v, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) d2r_store8(g_mem, a + i, v, 0);
}
static int all_eq(uint32_t a, uint32_t n, uint8_t v) {
    for (uint32_t i = 0; i < n; i++) if (d2r_load8(g_mem, a + i, 0) != v) return 0;
    return 1;
}
static uint64_t ld64(uint32_t a) { return (uint64_t)ld(a) | ((uint64_t)ld(a + 4) << 32); }

/* ---- 1+2: inventories and disjoint ownership -------------------------------- */

static int lane_has(const char *name) { /* process lane, dll is KERNEL32 here */
    uint32_t n = 0;
    const d2r_kernel32_process_entry *e = d2r_kernel32_process_entries(&n);
    for (uint32_t i = 0; i < n; i++)
        if (strcmp(e[i].name, name) == 0 &&
            strcmp(e[i].dll, "KERNEL32.dll") == 0) return 1;
    return 0;
}

static void test_inventories(void) {
    uint32_t n = 0;
    const d2r_kernel32_process_entry *e = d2r_kernel32_process_entries(&n);
    CHECK(n == 20);
    for (uint32_t i = 0; i < n; i++) {
        CHECK(e[i].conv == D2R_CONV_STDCALL);
        for (uint32_t j = i + 1; j < n; j++)   /* no internal duplicates */
            CHECK(strcmp(e[i].name, e[j].name) != 0 ||
                  strcmp(e[i].dll, e[j].dll) != 0);
    }

    /* every process entry this test's PE also imports is declared with the
     * stack width this test's hand-written contract table records (the full
     * 20-entry width/behaviour sweep lives in
     * tests/claude_wave4/kernel32_process_test.c) */
    for (uint32_t i = 0; i < n; i++) {
        for (size_t j = 0; j < NIMP; j++)
            if (strcmp(IMPORTS[j].name, e[i].name) == 0 &&
                strcmp(IMPORTS[j].dll, e[i].dll) == 0)
                CHECK(IMPORTS[j].stack_bytes == 4u * e[i].nargs);
    }

    /* the moved names: absent from process, present exactly once in the
     * owning sibling lane's inventory */
    uint32_t ns = 0, nm = 0;
    const d2r_kernel32_sync_entry *sy = d2r_kernel32_sync_table(&ns);
    const d2r_k32mem_adapter *me = d2r_kernel32_memory_table(&nm);
    static const char *sync_owned[] = {"GetCurrentThread", "GetCurrentThreadId", "Sleep"};
    for (size_t i = 0; i < sizeof sync_owned / sizeof sync_owned[0]; i++) {
        int in_process = lane_has(sync_owned[i]), in_sync = 0;
        for (uint32_t j = 0; j < ns; j++)
            if (strcmp(sy[j].name, sync_owned[i]) == 0) in_sync++;
        CHECK(!in_process && in_sync == 1);
    }
    {
        int in_process = lane_has("GetSystemInfo"), in_memory = 0;
        for (uint32_t j = 0; j < nm; j++)
            if (strcmp(me[j].name, "GetSystemInfo") == 0 &&
                strcasecmp(me[j].dll, "kernel32.dll") == 0) in_memory++;
        CHECK(!in_process && in_memory == 1);
    }

    /* full disjointness of (dll, name) between the three lanes */
    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t j = 0; j < ns; j++)
            if (strcasecmp(e[i].dll, "kernel32.dll") == 0)
                CHECK(strcmp(e[i].name, sy[j].name) != 0);
        for (uint32_t j = 0; j < nm; j++)
            CHECK(strcasecmp(e[i].dll, me[j].dll) != 0 ||
                  strcmp(e[i].name, me[j].name) != 0);
    }
}

/* ---- 3: combined-lane binding, identical in both registration orders ------- */

static void check_combined_answers(void) {
    /* moved to sync: thread pseudo handle and thread id with winshim policy */
    CHECK(call0("GetCurrentThread") == 0xFFFFFFFEu);
    CHECK(call0("GetCurrentThread") == d2r_GetCurrentThread());
    uint32_t tid = call0("GetCurrentThreadId");
    CHECK(tid != 0 && tid == d2r_GetCurrentThreadId());

    /* moved to memory: SYSTEM_INFO is the owner's answer. Compare the policy
     * fields with a direct winshim d2r_GetSystemInfo call: with single
     * ownership the dispatcher binding IS the owner's body, in every
     * registration order (the removed process body used to patch
     * wProcessorLevel/wProcessorRevision to 6/0x0303, so order decided). */
    fill(BUF, 0xAA, 0x100);
    call1("GetSystemInfo", BUF);
    CHECK(all_eq(BUF + 36, 0x100 - 36, 0xAA));        /* exactly 36 bytes */
    fill(BUF + 0x200, 0xAA, 0x100);
    d2r_GetSystemInfo(g_mem, BUF + 0x200);
    CHECK(ld16(BUF + 32) == ld16(BUF + 0x200 + 32));  /* wProcessorLevel   */
    CHECK(ld16(BUF + 34) == ld16(BUF + 0x200 + 34));  /* wProcessorRevision*/
    CHECK(ld(BUF + 4) == 4096 && ld(BUF + 4) == ld(BUF + 0x200 + 4));
    CHECK(ld(BUF + 8) < ld(BUF + 12));                /* min < max app addr */
    CHECK(ld16(BUF + 0) == 0);                        /* INTEL, reserved 0  */

    /* moved to sync: Sleep keeps time and restores ESP (checked in callk) */
    fill(BUF, 0xAA, 0x40);
    CHECK(call1("QueryPerformanceCounter", BUF) == 1);
    uint64_t c0 = ld64(BUF);
    call1("Sleep", 25);
    CHECK(call1("QueryPerformanceCounter", BUF) == 1);
    uint64_t c1 = ld64(BUF);
    CHECK(c1 > c0 && (c1 - c0) / 1000000ull >= 20 && (c1 - c0) / 1000000ull < 5000);
    call1("Sleep", 0);                                /* yield path returns */

    /* process-lane imports still answer through the same dispatcher */
    CHECK(call0("GetCurrentProcess") == 0xFFFFFFFFu);
    CHECK(call0("GetCurrentProcessId") == (uint32_t)getpid());
    uint32_t v = call0("GetVersion");
    CHECK((v & 0xFFu) == 5 && ((v >> 8) & 0xFFu) == 1 && (v >> 16) == 2600);
    fill(BUF, 0xAA, 0x100);
    call1("GetStartupInfoA", BUF);
    CHECK(ld(BUF) == 68 && all_eq(BUF + 68, 0x100 - 68, 0xAA));
    CHECK(call0("GetTickCount") != 0 || call0("timeGetTime") != 0);
    CHECK(call1("QueryPerformanceFrequency", BUF) == 1 && ld64(BUF) >= 1000000ull);
}

static void test_combined_binding(void) {
    /* order A: process first, then the two owning lanes */
    CHECK(d2r_register_kernel32_process() == 0);
    CHECK(d2r_register_kernel32_sync() > 0);
    CHECK(d2r_register_kernel32_memory() == 0);
    check_combined_answers();

    /* order B: owners first, process last — identical observable answers */
    d2r_shim_reset();
    CHECK(d2r_register_kernel32_sync() > 0);
    CHECK(d2r_register_kernel32_memory() == 0);
    CHECK(d2r_register_kernel32_process() == 0);
    check_combined_answers();
}

/* ---- 5: what no lane owns still traps --------------------------------------- */

static void test_unowned_traps(void) {
    ncpu_traps = 0;
    uint32_t args[10] = {0};
    g_expect_unbound = 1;
    (void)callk("CreateProcessA", args, 10);
    g_expect_unbound = 0;
    CHECK(ncpu_traps >= 1);
    CHECK(strstr(first_cpu_trap, "KERNEL32.dll!CreateProcessA") &&
          strstr(first_cpu_trap, "no registered shim"));
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
}

/* ---- 6: the winshim thread-id policy through the sync binding ---------------- */

/* DWORD WINAPI T(p) { *(DWORD*)p = GetCurrentThreadId(); return 0xBEEF; } */
static void call_iat(d2r_cpu *c, uint32_t slot, uint32_t pc) {
    push(c, pc + 6u);
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, slot, 4, pc), pc);
}
static void f_worker(d2r_cpu *c) {
    uint32_t p = (uint32_t)d2r_load(c->mem, esp_of(c) + 4u, 4, 0);
    call_iat(c, iat_slot_of("GetCurrentThreadId"), 0x00401800u);
    d2r_store32(c->mem, p, (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4), 0);
    d2r_reg_put(c, D2R_REG_EAX, 4, 0xBEEFu);
    uint32_t esp = esp_of(c);                               /* ret 4 */
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + 4u);
}
static const d2r_target targets[] = {{0x00401800u, f_worker}};

static void test_worker_thread_id(void) {
    uint32_t main_tid = call0("GetCurrentThreadId");
    uint32_t idp = BUF + 0x400, outp = BUF + 0x404;
    d2r_store32(g_mem, idp, 0, 0);
    d2r_store32(g_mem, outp, 0, 0);
    uint32_t h = d2r_CreateThread(g_mem, 0, 0x10000, 0x00401800u, outp, 0, idp);
    CHECK(h != 0);
    CHECK(d2r_WaitForObject(g_mem, h, 10000) == D2R_WAIT_OBJECT_0);
    uint32_t created = ld(idp), seen = ld(outp);
    CHECK(created != 0 && created == seen);
    CHECK(created != main_tid);
    CHECK(d2r_GetExitCodeThread(g_mem, h, BUF + 0x408) == 1 && ld(BUF + 0x408) == 0xBEEFu);
    d2r_CloseHandle(h);
}

int main(void) {
    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;

    uint32_t len = build_pe();
    int lrc = d2r_pe_load(g_mem, pe, len, 0, &g_img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && g_img && d2r_pe_thunk_count(g_img) == NIMP);
    if (!g_img) return 1;

    d2r_dispatch_init(g_mem, targets, 1);
    CHECK(d2r_dispatch_add_image(g_img) == 0);

    /* contracts first, so the dispatcher validates every adapter at bind */
    static d2r_import_contract contracts[sizeof IMPORTS / sizeof IMPORTS[0]];
    static char lower[sizeof IMPORTS / sizeof IMPORTS[0]][16];
    for (size_t i = 0; i < NIMP; i++) {
        snprintf(lower[i], sizeof lower[i], "%s",
                 strcmp(IMPORTS[i].dll, "WINMM.dll") == 0 ? "winmm.dll" : "kernel32.dll");
        contracts[i].dll = lower[i];
        contracts[i].name = IMPORTS[i].name;
        contracts[i].ordinal = 0;
        contracts[i].conv = D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = (int16_t)IMPORTS[i].stack_bytes;
    }
    d2r_dispatch_set_contracts(contracts, (uint32_t)NIMP);

    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    CHECK(d2r_mem_map(g_mem, BUF, 0x10000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    ncpu_traps = 0;
    test_inventories();
    test_combined_binding();
    CHECK(ncpu_traps == 0);
    test_unowned_traps();
    test_worker_thread_id();

    d2r_dispatch_stats st_ = d2r_dispatch_get_stats();
    CHECK(st_.shim_calls > 25);   /* two full combined passes + the worker */

    d2r_registry_reset();            /* join guest workers before teardown */
    d2r_shim_reset();
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    d2r_pe_destroy(g_img);
    g_img = NULL;
    g_cpu.mem = NULL;
    CHECK(d2r_mem_destroy(g_mem) == 0);
    g_mem = NULL;
    if (failures) {
        fprintf(stderr, "process_adapter: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("process_adapter: PASS");
    return 0;
}
