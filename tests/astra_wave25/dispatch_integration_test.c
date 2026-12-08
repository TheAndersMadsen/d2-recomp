/* Authored PE/import fixtures only. Link address_space, cpu, dispatch,
 * pe_image, winshim and platform/host/game_session with -pthread -lm.
 * Negative control: -DNEGATIVE_REMOVE -Wl,--wrap=d2r_dispatch_remove_image.
 * No simultaneous guest processes: every session joins before the next starts.
 */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "game_session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define REQUIRE(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); \
} } while (0)

/* Deliberately leave a live, cached image registered. The unchanged oracle
 * must reject this before any PE/arena release, without relying on a crash. */
#ifdef NEGATIVE_REMOVE
int __wrap_d2r_dispatch_remove_image(const d2r_pe_image *image) {
    (void)image;
    return 0;
}
#endif

static unsigned calls, traps, checks;
static char trap_message[640];
static void trap(const char *message, uint32_t pc, void *user) {
    (void)pc; (void)user;
    traps++;
    snprintf(trap_message, sizeof trap_message, "%s", message);
}
static uint32_t first(d2r_cpu *cpu, const uint32_t *args) {
    REQUIRE(d2r_current_cpu() == cpu);
    calls++;
    return args[0] + 100;
}
static uint32_t second(d2r_cpu *cpu, const uint32_t *args) {
    REQUIRE(d2r_current_cpu() == cpu);
    calls++;
    return args[0] + 200;
}
static void put16(unsigned char *p, unsigned n) {
    p[0] = (unsigned char)n; p[1] = (unsigned char)(n >> 8);
}
static void put32(unsigned char *p, uint32_t n) {
    put16(p, n); put16(p + 2, n >> 16);
}
static d2r_pe_image *load_image(d2r_memory *mem, uint32_t base,
                                const char *dll) {
    /* One inert read/write section; named Step and ordinal 7 imports.
     * Preferred base equals requested base, so no relocation is needed. */
    unsigned char pe[0x600] = {0};
    pe[0] = 'M'; pe[1] = 'Z'; put32(pe + 0x3c, 0x80);
    pe[0x80] = 'P'; pe[0x81] = 'E';
    put16(pe + 0x84, 0x14c); put16(pe + 0x86, 1);
    put16(pe + 0x94, 224); put16(pe + 0x96, 0x2102);
    unsigned char *opt = pe + 0x98;
    put16(opt, 0x10b); put32(opt + 28, base);
    put32(opt + 32, 0x1000); put32(opt + 36, 0x200);
    put32(opt + 56, 0x2000); put32(opt + 60, 0x200);
    put32(opt + 92, 16); put32(opt + 104, 0x1000);
    put32(opt + 108, 40);
    unsigned char *section = pe + 0x178;
    memcpy(section, ".data", 5); put32(section + 8, 0x400);
    put32(section + 12, 0x1000); put32(section + 16, 0x400);
    put32(section + 20, 0x200); put32(section + 36, 0xc0000040);
    put32(pe + 0x200, 0x1080); put32(pe + 0x20c, 0x1060);
    put32(pe + 0x210, 0x10a0);
    REQUIRE(strlen(dll) < 32);
    strcpy((char *)pe + 0x260, dll);
    put32(pe + 0x280, 0x10c0); put32(pe + 0x284, 0x80000007);
    put32(pe + 0x2a0, 0x10c0); put32(pe + 0x2a4, 0x80000007);
    memcpy(pe + 0x2c2, "Step", 5);
    d2r_pe_image *image = NULL;
    REQUIRE(d2r_pe_load(mem, pe, sizeof pe, base, &image) == 0);
    REQUIRE(image != NULL);
    REQUIRE(d2r_dispatch_add_image(image) == 0);
    return image;
}

/* Use the raw dispatcher so d2r_call_guest's stack restoration cannot hide
 * stale cached callee-pop counts. Returning traps are only unresolved imports;
 * every stack access here is to fully mapped, valid storage. */
