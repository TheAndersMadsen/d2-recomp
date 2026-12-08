/* Production dispatch adapter with authored certified targets; no game bytes. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include "d2r/winshim.h"
#include <pthread.h>
#include <stdatomic.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); _Exit(1); } } while (0)
static d2r_memory *memory;
static d2r_guest_session *session;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int entered, released, finished;
static int child_stop, legacy, entry_race;
static int adapter_entered, adapter_released;
static uint32_t stack, teb;
static atomic_int allocated, freed, joins, failed_unmap, failed_create, go;
static uint32_t raced_handle;
static d2r_cpu primary;

static void wait_for(const int *flag) {
    struct timespec deadline;
    CHECK(clock_gettime(CLOCK_REALTIME, &deadline) == 0);
    deadline.tv_sec += 5;
    while (!*flag) CHECK(pthread_cond_timedwait(&cv, &lock, &deadline) == 0);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if (atomic_load(&failed_unmap)) return -1;
    return __real_d2r_mem_unmap(m, a, n);
}
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t t, void **v) {
    atomic_fetch_add(&joins, 1);
    return __real_pthread_join(t, v);
}
struct launch { void *(*fn)(void *); void *arg; };
static void *observe(void *arg) {
    struct launch *l = arg;
    void *(*fn)(void *) = l->fn;
    void *a = l->arg;
    free(l);
    void *result = fn(a); /* STOPPED must return normally through the trampoline. */
    CHECK(d2r_current_cpu() == NULL);
    d2r_teb *fallback = d2r_teb_current();
    CHECK(fallback->self == (uint32_t)(uintptr_t)fallback);
    pthread_mutex_lock(&lock);
    finished = 1;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&lock);
    return result;
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *p) {
    if (atomic_load(&failed_create)) return 11;
    struct launch *l = malloc(sizeof *l);
    CHECK(l);
    *l = (struct launch){fn, p};
    int rc = __real_pthread_create(t, a, observe, l);
    if (rc) free(l);
    return rc;
}

