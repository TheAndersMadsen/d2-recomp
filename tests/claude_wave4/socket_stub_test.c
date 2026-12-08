/* tests/claude_wave4/socket_stub_test.c — self-test for the offline WS2_32
 * ordinal adapters (runtime/src/socket_stub_adapters.c).
 *
 * Scope (all synthetic, no Blizzard bytes):
 *   - a synthetic PE imports the 24 WS2_32 ordinals by ordinal; every row
 *     is stamped with an evidence tier (7 DUAL: bounded reviewed caller
 *     corroboration plus catalogue; 17 CATALOGUE: verified catalogue;
 *     this test checks labels, not caller-proof validity) and
 *     every row is called through the REAL dispatcher thunk path with the
 *     stack checked byte-exactly (stdcall callee pops exactly nargs
 *     dwords), with and without a contract catalogue; the pending-row
 *     failure mode (no registered shim -> loud trap even under a
 *     verifying catalogue) is tested with registrations dropped; this
 *     does not execute the PENDING branch; an
 *     unverified contract, a stack-size disagreement and a missing
 *     contract row trap;
 *   - Winsock state machine: not-initialised -> WSANOTINITIALISED, started ->
 *     WSAENETDOWN, nested WSAStartup/WSACleanup, version negotiation,
 *     WSASYSNOTREADY refusal policy, last-error bookkeeping;
 *   - guest output buffers are untouched on every failure and WSADATA is
 *     fully initialised on success;
 *   - the Fog local-IP / hostname call sequence degrades gracefully;
 *   - pure helpers: htons/ntohs, inet_addr, inet_ntoa (per-thread buffer),
 *     __WSAFDIsSet;
 *   - the adapter source contains no host-socket header or call.
 *
 * Build (from the repo root; cpu.c/dispatch.c/pe_image.c/winshim.c are the
 * real modules, nothing is faked):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include -o \
 *      build/claude-wave4/sockets/socket_stub_test \
 *      tests/claude_wave4/socket_stub_test.c runtime/src/socket_stub_adapters.c \
 *      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/winshim.c runtime/src/address_space.c -pthread
 *   build/claude-wave4/sockets/socket_stub_test
 */
#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/socket_stub_adapters.h"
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

static int  ntraps;
static char first_trap[512], last_trap[512];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
    snprintf(last_trap, sizeof last_trap, "%s", what);
}

/* ---- the independently authored expectation: ordinal, API, stack dwords,
 * and the evidence tier expected for each row (2 = dual: derived from the
 * shipped binary AND catalogue-verified; 1 = catalogue verified by the
 * abi_contracts handoff; 0 = pending: never registered) ------------------ */
typedef struct { uint16_t ord; const char *name; uint8_t nargs, proof; } want_row;
static const want_row WANT[] = {
    {1,   "accept",          3, 1}, {2,   "bind",            3, 1},
    {3,   "closesocket",     1, 2}, {4,   "connect",         3, 1},
    {5,   "getpeername",     3, 1}, {6,   "getsockname",     3, 2},
    {9,   "htons",           1, 1}, {10,  "ioctlsocket",     3, 2},
    {11,  "inet_addr",       1, 1}, {12,  "inet_ntoa",       1, 2},
    {13,  "listen",          2, 1}, {15,  "ntohs",           1, 1},
    {16,  "recv",            4, 1}, {18,  "select",          5, 1},
    {19,  "send",            4, 2}, {21,  "setsockopt",      5, 1},
    {23,  "socket",          3, 1}, {52,  "gethostbyname",   1, 1},
    {57,  "gethostname",     2, 1}, {111, "WSAGetLastError", 0, 2},
    {112, "WSASetLastError", 1, 1}, {115, "WSAStartup",      2, 2},
    {116, "WSACleanup",      0, 1}, {151, "__WSAFDIsSet",    2, 1},
};
#define NWANT (sizeof WANT / sizeof WANT[0])
#define NDUAL 7u

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 ------------------------ */
#define BASE    0x00400000u
#define RDATA   0x2000u
#define ILT_OFF 0x100u
#define IAT_OFF 0x200u
#define NAME_OFF 0x300u
#define IAT_VA  (BASE + RDATA + IAT_OFF)

