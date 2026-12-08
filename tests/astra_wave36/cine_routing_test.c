/* Reuse the independently authored PE/IAT fixture, including its unchanged
 * legacy cases. This test links the real adapter, dispatcher and CPU. */
#define main audio_stub_fixture_main
#include "../claude_wave4/audio_stub_test.c"
#undef main
#include <assert.h>
#include <limits.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

/* Authored host provider, not a decoder or production surface resolver. */
typedef struct provider {
    d2r_memory *mem;
    unsigned opens, closes, frames, waits, copies, nexts;
    int live, status, clock_ok, lock_live;
    uint64_t now, last;
    uint32_t args[7];
    int32_t pitch;
} provider;
static provider host;
static int clock_read(provider *p, uint64_t *ns) {
    if (!p->clock_ok || p->now < p->last) return -1;
    *ns = p->now; p->last = *ns; return 0;
}
static void check_owner(void *v, d2r_memory *mem) {
    assert(v == &host && mem == host.mem);
}
static uint32_t p_open(void *v, d2r_memory *m, uint32_t file, uint32_t flags) {
    check_owner(v, m); assert(file == 0x12345678 && flags == 0x00800000);
    ++host.opens; host.live = 1; return 0x76543210;
}
static void p_close(void *v, d2r_memory *m, uint32_t object) {
    check_owner(v, m); assert(object == 0x76543210);
    ++host.closes; host.live = 0;
}
static int p_frame(void *v, d2r_memory *m, uint32_t object) {
    uint64_t ns;
    check_owner(v, m); assert(object == 0x76543210);
    if (!host.live || clock_read(v, &ns)) return -1;
    assert(ns == host.now); ++host.frames; return host.status;
}
static int p_wait(void *v, d2r_memory *m, uint32_t object) {
    uint64_t ns;
    check_owner(v, m); assert(object == 0x76543210);
    if (!host.live || clock_read(v, &ns)) return -1;
    assert(ns == host.now); ++host.waits; return host.status;
}
static int p_copy(void *v, d2r_memory *m, uint32_t object, uint32_t dest,
                  int32_t pitch, uint32_t height, uint32_t x, uint32_t y,
                  uint32_t flags) {
    check_owner(v, m);
    uint32_t got[] = {object, dest, (uint32_t)pitch, height, x, y, flags};
    assert(!memcmp(got, host.args, sizeof got));
    assert(pitch == host.pitch);
    /* Host allocation is one mapped page; height argument is deliberately
     * UINT32_MAX. Never derive a capacity from that guest word. */
    if (!host.live || !host.lock_live || dest != DATA || pitch != 64 ||
        x != 3 || y != 5 || flags != 0x10002) return -1;
    assert(d2r_mem_is_mapped(m, DATA, 4096));
    ++host.copies; return host.status;
}
static int p_next(void *v, d2r_memory *m, uint32_t object) {
    check_owner(v, m); assert(object == 0x76543210);
    if (!host.live) return -1;
    ++host.nexts; return host.status;
}
static uint32_t invoke(unsigned idx, unsigned n, uint32_t eax) {
    int balanced = 0;
    d2r_reg_put(&g_c, D2R_REG_EAX, 4, eax);
    uint32_t result = call_import(idx, host.args, n, &balanced);
    assert(balanced); return result;
}
static const char *expected_error;
static void exit_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    _exit(pc == 0xfffffff4u && strstr(what, expected_error) ? 73 : 74);
}
static void failure(unsigned idx, unsigned n, const char *name, int returns) {
    pid_t child = fork(); assert(child >= 0);
    if (!child) {
        struct rlimit limit = {0, 0}; (void)setrlimit(RLIMIT_CORE, &limit);
        expected_error = name;
        d2r_cpu_set_trap(returns ? count_trap : exit_trap, NULL);
        (void)invoke(idx, n, 0xabcdef98);
        _exit(75); /* Failed provider MUST NOT reach here. */
    }
    int status; assert(waitpid(child, &status, 0) == child);
    if (returns) assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    else assert(WIFEXITED(status) && WEXITSTATUS(status) == 73);
}
int main(void) {
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve(); assert(g_mem);
    d2r_pe_image *img = NULL;
    assert(!d2r_pe_load(g_mem, pe, build_pe(), 0, &img));
    assert(!d2r_mem_map(g_mem, DATA, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    d2r_dispatch_init(g_mem, targets, 1);
    assert(!d2r_dispatch_add_image(img));
    d2r_dispatch_set_contracts(k_real, NK_REAL);
    assert(!d2r_thread_setup_main(&g_c, g_mem));
    d2r_cpu_set_trap(count_trap, NULL);
    assert(!d2r_register_audio_stubs());
    test_tables(); test_ddraw(); test_codecs();
    assert(!failures && !ntraps);
    host = (provider){.mem=g_mem, .clock_ok=1, .lock_live=1, .now=42};
    d2r_bink_playback table = {D2R_BINK_PLAYBACK_VERSION,
        {&host, p_open, p_close}, p_frame, p_wait, p_copy, p_next};
    d2r_bink_playback empty = {0};
    assert(d2r_audio_set_bink_playback(&empty) == -1);
    assert(!d2r_audio_set_bink_playback(&table));
    /* All incomplete/version-invalid replacements preserve the live table. */
    for (unsigned i = 0; i < 7; ++i) {
        d2r_bink_playback bad = table;
        switch (i) {
        case 0: bad.lifecycle.open = NULL; break;
        case 1: bad.lifecycle.close = NULL; break;
        case 2: bad.do_frame = NULL; break;
        case 3: bad.wait = NULL; break;
        case 4: bad.copy = NULL; break;
        case 5: bad.next = NULL; break;
        default: bad.version = 99; break;
        }
        assert(d2r_audio_set_bink_playback(&bad) == -1);
        host.args[0] = 0x12345678; host.args[1] = 0x00800000;
        assert(invoke(9, 2, 55) == 0x76543210);
    }
    assert(host.opens == 7);
    /* Installation copies the table; caller storage need not remain live. */
    d2r_bink_playback replacement = table;
    assert(!d2r_audio_set_bink_playback(&replacement));
    memset(&replacement, 0, sizeof replacement);
    host.args[0] = 0x76543210;
    d2r_audio_stub_reset_counts();
    assert(invoke(7, 1, 55) == 0 && host.frames == 1);
    assert(invoke(12, 1, 55) == 0 && host.waits == 1);
    host.status = 1;
    assert(invoke(12, 1, 55) == 1 && host.waits == 2);
    assert(invoke(8, 1, 0x87654321) == 0x87654321);
    host.status = 0;
    assert(invoke(8, 1, 0x98765432) == 0x98765432 && host.nexts == 2);
    uint32_t copy[] = {0x76543210, DATA, 64, UINT32_MAX, 3, 5, 0x10002};
    memcpy(host.args, copy, sizeof copy); host.pitch = 64;
    assert(invoke(5, 7, 55) == 1 && host.copies == 1);
    assert(d2r_audio_stub_total_calls() == 6);
    for (unsigned i = 0; i < d2r_audio_stub_count(); ++i) {
        const char *name = d2r_audio_stub_info_at(i)->name;
        unsigned want = !strcmp(name, "_BinkDoFrame@4") ||
                        !strcmp(name, "_BinkCopyToBuffer@28") ? 1 :
                        !strcmp(name, "_BinkWait@4") ||
                        !strcmp(name, "_BinkNextFrame@4") ? 2 : 0;
        assert(d2r_audio_stub_call_count(i) == want);
    }
    unsigned ids[] = {7, 12, 5, 8};
    const char *names[] = {"BinkDoFrame:", "BinkWait:", "BinkCopyToBuffer:", "BinkNextFrame:"};
    for (unsigned i = 0; i < 4; ++i) {
        host.status = -1; failure(ids[i], i == 2 ? 7 : 1, names[i], 0);
        host.status = 2; failure(ids[i], i == 2 ? 7 : 1, names[i], 0);
    }
    host.status = -1; failure(7, 1, names[0], 1);
    host.status = 0; host.clock_ok = 0;
    failure(7, 1, names[0], 0); failure(12, 1, names[1], 0);
    host.clock_ok = 1; host.now = 41;
    failure(7, 1, names[0], 0); failure(12, 1, names[1], 0);
    host.now = 43; host.lock_live = 0; failure(5, 7, names[2], 0);
    host.lock_live = 1;
    host.args[2] = 0x80000000; host.pitch = INT32_MIN;
    failure(5, 7, names[2], 0);
    host.args[2] = UINT32_MAX; host.pitch = -1;
    failure(5, 7, names[2], 0);
    host.args[2] = INT32_MAX; host.pitch = INT32_MAX;
    failure(5, 7, names[2], 0);
    memcpy(host.args, copy, sizeof copy); host.pitch = 64;
    assert(invoke(4, 1, 0x11223344) == 0x11223344 && host.closes == 1);
    failure(7, 1, names[0], 0);
    d2r_bink_lifecycle bad_lifecycle = {0};
    assert(d2r_audio_set_bink_lifecycle(&bad_lifecycle) == -1);
    failure(7, 1, names[0], 0); /* invalid legacy replacement kept frames */
    assert(!d2r_audio_set_bink_lifecycle(&table.lifecycle));
    assert(invoke(7, 1, 55) == 0); /* frame routing disabled */
    assert(!d2r_audio_set_bink_playback(&table));
    assert(!d2r_audio_set_bink_lifecycle(NULL));
    assert(invoke(9, 2, 55) == 0 && invoke(5, 7, 55) == 0);
    assert(!d2r_audio_set_bink_playback(&table));
    assert(!d2r_audio_set_bink_playback(NULL));
    for (unsigned i = 0; i < 4; ++i) assert(invoke(ids[i], i == 2 ? 7 : 1, 55) == 0);
    assert(invoke(9, 2, 55) == 0);
    assert(!d2r_audio_set_bink_playback(NULL));
    assert(!ntraps && !failures);
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    memset(&g_c, 0, sizeof g_c); memset(&host, 0, sizeof host);
    assert(!d2r_pe_destroy(img)); assert(!d2r_mem_destroy(g_mem)); g_mem = NULL;
    puts("cine routing: PASS (real IAT/stdcall/EAX, provider, clock/lock failures, tables, counters, teardown)");
    return 0;
}
