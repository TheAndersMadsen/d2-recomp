/* tests/glm_wave2/kernel32_process_min_test.c — acceptance test for the
 * wave-44 glm2-process-family-min lane: the minimal HONEST KERNEL32
 * process-family adapters in runtime/src/kernel32_process_min.c
 * (docs/fleet/PROCESS_MIN.md).
 *
 * Everything is the production code: raw winshim.c, dispatch.c, cpu.c,
 * pe_image.c, address_space.c and the new lane. The only synthetic parts
 * are the guest (an in-memory PE importing the four adapted names plus the
 * deliberately UNBOUND CreateProcessW) and the import-contract table,
 * authored here from metadata/win32-import-contracts.json
 * (CreateProcessA stdcall/40, FatalAppExitA 8, FlushInstructionCache 12,
 * ReadProcessMemory 20 — CreateProcessW has no catalogue row and must
 * trap as "no registered shim"). Guest calls go the way lifted code makes
 * them: push dwords right to left, push a return address, d2r_dispatch()
 * to the synthetic thunk, then check EAX, EIP and ESP (ESP back to the
 * pre-push value proves the stdcall pop width). Error codes are verified
 * through the REAL SetLastError/GetLastError TEB path installed by
 * d2r_thread_setup_main().
 *
 * What is proved:
 *   1. registry parity: the 4 published entries == the 4 registrations,
 *      all stdcall with the catalogue stack widths; registration is
 *      idempotent; the deferred list is populated and documented;
 *   2. CreateProcessA policy matrix through the real dispatcher:
 *      default deny (FALSE + ERROR_ACCESS_DENIED after SetLastError,
 *      PROCESS_INFORMATION untouched, no callback consulted), injected
 *      callback adopted TRUE (EAX 1, PI zero-filled — zero handles fail
 *      loudly downstream — last error untouched, parsed command line +
 *      startup summary exact), adopted FALSE (same refusal as default),
 *      parameter guards (NULL STARTUPINFO/PROCESS_INFORMATION, no module
 *      name, unreadable string -> ERROR_INVALID_PARAMETER, callback never
 *      consulted), truncation flagging at the 4096 capture cap;
 *   3. FatalAppExitA hook ordering: default = stderr log + CONTINUE (the
 *      guest resumes), settable hook receives uAction + captured message
 *      and returning keeps the guest alive; unreadable message pointer
 *      arrives as the documented marker; no last-error touch;
 *   4. FlushInstructionCache: TRUE, idempotent, all arguments ignored,
 *      no trap (nothing to flush: no guest page is ever writable+exec);
 *   5. ReadProcessMemory: foreign handle -> ERROR_INVALID_HANDLE (count
 *      untouched), self pseudo-handle -> real bounded copy (exact bytes,
 *      *count exact, overlapping ranges memmove-correct, READ-only source
 *      fine, count pointer optional), all-or-nothing refusal ->
 *      ERROR_PARTIAL_COPY with *count = 0, unwritable count pointer ->
 *      ERROR_INVALID_PARAMETER, nSize 0 -> TRUE with *count = 0;
 *   6. CreateProcessW stays unbound: the call traps loudly naming the
 *      import ("no registered shim") instead of silently succeeding;
 *   7. d2r_process_min_reset() restores defaults and zero counters.
 *
 * Deterministic: no clocks, no threads beyond the runtime infrastructure,
 * every oracle authored here. Exact link set — the kernel32 adapter lane
 * link set (tests/glm_wave1/integration_acceptance.py "kernel32_process",
 * i.e. CORE = dispatch.c cpu.c pe_image.c address_space.c + winshim.c),
 * with the new lane swapped for its sibling:
 *
 *   tests/glm_wave2/kernel32_process_min_test.c
 *   runtime/src/kernel32_process_min.c runtime/src/dispatch.c
 *   runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c
 *   runtime/src/winshim.c
 *
 * Reproduce (repository root, unique output dir per run):
 *
 *   out=$(mktemp -d build/glm2-process-min/run-XXXXXXXX); mkdir -p "$out"
 *   for cc in gcc clang; do
 *     $cc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include \
 *         -o "$out/$cc" \
 *         tests/glm_wave2/kernel32_process_min_test.c \
 *         runtime/src/kernel32_process_min.c runtime/src/dispatch.c \
 *         runtime/src/cpu.c runtime/src/pe_image.c \
 *         runtime/src/address_space.c runtime/src/winshim.c -pthread -lm
 *     timeout 60s "$out/$cc"
 *   done
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_process_min.h"
#include "d2r/pe_image.h"
#include "d2r/winshim.h"

static int g_checks, g_failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        g_checks++;                                                          \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)

/* ---- trap capture (must stay at 0 except the one deliberate W trap) ------- */
static int  ncpu_traps, nmem_traps;
static char last_cpu_trap[512];
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    snprintf(last_cpu_trap, sizeof last_cpu_trap, "%s", what);
    ncpu_traps++;
}
static void mem_trap(const d2r_trap_info *i, void *user) {
    (void)i; (void)user;
    nmem_traps++;
}