static uint8_t pe[0xA00];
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
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x28); /* import directory */
    static const struct { const char *n; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0x400, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600; /* file offset of .rdata */
    p32(r + 0, RDATA + ILT_OFF);
    p32(r + 12, RDATA + NAME_OFF);
    p32(r + 16, RDATA + IAT_OFF);
    for (uint32_t i = 0; i < NWANT; i++) {
        p32(r + ILT_OFF + 4 * i, 0x80000000u | WANT[i].ord);
        p32(r + IAT_OFF + 4 * i, 0x80000000u | WANT[i].ord);
    }
    memcpy(pe + r + NAME_OFF, "WS2_32.dll", 11);
    return sizeof pe;
}

/* ---- guest-stack helpers (the shape pcodelift emits) --------------------- */
static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}

static d2r_cpu g_cpu;
static d2r_memory *g_mem;

static int row_of(uint32_t ord) {
    for (uint32_t i = 0; i < NWANT; i++)
        if (WANT[i].ord == ord) return (int)i;
    return -1;
}

/* Call ordinal `ord` through its IAT thunk exactly like a lifted
 * `call [iat]`: push args right-to-left + return address, dispatch, and
 * verify the callee popped exactly its dwords. */
static uint32_t gcall(uint32_t ord, const uint32_t *args) {
    int row = row_of(ord);
    CHECK(row >= 0);
    if (row < 0) return 0;
    uint32_t n = WANT[row].nargs;
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    for (uint32_t i = n; i-- > 0;) push(&g_cpu, args[i]);
    push(&g_cpu, 0x00401006u);
    uint32_t target = d2r_load32(g_mem, IAT_VA + 4u * (uint32_t)row, 0);
    d2r_dispatch(&g_cpu, target, 0x00401000u);
    uint32_t eax = (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EAX, 4);
    if (ntraps == 0) {
        CHECK(d2r_reg_get(&g_cpu, D2R_REG_EIP, 4) == 0x00401006u);
        CHECK(esp_of(&g_cpu) == D2R_MAIN_ESP);
    }
    return eax;
}
#define G0(ord) gcall((ord), (const uint32_t[]){0})
#define GA(ord, ...) gcall((ord), (const uint32_t[]){__VA_ARGS__})

/* ---- guest scratch memory ------------------------------------------------ */
#define SCR       0x20000000u
#define SCR_SIZE  0x10000u
#define POISON    0xA5u
#define UNMAPPED  0x30000000u

static void poison(uint32_t addr, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) d2r_store8(g_mem, addr + i, POISON, 0);
}
static int poisoned(uint32_t addr, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (d2r_load8(g_mem, addr + i, 0) != POISON) return 0;
    return 1;
}
static void put_cstr(uint32_t addr, const char *s) {
    do d2r_store8(g_mem, addr++, (uint8_t)*s, 0); while (*s++);
}
static void get_cstr(uint32_t addr, char *out, size_t cap) {
    size_t i = 0;
    for (; i + 1 < cap; i++) {
        out[i] = (char)d2r_load8(g_mem, addr + (uint32_t)i, 0);
        if (!out[i]) return;
    }
    out[i] = 0;
}

#define SOCKERR ((uint32_t)D2R_SOCKET_ERROR)

