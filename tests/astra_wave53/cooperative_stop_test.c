/* Authored certified closure only: primary -> imported Spawn -> callback ->
 * CreateThread primitive; child polls shared stop. No lifted/game execution. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "game_runtime_session.h"
#include "game_audio_binding.h"
#include "d2r/teb.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

typedef struct fixture {
    d2r_game_runtime_session *owner;
    d2r_game_runtime *runtime; /* borrowed for assertions only */
    d2r_apple_session *session;
    d2r_memory *mem;
    d2r_guest_session *guest;
    uint32_t thunk, suspended;
    int borrowed, guest_frees, suspended_joins, fail_primary_unmap;
    int fail_add_image, rollback_test;
    int stack_freed, teb_freed, peb_freed;
    atomic_int primary_unbound, callback_calls, import_calls;
    d2r_game_audio_binding *binding;
    d2r_apple_user32_input input;
    d2r_u32_host *host;
    pthread_t primary, child, producer, output;
    atomic_int primary_entered, primary_release, child_entered, child_release;
    atomic_int child_tail, producer_release, producer_done, output_release;
    int started, primary_joins, child_joins, producer_joins, closes, media, resources;
    int producer_calls, media_calls, resource_calls, destroyed;
    int producer_status, media_status, fail_arena;
    int fail_primary_join, fail_child_join, fail_create;
    d2r_dsound_output_render_fn render;
    void *render_user;
} fixture;
static fixture *f;
static pthread_key_t tail_key;
static void wait_for(atomic_int *a) { while (!atomic_load(a)) sched_yield(); }
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *u) {
    if (f->fail_create) { f->fail_create = 0; return EAGAIN; }
    return __real_pthread_create(t, a, fn, u);
}
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t t, void **out) {
    int *count = NULL;
    if (f->started && pthread_equal(t, f->primary)) {
        if (f->fail_primary_join) { f->fail_primary_join = 0; return EINVAL; }
        count = &f->primary_joins;
    } else if (atomic_load(&f->child_entered) && pthread_equal(t, f->child)) {
        assert(f->primary_joins == 1);
        if (f->fail_child_join) { f->fail_child_join = 0; return EINVAL; }
        count = &f->child_joins;
    }
    else if (f->started) count = &f->suspended_joins;
    int rc = __real_pthread_join(t, out);
    if (!rc && count) ++*count;
    return rc;
}
int __real_munmap(void *, size_t);
int __wrap_munmap(void *p, size_t n) {
    if (f->fail_arena) { f->fail_arena = 0; errno = EBUSY; return -1; }
    return __real_munmap(p, n);
}
void __real_d2r_guest_session_destroy(d2r_guest_session *);
void __wrap_d2r_guest_session_destroy(d2r_guest_session *s) {
    if (s == f->guest) {
        if (f->rollback_test) assert(!f->started && !f->mem);
        else assert(f->resources == 1 && !f->mem);
        ++f->guest_frees;
    }
    __real_d2r_guest_session_destroy(s);
}
static void guest_return(d2r_cpu *c, uint32_t eax) {
    uint32_t sp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EAX, 4, eax);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, sp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, sp + 4);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if (a == D2R_MAIN_STACK_LIMIT && f->fail_primary_unmap) {
        f->fail_primary_unmap = 0;
        assert(d2r_mem_is_mapped(m, a, n));
        return -1;
    }
    return __real_d2r_mem_unmap(m, a, n);
}
int __real_d2r_dispatch_add_image(const d2r_pe_image *);
int __wrap_d2r_dispatch_add_image(const d2r_pe_image *image) {
    if (f->fail_add_image) { f->fail_add_image = 0; return -1; }
    return __real_d2r_dispatch_add_image(image);
}
static void tail(void *p) { (void)p; atomic_store(&f->child_tail, 1); }
static void child(d2r_cpu *cpu) {
    f->child = pthread_self();
    assert(d2r_current_cpu() == cpu && d2r_teb_current());
    assert(!pthread_setspecific(tail_key, (void *)1));
    atomic_store(&f->child_entered, 1);
    assert(cpu->session == f->guest);
    while (!d2r_guest_stopped(cpu)) sched_yield();
    /* Authored blocking callback policy: stop cannot release this gate. */
    wait_for(&f->child_release);
    return; /* ordinary STOPPED unwind; no synthetic RET/EAX */
}
static void *producer(void *p) {
    (void)p; wait_for(&f->producer_release);
    assert(d2r_dispatch_memory() == f->mem);
    assert(d2r_find_target(0x401000));
    atomic_store(&f->producer_done, 1); return NULL;
}
static void *output(void *p) {
    (void)p; wait_for(&f->output_release);
    assert(d2r_mem_is_mapped(f->mem, D2R_DSOUND_REGION, 4096));
    float samples[8]; f->render(f->render_user, samples, 4);
    for (int i = 0; i < 8; ++i) assert(samples[i] == 0);
    return NULL;
}
static void *audio_open(void *u, d2r_dsound_output_render_fn render, void *ctx) {
    assert(u == f); f->render = render; f->render_user = ctx; return f;
}
static int audio_start(void *u, void *stream) {
    assert(u == f && stream == f);
    assert(!pthread_create(&f->output, NULL, output, NULL)); return 0;
}
static void audio_close(void *u, void *stream) {
    assert(u == f && stream == f && !f->media);
    if (f->started) {
        assert(f->primary_joins == 1 && f->child_joins == 1 && f->suspended_joins == 1 && f->producer_joins == 1);
        assert(f->input.host);
    }
    assert(d2r_dispatch_memory() == f->mem);
    atomic_store(&f->output_release, 1);
    assert(!__real_pthread_join(f->output, NULL)); ++f->closes;
}
static const d2r_dsound_output_hooks audio_hooks = {audio_open, audio_start, audio_close};
static void retained(void) {
    assert(d2r_dispatch_memory() == f->mem && d2r_find_target(0x401000));
    assert(d2r_game_runtime_spec(f->runtime));
    assert(!f->media && !f->resources);
}
static void no_reentry(void) {
    assert(d2r_game_runtime_session_poll(f->owner, NULL, NULL, 0) == -1);
    assert(d2r_game_runtime_session_abort_unstarted(f->owner, NULL, 0) == -1);
    assert(!d2r_game_runtime_session_destroy(&f->owner));
}
static d2r_apple_completion_status producers(void *u) {
    assert(u == f); ++f->producer_calls; retained(); no_reentry();
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(f->runtime, &l));
    assert(l.phase == D2R_GAME_RUNTIME_QUIESCED && l.thread_group_ended);
    if (f->started) {
        assert(f->primary_joins == 1 && f->child_joins == 1 && f->input.host && !f->closes);
        if (f->producer_status != 1) return (d2r_apple_completion_status)f->producer_status;
        atomic_store(&f->producer_release, 1);
        assert(!__real_pthread_join(f->producer, NULL));
        assert(atomic_load(&f->producer_done)); ++f->producer_joins;
    }
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status media(void *u) {
    assert(u == f); ++f->media_calls; retained(); no_reentry();
    assert(f->closes == 1 && !f->input.host);
    if (f->media_status != 1) return (d2r_apple_completion_status)f->media_status;
    d2r_game_audio_close(&f->binding); assert(!f->binding);
    d2r_u32_host_destroy(f->host); f->host = NULL;
    ++f->media; return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status resources(void *u) {
    assert(u == f); ++f->resource_calls; no_reentry();
    assert(f->media == 1 && !d2r_dispatch_memory());
    assert(!d2r_game_runtime_session_borrow(f->owner));
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(f->runtime, &l) && l.phase == D2R_GAME_RUNTIME_RETIRED);
    assert(d2r_game_runtime_guest_session(f->runtime) == f->guest);
    assert(!f->guest_frees);
    if (f->started) {
        assert(atomic_load(&f->primary_unbound));
        if (!f->stack_freed) {
            if (d2r_mem_unmap(f->mem, D2R_MAIN_STACK_LIMIT,
                D2R_MAIN_STACK_BASE - D2R_MAIN_STACK_LIMIT)) return D2R_APPLE_COMPLETION_FAILED;
            f->stack_freed = 1;
        }
        if (!f->teb_freed) {
            if (d2r_mem_unmap(f->mem, D2R_MAIN_TEB, 0x1000)) return D2R_APPLE_COMPLETION_FAILED;
            f->teb_freed = 1;
        }
        if (!f->peb_freed) {
            if (d2r_mem_unmap(f->mem, D2R_PEB, 0x1000)) return D2R_APPLE_COMPLETION_FAILED;
            f->peb_freed = 1;
        }
    }
    if (d2r_mem_destroy(f->mem)) return D2R_APPLE_COMPLETION_FAILED;
    f->mem = NULL; ++f->resources; return D2R_APPLE_COMPLETION_READY;
}
static int create_surface(void *u, uint32_t w, uint32_t h) { assert(u == f && w == 1 && h == 1); return 1; }
static void destroy_surface(void *u, int h) {
    assert(u == f && h == 1 && f->media == 1 && f->closes == 1);
    assert(d2r_dispatch_memory() == f->mem); ++f->destroyed;
}
static void palette(void *u, const d2r_palette *p) { (void)u; (void)p; }
static void upload(void *u, int h, const uint32_t *p, uint32_t pitch, const d2r_rect *r) {
    assert(u == f && h == 1 && *p == 40 && pitch == 1 && r->w == 1);
}
static void present(void *u, int h) { assert(u == f && h == 1); }
/* Explicitly authored callback audit: CreateThread is a host primitive here,
 * not the baseline (uncertified) kernel32 import. No locks or nonlocal exit. */