/* ---- the synthetic guest PE ------------------------------------------------ */
typedef struct { const char *dll; const char *name; uint32_t stack_bytes; } imp_t;

/* stack_bytes from metadata/win32-import-contracts.json, written by hand.
 * CreateProcessW is deliberately listed AND deliberately unregistered: its
 * call must trap (no ABI row, no shim, no silent success). */
static const imp_t IMPORTS[] = {
    {"KERNEL32.dll", "CreateProcessA", 40},
    {"KERNEL32.dll", "CreateProcessW", 40},
    {"KERNEL32.dll", "FatalAppExitA", 8},
    {"KERNEL32.dll", "FlushInstructionCache", 12},
    {"KERNEL32.dll", "ReadProcessMemory", 20},
};
#define NIMP (sizeof IMPORTS / sizeof IMPORTS[0])

#define BASE  0x00400000u
#define RDATA 0x2000u
#define K32_OFT 0x100u
#define K32_IAT 0x180u
#define NAMES   0x200u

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
    p32(r + 0, RDATA + K32_OFT); p32(r + 12, RDATA + 0x40); p32(r + 16, RDATA + K32_IAT);
    uint32_t np = NAMES;
    for (size_t i = 0; i < NIMP; i++) {
        uint32_t hn = RDATA + np;                       /* hint(2) + name */
        memcpy(pe + r + np + 2, IMPORTS[i].name, strlen(IMPORTS[i].name) + 1);
        np += 2 + (uint32_t)strlen(IMPORTS[i].name) + 1;
        np = (np + 1) & ~1u;
        p32(r + K32_OFT + 4 * i, hn); p32(r + K32_IAT + 4 * i, hn);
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

/* ---- guest-call plumbing --------------------------------------------------- */
static d2r_memory *g_mem;
static d2r_cpu     g_cpu;
#define RET_ADDR 0x00401006u

/* guest data layout (RW scratch) */
#define BUF     0x00600000u /* 64 KiB RW scratch                            */
#define BUFSZ   0x010000u
#define APP     (BUF + 0x100u)
#define CMD     (BUF + 0x200u)
#define LONGCMD (BUF + 0x400u) /* 5000 'A', never NUL-terminated            */
#define SI      (BUF + 0x2000u) /* STARTUPINFOA                             */
#define PI      (BUF + 0x2100u) /* PROCESS_INFORMATION                      */
#define PATSRC  (BUF + 0x3000u)
#define PATDST  (BUF + 0x3100u)
#define OVER    (BUF + 0x3200u)
#define COUNTP  (BUF + 0x3300u)
#define RO      0x00610000u /* one page, READ-only during the rpm test      */
#define UNMAPPED 0x00700000u

static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store32(c->mem, esp, v, 0);
}

static int g_expect_unbound; /* next call traps; the stack stays as pushed */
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
        g_failures++;
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
    }
    return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EAX, 4);
}
/* FlushInstructionCache is stdcall/12 — all three dwords must be pushed
 * even though the no-op shim ignores them, so the contract pop lands ESP. */
static uint32_t call_flush3(uint32_t handle, uint32_t base, uint32_t size) {
    uint32_t a[3] = {handle, base, size};
    return callk("FlushInstructionCache", a, 3);
}
static uint32_t call_create(uint32_t app, uint32_t cmd, uint32_t inherit,
                            uint32_t flags, uint32_t si, uint32_t pi) {
    uint32_t a[10] = {app, cmd, 0, 0, inherit, flags, 0, 0, si, pi};
    return callk("CreateProcessA", a, 10);
}
static uint32_t call_fatal(uint32_t action, uint32_t msg) {
    uint32_t a[2] = {action, msg};
    return callk("FatalAppExitA", a, 2);
}
static uint32_t call_rpm(uint32_t h, uint32_t base, uint32_t buf,
                         uint32_t size, uint32_t countp) {
    uint32_t a[5] = {h, base, buf, size, countp};
    return callk("ReadProcessMemory", a, 5);
}

