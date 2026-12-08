/* Authored group tests through real winshim and dispatch, no game bytes. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"
#include <pthread.h>
#include <stdatomic.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define REQUIRE(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); _Exit(1); \
} } while (0)
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int entered, released, finished, explicit_exit;
static uint32_t teb_address, stack_address;
static d2r_memory *memory;
static uint64_t owner;
static atomic_int joins, fail_unmap, fail_create;
static atomic_int race_go;
static uint32_t race_handle;
static int race_close;
static pthread_key_t tail_key;
static int tail_entered, tail_released, barrier_started, barrier_done, barrier_rc;
struct launch { void *(*entry)(void *); void *arg; };
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t thread, void **value) {
    REQUIRE(!pthread_equal(thread, pthread_self()));
    atomic_fetch_add(&joins, 1);
    return __real_pthread_join(thread, value);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *mem, uint32_t addr, uint32_t size) {
    if (atomic_load(&fail_unmap)) return -1;
    return __real_d2r_mem_unmap(mem, addr, size);
}

static void wait_flag(const int *flag) {
    struct timespec due;
    REQUIRE(clock_gettime(CLOCK_REALTIME, &due) == 0);
    due.tv_sec += 5;
    while (!*flag)
        REQUIRE(pthread_cond_timedwait(&changed, &gate, &due) == 0);
}

static void native_tail(void *unused) {
    (void)unused;
    REQUIRE(pthread_mutex_lock(&gate) == 0);
    tail_entered = 1;
    pthread_cond_broadcast(&changed);
    wait_flag(&tail_released);
    REQUIRE(pthread_mutex_unlock(&gate) == 0);
}

/* Runs after the real trampoline and dispatcher cleanup, on both normal
 * return and ExitThread. TLS destructors/native termination may follow. */
static void observe_finish(void *unused) {
    (void)unused;
    REQUIRE(d2r_current_cpu() == NULL);
    REQUIRE(d2r_teb_current()->self != teb_address);
    if (!atomic_load(&fail_unmap)) {
        REQUIRE(d2r_mem_is_free(memory, teb_address, 0x1000));
        REQUIRE(d2r_mem_is_free(memory, stack_address, 0x10000));
    }
    REQUIRE(pthread_mutex_lock(&gate) == 0);
    finished = 1;
    REQUIRE(pthread_cond_broadcast(&changed) == 0);
    REQUIRE(pthread_mutex_unlock(&gate) == 0);
}
static void *observed_entry(void *unused) {
    struct launch *launch = unused;
    void *(*entry)(void *) = launch->entry;
    void *arg = launch->arg;
    free(launch);
    REQUIRE(pthread_setspecific(tail_key, (void *)1) == 0);
    void *result;
    pthread_cleanup_push(observe_finish, NULL);
    result = entry(arg);
    pthread_cleanup_pop(1);
    return result;
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *,
                          void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                          void *(*entry)(void *), void *arg) {
    if (atomic_load(&fail_create)) return 11;
    struct launch *launch = malloc(sizeof *launch);
    REQUIRE(launch != NULL);
    launch->entry = entry;
    launch->arg = arg;
    int rc = __real_pthread_create(thread, attr, observed_entry, launch);
    if (rc) free(launch);
    return rc;
}