static void spawn_callback(d2r_cpu *c) {
    assert(c->session == f->guest && d2r_current_cpu() == c);
    atomic_fetch_add(&f->callback_calls, 1);
    uint32_t h = d2r_CreateThread(c->mem, 0, 0x10000, 0x401100, 0, 0, 0);
    assert(h); wait_for(&f->child_entered); assert(d2r_CloseHandle(h));
    f->suspended = d2r_CreateThread(c->mem, 0, 0x10000, 0x401100, 0,
                                    D2R_CREATE_SUSPENDED, 0);
    assert(f->suspended);
    guest_return(c, 53);
}
/* Actual registered import body consumes its nested callback outcome. */
static uint32_t spawn_import(d2r_cpu *c, const uint32_t *args) {
    (void)args;
    atomic_fetch_add(&f->import_calls, 1);
    uint32_t eax = 999;
    d2r_guest_outcome rc = d2r_call_guest_ex(c, 0x401200, NULL, 0, &eax);
    if (rc == D2R_GUEST_STOPPED) return 0;
    assert(eax == 53);
    return eax;
}
static void primary_guest(d2r_cpu *c) {
    uint32_t eax = 999;
    assert(c->session == f->guest);
    assert(d2r_call_guest_ex(c, f->thunk, NULL, 0, &eax) == D2R_GUEST_RETURNED);
    assert(eax == 53);
    atomic_store(&f->primary_entered, 1);
    while (!d2r_guest_stopped(c)) sched_yield();
}
static const d2r_guest_certificate primary_cert = {primary_guest, D2R_COOPERATIVE_ABI};
static const d2r_guest_certificate child_cert = {child, D2R_COOPERATIVE_ABI};
static const d2r_guest_certificate callback_cert = {spawn_callback, D2R_COOPERATIVE_ABI};
static const d2r_guest_certificate *const certs[] = {&primary_cert, &child_cert, &callback_cert};
static int primary(d2r_apple_session *s, void *u) {
    (void)s; assert(u == f); f->primary = pthread_self();
    d2r_cpu cpu;
    d2r_teb *saved = d2r_teb_install(NULL);
    assert(!d2r_thread_setup_main(&cpu, f->mem));
    d2r_cpu_bind_session(&cpu, f->guest);
    assert(!pthread_create(&f->producer, NULL, producer, NULL));
    uint32_t eax = 991;
    assert(d2r_call_guest_ex(&cpu, 0x401000, NULL, 0, &eax) == D2R_GUEST_STOPPED);
    assert(eax == 991 && !d2r_current_cpu());
    assert(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    d2r_cpu_bind_session(&cpu, NULL);
    d2r_teb_install(saved);
    memset(&cpu, 0, sizeof cpu);
    atomic_store(&f->primary_unbound, 1);
    return 53;
}
static unsigned char pe[0x600];
static void put16(unsigned off, unsigned v) {
    pe[off] = (unsigned char)v; pe[off+1] = (unsigned char)(v >> 8);
}
static void put32(unsigned off, unsigned v) {
    put16(off, v); put16(off+2, v >> 16);
}
static void make_image(void) {
    memcpy(pe, "MZ", 2); put32(0x3c, 0x80); memcpy(pe+0x80, "PE\0\0", 4);
    put16(0x84, 0x14c); put16(0x86, 1); put16(0x94, 224); put16(0x96, 0x102);
    put16(0x98, 0x10b); put32(0xa8, 0x1000); put32(0xb4, 0x400000);
    put32(0xb8, 0x1000); put32(0xbc, 0x200); put16(0xc0, 4); put16(0xc8, 4);
    put32(0xd0, 0x2000); put32(0xd4, 0x400); put16(0xdc, 3); put32(0xf4, 16);
    memcpy(pe+0x178, ".text", 5); put32(0x180, 0x1000); put32(0x184, 0x1000);
    put32(0x188, 0x200); put32(0x18c, 0x400); put32(0x19c, 0x60000020);
    /* One real authored import descriptor/INT/IAT/name in the mapped section. */
    put32(0x100, 0x1040); put32(0x104, 40);
    put32(0x440, 0x1080); put32(0x44c, 0x10a0); put32(0x450, 0x1090);
    put32(0x480, 0x10c0); put32(0x490, 0x10c0);
    memcpy(pe + 0x4a0, "authored.dll", 13); memcpy(pe + 0x4c2, "Spawn", 6);
    pe[0x400] = 0xc3; /* authored RET byte; never executed */
}
static void *wrong_thread(void *p) {
    (void)p;
    assert(!d2r_game_runtime_session_borrow(f->owner));
    assert(!d2r_game_runtime_session_stop(f->owner, 7));
    assert(!d2r_game_runtime_request_stop(f->runtime, 7));
    assert(!d2r_game_runtime_guest_session(f->runtime));
    assert(d2r_game_runtime_session_poll(f->owner, NULL, NULL, 0) == -1);
    assert(d2r_game_runtime_session_abort_unstarted(f->owner, NULL, 0) == -1);
    d2r_game_runtime_session *o = f->owner;
    assert(!d2r_game_runtime_session_destroy(&o));
    d2r_game_runtime *r = f->runtime; d2r_apple_session *s = f->session;
    d2r_game_runtime_session_hooks hooks = {producers, media, resources, f};
    assert(!d2r_game_runtime_session_adopt(&r, &s, &hooks));
    assert(r == f->runtime && s == f->session); return NULL;
}
static void run_case(int mode) {
    fixture state = {0}; f = &state;
    f->mem = d2r_mem_reserve(); assert(f->mem);
    d2r_pe_image *image = NULL;
    assert(!d2r_pe_load(f->mem, pe, sizeof pe, 0, &image));
    static const d2r_target targets[] = {{0x401000, primary_guest}, {0x401100, child}, {0x401200, spawn_callback}};
    static const d2r_import_contract contracts[] = {
        {"authored.dll", "Spawn", 0, D2R_CONTRACT_STDCALL, 0}};
    static const char digest[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    d2r_game_launch_spec spec = {.targets=targets, .target_count=3,
        .contracts=contracts, .contract_count=1, .identity={digest,digest,0x400000,0x2000},
        .entry=0x401000, .command_line="Game.exe -w -ns", .module_path="C:\\Game.exe",
        .current_directory="C:\\", .sandbox_root="/tmp"};
    f->borrowed = mode == 1;
    if (f->borrowed) {
        f->guest = d2r_guest_session_create(certs, 3); assert(f->guest);
        spec.guest_session = f->guest;
    } else {
        spec.guest_certificates = certs; spec.guest_certificate_count = 3;
    }
    char error[160]; d2r_game_runtime *runtime = NULL;
    d2r_game_launch_spec bad = spec;
    bad.guest_session = f->guest;
    bad.guest_certificates = certs; bad.guest_certificate_count = 0;
    assert(!d2r_game_runtime_prepare(&runtime, f->mem, image, &bad, error, sizeof error));
    assert(!runtime && !d2r_dispatch_memory());
    bad = spec; bad.guest_session = NULL;
    d2r_guest_certificate invalid = {primary_guest, 0};
    const d2r_guest_certificate *invalids[] = {&invalid};
    bad.guest_certificates = invalids; bad.guest_certificate_count = 1;
    assert(!d2r_game_runtime_prepare(&runtime, f->mem, image, &bad, error, sizeof error));
    assert(!runtime && strstr(error, "session creation refused"));
    /* Foreign group refusal must not take borrowed ownership or mutate dispatch. */
    uint64_t group;
    assert(d2r_thread_group_begin(f->mem, &group) == D2R_THREAD_GROUP_COMPLETE);
    assert(!d2r_game_runtime_prepare(&runtime, f->mem, image, &spec, error, sizeof error));
    assert(!runtime && !d2r_dispatch_memory() && !f->guest_frees);
    assert(d2r_thread_group_close_admission(group) == D2R_THREAD_GROUP_COMPLETE);
    assert(d2r_thread_group_join_barrier(group) == D2R_THREAD_GROUP_COMPLETE);
    assert(d2r_thread_group_end(group) == D2R_THREAD_GROUP_COMPLETE);
    /* A later preparation failure retains the owner and its owned session. */
    f->fail_add_image = 1; f->rollback_test = 1;
    assert(!d2r_game_runtime_prepare(&runtime, f->mem, image, &spec, error, sizeof error));
    assert(runtime && !d2r_dispatch_memory());
    f->guest = d2r_game_runtime_guest_session(runtime); assert(f->guest);
    d2r_game_runtime_ledger rollback;
    assert(d2r_game_runtime_inspect(runtime, &rollback));
    assert(rollback.phase == D2R_GAME_RUNTIME_RETIRED && rollback.thread_group_ended);
    assert(!d2r_game_runtime_request_stop(runtime, 1) && !f->guest_frees);
    /* Even a retired rollback retains the owner until checked resource release. */
    assert(!d2r_mem_destroy(f->mem)); f->mem = NULL; image = NULL;
    assert(d2r_game_runtime_destroy(&runtime));
    assert(f->guest_frees == (f->borrowed ? 0 : 1));
    if (!f->borrowed) f->guest = NULL;
    f->guest_frees = 0; f->rollback_test = 0;
    f->mem = d2r_mem_reserve(); assert(f->mem);
    assert(!d2r_pe_load(f->mem, pe, sizeof pe, 0, &image));
    assert(d2r_game_runtime_prepare(&runtime, f->mem, image, &spec, error, sizeof error));
    f->runtime = runtime;
    f->guest = d2r_game_runtime_guest_session(runtime); assert(f->guest);
    assert(d2r_game_runtime_spec(runtime)->guest_session == f->guest);
    assert(!d2r_game_runtime_spec(runtime)->guest_certificates);
    f->thunk = d2r_pe_thunk_at(image, 0)->thunk_addr;
    assert(!d2r_register_cooperative_shim("authored.dll", "Spawn", spawn_import,
                                         0, D2R_CONV_STDCALL, D2R_COOPERATIVE_ABI));
    f->binding = d2r_game_audio_init(f->mem, D2R_DSOUND_MIX); assert(f->binding);
    d2r_apple_controls controls;
    d2r_apple_user32_input_init(&f->input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *life = d2r_apple_lifecycle_create(NULL, NULL); assert(life);
    d2r_video_backend dst = {"authored", f, create_surface, destroy_surface, palette, upload, present};
    d2r_apple_session *session = d2r_apple_session_create(&dst, 1, life, &f->input); assert(session);
    f->session = session;
    d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    f->host = d2r_u32_host_create(&cfg, NULL); assert(f->host);
    d2r_game_runtime_session_hooks hooks = {producers, media, resources, f};
    d2r_game_runtime_session_hooks missing = hooks; missing.fence_producers = NULL;
    assert(!d2r_game_runtime_session_adopt(&runtime, &session, &missing));
    assert(runtime && session);
    f->owner = d2r_game_runtime_session_adopt(&runtime, &session, &hooks);
    assert(f->owner && !runtime && !session);
    assert(d2r_game_runtime_session_borrow(f->owner) == f->session);
    assert(!d2r_game_runtime_session_destroy(&f->owner));
    pthread_t wrong; assert(!pthread_create(&wrong, NULL, wrong_thread, NULL));
    assert(!__real_pthread_join(wrong, NULL));
    int result = 991;
    assert(!d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) && result == 991);
    assert(d2r_apple_session_open_audio(f->session, &audio_hooks, f));
    if (mode >= 2) {
        if (mode == 3) {
            f->fail_create = 1;
            assert(!d2r_apple_session_start(f->session, f->host, primary, f));
            assert(f->closes == 1 && !f->input.host);
        }
        f->media_status = 0;
        assert(d2r_game_runtime_session_abort_unstarted(f->owner, error, sizeof error) == 0);
        assert(!f->primary_joins && !f->child_joins && f->producer_calls == 1 && f->closes == 1);
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == -1);
        f->media_status = 1;
        assert(d2r_game_runtime_session_abort_unstarted(f->owner, error, sizeof error) == 1);
        assert(d2r_game_runtime_session_abort_unstarted(f->owner, error, sizeof error) == 1);
    } else {
        assert(d2r_apple_session_start(f->session, f->host, primary, f)); f->started = 1;
        wait_for(&f->primary_entered);
        (void)d2r_apple_session_pump(f->session, 1);
        assert(d2r_game_runtime_session_abort_unstarted(f->owner, error, sizeof error) == -1);
        assert(!d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error));
        d2r_game_runtime_ledger l;
        assert(d2r_game_runtime_inspect(f->runtime, &l) && l.phase == D2R_GAME_RUNTIME_PREPARED);
        assert(atomic_load(&f->import_calls) == 1 && atomic_load(&f->callback_calls) == 1);
        if (mode == 1) assert(d2r_apple_session_stop(f->session));
        else assert(d2r_game_runtime_session_stop(f->owner, 53));
        f->fail_primary_join = 1;
        int rc;
        do { rc = d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error); } while (rc == 0);
        assert(rc == -1 && result == 991 && !f->primary_joins);
        assert(d2r_game_runtime_inspect(f->runtime, &l) && l.phase == D2R_GAME_RUNTIME_PREPARED);
        assert(!d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error));
        assert(f->primary_joins == 1 && !f->producer_calls && !f->closes); retained();
        assert(d2r_game_runtime_inspect(f->runtime, &l) && l.thread_group_result == D2R_THREAD_GROUP_BUSY);
        assert(!d2r_CreateThread(f->mem, 0, 0x10000, 0x401000, 0, 0, 0));
        uint32_t code = 999;
        assert(d2r_guest_exit_code(f->guest, &code) && code == (mode == 1 ? 0u : 53u));
        assert(d2r_game_runtime_request_stop(f->runtime, 999));
        assert(d2r_guest_exit_code(f->guest, &code) && code == (mode == 1 ? 0u : 53u));
        /* Suspended gate is intentionally unaffected by stop. */
        if (!mode) {
            assert(d2r_ResumeThread(f->suspended) == 1);
            assert(d2r_WaitForObject(f->mem, f->suspended, 5000) == D2R_WAIT_OBJECT_0);
        }
        assert(d2r_CloseHandle(f->suspended));
        assert(f->suspended_joins == 1);
        atomic_store(&f->child_release, 1); wait_for(&f->child_tail);
        f->fail_child_join = 1;
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == -2);
        assert(d2r_game_runtime_inspect(f->runtime, &l) && l.thread_group_result == D2R_THREAD_GROUP_INCOMPLETE);
        assert(!f->child_joins && !f->producer_calls && !f->closes); retained();
        assert(!d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error));
        assert(f->child_joins == 1 && f->producer_calls == 1 && !f->closes);
        f->producer_status = -2;
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == -2);
        f->producer_status = 77;
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == -2);
        assert(result == 991 && f->input.host && !f->closes); retained();
        f->producer_status = 1;
        assert(!d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error));
        assert(f->producer_joins == 1 && f->closes == 1 && !f->input.host && !f->media);
        f->media_status = -2;
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == -2);
        f->media_status = 1; f->fail_primary_unmap = 1;
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == -2);
        assert(result == 991 && f->media == 1 && !f->resources && f->destroyed == 0);
        assert(!d2r_dispatch_memory());
        d2r_game_runtime *other = NULL;
        assert(!d2r_game_runtime_prepare(&other, f->mem, image, &spec, error, sizeof error));
        assert(!other && strstr(error, "token busy"));
        f->fail_arena = 1;
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == -2);
        assert(f->stack_freed && f->teb_freed && f->peb_freed && !f->guest_frees);
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == 1 && result == 53);
        assert(d2r_game_runtime_session_poll(f->owner, &result, error, sizeof error) == 1 && result == 53);
        assert(d2r_game_runtime_session_abort_unstarted(f->owner, error, sizeof error) == -1);
        assert(f->producer_calls == 4 && f->media_calls == 3 && f->resource_calls == 3);
        assert(f->primary_joins == 1 && f->child_joins == 1);
    }
    assert(f->media == 1 && f->resources == 1 && !f->mem);
    assert(d2r_game_runtime_session_destroy(&f->owner) && !f->owner);
    assert(d2r_game_runtime_session_destroy(&f->owner));
    if (f->borrowed) {
        assert(!f->guest_frees);
        uint32_t code; assert(d2r_guest_exit_code(f->guest, &code));
        d2r_guest_session_destroy(f->guest);
    }
    assert(f->guest_frees == 1);
    d2r_apple_lifecycle_destroy(life);
    printf("PASS mode %d: real runtime/session/group; ordered fences/media/retire/release; retained retries\n", mode);
}
int main(void) {
    alarm(20); make_image(); assert(!pthread_key_create(&tail_key, tail));
    for (int mode = 0; mode < 4; ++mode) run_case(mode);
    assert(!pthread_key_delete(tail_key));
    puts("PASS cooperative shared stop: owned/borrowed; actual import/callback; suspended resume/close; primary/child/producer/output joins; checked retention");
    return 0;
}