/* Every failing network entry, called with outputs pre-poisoned. */
static void check_all_fail(uint32_t want_err, const char *tag) {
    uint32_t buf = SCR + 0x1000, sa = SCR + 0x1400;
    struct { uint32_t ord; uint32_t ret; } sockerr_rows[] = {
        {2, SOCKERR}, {3, SOCKERR}, {4, SOCKERR}, {5, SOCKERR}, {6, SOCKERR},
        {10, SOCKERR}, {13, SOCKERR}, {16, SOCKERR}, {18, SOCKERR},
        {19, SOCKERR}, {21, SOCKERR}, {57, SOCKERR},
    };
    for (uint32_t i = 0; i < sizeof sockerr_rows / sizeof sockerr_rows[0]; i++) {
        poison(buf, 0x400);
        poison(sa, 0x40);
        d2r_SetLastError(0x1234);
        uint32_t ord = sockerr_rows[i].ord;
        uint32_t args[5] = {7, sa, buf, 0x20, buf};
        uint32_t r = gcall(ord, args);
        if (r != sockerr_rows[i].ret || d2r_GetLastError() != want_err ||
            !poisoned(buf, 0x400) || !poisoned(sa, 0x40)) {
            fprintf(stderr, "FAIL %s: ordinal %u ret=%08x err=%u\n", tag, ord,
                    r, d2r_GetLastError());
            failures++;
        }
    }
    d2r_SetLastError(0);
    CHECK(GA(23, 2, 1, 6) == D2R_INVALID_SOCKET);       /* socket */
    CHECK(d2r_GetLastError() == want_err);
    d2r_SetLastError(0);
    CHECK(GA(1, 7, sa, buf) == D2R_INVALID_SOCKET);     /* accept */
    CHECK(d2r_GetLastError() == want_err);
    CHECK(poisoned(sa, 0x40) && poisoned(buf, 0x400));
    d2r_SetLastError(0);
    CHECK(GA(52, buf) == 0);                            /* gethostbyname */
    CHECK(d2r_GetLastError() == want_err);
}

/* ---- source hygiene: the adapter must not contain host-network code ----- */
static void check_no_host_network(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "FAIL cannot open %s for the no-host-network scan\n", path);
        failures++;
        return;
    }
    static char src[1 << 18];
    size_t n = fread(src, 1, sizeof src - 1, f);
    fclose(f);
    src[n] = 0;
    static const char *banned[] = {
        "sys/socket.h", "netinet/", "arpa/inet.h", "netdb.h", "winsock",
        "WinSock", "ws2tcpip", "getaddrinfo", "getsockopt(", "AF_INET",
        "SOCK_STREAM", "poll.h", "sys/select.h", "dlopen",
    };
    for (size_t i = 0; i < sizeof banned / sizeof banned[0]; i++)
        if (strstr(src, banned[i])) {
            fprintf(stderr, "FAIL adapter source mentions '%s'\n", banned[i]);
            failures++;
        }
    CHECK(strstr(src, "#include <sys/") == NULL);
    CHECK(strstr(src, "#include <netinet") == NULL);
    CHECK(strstr(src, "#include <unistd.h>") == NULL);
}

/* ---- per-thread inet_ntoa buffer + direct body access ------------------- */
static d2r_shim_fn fn_of(uint32_t ord) {
    uint32_t n;
    const d2r_socket_stub_adapter *t = d2r_socket_stub_table(&n);
    for (uint32_t i = 0; i < n; i++)
        if (t[i].ordinal == ord) return t[i].fn;
    return NULL;
}
static uint32_t th_addr[2];
static void *th_main(void *arg) {
    d2r_cpu c;
    memset(&c, 0, sizeof c);
    c.mem = g_mem;
    uint32_t a = 0x0403020Au; /* 10.2.3.4 */
    th_addr[(uintptr_t)arg] = fn_of(12)(&c, &a);
    return NULL;
}