static uint32_t ld(uint32_t a) { return d2r_load32(g_mem, a, 0); }
static uint8_t ld8(uint32_t a) { return d2r_load8(g_mem, a, 0); }
static void st(uint32_t a, uint32_t v) { d2r_store32(g_mem, a, v, 0); }
static void st8(uint32_t a, uint8_t v) { d2r_store8(g_mem, a, v, 0); }
static void put_str(uint32_t a, const char *s) {
    for (uint32_t i = 0;; i++) { st8(a + i, (uint8_t)s[i]); if (!s[i]) break; }
}
static void fill(uint32_t a, uint8_t v, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) st8(a + i, v);
}
static int all_eq(uint32_t a, uint32_t n, uint8_t v) {
    for (uint32_t i = 0; i < n; i++) if (ld8(a + i) != v) return 0;
    return 1;
}
/* author STARTUPINFOA: cb=68, STARTF_USESHOWWINDOW|STARTF_USESTDHANDLES,
 * wShowWindow=SW_SHNORMAL — the exact fields the policy reads */
static void put_si(void) {
    for (uint32_t i = 0; i < D2R_PROCESS_MIN_STARTUPINFO_SIZE; i += 4)
        st(SI + i, 0);
    st(SI + 0, D2R_PROCESS_MIN_STARTUPINFO_SIZE);
    st(SI + 44, 0x00000101u);
    d2r_store16(g_mem, SI + 48, 1, 0);
}

/* ---- fixtures --------------------------------------------------------------- */
static int g_marker; /* the create-callback user pointer */
static int g_cb_calls, g_cb_result;
static char g_last_app[4200], g_last_cmd[4200];
static uint32_t g_last_app_len, g_last_cmd_len;
static d2r_process_min_create_req g_last_req;
static void *g_last_user;
static int create_cb(const d2r_process_min_create_req *req, void *user) {
    g_cb_calls++;
    g_last_req = *req;
    g_last_user = user;
    g_last_app_len = g_last_cmd_len = 0;
    g_last_app[0] = g_last_cmd[0] = 0;
    if (req->application_name) {
        g_last_app_len = (uint32_t)strlen(req->application_name);
        memcpy(g_last_app, req->application_name, g_last_app_len + 1);
    }
    if (req->command_line) {
        g_last_cmd_len = (uint32_t)strlen(req->command_line);
        memcpy(g_last_cmd, req->command_line, g_last_cmd_len + 1);
    }
    return g_cb_result;
}

static int g_fatal_calls;
static uint32_t g_fatal_action;
static char g_fatal_msg[4200];
static void *g_fatal_user;
static void fatal_hook(uint32_t action, const char *message, void *user) {
    g_fatal_calls++;
    g_fatal_action = action;
    g_fatal_user = user;
    snprintf(g_fatal_msg, sizeof g_fatal_msg, "%s",
             message ? message : "(null message)");
}

static d2r_process_min_stats s0, s1;
static void snap(void) { d2r_process_min_stats_get(&s0); }
#define DELTA(f) (s1.f - s0.f)

/* ---- tests ------------------------------------------------------------------- */

static void test_registry(void) {
    uint32_t n = 0;
    const d2r_process_min_entry *e = d2r_process_min_entries(&n);
    CHECK(n == 4);
    for (uint32_t i = 0; i < n; i++) {
        CHECK(e[i].conv == D2R_CONV_STDCALL);
        CHECK(strcmp(e[i].dll, "KERNEL32.dll") == 0);
        int found = 0;
        for (size_t j = 0; j < NIMP; j++)
            if (strcmp(IMPORTS[j].name, e[i].name) == 0 &&
                IMPORTS[j].stack_bytes == 4u * e[i].nargs)
                found = 1;
        CHECK(found); /* published width == the catalogue width above */
    }
    CHECK(d2r_register_kernel32_process_min() == 0);
    CHECK(d2r_register_kernel32_process_min() == 0);   /* idempotent */
    uint32_t nd = 0;
    const d2r_process_min_deferred *d = d2r_process_min_deferred_entries(&nd);
    CHECK(nd >= 10);
    for (uint32_t i = 0; i < nd; i++)
        CHECK(d[i].dll && d[i].name && d[i].reason && d[i].reason[0]);
    /* no registered name may appear in the deferred list */
    for (uint32_t i = 0; i < n; i++)
        for (uint32_t j = 0; j < nd; j++)
            CHECK(strcmp(e[i].name, d[j].name) != 0);
}