static void authored_child(d2r_cpu *cpu) {
    REQUIRE(d2r_current_cpu() == cpu);
    REQUIRE(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
    REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    REQUIRE(pthread_mutex_lock(&gate) == 0);
    teb_address = d2r_teb_current()->self;
    stack_address = d2r_teb_current()->stack_limit;
    entered = 1;
    REQUIRE(pthread_cond_broadcast(&changed) == 0);
    wait_flag(&released);
    REQUIRE(pthread_mutex_unlock(&gate) == 0);
    if (explicit_exit) d2r_ExitThread(73);
    uint32_t esp = (uint32_t)d2r_reg_get(cpu, D2R_REG_ESP, 4);
    d2r_reg_put(cpu, D2R_REG_EIP, 4, d2r_load32(cpu->mem, esp, 0));
    d2r_reg_put(cpu, D2R_REG_ESP, 4, esp + 8);
    d2r_reg_put(cpu, D2R_REG_EAX, 4, 73);
}
static void *create_racer(void *unused) {
    (void)unused;
    while (!atomic_load(&race_go)) sched_yield();
    race_handle = d2r_CreateThread(memory, 0, 0x10000, 0x00401000u,
                                   0, D2R_CREATE_SUSPENDED, 0);
    return NULL;
}
static void *close_racer(void *unused) {
    (void)unused;
    while (!atomic_load(&race_go)) sched_yield();
    race_close = d2r_thread_group_close_admission(owner);
    return NULL;
}
static void *barrier_caller(void *unused) {
    (void)unused;
    pthread_mutex_lock(&gate);
    barrier_started = 1;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&gate);
    int rc = d2r_thread_group_join_barrier(owner);
    pthread_mutex_lock(&gate);
    barrier_rc = rc;
    barrier_done = 1;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&gate);
    return NULL;
}
int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    explicit_exit = strcmp(argv[1], "exit") == 0;
    int cleanup_failure = strcmp(argv[1], "cleanup") == 0;
    int concurrent_close = strcmp(argv[1], "close") == 0;
    REQUIRE(explicit_exit || cleanup_failure || concurrent_close || strcmp(argv[1], "return") == 0);
    alarm(20);
    REQUIRE(pthread_key_create(&tail_key, native_tail) == 0);
    memory = d2r_mem_reserve();
    REQUIRE(memory != NULL);
    static const d2r_target targets[] = {{0x00401000u, authored_child}};
    d2r_dispatch_init(memory, targets, 1);
    REQUIRE(d2r_thread_group_begin(memory, &owner) == D2R_THREAD_GROUP_COMPLETE);
    REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    REQUIRE(d2r_thread_group_close_admission(owner + 1) == D2R_THREAD_GROUP_INVALID);
    /* Failed native create must unwind membership and leave admission open. */
    atomic_store(&fail_create, 1);
    REQUIRE(!d2r_CreateThread(memory, 0, 0x10000, targets[0].addr, 0, 0, 0));
    atomic_store(&fail_create, 0);
    uint32_t handle = d2r_CreateThread(memory, 0, 0x10000, targets[0].addr,
                                      0, 0, 0);
    REQUIRE(handle != 0);
    pthread_mutex_lock(&gate);
    wait_flag(&entered);
    pthread_mutex_unlock(&gate);
    if (!concurrent_close) {
        REQUIRE(d2r_CloseHandle(handle) == 1);
        REQUIRE(d2r_WaitForObject(memory, handle, 0) == D2R_WAIT_FAILED);
        REQUIRE(d2r_GetExitCodeThread(memory, handle, 0) == 0);
    }
    REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    REQUIRE(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_BUSY);
    REQUIRE(!d2r_CreateThread(memory, 0, 0x10000, targets[0].addr, 0, 0, 0));
    d2r_registry_reset(); /* explicitly refused while group is bound */
    REQUIRE(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    REQUIRE(d2r_mem_is_mapped(memory, teb_address, 0x1000));
    REQUIRE(d2r_mem_is_mapped(memory, stack_address, 0x10000));
    pthread_mutex_lock(&gate);
    atomic_store(&fail_unmap, cleanup_failure);
    released = 1;
    pthread_cond_broadcast(&changed);
    wait_flag(&tail_entered);
    REQUIRE(finished);
    pthread_mutex_unlock(&gate);
    /* Native TLS is still live after winshim exit. Only a true join can
     * complete the barrier; another barrier must report busy meanwhile. */
    pthread_t barrier;
    REQUIRE(__real_pthread_create(&barrier, NULL, barrier_caller, NULL) == 0);
    pthread_mutex_lock(&gate);
    wait_flag(&barrier_started);
    pthread_mutex_unlock(&gate);
    while (atomic_load(&joins) == 0) sched_yield();
    if (concurrent_close) {
        REQUIRE(d2r_WaitForObject(memory, handle, 0) == D2R_WAIT_OBJECT_0);
        REQUIRE(d2r_GetExitCodeThread(memory, handle, 0) == 1);
        REQUIRE(d2r_CloseHandle(handle) == 1);
        REQUIRE(d2r_WaitForObject(memory, handle, 0) == D2R_WAIT_FAILED);
    }
    REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    pthread_mutex_lock(&gate);
    REQUIRE(!barrier_done);
    tail_released = 1;
    pthread_cond_broadcast(&changed);
    wait_flag(&barrier_done);
    pthread_mutex_unlock(&gate);
    REQUIRE(__real_pthread_join(barrier, NULL) == 0);
    REQUIRE(atomic_load(&joins) == 1);
    REQUIRE(barrier_rc == (cleanup_failure ? D2R_THREAD_GROUP_INCOMPLETE
                                          : D2R_THREAD_GROUP_COMPLETE));
    if (cleanup_failure) {
        REQUIRE(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_BUSY);
        REQUIRE(d2r_mem_is_mapped(memory, stack_address, 0x10000));
        atomic_store(&fail_unmap, 0);
        REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
        REQUIRE(atomic_load(&joins) == 1); /* retry cleanup, never double join */
    }
    REQUIRE(d2r_mem_is_free(memory, teb_address, 0x1000));
    REQUIRE(d2r_mem_is_free(memory, stack_address, 0x10000));
    REQUIRE(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
    REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_INVALID);
    /* Race admission with close. Successful creates are suspended, then
     * close preserves the old pre-start cancellation/join behavior. */
    int admitted = 0, rejected = 0;
    for (int i = 0; i < 64; i++) {
        uint64_t old = owner;
        REQUIRE(d2r_thread_group_begin(memory, &owner) == D2R_THREAD_GROUP_COMPLETE);
        REQUIRE(owner != old);
        atomic_store(&race_go, 0);
        pthread_t creator, closer;
        REQUIRE(__real_pthread_create(&creator, NULL, create_racer, NULL) == 0);
        REQUIRE(__real_pthread_create(&closer, NULL, close_racer, NULL) == 0);
        atomic_store(&race_go, 1);
        REQUIRE(__real_pthread_join(creator, NULL) == 0);
        REQUIRE(__real_pthread_join(closer, NULL) == 0);
        REQUIRE(race_close == D2R_THREAD_GROUP_COMPLETE);
        if (race_handle) {
            admitted++;
            REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
            REQUIRE(d2r_CloseHandle(race_handle));
        } else rejected++;
        REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
        REQUIRE(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
    }
    REQUIRE(atomic_load(&joins) == 1 + admitted);
    /* Membership storage must not depend on the 32 reusable handle slots. */
    REQUIRE(d2r_thread_group_begin(memory, &owner) == D2R_THREAD_GROUP_COMPLETE);
    for (int i = 0; i < 40; i++) {
        uint32_t h = d2r_CreateThread(memory, 0, 0x10000, targets[0].addr,
                                     0, D2R_CREATE_SUSPENDED, 0);
        REQUIRE(h != 0);
        REQUIRE(d2r_CloseHandle(h));
    }
    REQUIRE(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
    REQUIRE(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
    REQUIRE(atomic_load(&joins) == 41 + admitted);
    REQUIRE(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
    d2r_registry_reset();
    printf("PASS: %s retained close/finish, native TLS join, cleanup retry, "
           "self/concurrent barrier; 64 admission races (%d admitted, %d rejected)\n",
           argv[1], admitted, rejected);
    return 0;
}