int main(int argc, char **argv) {
    const char *src_path = argc > 1 ? argv[1] : "runtime/src/socket_stub_adapters.c";
    d2r_cpu_set_trap(count_trap, NULL);
    d2r_pe_reset_thunk_region();
    d2r_shim_reset();
    d2r_socket_stub_reset();

    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    d2r_pe_image *img = NULL;
    uint32_t len = build_pe();
    int lrc = d2r_pe_load(g_mem, pe, len, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == NWANT);

    static const d2r_target dummy[] = {{0x00401000u, NULL}};
    d2r_dispatch_init(g_mem, dummy, 1);
    CHECK(d2r_dispatch_add_image(img) == 0);
    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    CHECK(d2r_mem_map(g_mem, SCR, SCR_SIZE, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    /* 1. table identity: exactly the independently listed ordinals, with
     *    the expected evidence tiers ------------------------------------- */
    {
        uint32_t n = 0, ndual = 0, nreg = 0;
        const d2r_socket_stub_adapter *t = d2r_socket_stub_table(&n);
        CHECK(n == NWANT);
        for (uint32_t i = 0; i < n && i < NWANT; i++) {
            CHECK(t[i].ordinal == WANT[i].ord);
            CHECK(strcmp(t[i].name, WANT[i].name) == 0);
            CHECK(t[i].nargs == WANT[i].nargs);
            /* Per-ordinal equality rejects false promotions even if total
             * DUAL/CATALOGUE counts are unchanged. This checks labels,
             * not the validity of the underlying caller proof. */
            CHECK(t[i].proof == WANT[i].proof);
            CHECK(t[i].fn != NULL);
            ndual += WANT[i].proof == D2R_SOCKET_PROOF_DUAL;
            nreg += WANT[i].proof != D2R_SOCKET_PROOF_PENDING;
        }
        CHECK(ndual == NDUAL);
        CHECK(nreg == NWANT); /* nothing pending today */
    }
    CHECK(d2r_register_socket_stubs() == (int)NWANT);
    CHECK(d2r_register_socket_stubs() == (int)NWANT); /* idempotent */

    /* 2. every row binds without a catalogue (registration decides) ----- */
    ntraps = 0;
    for (uint32_t i = 0; i < NWANT; i++) {
        uint32_t args[5] = {SCR, SCR, SCR, SCR, SCR};
        if (WANT[i].ord == 12 || WANT[i].ord == 11) args[0] = 0; /* NULL str */
        (void)gcall(WANT[i].ord, args); /* gcall checks ESP and EIP */
    }
    CHECK(ntraps == 0);
    /* an unregistered ordinal (the pending-row failure mode) traps loudly
     * even under a catalogue that would verify it */
    {
        static d2r_import_contract cat[NWANT];
        for (uint32_t i = 0; i < NWANT; i++) {
            cat[i].dll = "ws2_32.dll";
            cat[i].name = NULL;
            cat[i].ordinal = WANT[i].ord;
            cat[i].conv = D2R_CONTRACT_STDCALL;
            cat[i].stack_bytes = (int16_t)(4 * WANT[i].nargs);
        }
        d2r_dispatch_set_contracts(cat, NWANT);
        d2r_shim_reset();
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(116);
        CHECK(ntraps >= 1);
        CHECK(strstr(first_trap, "has no registered shim") != NULL);
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);
        d2r_dispatch_set_contracts(NULL, 0);
        CHECK(d2r_register_socket_stubs() == (int)NWANT);
    }
    d2r_socket_stub_reset();

    /* 3. stack behaviour with a catalogue (what build_game.py emits from
     *    the verified catalogue rows) ------------------------------------ */
    {
        static d2r_import_contract k[NWANT];
        for (uint32_t i = 0; i < NWANT; i++) {
            k[i].dll = "ws2_32.dll";
            k[i].name = NULL;
            k[i].ordinal = WANT[i].ord;
            k[i].conv = D2R_CONTRACT_STDCALL;
            k[i].stack_bytes = (int16_t)(4 * WANT[i].nargs);
        }
        d2r_dispatch_set_contracts(k, NWANT);
        ntraps = 0;
        for (uint32_t i = 0; i < NWANT; i++) {
            uint32_t args[5] = {SCR, SCR, SCR, SCR, SCR};
            if (WANT[i].ord == 12 || WANT[i].ord == 11) args[0] = 0;
            (void)gcall(WANT[i].ord, args);
        }
        CHECK(ntraps == 0);
        d2r_socket_stub_reset();

        /* synthetic negative control: ordinal 12 unknown */
        k[row_of(12)].conv = D2R_CONTRACT_UNKNOWN;
        k[row_of(12)].stack_bytes = -1;
        d2r_dispatch_set_contracts(k, NWANT);
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(12, 0);
        CHECK(ntraps >= 1 && strstr(first_trap, "unverified calling convention"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);

        /* a stack-size disagreement is refused too */
        k[row_of(12)].conv = D2R_CONTRACT_STDCALL;
        k[row_of(12)].stack_bytes = 8;
        d2r_dispatch_set_contracts(k, NWANT);
        ntraps = 0;
        (void)GA(12, 0);
        CHECK(ntraps >= 1);
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);

        /* and a missing row */
        d2r_dispatch_set_contracts(k, row_of(12)); /* rows for ordinals 1..11 */
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(12, 0);
        CHECK(ntraps >= 1 && strstr(first_trap, "no ABI contract"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);

        d2r_dispatch_set_contracts(NULL, 0);
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
        ntraps = 0;
    }

    /* 4. before WSAStartup: failures are WSANOTINITIALISED --------------- */
    d2r_socket_stub_reset();
    check_all_fail(D2R_WSANOTINITIALISED, "pre-startup");
    d2r_SetLastError(0);
    CHECK(G0(116) == SOCKERR);                       /* cleanup w/o startup */
    CHECK(G0(111) == D2R_WSANOTINITIALISED);
    CHECK(d2r_socket_stub_get_stats().startup_depth == 0);

    /* 5. WSAStartup: WSADATA fully initialised, last-error untouched ----- */
    {
        uint32_t wd = SCR + 0x2000;
        poison(wd, D2R_WSADATA_SIZE + 8);
        d2r_SetLastError(777);
        CHECK(GA(115, 0x0101, wd) == 0);
        CHECK(d2r_GetLastError() == 777);
        CHECK(d2r_load16(g_mem, wd + D2R_WSADATA_OFF_VERSION, 0) == 0x0101);
        CHECK(d2r_load16(g_mem, wd + D2R_WSADATA_OFF_HIGHVERSION, 0) == 0x0202);
        char s[300];
        get_cstr(wd + D2R_WSADATA_OFF_DESCRIPTION, s, sizeof s);
        CHECK(strcmp(s, "d2r offline Winsock stub") == 0);
        get_cstr(wd + D2R_WSADATA_OFF_STATUS, s, sizeof s);
        CHECK(strncmp(s, "No network", 10) == 0);
        CHECK(d2r_load16(g_mem, wd + D2R_WSADATA_OFF_MAXSOCKETS, 0) == 0);
        CHECK(d2r_load16(g_mem, wd + D2R_WSADATA_OFF_MAXUDPDG, 0) == 0);
        CHECK(d2r_load32(g_mem, wd + D2R_WSADATA_OFF_VENDORINFO, 0) == 0);
        /* no byte of the struct is left poisoned; the byte after it is */
        int stale = 0;
        for (uint32_t i = D2R_WSADATA_OFF_DESCRIPTION; i < D2R_WSADATA_SIZE; i++)
            if (d2r_load8(g_mem, wd + i, 0) == POISON) stale++;
        CHECK(stale == 0);
        CHECK(d2r_load8(g_mem, wd + D2R_WSADATA_SIZE, 0) == POISON);
        CHECK(d2r_socket_stub_get_stats().startup_depth == 1);
    }

    /* 6. started: every network failure returns WSAENETDOWN -------------- */
    check_all_fail(D2R_WSAENETDOWN, "started");
    CHECK(d2r_socket_stub_get_stats().failures >= 15);

    /* 7. WSAGet/SetLastError bookkeeping --------------------------------- */
    d2r_SetLastError(0);
    (void)GA(112, 4321);
    CHECK(d2r_GetLastError() == 4321);
    CHECK(G0(111) == 4321);
    CHECK(G0(111) == 4321);                           /* reading does not clear */
    (void)GA(112, 0);
    CHECK(G0(111) == 0);
    CHECK(GA(9, 0x1234) == 0x3412);                   /* htons            */
    CHECK(G0(111) == 0);                              /* success keeps it 0 */

    /* 8. nested startup/cleanup ------------------------------------------ */
    {
        uint32_t wd = SCR + 0x2000;
        CHECK(GA(115, 0x0202, wd) == 0);
        CHECK(d2r_load16(g_mem, wd, 0) == 0x0202);
        CHECK(d2r_socket_stub_get_stats().startup_depth == 2);
        CHECK(G0(116) == 0);
        CHECK(d2r_socket_stub_get_stats().startup_depth == 1);
        d2r_SetLastError(0);
        CHECK(GA(16, 7, SCR, 0x20, 0) == SOCKERR);     /* recv, still started */
        CHECK(d2r_GetLastError() == D2R_WSAENETDOWN);
        CHECK(G0(116) == 0);
        CHECK(d2r_socket_stub_get_stats().startup_depth == 0);
        d2r_SetLastError(0);
        CHECK(G0(116) == SOCKERR);
        CHECK(G0(111) == D2R_WSANOTINITIALISED);
        d2r_SetLastError(0);
        CHECK(GA(19, 7, SCR, 0x20, 0) == SOCKERR);     /* send, un-initialised */
        CHECK(d2r_GetLastError() == D2R_WSANOTINITIALISED);
    }

    /* 9. version negotiation and argument errors ------------------------- */
    {
        uint32_t wd = SCR + 0x2000;
        poison(wd, D2R_WSADATA_SIZE);
        d2r_SetLastError(55);
        CHECK(GA(115, 0x0000, wd) == D2R_WSAVERNOTSUPPORTED);
        CHECK(poisoned(wd, D2R_WSADATA_SIZE));
        CHECK(GA(115, 0x0101, 0) == D2R_WSAEFAULT);
        CHECK(GA(115, 0x0101, UNMAPPED) == D2R_WSAEFAULT);
        CHECK(GA(115, 0x0101, SCR + SCR_SIZE - 8) == D2R_WSAEFAULT); /* straddles end */
        CHECK(d2r_GetLastError() == 55);              /* return value only */
        CHECK(d2r_socket_stub_get_stats().startup_depth == 0);
        CHECK(GA(115, 0x0303, wd) == 0);              /* above 2.2 -> 2.2 */
        CHECK(d2r_load16(g_mem, wd, 0) == 0x0202);
        CHECK(GA(115, 0xFFFF0002u, wd) == 0);         /* high word ignored */
        CHECK(d2r_load16(g_mem, wd, 0) == 0x0002);
        CHECK(G0(116) == 0 && G0(116) == 0);
    }

    /* 10. refusal policy: WSASYSNOTREADY, never initialised -------------- */
    {
        uint32_t wd = SCR + 0x2000;
        d2r_socket_stub_reset();
        d2r_socket_stub_set_startup_policy(D2R_SOCKET_STARTUP_REFUSE);
        poison(wd, D2R_WSADATA_SIZE);
        d2r_SetLastError(66);
        CHECK(GA(115, 0x0101, wd) == D2R_WSASYSNOTREADY);
        CHECK(poisoned(wd, D2R_WSADATA_SIZE));
        CHECK(d2r_GetLastError() == 66);
        CHECK(d2r_socket_stub_get_stats().startup_depth == 0);
        check_all_fail(D2R_WSANOTINITIALISED, "refused");
        d2r_socket_stub_reset(); /* back to ACCEPT */
        CHECK(GA(115, 0x0101, wd) == 0);
        CHECK(G0(116) == 0);
    }

    /* 11. Fog's own local-IP / host-name sequence degrades gracefully ---- */
    {
        uint32_t wd = SCR + 0x2000, name = SCR + 0x3000;
        d2r_socket_stub_reset();
        poison(name, 0x40);
        (void)GA(115, 0x0101, wd);                    /* result ignored by Fog */
        CHECK(GA(57, name, 0x40) == SOCKERR);          /* gethostname fails  */
        CHECK(poisoned(name, 0x40));
        uint32_t ip = 0x0101;                         /* Fog's default value   */
        uint32_t text = GA(12, ip);                   /* inet_ntoa, no NULL check */
        CHECK(text != 0);
        char s[32];
        get_cstr(text, s, sizeof s);
        CHECK(strcmp(s, "1.1.0.0") == 0);
        CHECK(G0(116) == 0);
        /* host resolution retry path: NULL with WSANOTINITIALISED re-enters
         * startup; with the stub it must still end in NULL, never loop. */
        d2r_socket_stub_reset();
        d2r_socket_stub_set_startup_policy(D2R_SOCKET_STARTUP_REFUSE);
        CHECK(GA(52, name) == 0);
        CHECK(G0(111) == D2R_WSANOTINITIALISED);
        CHECK(GA(115, 0x0101, wd) == D2R_WSASYSNOTREADY);
        CHECK(GA(52, name) == 0);
        d2r_socket_stub_reset();
    }

    /* 12. htons / ntohs --------------------------------------------------- */
    CHECK(GA(9, 0x1234) == 0x3412);
    CHECK(GA(15, 0x3412) == 0x1234);
    CHECK(GA(9, 0xABCD1234u) == 0x3412);              /* upper 16 bits ignored */
    CHECK(GA(9, 0x00FF) == 0xFF00);
    CHECK(GA(15, GA(9, 0xBEEF)) == 0xBEEF);

    /* 13. inet_addr -------------------------------------------------------- */
    {
        static const struct { const char *s; uint32_t want; } cases[] = {
            {"1.2.3.4", 0x04030201u},
            {"127.0.0.1", 0x0100007Fu},
            {"0.0.0.0", 0u},
            {"255.255.255.254", 0xFEFFFFFFu},
            {"255.255.255.255", 0xFFFFFFFFu},        /* == INADDR_NONE by definition */
            {"10.1", 0x0100000Au},                   /* a.b: b fills 24 bits */
            {"10.1.2", 0x0200010Au},                 /* a.b.c: c fills 16 bits */
            {"0x7f.1", 0x0100007Fu},
            {"0x7F000001", 0x0100007Fu},
            {"017.0.0.1", 0x0100000Fu},              /* octal 017 = 15 */
            {"3232235777", 0x0101A8C0u},             /* single 32-bit value */
            {"192.168.1.1  ", 0x0101A8C0u},          /* trailing space ok */
            {"", D2R_INADDR_NONE},
            {"1.2.3.4.5", D2R_INADDR_NONE},
            {"1.2.3.256", D2R_INADDR_NONE},
            {"256.1.1.1", D2R_INADDR_NONE},
            {"1..2.3", D2R_INADDR_NONE},
            {"1.2.3.", D2R_INADDR_NONE},
            {".1.2.3", D2R_INADDR_NONE},
            {"abc", D2R_INADDR_NONE},
            {"1.2.3.4x", D2R_INADDR_NONE},
            {"08.0.0.1", D2R_INADDR_NONE},           /* 8 is not octal */
            {"0x", D2R_INADDR_NONE},
            {"4294967296", D2R_INADDR_NONE},
            {"1.65536", 0x00000101u},                /* a.b: b may use 24 bits */
            {"1.16777216", D2R_INADDR_NONE},         /* ... but not 25 */
        };
        for (uint32_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            put_cstr(SCR + 0x4000, cases[i].s);
            uint32_t got = GA(11, SCR + 0x4000);
            uint32_t want = cases[i].want;
            if (got != want) {
                fprintf(stderr, "FAIL inet_addr(\"%s\") = %08x want %08x\n",
                        cases[i].s, got, want);
                failures++;
            }
        }
        CHECK(GA(11, 0) == D2R_INADDR_NONE);          /* NULL string */
        CHECK(GA(11, UNMAPPED) == D2R_INADDR_NONE);
        /* unterminated string running off the mapped range */
        for (uint32_t i = 0; i < 0x40; i++) d2r_store8(g_mem, SCR + SCR_SIZE - 0x40 + i, '1', 0);
        CHECK(GA(11, SCR + SCR_SIZE - 0x40) == D2R_INADDR_NONE);
    }

    /* 14. inet_ntoa -------------------------------------------------------- */
    {
        char s[32];
        uint32_t p = GA(12, 0x0100007Fu);
        CHECK(p != 0);
        get_cstr(p, s, sizeof s);
        CHECK(strcmp(s, "127.0.0.1") == 0);
        CHECK(GA(12, 0xFFFFFFFFu) == p);              /* same per-thread buffer */
        get_cstr(p, s, sizeof s);
        CHECK(strcmp(s, "255.255.255.255") == 0);
        CHECK(d2r_load8(g_mem, p + 15, 0) == 0);      /* NUL inside 16 bytes */
        (void)GA(12, 0u);
        get_cstr(p, s, sizeof s);
        CHECK(strcmp(s, "0.0.0.0") == 0);
        CHECK(d2r_load8(g_mem, p + 7, 0) == 0);       /* shorter text NUL-ends */
        /* round trip */
        put_cstr(SCR + 0x4000, "198.51.100.7");
        get_cstr(GA(12, GA(11, SCR + 0x4000)), s, sizeof s);
        CHECK(strcmp(s, "198.51.100.7") == 0);
        /* a different native thread gets its own buffer */
        pthread_t t0, t1;
        CHECK(pthread_create(&t0, NULL, th_main, (void *)0) == 0);
        pthread_join(t0, NULL);
        CHECK(pthread_create(&t1, NULL, th_main, (void *)1) == 0);
        pthread_join(t1, NULL);
        CHECK(th_addr[0] != 0 && th_addr[1] != 0);
        CHECK(th_addr[0] != p);
        get_cstr(th_addr[0], s, sizeof s);
        CHECK(strcmp(s, "10.2.3.4") == 0);
        get_cstr(p, s, sizeof s);                     /* ours is unaffected */
        CHECK(strcmp(s, "198.51.100.7") == 0);
    }

    /* 15. __WSAFDIsSet over a guest fd_set ------------------------------- */
    {
        uint32_t set = SCR + 0x5000;
        d2r_store32(g_mem, set, 3, 0);
        d2r_store32(g_mem, set + 4, 5, 0);
        d2r_store32(g_mem, set + 8, 9, 0);
        d2r_store32(g_mem, set + 12, 0xFFFFFFFFu, 0);
        d2r_SetLastError(0);
        CHECK(GA(151, 5, set) == 1);
        CHECK(GA(151, 9, set) == 1);
        CHECK(GA(151, 0xFFFFFFFFu, set) == 1);
        CHECK(GA(151, 6, set) == 0);
        CHECK(GA(151, 5, 0) == 0);
        CHECK(GA(151, 5, UNMAPPED) == 0);
        d2r_store32(g_mem, set, 0, 0);
        CHECK(GA(151, 5, set) == 0);                   /* count 0 */
        d2r_store32(g_mem, set, 1000, 0);             /* count clamped to 64 */
        for (uint32_t i = 0; i < 64; i++) d2r_store32(g_mem, set + 4 + 4 * i, 100 + i, 0);
        d2r_store32(g_mem, set + 4 + 4 * 64, 777, 0); /* element 65: not examined */
        CHECK(GA(151, 163, set) == 1);
        CHECK(GA(151, 777, set) == 0);
        CHECK(d2r_GetLastError() == 0);
    }

    /* 16. no host-network code in the adapter source ---------------------- */
    check_no_host_network(src_path);

    d2r_shim_reset();
    d2r_socket_stub_reset();

    if (failures) {
        fprintf(stderr, "socket_stub_test: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("socket_stub_test: all checks passed (%u ordinals, %u dual-proof)\n",
           (unsigned)NWANT, (unsigned)NDUAL);
    return 0;
}