static void test_create_deny_default(void) {
    d2r_process_min_set_config(NULL); /* default policy: deny */
    snap();
    fill(PI, 0xAA, 16);
    d2r_SetLastError(0x5A5Au);
    int cb_before = g_cb_calls;
    uint32_t rc = call_create(APP, CMD, 0, 0, SI, PI);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0);                              /* FALSE, never a fake TRUE */
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    CHECK(all_eq(PI, 16, 0xAA));                 /* out-struct untouched     */
    CHECK(g_cb_calls == cb_before);              /* nobody consulted         */
    CHECK(DELTA(create_calls) == 1 && DELTA(create_denied) == 1 &&
          DELTA(create_adopted) == 0 && DELTA(create_failed_parse) == 0);
}

static void test_create_adopt_true(void) {
    d2r_process_min_config cfg = {0};
    cfg.create_callback = create_cb;
    cfg.create_user = &g_marker;
    g_cb_result = 1;
    d2r_process_min_set_config(&cfg);
    snap();
    fill(PI, 0xAA, 16);
    put_si();
    d2r_SetLastError(0x5A5Au);
    int cb_before = g_cb_calls;
    uint32_t rc = call_create(APP, CMD, 1, 0x00000004u /*CREATE_SUSPENDED*/,
                              SI, PI);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 1);                              /* adopted TRUE             */
    CHECK(d2r_GetLastError() == 0x5A5Au);        /* adopt never touches it   */
    CHECK(all_eq(PI, 16, 0));                    /* zeros: invalid handles   */
    CHECK(g_cb_calls == cb_before + 1);
    CHECK(g_last_user == &g_marker);
    /* the req struct is only valid DURING the callback; the assertions use
     * the deep copies the callback made while it was live */
    CHECK(g_last_app_len == 8 && strcmp(g_last_app, "Game.exe") == 0);
    CHECK(g_last_cmd_len == 11 && strcmp(g_last_cmd, "Game.exe -w") == 0);
    CHECK(g_last_req.truncated == 0);
    CHECK(g_last_req.inherit_handles == 1);
    CHECK(g_last_req.creation_flags == 0x00000004u);
    CHECK(g_last_req.startup.cb == D2R_PROCESS_MIN_STARTUPINFO_SIZE);
    CHECK(g_last_req.startup.dwFlags == 0x00000101u);
    CHECK(g_last_req.startup.wShowWindow == 1);
    CHECK(g_last_req.startup.reserved == 0);
    CHECK(DELTA(create_calls) == 1 && DELTA(create_adopted) == 1 &&
          DELTA(create_denied) == 0);
}

static void test_create_adopt_false(void) {
    g_cb_result = 0; /* the callback refuses: same observable as the default */
    snap();
    fill(PI, 0xAA, 16);
    d2r_SetLastError(0x5A5Au);
    uint32_t rc = call_create(APP, CMD, 0, 0, SI, PI);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    CHECK(all_eq(PI, 16, 0xAA));
    CHECK(DELTA(create_calls) == 1 && DELTA(create_denied) == 1 &&
          DELTA(create_adopted) == 0);
}

static void test_create_guards(void) {
    g_cb_result = 1; /* guards must fire BEFORE the callback is consulted  */
    int cb_before = g_cb_calls;
    put_si();

    snap();
    d2r_SetLastError(0);
    uint32_t rc = call_create(APP, CMD, 0, 0, 0 /*no STARTUPINFO*/, PI);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(DELTA(create_failed_parse) == 1);

    snap();
    d2r_SetLastError(0);
    rc = call_create(APP, CMD, 0, 0, SI, 0 /*no PROCESS_INFORMATION*/);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(DELTA(create_failed_parse) == 1);

    snap();
    d2r_SetLastError(0);
    rc = call_create(0, 0, 0, 0, SI, PI); /* no module name anywhere */
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(DELTA(create_failed_parse) == 1);

    snap();
    d2r_SetLastError(0);
    rc = call_create(0, UNMAPPED, 0, 0, SI, PI); /* unreadable string */
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(DELTA(create_failed_parse) == 1);

    CHECK(g_cb_calls == cb_before); /* not once in any guard case */
}

