/* Authored PE only. Production six-function host drives all compositions.
 * Link wrappers inject bounded failures; successful joins/destruction are real. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "game_primary_host.h"
#include "d2r/teb.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

typedef struct fixture {
    d2r_game_primary_host *host;
    d2r_memory *mem;
    d2r_pe_image *image;
    d2r_mem_owner metadata;
    d2r_apple_controls controls;
    d2r_apple_user32_input input;
    d2r_apple_lifecycle *life;
    d2r_game_launch_spec spec;
    uint32_t args[2];
    d2r_game_primary_host_result result;
    int fail_alloc, fail_host, fail_session, fail_primary, fail_adopt, fail_create;
    int fail_add, fail_join, fail_map, fail_unmap, terminal_map, terminal_unmap;
    int fail_protect, fail_arena, fail_runtime_destroy, fail_session_destroy;
    int map_calls, unmap_calls, arena_calls, metadata_frees, guest_frees;
    int joins, input_frees, session_frees, result_reads, transfers, started;
    int tls_delay;
    atomic_int entered, returned, tls_entered, tls_done, join_started;
    pthread_t worker;
} fixture;
static fixture *f;
static pthread_key_t key;
static int cases;
static void wait_for(atomic_int *a) { while (!atomic_load(a)) sched_yield(); }
static void tail(void *p) {
    (void)p;
    atomic_store(&f->tls_entered, 1);
    struct timespec delay = {0, 30000000};
    if (f->tls_delay) { wait_for(&f->join_started); nanosleep(&delay, NULL); }
    atomic_store(&f->tls_done, 1);
}
void *__real_calloc(size_t, size_t);
void *__wrap_calloc(size_t n, size_t z) {
    if (f && f->fail_alloc) { f->fail_alloc = 0; return NULL; }
    return __real_calloc(n, z);
}
d2r_u32_host *__real_d2r_u32_host_create(const d2r_u32_host_config *, const d2r_u32_host_services *);
d2r_u32_host *__wrap_d2r_u32_host_create(const d2r_u32_host_config *c, const d2r_u32_host_services *s) {
    if (f->fail_host) { f->fail_host = 0; return NULL; }
    assert(!s && c->events == D2R_U32_HOST_EVENTS_PUSHED);
    return __real_d2r_u32_host_create(c, s);
}
void __real_d2r_u32_host_destroy(d2r_u32_host *h);
void __wrap_d2r_u32_host_destroy(d2r_u32_host *h) {
    assert(!f->input.host && !d2r_dispatch_memory());
    if (f->started) assert(f->joins == 1 && atomic_load(&f->tls_done));
    ++f->input_frees; __real_d2r_u32_host_destroy(h);
}
d2r_apple_session *__real_d2r_apple_session_create(const d2r_video_backend *, uint32_t, d2r_apple_lifecycle *, d2r_apple_user32_input *);
d2r_apple_session *__wrap_d2r_apple_session_create(const d2r_video_backend *v, uint32_t n, d2r_apple_lifecycle *l, d2r_apple_user32_input *i) {
    if (f->fail_session) { f->fail_session = 0; return NULL; }
    return __real_d2r_apple_session_create(v, n, l, i);
}
int __real_d2r_apple_session_destroy(d2r_apple_session *s);
int __wrap_d2r_apple_session_destroy(d2r_apple_session *s) {
    if (f->fail_session_destroy) { --f->fail_session_destroy; return 0; }
    int rc = __real_d2r_apple_session_destroy(s);
    if (rc) ++f->session_frees;
    return rc;
}
int __real_d2r_apple_session_pump(d2r_apple_session *, int);
int __wrap_d2r_apple_session_pump(d2r_apple_session *s, int present) {
    assert(!f->session_frees); /* catches cached destroyed Apple pointer */
    return __real_d2r_apple_session_pump(s, present);
}
d2r_game_primary *__real_d2r_game_primary_create(d2r_game_runtime *, d2r_memory *);
d2r_game_primary *__wrap_d2r_game_primary_create(d2r_game_runtime *r, d2r_memory *m) {
    if (f->fail_primary) { f->fail_primary = 0; return NULL; }
    return __real_d2r_game_primary_create(r, m);
}
d2r_game_runtime_session *__real_d2r_game_runtime_session_adopt(d2r_game_runtime **, d2r_apple_session **, const d2r_game_runtime_session_hooks *);
d2r_game_runtime_session *__wrap_d2r_game_runtime_session_adopt(d2r_game_runtime **r, d2r_apple_session **s, const d2r_game_runtime_session_hooks *h) {
    if (f->fail_adopt) { f->fail_adopt = 0; return NULL; }
    return __real_d2r_game_runtime_session_adopt(r, s, h);
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *u) {
    if (f->fail_create) { f->fail_create = 0; return EAGAIN; }
    int rc = __real_pthread_create(t, a, fn, u);
    if (!rc) { f->worker = *t; f->started = 1; }
    return rc;
}
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t t, void **u) {
    assert(pthread_equal(t, f->worker));
    if (f->fail_join) { --f->fail_join; return EINVAL; }
    assert(!f->metadata_frees && !f->guest_frees && !f->result_reads);
    if (f->tls_delay) assert(!atomic_load(&f->tls_done));
    atomic_store(&f->join_started, 1);
    int rc = __real_pthread_join(t, u);
    assert(!rc && atomic_load(&f->tls_done));
    ++f->joins; return rc;
}
int __real_d2r_game_primary_run(d2r_apple_session *, void *);
int __wrap_d2r_game_primary_run(d2r_apple_session *s, void *p) {
    assert(!pthread_setspecific(key, (void *)1));
    atomic_store(&f->entered, 1);
    d2r_cpu *prior_cpu = d2r_current_cpu();
    d2r_teb *prior_teb = d2r_teb_current();
    int rc = __real_d2r_game_primary_run(s, p);
    assert(d2r_current_cpu() == prior_cpu && d2r_teb_current() == prior_teb);
    atomic_store(&f->returned, 1);
    return rc;
}
int __real_d2r_game_primary_result_read(d2r_game_primary *, d2r_game_primary_result *, uint32_t *);
int __wrap_d2r_game_primary_result_read(d2r_game_primary *p, d2r_game_primary_result *r, uint32_t *eax) {
    assert(f->joins == 1 && atomic_load(&f->tls_done) && !d2r_dispatch_memory());
    ++f->result_reads;
    return __real_d2r_game_primary_result_read(p, r, eax);
}
int __real_d2r_game_primary_take_arena(d2r_game_primary *, d2r_memory **);
int __wrap_d2r_game_primary_take_arena(d2r_game_primary *p, d2r_memory **m) {
    assert(!f->input.host && !d2r_dispatch_memory() && !f->metadata_frees);
    if (f->started) assert(f->joins == 1);
    int rc = __real_d2r_game_primary_take_arena(p, m);
    if (rc) ++f->transfers;
    return rc;
}
int __real_d2r_dispatch_add_image(const d2r_pe_image *);
int __wrap_d2r_dispatch_add_image(const d2r_pe_image *i) {
    if (f->fail_add) { f->fail_add = 0; return -1; }
    return __real_d2r_dispatch_add_image(i);
}
int __real_d2r_mem_map(d2r_memory *, uint32_t, uint32_t, int);
int __wrap_d2r_mem_map(d2r_memory *m, uint32_t a, uint32_t n, int prot) {
    if (a == D2R_MAIN_STACK_LIMIT || a == D2R_MAIN_TEB || a == D2R_PEB) {
        ++f->map_calls;
        if (f->map_calls == f->fail_map) return -1;
        if (f->map_calls == f->terminal_map) f->fail_protect = 2;
    }
    return __real_d2r_mem_map(m, a, n, prot);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if (a == D2R_MAIN_STACK_LIMIT || a == D2R_MAIN_TEB || a == D2R_PEB) {
        ++f->unmap_calls;
        if (f->fail_unmap) { --f->fail_unmap; return -1; }
        if (f->terminal_unmap) { f->terminal_unmap = 0; f->fail_protect = 2; }
    }
    return __real_d2r_mem_unmap(m, a, n);
}
int __real_mprotect(void *, size_t, int);
int __wrap_mprotect(void *p, size_t n, int prot) {
    if (f && f->fail_protect) { --f->fail_protect; errno = ENOMEM; return -1; }
    return __real_mprotect(p, n, prot);
}
int __real_munmap(void *, size_t);
int __wrap_munmap(void *p, size_t n) {
    if (f && n == (UINT64_C(1) << 32)) {
        ++f->arena_calls;
        assert(!d2r_dispatch_memory());
        if (f->fail_arena) { --f->fail_arena; errno = EBUSY; return -1; }
    }
    return __real_munmap(p, n);
}
void __real_d2r_guest_session_destroy(d2r_guest_session *);
void __wrap_d2r_guest_session_destroy(d2r_guest_session *s) {
    assert(f->metadata_frees == 1 && !d2r_dispatch_memory());
    ++f->guest_frees; __real_d2r_guest_session_destroy(s);
}
int __real_d2r_game_runtime_destroy(d2r_game_runtime **);
int __wrap_d2r_game_runtime_destroy(d2r_game_runtime **r) {
    if (r && *r && f->fail_runtime_destroy) {
        assert(f->metadata_frees == 1 && !f->guest_frees);
        --f->fail_runtime_destroy; return 0;
    }
    return __real_d2r_game_runtime_destroy(r);
}
static void metadata_release(d2r_mem_owner *o) {
    assert(o == &f->metadata && !d2r_dispatch_memory());
    assert(!f->guest_frees && !f->input.host);
    if (f->started) assert(f->joins == 1 && f->result_reads == 1);
    ++f->metadata_frees;
}
#include "primary_host_fixture.h" /* recipe-pinned authored bytes/digests */
static const d2r_guest_certificate *const certs[] = {&d2r_game_primary_host_certificate};
static void init(fixture *s, unsigned mode) {
    memset(s, 0, sizeof *s); f = s;
    atomic_init(&s->entered, 0); atomic_init(&s->returned, 0);
    atomic_init(&s->tls_entered, 0); atomic_init(&s->tls_done, 0);
    atomic_init(&s->join_started, 0);
    d2r_pe_reset_thunk_region();
    s->mem = d2r_mem_reserve(); assert(s->mem);
    assert(!d2r_pe_load(s->mem, pe, sizeof pe, 0, &s->image));
    s->metadata.release = metadata_release;
    d2r_mem_attach_owner(s->mem, &s->metadata);
    d2r_apple_controls_init(&s->controls, NULL);
    d2r_apple_user32_input_init(&s->input, &s->controls, NULL, NULL, NULL);
    s->life = d2r_apple_lifecycle_create(NULL, NULL); assert(s->life);
    s->args[0] = mode; s->args[1] = 73;
    s->spec = (d2r_game_launch_spec){.targets=&d2r_game_primary_host_target,
        .target_count=1, .contracts=&d2r_game_primary_host_contract, .contract_count=1,
        .identity={D2R_TEST_PE_SHA256,D2R_TEST_CLOSURE_SHA256,0x400000,0x2000}, .entry=0x401000,
        .arguments=s->args, .argument_count=2, .command_line="authored.exe",
        .module_path="C:\\authored.exe", .current_directory="C:\\", .sandbox_root="/tmp",
        .guest_certificates=certs, .guest_certificate_count=1};
}
/* No capture is installed by the admitted closure; destination never runs. */
static int surface(void *u, uint32_t w, uint32_t h) { (void)u; (void)w; (void)h; assert(0); return 0; }
static void destroy_surface(void *u, int h) { (void)u; (void)h; assert(0); }
static void palette(void *u, const d2r_palette *p) { (void)u; (void)p; assert(0); }
static void upload(void *u, int h, const uint32_t *p, uint32_t n, const d2r_rect *r) {
    (void)u; (void)h; (void)p; (void)n; (void)r; assert(0);
}
static void present(void *u, int h) { (void)u; (void)h; assert(0); }
static const d2r_video_backend destination = {"unused", NULL, surface, destroy_surface, palette, upload, present};
static int prepare(void) {
    char error[180];
    int rc = d2r_game_primary_host_prepare(&f->host, &f->mem, &f->image, &f->spec,
                                         &destination, 1, f->life, &f->input, error, sizeof error);
    if (!rc) fprintf(stderr, "prepare refused: %s\n", error);
    return rc;
}
static int poll(void) {
    char error[180];
    return d2r_game_primary_host_poll(f->host, 0, &f->result, error, sizeof error);
}
static int abort_host(void) {
    char error[180];
    return d2r_game_primary_host_abort_unstarted(f->host, &f->result, error, sizeof error);
}
static int until_nonzero(void) { int rc; do { rc = poll(); sched_yield(); } while (!rc); return rc; }
static void token_busy(void) {
    /* Same loaded geometry in another arena; no new owner can take the token.
     * Use real runtime API (no second host/input), do not reset live globals. */
    d2r_memory *m = d2r_mem_reserve(); d2r_pe_image *i = NULL;
    assert(m && !d2r_pe_load(m, pe, sizeof pe, 0, &i));
    d2r_game_runtime *r = NULL; char error[180];
    assert(!d2r_game_runtime_prepare(&r, m, i, &f->spec, error, sizeof error));
    assert(!r && strstr(error, "token busy"));
    /* A separate arena: exclude its destruction from owned-arena evidence. */
    fixture *saved = f; f = NULL;
    assert(!d2r_mem_destroy(m)); f = saved;
}
static void finish_case(const char *name, int owned_guest, int expected_input) {
    assert(f->result.complete && f->result.snapshot_valid && f->result.cleanup_status == 1);
    assert(f->metadata_frees == 1 && f->guest_frees == owned_guest);
    assert(f->input_frees == expected_input && !f->input.host);
    d2r_game_primary_host_result copy = f->result, final = {0};
    assert(d2r_game_primary_host_destroy(&f->host, &final) && !f->host);
    assert(!memcmp(&copy, &final, sizeof final));
    assert(d2r_game_primary_host_destroy(&f->host, NULL));
    d2r_apple_lifecycle_destroy(f->life);
    printf("PASS %s\n", name); ++cases;
}
static void *wrong_thread(void *p) {
    (void)p;
    assert(!d2r_game_primary_host_start(f->host));
    assert(!d2r_game_primary_host_stop(f->host, 7));
    assert(d2r_game_primary_host_poll(f->host, 0, NULL, NULL, 0) == -1);
    assert(d2r_game_primary_host_abort_unstarted(f->host, NULL, NULL, 0) == -1);
    d2r_game_primary_host *h = f->host;
    assert(!d2r_game_primary_host_destroy(&h, NULL) && h == f->host);
    return NULL;
}
static void run_case(unsigned mode, int variant) {
    fixture s; init(&s, mode);
    s.tls_delay = variant == 1;
    if (variant == 8) s.args[1] = 0;
    assert(prepare() && s.host && !s.mem && !s.image);
    assert(!d2r_game_primary_host_destroy(&s.host, NULL));
    if (variant == 1) {
        pthread_t other;
        assert(!__real_pthread_create(&other, NULL, wrong_thread, NULL));
        assert(!__real_pthread_join(other, NULL));
    }
    if (variant == 2) s.fail_join = 1;
    if (variant == 3) s.fail_unmap = 1;
    if (variant == 4) { s.terminal_unmap = 1; s.fail_arena = 2; }
    if (variant == 5) s.fail_runtime_destroy = 2;
    if (variant == 6) s.fail_session_destroy = 1;
    if (variant >= 10 && variant <= 12) s.fail_map = variant - 9;
    if (variant >= 20 && variant <= 22) { s.terminal_map = variant - 19; s.fail_arena = 2; }
    assert(d2r_game_primary_host_start(s.host));
    assert(!d2r_game_primary_host_start(s.host));
    assert(abort_host() == -1); /* rejected repeat start cannot select abort */
    wait_for(&s.entered);
    if (mode == 1) {
        wait_for(&s.returned);
        assert(d2r_game_primary_host_stop(s.host, 99));
    }
    if (mode == 2) {
        assert(poll() == 0 && !s.result.snapshot_valid);
        if (variant == 7) d2r_apple_lifecycle_stop(s.life);
        else { assert(d2r_game_primary_host_stop(s.host, 91)); assert(d2r_game_primary_host_stop(s.host, 92)); }
    }
    int rc, failures = 0;
    d2r_game_primary_host_result saved = {0};
    while ((rc = until_nonzero()) != 1) {
        assert(rc == -2 || (variant == 2 && rc == -1));
        ++failures;
        assert(!d2r_game_primary_host_destroy(&s.host, NULL));
        assert(!s.guest_frees);
        token_busy();
        if (s.result.snapshot_valid) {
            if (saved.snapshot_valid) {
                assert(saved.eax == s.result.eax && saved.stop_code == s.result.stop_code);
                assert(saved.run == s.result.run && saved.eax_valid == s.result.eax_valid);
            }
            saved = s.result;
        }
    }
    if (variant == 4) assert(failures == 3 && s.arena_calls == 3 && s.unmap_calls == 1);
    if (variant >= 20 && variant <= 22) assert(failures == 2 && s.arena_calls == 3 && !s.unmap_calls);
    if (variant == 5) assert(failures == 2 && s.arena_calls == 1);
    if (variant == 2 || variant == 3 || variant == 6) assert(failures == 1);
    assert(s.joins == 1 && s.transfers == 1 && s.result_reads == 1 && s.session_frees == 1);
    assert(s.result.run_valid && s.result.started);
    if (variant >= 10) {
        assert(s.result.run == D2R_PRIMARY_SETUP_FAILED && !s.result.eax_valid);
    } else if (mode == 0) {
        assert(s.result.run == D2R_PRIMARY_RETURNED && s.result.eax_valid && s.result.eax == 73);
        assert(s.result.stop_code_valid && !s.result.stop_code && s.result.synthesized_stop);
    } else {
        assert(s.result.run == D2R_PRIMARY_STOPPED && !s.result.eax_valid);
        assert(s.result.stop_code_valid && s.result.stop_code == (mode == 1 ? s.args[1] : variant == 7 ? 0u : 91u));
        assert(!s.result.synthesized_stop);
    }
    assert(poll() == 1 && s.result_reads == 1);
    char name[80]; snprintf(name, sizeof name, "run mode=%u fault=%d", mode, variant);
    finish_case(name, 1, 1);
}
static void abort_case(int fault) {
    fixture s; init(&s, 0);
    if (fault == 1) s.fail_host = 1;
    if (fault == 2) s.fail_session = 1;
    if (fault == 3) s.spec.identity.pe_sha256 = "bad";
    if (fault == 4) s.fail_add = 1;
    if (fault == 5) s.fail_primary = 1;
    if (fault == 6) s.fail_adopt = 1;
    int ok = prepare();
    assert(ok == (fault == 0 || fault >= 7));
    assert(s.host && !s.mem && !s.image);
    if (fault == 7) {
        s.fail_create = 1;
        assert(!d2r_game_primary_host_start(s.host));
        assert(!d2r_game_primary_host_start(s.host));
    }
    if (fault == 8) {
        assert(d2r_game_primary_host_stop(s.host, 17));
        assert(!d2r_game_primary_host_start(s.host));
    }
    s.fail_arena = 2;
    assert(abort_host() == -2);
    assert(!d2r_game_primary_host_start(s.host));
    assert(!d2r_game_primary_host_destroy(&s.host, NULL));
    assert(!s.metadata_frees && !s.guest_frees);
    if (fault == 0 || fault >= 4) token_busy();
    assert(abort_host() == -2);
    assert(abort_host() == 1 && abort_host() == 1);
    assert(!s.result.run_valid && !s.result.eax_valid && !s.result.started);
    assert(!atomic_load(&s.entered) && !s.joins && s.arena_calls == 3);
    char name[80]; snprintf(name, sizeof name, "abort fault=%d", fault);
    finish_case(name, fault == 0 || fault >= 4, fault != 1);
}
static void refusal_case(int fault) {
    fixture s; init(&s, 0);
    d2r_memory *m = s.mem; d2r_pe_image *i = s.image;
    d2r_game_launch_spec original = s.spec;
    d2r_target bad = d2r_game_primary_host_target;
    if (fault == 0) s.fail_alloc = 1;
    if (fault == 1) { bad.fn = NULL; s.spec.targets = &bad; }
    if (fault == 2) { s.spec.guest_certificates = NULL; s.spec.guest_certificate_count = 0; }
    if (fault == 3) s.args[0] = 3;
    if (fault == 4) s.spec.contract_count = 0;
    assert(!prepare() && !s.host && s.mem == m && s.image == i);
    s.spec = original; s.args[0] = 0;
    assert(prepare() && abort_host() == 1);
    char name[80]; snprintf(name, sizeof name, "preacquisition refusal=%d", fault);
    finish_case(name, 1, 1);
}
static atomic_int origin_gate, origin_sampled, origin_release;
static pthread_t origin_owner;
int __real_d2r_guest_exit_code(const d2r_guest_session *, uint32_t *);
int __wrap_d2r_guest_exit_code(const d2r_guest_session *g, uint32_t *code) {
    int rc = __real_d2r_guest_exit_code(g, code);
    /* Gate only the worker's host-origin read, after adapter return. */
    if (atomic_load(&origin_gate) && atomic_load(&f->returned) &&
        !pthread_equal(pthread_self(), origin_owner)) {
        assert(!rc);
        atomic_store(&origin_sampled, 1);
        wait_for(&origin_release);
    }
    return rc;
}
static void origin_case(int explicit, int retry) {
    fixture s; init(&s, 0); origin_owner = pthread_self();
    atomic_store(&origin_gate, 1); atomic_store(&origin_sampled, 0);
    atomic_store(&origin_release, 0);
    assert(prepare() && d2r_game_primary_host_start(s.host));
    wait_for(&origin_sampled);
    if (explicit) assert(d2r_game_primary_host_stop(s.host, 19));
    else d2r_apple_lifecycle_stop(s.life);
    /* Notification is held back; this tick publishes lifecycle stop first. */
    assert(poll() == 0 && !s.result.snapshot_valid);
    assert(!s.joins && !s.metadata_frees && !s.guest_frees);
    s.fail_runtime_destroy = retry ? 2 : 0;
    atomic_store(&origin_release, 1);
    if (retry) {
        assert(until_nonzero() == -2);
        assert(s.result.snapshot_valid && !s.result.synthesized_stop);
        d2r_game_primary_host_result saved = s.result;
        token_busy();
        assert(until_nonzero() == -2);
        assert(!memcmp(&saved, &s.result, sizeof saved));
    }
    assert(until_nonzero() == 1);
    atomic_store(&origin_gate, 0);
    assert(s.result.run == D2R_PRIMARY_RETURNED && s.result.eax == 73);
    assert(s.result.stop_code_valid && s.result.stop_code == (explicit ? 19u : 0u));
    printf("ORIGIN explicit=%d synthesized_stop=%d expected=0\n", explicit, s.result.synthesized_stop);
    assert(!s.result.synthesized_stop);
    assert(s.result.eax_valid && s.joins == 1 && s.transfers == 1 && s.result_reads == 1);
    finish_case("W63 stop-origin interleaving", 1, 1);
}
int main(void) {
    alarm(20); assert(!pthread_key_create(&key, tail));
    for (int i = 0; i <= 6; ++i) run_case(0, i);
    run_case(1, 0); run_case(1, 8); run_case(2, 0); run_case(2, 7);
    for (int i = 10; i <= 12; ++i) run_case(0, i);
    for (int i = 20; i <= 22; ++i) run_case(0, i);
    for (int i = 0; i <= 8; ++i) abort_case(i);
    for (int i = 0; i <= 4; ++i) refusal_case(i);
    origin_case(0, 0); origin_case(1, 0); origin_case(0, 1);
    assert(!pthread_key_delete(key));
    printf("PASS %d production host scenarios; actual joins, retained retries, exactly-once release\n", cases);
    return 0;
}
