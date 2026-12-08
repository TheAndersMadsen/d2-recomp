/* tests/glm_wave1/socket_adapter_test.c — proof test for the reworked
 * WS2_32 ordinal lane (runtime/src/socket_stub_adapters.c).
 *
 * Everything here is authored independently of the adapter: the ordinal /
 * name / stack-dword / proof-tier expectations are this file's own
 * tables, and every guest call goes through the REAL dispatcher thunk path
 * of a synthetic PE that imports WS2_32.dll by ordinal (nothing is faked,
 * no Blizzard bytes are involved).
 *
 * What is proved:
 *   1. the lane registers ONLY non-pending rows and stamps every row with
 *      an evidence tier: 7 DUAL rows (bounded reviewed caller corroboration
 *      plus catalogue) and 17 CATALOGUE rows (verified catalogue);
 *      these assertions check labels, not caller-proof validity;
 *      a PENDING row would not be registered, and the exact failure it
 *      produces ("has no registered shim", even under a verifying
 *      catalogue) is tested with registrations dropped (not the PENDING branch);
 *   2. for EVERY ordinal: a real IAT call binds, the shim receives the
 *      pushed argument dwords (value-sensitive results prove it), ESP is
 *      popped exactly nargs*4 (stdcall callee cleanup, checked to the
 *      byte), EIP returns to the caller, and EAX carries the documented
 *      result; one deliberately wrong-arity call is shown to corrupt the
 *      guest stack by exactly the difference;
 *   3. the contract catalogue gates binding exactly as the dispatcher
 *      implements it: unknown convention traps, stack-size disagreement
 *      traps, a missing row traps, and a catalogue that marks all 24
 *      ordinals unknown (the pre-verification metadata state) refuses
 *      even the dual-proven rows;
 *   4. the offline no-sockets error policy through the real IAT path:
 *      WSANOTINITIALISED (10093) before WSAStartup, WSAENETDOWN (10050)
 *      after it, SOCKET_ERROR / INVALID_SOCKET / NULL return shapes,
 *      WSAGetLastError bookkeeping, full WSADATA initialisation, failure
 *      paths leaving guest output buffers untouched, the refusal policy,
 *      and per-thread inet_ntoa buffers;
 *   5. the adapter source contains no host-network code.
 *
 * Build (repo root):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o \
 *      build/glm-wave1/socket_adapter/socket_adapter_test \
 *      tests/glm_wave1/socket_adapter_test.c runtime/src/socket_stub_adapters.c \
 *      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/winshim.c runtime/src/address_space.c -pthread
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

/* ---- trap capture -------------------------------------------------------- */
static int  ntraps;
static char first_trap[512], last_trap[512];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
    snprintf(last_trap, sizeof last_trap, "%s", what);
}

/* ---- independent expectation: all 24 ordinals of the 1.14b import,
 * with the evidence tier this file expects for each row (2 = dual:
 * retained bounded caller evidence AND catalogue-verified; 1 = catalogue
 * verified by the abi_contracts handoff; 0 = pending: never registered) */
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

static int row_of(uint32_t ord) {
    for (uint32_t i = 0; i < NWANT; i++)
        if (WANT[i].ord == ord) return (int)i;
    return -1;
}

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
    pe[0x400] = 0xC3; /* a `ret` so .text is non-empty */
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

/* ---- guest call through the real IAT thunk ------------------------------ */
static d2r_cpu g_cpu;
static d2r_memory *g_mem;

static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}

/* Call `ord` exactly like lifted code: push `n` dwords (must equal the
 * proven arity), push the return address, jump through the IAT slot.
 * Returns EAX; CHECKs EIP and byte-exact ESP restoration on the no-trap
 * path (stdcall callee popped exactly n*4). */