static void test_create_truncated(void) {
    g_cb_result = 1;
    for (int i = 0; i < 5000; i++) st8(LONGCMD + (uint32_t)i, 'A');
    snap();
    d2r_SetLastError(0x5A5Au);
    uint32_t rc = call_create(0, LONGCMD, 0, 0, SI, PI);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 1);  /* truncation is flagged, not fatal */
    CHECK(g_last_req.truncated == D2R_PROCESS_MIN_TRUNCATED_CMD);
    CHECK(g_last_cmd_len == D2R_PROCESS_MIN_STRING_MAX);
    for (uint32_t i = 0; i < g_last_cmd_len; i++)
        if (g_last_cmd[i] != 'A') { CHECK(0 && "captured bytes corrupted"); break; }
    CHECK(DELTA(create_adopted) == 1);
}

static void test_fatal_default(void) {
    d2r_process_min_set_config(NULL); /* default: stderr log + continue */
    put_str(APP, "boom");
    snap();
    d2r_SetLastError(0x5A5Au);
    uint32_t rc = call_fatal(9, APP);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0);                       /* VOID import; EAX is not a BOOL */
    CHECK(d2r_GetLastError() == 0x5A5Au); /* and it never touches last error */
    CHECK(DELTA(fatal_calls) == 1 && DELTA(fatal_defaulted) == 1 &&
          DELTA(fatal_hooked) == 0);
    /* the guest must be alive right after a "fatal" exit: */
    CHECK(call_flush3(0, 0, 0) == 1);
}

static void test_fatal_hook(void) {
    d2r_process_min_config cfg = {0};
    cfg.fatal_hook = fatal_hook;
    cfg.fatal_user = &g_marker;
    d2r_process_min_set_config(&cfg);
    put_str(APP, "fatal: out of memory");

    snap();
    d2r_SetLastError(0x5A5Au);
    int fc = g_fatal_calls;
    uint32_t rc = call_fatal(7, APP);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0);
    CHECK(g_fatal_calls == fc + 1);       /* exactly one delivery        */
    CHECK(g_fatal_action == 7);           /* uAction passed through      */
    CHECK(strcmp(g_fatal_msg, "fatal: out of memory") == 0); /* copy, exact */
    CHECK(g_fatal_user == &g_marker);
    CHECK(d2r_GetLastError() == 0x5A5Au);
    CHECK(DELTA(fatal_calls) == 1 && DELTA(fatal_hooked) == 1 &&
          DELTA(fatal_defaulted) == 0);

    CHECK(call_fatal(7, 0 /*NULL message*/) == 0);
    CHECK(g_fatal_msg[0] == 0);           /* empty, not the null-marker  */

    CHECK(call_fatal(7, UNMAPPED) == 0);  /* would fault on real Windows */
    CHECK(strcmp(g_fatal_msg, D2R_PROCESS_MIN_UNREADABLE_STRING) == 0);

    CHECK(call_flush3(D2R_CURRENT_PROCESS, 0, 0) == 1); /* guest resumed past it */
}

static void test_flush(void) {
    d2r_process_min_set_config(NULL);
    snap();
    d2r_SetLastError(0x5A5Au);
    uint32_t r1 = call_flush3(0xDEADBEEFu, 0xCAFEBABEu, 0xFFFFFFFFu);
    uint32_t r2 = call_flush3(0, 0, 0);   /* idempotent: same answer     */
    uint32_t r3 = call_flush3(1, BASE, 0x1000u);
    d2r_process_min_stats_get(&s1);
    CHECK(r1 == 1 && r2 == 1 && r3 == 1);
    CHECK(d2r_GetLastError() == 0x5A5Au); /* no error path at all        */
    CHECK(DELTA(flush_calls) == 3);
}