/* Observe production CPU lifetime; do not substitute the dispatcher boundary. */
static _Thread_local d2r_cpu *worker_cpu;
void __real_d2r_cpu_bind_session(d2r_cpu *, d2r_guest_session *);
void __wrap_d2r_cpu_bind_session(d2r_cpu *c, d2r_guest_session *s) {
    __real_d2r_cpu_bind_session(c, s);
    if (c == &primary || !s) return;
    CHECK(!worker_cpu);
    worker_cpu = c;
    CHECK(c->mem == memory && s == session);
    CHECK(d2r_current_cpu() == NULL);
    atomic_fetch_add(&allocated, 1);
    if (entry_race) {
        pthread_mutex_lock(&lock);
        adapter_entered = 1;
        pthread_cond_broadcast(&cv);
        wait_for(&adapter_released);
        pthread_mutex_unlock(&lock);
    }
}
void __real_free(void *);
void __wrap_free(void *p) {
    if (p && p == worker_cpu) {
        CHECK(worker_cpu->session == NULL);
        CHECK(d2r_current_cpu() == NULL);
        CHECK(d2r_reg_get(worker_cpu, D2R_REG_ESP, 4) ==
              ((d2r_teb_current()->stack_base - 0x10u) & ~0xFu));
        CHECK(d2r_reg_get(worker_cpu, D2R_REG_FS_OFFSET, 4) ==
              d2r_teb_current()->self);
        worker_cpu = NULL;
        atomic_fetch_add(&freed, 1);
    }
    __real_free(p);
}
static d2r_thread_stop_binding binding(void) {
    d2r_thread_stop_binding b;
    CHECK(d2r_dispatch_worker_binding(session, &b) == 0);
    CHECK(b.abi == D2R_THREAD_STOP_ABI && b.session == session);
    d2r_thread_stop_binding saved = b;
    CHECK(d2r_dispatch_worker_binding(NULL, &b) == -1);
    CHECK(b.abi == saved.abi && b.session == saved.session &&
          b.entry == saved.entry && b.stopped == saved.stopped);
    CHECK(d2r_dispatch_worker_binding(session, NULL) == -1);
    return b;
}
static int traps;
static void expected_trap(const char *what, uint32_t pc, void *user) {
    (void)what; (void)pc; (void)user;
    ++traps;
}
static void cleanup(void) {
    d2r_registry_reset();
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    CHECK(d2r_mem_destroy(memory) == 0);
    memory = NULL;
}
static void guest(d2r_cpu *c) {
    CHECK(c == d2r_current_cpu());
    CHECK(d2r_load32(c->mem, d2r_reg_get(c, D2R_REG_ESP, 4) + 4, 0) == 0x12345678u);
    CHECK(c->session == (legacy ? NULL : session));
    pthread_mutex_lock(&lock);
    stack = d2r_teb_current()->stack_limit;
    teb = d2r_teb_current()->self;
    CHECK(d2r_reg_get(c, D2R_REG_FS_OFFSET, 4) == teb);
    entered = 1;
    pthread_cond_broadcast(&cv);
    wait_for(&released);
    pthread_mutex_unlock(&lock);
    if (child_stop) CHECK(d2r_guest_request_stop(c, 0x89abcdef));
    if (d2r_guest_stopped(c)) return; /* intentionally no RET or EAX synthesis */
    uint32_t esp = d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 8);
    d2r_reg_put(c, D2R_REG_EAX, 4, 73);
}
static void new_session(void) {
    static const d2r_guest_certificate cert = {guest, D2R_COOPERATIVE_ABI};
    const d2r_guest_certificate *certs[] = {&cert};
    session = d2r_guest_session_create(certs, 1);
    CHECK(session);
    d2r_cpu_init(&primary, memory);
    d2r_cpu_bind_session(&primary, session);
}
static void retire_session(void) {
    d2r_cpu_bind_session(&primary, NULL);
    d2r_guest_session_destroy(session);
    session = NULL;
}
static void *create_race(void *unused) {
    (void)unused;
    while (!atomic_load(&go)) sched_yield();
    raced_handle = d2r_CreateThread(memory, 0, 0x10000, 0x401000, 0, D2R_CREATE_SUSPENDED, 0);
    return NULL;
}
static void *stop_race(void *unused) {
    (void)unused;
    while (!atomic_load(&go)) sched_yield();
    CHECK(d2r_guest_request_stop(&primary, 0));
    return NULL;
}
int main(int argc, char **argv) {
    CHECK(argc == 2);
    alarm(25);
    child_stop = !strcmp(argv[1], "child");
    legacy = !strcmp(argv[1], "legacy");
    entry_race = !strcmp(argv[1], "entryrace");
    int suspended = !strcmp(argv[1], "suspended");
    int host_stop = !strcmp(argv[1], "host");
    int retry = !strcmp(argv[1], "retry");
    CHECK(entry_race || suspended || child_stop || legacy || host_stop || retry || !strcmp(argv[1], "return"));
    memory = d2r_mem_reserve();
    CHECK(memory);
    CHECK(d2r_mem_map(memory, 0x10000000, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    static const d2r_target targets[] = {{0x401000, guest}};
    d2r_dispatch_init(memory, targets, 1);
    new_session();
    uint64_t owner = 0;
    d2r_thread_stop_binding b = binding(), bad = b;
    uint32_t untouched = 0xfeedface;
    CHECK(!b.stopped(session, &untouched) && untouched == 0xfeedface);
    d2r_cpu_set_trap(expected_trap, NULL);
    CHECK(b.entry(session, NULL, 0x401000, 0, &untouched) == -1);
    CHECK(b.entry(NULL, memory, 0x401000, 0, &untouched) == -1);
    CHECK(b.entry(session, memory, 0x401000, 0, &untouched) == -1);
    CHECK(traps == 3 && untouched == 0xfeedface && !entered);
    d2r_cpu_set_trap(NULL, NULL);
    bad.abi++;
    CHECK(d2r_thread_group_begin_stop(memory, &bad, &owner) == D2R_THREAD_GROUP_INVALID);
    CHECK(owner == 0);
    bad = b; bad.entry = NULL;
    CHECK(d2r_thread_group_begin_stop(memory, &bad, &owner) == D2R_THREAD_GROUP_INVALID);
    bad = b; bad.stopped = NULL;
    CHECK(d2r_thread_group_begin_stop(memory, &bad, &owner) == D2R_THREAD_GROUP_INVALID);
    bad = b; bad.session = NULL;
    CHECK(d2r_thread_group_begin_stop(memory, &bad, &owner) == D2R_THREAD_GROUP_INVALID);
    CHECK((legacy ? d2r_thread_group_begin(memory, &owner) :
        d2r_thread_group_begin_stop(memory, &b, &owner)) == D2R_THREAD_GROUP_COMPLETE);
    memset(&b, 0, sizeof b); /* caller descriptor no longer needed */
    b = binding();
    CHECK(d2r_thread_group_begin_stop(memory, &b, &owner) == D2R_THREAD_GROUP_BUSY);
    if (entry_race || suspended) {
        uint32_t h = d2r_CreateThread(memory, 0, 0x10000, 0x401000, 0,
                                     suspended ? D2R_CREATE_SUSPENDED : 0, 0);
        CHECK(h);
        if (entry_race) {
            pthread_mutex_lock(&lock);
            wait_for(&adapter_entered);
            pthread_mutex_unlock(&lock);
        }
        CHECK(d2r_guest_request_stop(&primary, 0));
        CHECK(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
        if (suspended) CHECK(d2r_ResumeThread(h) == 1);
        else {
            pthread_mutex_lock(&lock);
            adapter_released = 1;
            pthread_cond_broadcast(&cv);
            pthread_mutex_unlock(&lock);
        }
        CHECK(d2r_WaitForObject(memory, h, 5000) == D2R_WAIT_OBJECT_0);
        CHECK(d2r_GetExitCodeThread(memory, h, 0x10000000));
        CHECK(d2r_load32(memory, 0x10000000, 0) == 0);
        CHECK(d2r_CloseHandle(h));
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(!entered);
        CHECK(atomic_load(&allocated) == (entry_race ? 1 : 0));
        CHECK(atomic_load(&freed) == atomic_load(&allocated));
        retire_session();
        cleanup();
        printf("PASS %s: stop before guest admission, zero guest entries, exact CPU cleanup\n", argv[1]);
        return 0;
    }
    atomic_store(&failed_create, 1);
    CHECK(!d2r_CreateThread(memory, 0, 0x10000, 0x401000, 0, 0, 0));
    atomic_store(&failed_create, 0);
    uint32_t h = d2r_CreateThread(memory, 0, 0x10000, 0x401000, 0x12345678u, 0, 0);
    CHECK(h);
    pthread_mutex_lock(&lock);
    wait_for(&entered);
    pthread_mutex_unlock(&lock);
    CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    int retain_handle = host_stop || child_stop || !strcmp(argv[1], "return");
    if (!retain_handle) CHECK(d2r_CloseHandle(h)); /* membership outlives handle */
    if (host_stop || retry || legacy) CHECK(d2r_guest_request_stop(&primary, 0));
    if (host_stop || retry) {
        CHECK(!d2r_CreateThread(memory, 0, 0x10000, 0x401000, 0, 0, 0));
        CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    }
    CHECK(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
    CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_BUSY);
    CHECK(d2r_mem_is_mapped(memory, stack, 0x10000));
    CHECK(d2r_mem_is_mapped(memory, teb, 0x1000));
    CHECK(atomic_load(&freed) == 0);
    d2r_registry_reset();
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    atomic_store(&failed_unmap, retry);
    pthread_mutex_lock(&lock);
    released = 1;
    pthread_cond_broadcast(&cv);
    wait_for(&finished);
    pthread_mutex_unlock(&lock);
    if (retain_handle) {
        CHECK(d2r_GetExitCodeThread(memory, h, 0x10000000));
        CHECK(d2r_load32(memory, 0x10000000, 0) == (child_stop ? 0x89abcdefu : host_stop ? 0u : 73u));
        CHECK(d2r_CloseHandle(h));
    }
    CHECK(atomic_load(&allocated) == (legacy ? 0 : 1));
    CHECK(atomic_load(&freed) == atomic_load(&allocated));
    CHECK(d2r_thread_group_join_barrier(owner) == (retry ? D2R_THREAD_GROUP_INCOMPLETE : D2R_THREAD_GROUP_COMPLETE));
    CHECK(atomic_load(&joins) == 1);
    if (retry) {
        CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_BUSY);
        CHECK(d2r_mem_is_mapped(memory, stack, 0x10000));
        CHECK(d2r_mem_is_mapped(memory, teb, 0x1000));
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_INCOMPLETE);
        atomic_store(&failed_unmap, 0);
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(atomic_load(&joins) == 1);
    }
    CHECK(d2r_mem_is_free(memory, stack, 0x10000));
    CHECK(d2r_mem_is_free(memory, teb, 0x1000));
    uint32_t code = 42;
    if (child_stop) {
        CHECK(d2r_guest_exit_code(session, &code) && code == 0x89abcdef);
        CHECK(d2r_guest_stopped(&primary));
    }
    CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
    CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_INVALID);
    retire_session();

    /* Admission races stop. Admitted suspended workers must skip even adapter
     * entry after stop, while a previously observed stop always rejects create. */
    int admitted = 0, rejected = 0;
    for (int i = 0; i < 64; ++i) {
        new_session();
        b = binding();
        CHECK(d2r_thread_group_begin_stop(memory, &b, &owner) == D2R_THREAD_GROUP_COMPLETE);
        atomic_store(&go, 0);
        pthread_t creator, stopper;
        CHECK(__real_pthread_create(&creator, NULL, create_race, NULL) == 0);
        CHECK(__real_pthread_create(&stopper, NULL, stop_race, NULL) == 0);
        atomic_store(&go, 1);
        CHECK(__real_pthread_join(creator, NULL) == 0);
        CHECK(__real_pthread_join(stopper, NULL) == 0);
        CHECK(!d2r_CreateThread(memory, 0, 0x10000, 0x401000, 0, 0, 0));
        CHECK(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
        if (raced_handle) {
            admitted++;
            CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
            CHECK(d2r_ResumeThread(raced_handle) == 1);
            CHECK(d2r_WaitForObject(memory, raced_handle, 5000) == D2R_WAIT_OBJECT_0);
            CHECK(d2r_GetExitCodeThread(memory, raced_handle, 0x10000000));
            CHECK(d2r_load32(memory, 0x10000000, 0) == 0);
            CHECK(d2r_CloseHandle(raced_handle));
        } else rejected++;
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
        retire_session();
    }
    CHECK(atomic_load(&allocated) == (legacy ? 0 : 1));
    CHECK(atomic_load(&joins) == 1 + admitted);
    cleanup();
    printf("PASS %s: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (%d admitted, %d rejected)\n", argv[1], admitted, rejected);
    return 0;
}