static void invoke(d2r_cpu *cpu, uint32_t thunk, int pop, uint32_t answer,
                   const char *diagnostic) {
    uint32_t sp = D2R_MAIN_ESP - 64;
    const uint32_t words[] = {0x12344321, 0xabcdef00, 17, 0x45677654};
    for (unsigned i = 0; i < 4; i++)
        d2r_store32(cpu->mem, sp - 4 + 4 * i, words[i], 0);
    d2r_reg_put(cpu, D2R_REG_ESP, 4, sp);
    d2r_reg_put(cpu, D2R_REG_EIP, 4, 0x401234);
    d2r_reg_put(cpu, D2R_REG_EAX, 4, 0x55667788);
    unsigned before = calls;
    traps = 0; trap_message[0] = 0;
    d2r_dispatch(cpu, thunk, 0x401234);
    REQUIRE(traps == (pop < 0 ? 1u : 0u));
    REQUIRE(calls == before + (pop < 0 ? 0u : 1u));
    REQUIRE(d2r_reg_get(cpu, D2R_REG_ESP, 4) == sp +
            (pop < 0 ? 0u : 4u + (uint32_t)pop));
    REQUIRE(d2r_reg_get(cpu, D2R_REG_EIP, 4) ==
            (pop < 0 ? 0x401234u : words[1]));
    REQUIRE(d2r_reg_get(cpu, D2R_REG_EAX, 4) ==
            (pop < 0 ? 0x55667788u : answer));
    if (diagnostic) REQUIRE(strstr(trap_message, diagnostic) != NULL);
    for (unsigned i = 0; i < 4; i++)
        REQUIRE(d2r_load32(cpu->mem, sp - 4 + 4 * i, 0) == words[i]);
    REQUIRE(d2r_current_cpu() == NULL);
    checks++;
}

static int run_session(d2r_game_session *session, void *user) {
    unsigned round = *(unsigned *)user;
    REQUIRE(!d2r_game_session_stopping(session));
    REQUIRE(d2r_dispatch_memory() == NULL);
    REQUIRE(d2r_dispatch_get_stats().shim_calls == 0);
    d2r_pe_reset_thunk_region(); /* prior session already released all images */
    d2r_memory *mem = d2r_mem_reserve(); REQUIRE(mem);
    d2r_dispatch_init(mem, NULL, 0);
    d2r_cpu cpu; REQUIRE(d2r_thread_setup_main(&cpu, mem) == 0);
    d2r_cpu_set_trap(trap, NULL);
    d2r_pe_image *a = load_image(mem, 0x400000, "alpha.dll");
    d2r_pe_image *b = load_image(mem, 0x500000, "beta.dll");
    REQUIRE(b != NULL);
    uint32_t ta = d2r_load32(mem, 0x4010a0, 0);
    uint32_t tb = d2r_load32(mem, 0x5010a4, 0);
    REQUIRE(ta == D2R_PE_THUNK_BASE); /* deliberately reused across sessions */
    /* No inherited shim registrations, even for identical DLL/name/ordinal. */
    invoke(&cpu, ta, -1, 0, "no registered shim");
    invoke(&cpu, tb, -1, 0, "no registered shim");
    d2r_import_contract *contracts = calloc(2, sizeof *contracts);
    REQUIRE(contracts);
    /* Alternate convention between sessions to catch stale contracts/pop. */
    int pop = round % 2 ? 0 : 4;
    d2r_conv conv = pop ? D2R_CONV_STDCALL : D2R_CONV_CDECL;
    uint8_t contract_conv = pop ? D2R_CONTRACT_STDCALL : D2R_CONTRACT_CDECL;
    contracts[0] = (d2r_import_contract){"alpha.dll", "Step", 0, contract_conv, 4};
    contracts[1] = (d2r_import_contract){"beta.dll", NULL, 7, contract_conv, 4};
    d2r_dispatch_set_contracts(contracts, 2);
    char dll[] = "ALPHA.DLL", name[] = "Step";
    REQUIRE(d2r_register_shim(dll, name, first, 1, conv) == 0);
    memset(dll, 'x', sizeof dll - 1); memset(name, 'x', sizeof name - 1);
    REQUIRE(d2r_register_shim_ordinal("BETA.DLL", 7, second, 1, conv) == 0);
    invoke(&cpu, ta, pop, 117, NULL);
    invoke(&cpu, tb, pop, 217, NULL);

    REQUIRE(d2r_dispatch_remove_image(a) == 0);
    /* Critical negative-control oracle executes while a is still alive. */
    invoke(&cpu, ta, -1, 0, "no import");
    REQUIRE(d2r_pe_destroy(a) == 0); a = NULL;
    invoke(&cpu, tb, pop, 217, NULL); /* another image's registration survives */
    d2r_shim_reset();
    invoke(&cpu, tb, -1, 0, "no registered shim");
    /* Reset clears shims, not contracts: a mismatched rebind must fail. */
    d2r_conv opposite = pop ? D2R_CONV_CDECL : D2R_CONV_STDCALL;
    REQUIRE(d2r_register_shim_ordinal("beta.dll", 7, first, 1, opposite) == 0);
    invoke(&cpu, tb, -1, 0, "contract");
    contracts[1].conv = pop ? D2R_CONTRACT_CDECL : D2R_CONTRACT_STDCALL;
    d2r_dispatch_set_contracts(contracts, 2); /* required after borrowed edit */
    invoke(&cpu, tb, pop ? 0 : 4, 117, NULL);

    /* Only this worker used guest runtime; callbacks have returned. The
     * arena-backed TEB belongs to this worker, so unbind on this same thread. */
    d2r_teb *old_teb = d2r_mem_host_ptr(mem, D2R_MAIN_TEB, sizeof *old_teb);
    REQUIRE(d2r_teb_install(NULL) == old_teb);
    REQUIRE(d2r_teb_current() != old_teb);
    d2r_dispatch_shutdown();
    memset(&cpu, 0, sizeof cpu);
    free(contracts); contracts = NULL;
    REQUIRE(d2r_dispatch_memory() == NULL);
    REQUIRE(d2r_current_cpu() == NULL);
    REQUIRE(d2r_dispatch_get_stats().shim_calls == 0);
    REQUIRE(d2r_dispatch_get_stats().unresolved == 0);
    REQUIRE(d2r_mem_destroy(mem) == 0); mem = NULL; b = NULL;
    /* b's record was arena-owned; shutdown removed its borrowed reference. */
    char description[128];
    d2r_dispatch_describe(tb, description, sizeof description);
    REQUIRE(strstr(description, "no import"));
    d2r_dispatch_shutdown();
    printf("PASS session %u: two-image removal, copied identity, reset/contract rebind, teardown\n", round);
    return (int)round + 10;
}