static void test_rpm(void) {
    d2r_process_min_set_config(NULL);
    uint8_t pattern[32];
    for (int i = 0; i < 32; i++) pattern[i] = (uint8_t)(0x40 + i);
    for (int i = 0; i < 32; i++) st8(PATSRC + (uint32_t)i, pattern[i]);

    /* foreign handle: the one error the handle model can state honestly */
    snap();
    fill(PATDST, 0xAA, 32);
    st(COUNTP, 0xAAAAAAu);
    d2r_SetLastError(0);
    uint32_t rc = call_rpm(0x12345678u, PATSRC, PATDST, 32, COUNTP);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(ld(COUNTP) == 0xAAAAAAu);       /* count untouched, like Win32 */
    CHECK(all_eq(PATDST, 32, 0xAA));      /* nothing copied              */
    CHECK(DELTA(rpm_calls) == 1 && DELTA(rpm_bad_handle) == 1);

    /* the self pseudo-handle: a real bounded copy */
    snap();
    d2r_SetLastError(0x5A5Au);
    rc = call_rpm(D2R_CURRENT_PROCESS, PATSRC, PATDST, 32, COUNTP);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 1 && d2r_GetLastError() == 0x5A5Au);
    CHECK(ld(COUNTP) == 32);
    int exact = 1;
    for (int i = 0; i < 32; i++) if (ld8(PATDST + (uint32_t)i) != pattern[i]) exact = 0;
    CHECK(exact);
    CHECK(DELTA(rpm_calls) == 1 && DELTA(rpm_ok) == 1);

    /* count pointer optional; zero size succeeds with *count = 0 */
    CHECK(call_rpm(D2R_CURRENT_PROCESS, PATSRC, PATDST, 32, 0) == 1);
    snap();
    rc = call_rpm(D2R_CURRENT_PROCESS, PATSRC, PATDST, 0, COUNTP);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 1 && ld(COUNTP) == 0 && DELTA(rpm_ok) == 1);

    /* all-or-nothing refusals: ERROR_PARTIAL_COPY, *count = 0 */
    snap();
    fill(PATDST, 0xAA, 32);
    d2r_SetLastError(0);
    rc = call_rpm(D2R_CURRENT_PROCESS, UNMAPPED, PATDST, 32, COUNTP);
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_PROCESS_MIN_ERROR_PARTIAL_COPY);
    CHECK(ld(COUNTP) == 0 && all_eq(PATDST, 32, 0xAA));
    CHECK(DELTA(rpm_partial) == 1);

    /* unwritable count pointer: the real API would fault (checked below,
     * once the RO page is actually read-only) */

    /* overlapping ranges: memmove semantics, deterministic bytes */
    for (uint32_t i = 0; i < 8; i++) st8(OVER + i, (uint8_t)(0x11 + i));
    rc = call_rpm(D2R_CURRENT_PROCESS, OVER, OVER + 2, 6, 0);
    CHECK(rc == 1);
    static const uint8_t moved[8] = {0x11, 0x12, 0x11, 0x12,
                                     0x13, 0x14, 0x15, 0x16};
    int moved_ok = 1;
    for (uint32_t i = 0; i < 8; i++) if (ld8(OVER + i) != moved[i]) moved_ok = 0;
    CHECK(moved_ok);

    /* re-protect the page READ-only, then: the read-only destination and
     * unwritable count-pointer refusals, then a READ-only source copy
     * (reads need no write permission) */
    for (uint32_t i = 0; i < 16; i++) st8(RO + 0x800u + i, (uint8_t)(0x70 + i));
    CHECK(d2r_mem_protect(g_mem, RO, 0x1000, D2R_PROT_READ) == 0);

    snap();
    d2r_SetLastError(0);
    rc = call_rpm(D2R_CURRENT_PROCESS, PATSRC, RO, 32, COUNTP); /* RO dest */
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_PROCESS_MIN_ERROR_PARTIAL_COPY);
    CHECK(ld(COUNTP) == 0 && DELTA(rpm_partial) == 1);

    snap();
    d2r_SetLastError(0);
    rc = call_rpm(D2R_CURRENT_PROCESS, PATSRC, PATDST, 32, RO); /* RO count */
    d2r_process_min_stats_get(&s1);
    CHECK(rc == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(DELTA(rpm_partial) == 1);

    rc = call_rpm(D2R_CURRENT_PROCESS, RO + 0x800u, PATDST, 16, COUNTP);
    CHECK(rc == 1 && ld(COUNTP) == 16);
    int ro_ok = 1;
    for (uint32_t i = 0; i < 16; i++)
        if (ld8(PATDST + i) != (uint8_t)(0x70 + i)) ro_ok = 0;
    CHECK(ro_ok);
    /* leave the page mapped RW again for teardown symmetry */
    CHECK(d2r_mem_protect(g_mem, RO, 0x1000,
                          D2R_PROT_READ | D2R_PROT_WRITE) == 0);
}