static uint32_t gcall_n(uint32_t ord, const uint32_t *args, uint32_t n) {
    int row = row_of(ord);
    CHECK(row >= 0);
    if (row < 0) return 0;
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
/* Calls with the arity THIS file expects for the ordinal (independent). */
static uint32_t gcall(uint32_t ord, const uint32_t *args) {
    return gcall_n(ord, args, WANT[row_of(ord)].nargs);
}
#define G0(ord) gcall((ord), (const uint32_t[]){0})
#define GA(ord, ...) gcall((ord), (const uint32_t[]){__VA_ARGS__})

/* ---- guest scratch ------------------------------------------------------- */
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

/* ---- source hygiene ------------------------------------------------------ */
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

/* ---- direct body access (per-thread buffer check) ----------------------- */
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

    /* 1. table identity against this file's independent expectation ------ */
    {
        uint32_t n = 0;
        const d2r_socket_stub_adapter *t = d2r_socket_stub_table(&n);
        CHECK(n == NWANT);
        uint32_t ndual = 0, nreg = 0;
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

    /* 2. registration: every non-pending row, idempotent ------------------ */
    CHECK(d2r_register_socket_stubs() == (int)NWANT);
    CHECK(d2r_register_socket_stubs() == (int)NWANT);

    /* 3. every row binds through the REAL IAT thunk with byte-exact ESP;
     *    argument dwords demonstrably reach the shim bodies ------------- */
    ntraps = 0;
    {
        uint32_t wd = SCR + 0x2000, buf = SCR + 0x1000, set = SCR + 0x5000;
        put_cstr(SCR + 0x4000, "127.0.0.1");
        poison(buf, 0x100);
        poison(wd, D2R_WSADATA_SIZE);
        d2r_store32(g_mem, set, 1, 0);
        d2r_store32(g_mem, set + 4, 0x1A2B3C4Du, 0);
        d2r_SetLastError(0);
        /* every ordinal, called with its tier's arity; gcall_n checks EIP
         * and that ESP came back to the mark (callee popped n*4 exactly) */
        CHECK(GA(1, 7, buf, buf) == D2R_INVALID_SOCKET);  /* accept         */
        CHECK(GA(2, 7, buf, 0x10) == SOCKERR);            /* bind           */
        CHECK(GA(3, 7) == SOCKERR);                       /* closesocket    */
        CHECK(GA(4, 7, buf, 0x10) == SOCKERR);            /* connect        */
        CHECK(GA(5, 7, buf, buf) == SOCKERR);             /* getpeername    */
        CHECK(GA(6, 7, buf, buf) == SOCKERR);             /* getsockname    */
        CHECK(GA(9, 0x1234) == 0x3412);                   /* htons (args)   */
        CHECK(GA(10, 7, 0, buf) == SOCKERR);              /* ioctlsocket    */
        CHECK(GA(11, SCR + 0x4000) == 0x0100007Fu);       /* inet_addr      */
        uint32_t p = GA(12, 0x0100007Fu);                 /* inet_ntoa      */
        CHECK(p != 0);
        char s[32];
        get_cstr(p, s, sizeof s);
        CHECK(strcmp(s, "127.0.0.1") == 0);
        CHECK(GA(13, 7, 0x10) == SOCKERR);                /* listen         */
        CHECK(GA(15, 0x3412) == 0x1234);                  /* ntohs (args)   */
        CHECK(GA(16, 7, buf, 0x20, 0) == SOCKERR);        /* recv           */
        CHECK(GA(18, 0, 0, 0, 0, 0) == SOCKERR);          /* select         */
        CHECK(GA(19, 7, buf, 0x20, 0) == SOCKERR);        /* send           */
        CHECK(GA(21, 7, 6, 1, buf, 4) == SOCKERR);        /* setsockopt     */
        CHECK(GA(23, 2, 1, 6) == D2R_INVALID_SOCKET);     /* socket         */
        CHECK(GA(52, SCR + 0x4000) == 0);                 /* gethostbyname  */
        CHECK(GA(57, buf, 0x40) == SOCKERR);              /* gethostname    */
        CHECK(G0(111) == D2R_WSANOTINITIALISED);          /* WSAGetLastError*/
        (void)GA(112, 5);                                 /* WSASetLastError*/
        CHECK(d2r_GetLastError() == 5);
        CHECK(GA(115, 0x0202, wd) == 0);                  /* WSAStartup     */
        CHECK(d2r_load16(g_mem, wd + D2R_WSADATA_OFF_HIGHVERSION, 0) == 0x0202);
        CHECK(G0(116) == 0);                              /* WSACleanup     */
        CHECK(GA(151, 0x1A2B3C4Du, set) == 1);            /* __WSAFDIsSet   */
        CHECK(poisoned(buf, 0x100));                      /* outputs kept   */
        CHECK(ntraps == 0);
        /* one wrong-arity call must visibly corrupt the guest stack:
         * pushing one dword too few leaves ESP four bytes below the mark */
        {
            d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
            uint32_t a[2] = {1, 2};
            for (uint32_t i = 2; i-- > 0;) push(&g_cpu, a[i]);
            push(&g_cpu, 0x00401006u);
            uint32_t target = d2r_load32(g_mem, IAT_VA + 4u * (uint32_t)row_of(3), 0);
            d2r_dispatch(&g_cpu, target, 0x00401000u);
            CHECK(esp_of(&g_cpu) == D2R_MAIN_ESP - 4u);   /* closesocket=1 */
        }
    }
    d2r_socket_stub_reset();

    /* 5. catalogue gating of proven rows ---------------------------------- */
    {
        static d2r_import_contract cat[NWANT];
        for (uint32_t i = 0; i < NWANT; i++) {
            cat[i].dll = "ws2_32.dll";
            cat[i].name = NULL;
            cat[i].ordinal = WANT[i].ord;
            cat[i].conv = D2R_CONTRACT_STDCALL;
            cat[i].stack_bytes = (int16_t)(4 * WANT[i].nargs);
        }
        /* 5a. agreeing catalogue: everything proven still binds */
        d2r_dispatch_set_contracts(cat, NWANT);
        ntraps = 0;
        CHECK(GA(12, 0x0100007Fu) != 0);
        d2r_SetLastError(0);
        CHECK(G0(111) == 0);
        CHECK(ntraps == 0);

        /* 5b. synthetic unknown convention: even a DUAL row is refused */
        cat[row_of(12)].conv = D2R_CONTRACT_UNKNOWN;
        cat[row_of(12)].stack_bytes = -1;
        d2r_dispatch_set_contracts(cat, NWANT); /* drops cached bindings */
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(12, 0x0100007Fu);
        CHECK(ntraps >= 1 && strstr(first_trap, "unverified calling convention"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);

        /* 5c. stack-size disagreement is refused */
        cat[row_of(12)].conv = D2R_CONTRACT_STDCALL;
        cat[row_of(12)].stack_bytes = 8;
        d2r_dispatch_set_contracts(cat, NWANT);
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(12, 0x0100007Fu);
        CHECK(ntraps >= 1);
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);

        /* 5d. missing row */
        d2r_dispatch_set_contracts(cat, row_of(12)); /* rows before ord 12 */
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(12, 0x0100007Fu);
        CHECK(ntraps >= 1 && strstr(first_trap, "no ABI contract"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);

        /* 5e. synthetic all-unknown catalogue (historical negative control):
         *     the lane refuses to bind under the real dispatcher */
        for (uint32_t i = 0; i < NWANT; i++) {
            cat[i].conv = D2R_CONTRACT_UNKNOWN;
            cat[i].stack_bytes = -1;
        }
        d2r_dispatch_set_contracts(cat, NWANT);
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(115, 0x0101, SCR + 0x2000);
        CHECK(ntraps >= 1 && strstr(first_trap, "unverified calling convention"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);

        /* 5f. the PENDING-row failure mode: an ordinal with no registered
         *     shim traps even when the catalogue would verify it (this is
         *     exactly what a demoted row does; nothing binds silently) */
        for (uint32_t i = 0; i < NWANT; i++) {
            cat[i].conv = D2R_CONTRACT_STDCALL;
            cat[i].stack_bytes = (int16_t)(4 * WANT[i].nargs);
        }
        d2r_dispatch_set_contracts(cat, NWANT);
        d2r_shim_reset(); /* drop every registration */
        ntraps = 0;
        first_trap[0] = 0;
        (void)GA(57, SCR, 0x40);
        CHECK(ntraps >= 1 && strstr(first_trap, "has no registered shim"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);
        CHECK(d2r_register_socket_stubs() == (int)NWANT); /* restore */

        d2r_dispatch_set_contracts(NULL, 0);
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
        ntraps = 0;
    }

    /* 6. offline no-sockets policy through the real IAT path -------------- */
    {
        uint32_t buf = SCR + 0x1000, wd = SCR + 0x2000;
        d2r_socket_stub_reset();
        /* 6a. before startup: WSANOTINITIALISED on every failing family */
        static const struct { uint32_t ord; uint32_t ret; } fam[] = {
            {2, SOCKERR}, {3, SOCKERR}, {6, SOCKERR}, {10, SOCKERR},
            {16, SOCKERR}, {19, SOCKERR}, {52, 0}, {57, SOCKERR},
            {23, D2R_INVALID_SOCKET},
        };
        for (uint32_t i = 0; i < sizeof fam / sizeof fam[0]; i++) {
            poison(buf, 0x100);
            d2r_SetLastError(0);
            uint32_t args[5] = {7, buf, buf, 0x20, buf};
            uint32_t r = gcall(fam[i].ord, args);
            CHECK(r == fam[i].ret);
            CHECK(d2r_GetLastError() == D2R_WSANOTINITIALISED);
            CHECK(poisoned(buf, 0x100));       /* outputs untouched */
        }
        /* 6b. started: WSAENETDOWN everywhere */
        CHECK(GA(115, 0x0101, wd) == 0);
        for (uint32_t i = 0; i < sizeof fam / sizeof fam[0]; i++) {
            d2r_SetLastError(0);
            uint32_t args[5] = {7, buf, buf, 0x20, buf};
            CHECK(gcall(fam[i].ord, args) == fam[i].ret);
            CHECK(d2r_GetLastError() == D2R_WSAENETDOWN);
        }
        CHECK(d2r_socket_stub_get_stats().failures >= 18);
        CHECK(d2r_socket_stub_get_stats().startup_depth == 1);
        /* 6c. WSAGetLastError bookkeeping (same slot as GetLastError) */
        d2r_SetLastError(4242);
        CHECK(G0(111) == 4242);
        CHECK(G0(111) == 4242);                 /* not cleared by reading */
        /* 6d. WSADATA is fully initialised and last-error untouched */
        poison(wd, D2R_WSADATA_SIZE + 4);
        d2r_SetLastError(77);
        CHECK(GA(115, 0x0101, wd) == 0);
        CHECK(d2r_GetLastError() == 77);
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
        int stale = 0;
        for (uint32_t i = 0; i < D2R_WSADATA_SIZE; i++)
            if (d2r_load8(g_mem, wd + i, 0) == POISON) stale++;
        CHECK(stale == 0);
        CHECK(d2r_load8(g_mem, wd + D2R_WSADATA_SIZE, 0) == POISON);
        /* 6e. argument-error paths of WSAStartup itself */
        d2r_SetLastError(9);
        CHECK(GA(115, 0x0000, wd) == D2R_WSAVERNOTSUPPORTED);
        CHECK(GA(115, 0x0101, 0) == D2R_WSAEFAULT);
        CHECK(GA(115, 0x0101, UNMAPPED) == D2R_WSAEFAULT);
        CHECK(GA(115, 0x0101, SCR + SCR_SIZE - 8) == D2R_WSAEFAULT);
        CHECK(d2r_GetLastError() == 9);          /* return value only */
        /* 6f. refusal policy: never initialised, still terminates */
        d2r_socket_stub_reset();
        d2r_socket_stub_set_startup_policy(D2R_SOCKET_STARTUP_REFUSE);
        poison(wd, D2R_WSADATA_SIZE);
        d2r_SetLastError(5);
        CHECK(GA(115, 0x0101, wd) == D2R_WSASYSNOTREADY);
        CHECK(poisoned(wd, D2R_WSADATA_SIZE));
        CHECK(d2r_GetLastError() == 5);
        uint32_t args[5] = {7, buf, buf, 0x20, buf};
        CHECK(gcall(52, args) == 0);             /* gethostbyname NULL */
        CHECK(d2r_GetLastError() == D2R_WSANOTINITIALISED);
        d2r_socket_stub_reset();
    }

    /* 7. per-thread inet_ntoa buffers are distinct per native thread ------ */
    {
        pthread_t t0, t1;
        CHECK(pthread_create(&t0, NULL, th_main, (void *)0) == 0);
        pthread_join(t0, NULL);
        CHECK(pthread_create(&t1, NULL, th_main, (void *)1) == 0);
        pthread_join(t1, NULL);
        CHECK(th_addr[0] != 0 && th_addr[1] != 0);
        CHECK(th_addr[0] != th_addr[1]);
        char s[32];
        get_cstr(th_addr[0], s, sizeof s);
        CHECK(strcmp(s, "10.2.3.4") == 0);
        get_cstr(th_addr[1], s, sizeof s);
        CHECK(strcmp(s, "10.2.3.4") == 0);
    }

    /* 8. adapter source hygiene ------------------------------------------- */
    check_no_host_network(src_path);

    d2r_shim_reset();
    d2r_socket_stub_reset();

    if (failures) {
        fprintf(stderr, "socket_adapter_test: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("socket_adapter_test: all checks passed (24 ordinals: "
           "%u dual-proof, %u catalogue-proof, all registered)\n",
           (unsigned)NDUAL, (unsigned)(NWANT - NDUAL));
    return 0;
}