/* No video is produced. Any backend call would indicate unintended work. */
static int surface(void *p, uint32_t w, uint32_t h) {
    (void)p; (void)w; (void)h; REQUIRE(0); return 0;
}
static void destroy(void *p, int h) { (void)p; (void)h; REQUIRE(0); }
static void palette(void *p, const d2r_palette *v) { (void)p; (void)v; REQUIRE(0); }
static void upload(void *p, int h, const uint32_t *v, uint32_t pitch,
                   const d2r_rect *r) {
    (void)p; (void)h; (void)v; (void)pitch; (void)r; REQUIRE(0);
}
static double now(void) {
    struct timespec t; REQUIRE(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
int main(void) {
    const d2r_video_backend backend = {"unused", NULL, surface, destroy,
                                      palette, upload, destroy};
    for (unsigned round = 0; round < 3; round++) {
        d2r_game_session *s = d2r_game_session_create(&backend, 1); REQUIRE(s);
        REQUIRE(d2r_game_session_start(s, run_session, &round) == 1);
        int result = -1, joined;
        double deadline = now() + 20;
        while ((joined = d2r_game_session_try_join(s, &result)) == 0) {
            REQUIRE(now() < deadline); /* watchdog, not a correctness oracle */
            const struct timespec pause = {0, 1000000};
            nanosleep(&pause, NULL);
        }
        REQUIRE(joined == 1 && result == (int)round + 10);
        REQUIRE(d2r_game_session_destroy(s) == 1);
        REQUIRE(d2r_dispatch_memory() == NULL);
    }
    REQUIRE(checks == 27 && calls == 12);
    printf("PASS dispatch integration: sessions=3 checked_transfers=%u shim_calls=%u\n",
           checks, calls);
    return 0;
}