static void test_unbound_w_traps(void) {
    int before = ncpu_traps;
    g_expect_unbound = 1;
    uint32_t a[10] = {0};
    (void)callk("CreateProcessW", a, 10);
    g_expect_unbound = 0;
    CHECK(ncpu_traps == before + 1);
    CHECK(strstr(last_cpu_trap, "CreateProcessW") != NULL);
    CHECK(strstr(last_cpu_trap, "no registered shim") != NULL);
}

static void test_reset(void) {
    d2r_process_min_config cfg = {0};
    cfg.create_callback = create_cb;
    cfg.fatal_hook = fatal_hook;
    d2r_process_min_set_config(&cfg);
    d2r_process_min_reset();
    d2r_process_min_config got;
    d2r_process_min_get_config(&got);
    CHECK(got.create_callback == NULL && got.fatal_hook == NULL);
    d2r_process_min_stats_get(&s1);
    CHECK(s1.create_calls == 0 && s1.fatal_calls == 0 && s1.rpm_ok == 0);
    /* back to the default honest deny */
    put_si();
    d2r_SetLastError(0);
    CHECK(call_create(APP, CMD, 0, 0, SI, PI) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
}

/* ---- main --------------------------------------------------------------------- */

int main(void) {
    alarm(60);

    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    d2r_mem_set_trap(g_mem, mem_trap, NULL);

    uint32_t len = build_pe();
    int lrc = d2r_pe_load(g_mem, pe, len, 0, &g_img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && g_img && d2r_pe_thunk_count(g_img) == NIMP);
    if (!g_img) return 1;

    d2r_dispatch_init(g_mem, NULL, 0);
    CHECK(d2r_dispatch_add_image(g_img) == 0);

    /* contracts first: the dispatcher validates every adapter at bind */
    static d2r_import_contract contracts[NIMP];
    static char dlls[NIMP][16];
    for (size_t i = 0; i < NIMP; i++) {
        snprintf(dlls[i], sizeof dlls[i], "kernel32.dll");
        contracts[i].dll = dlls[i];
        contracts[i].name = IMPORTS[i].name;
        contracts[i].ordinal = 0;
        contracts[i].conv = D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = (int16_t)IMPORTS[i].stack_bytes;
    }
    d2r_dispatch_set_contracts(contracts, (uint32_t)NIMP);

    d2r_process_min_reset();
    CHECK(d2r_register_kernel32_process_min() == 0);
    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    CHECK(d2r_mem_map(g_mem, BUF, BUFSZ,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_map(g_mem, RO, 0x1000, D2R_PROT_READ) == 0);
    /* the RO page needs authored content later; remap RW, re-protect in test */
    CHECK(d2r_mem_protect(g_mem, RO, 0x1000,
                          D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    put_str(APP, "Game.exe");
    put_str(CMD, "Game.exe -w");
    put_si();

    ncpu_traps = nmem_traps = 0;
    test_registry();
    test_create_deny_default();
    test_create_adopt_true();
    test_create_adopt_false();
    test_create_guards();
    test_create_truncated();
    test_fatal_default();
    test_fatal_hook();
    test_flush();
    test_rpm();
    test_unbound_w_traps();
    test_reset();
    CHECK(ncpu_traps == 1);   /* only the deliberate CreateProcessW trap */
    CHECK(nmem_traps == 0);   /* policy failures never fault the arena    */

    d2r_dispatch_stats dst = d2r_dispatch_get_stats();
    CHECK(dst.shim_calls > 20);

    d2r_process_min_reset();
    d2r_shim_reset();
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    d2r_pe_destroy(g_img);
    g_img = NULL;
    g_cpu.mem = NULL;
    CHECK(d2r_mem_destroy(g_mem) == 0);
    g_mem = NULL;

    if (g_failures) {
        fprintf(stderr, "kernel32 process-min: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("kernel32 process-min: PASS deny-default/adopt/hook policy matrix, "
           "real SetLastError path, flush TRUE idempotence, self-only "
           "ReadProcessMemory, W-twin traps unbound (%d checks)\n", g_checks);
    return 0;
}
