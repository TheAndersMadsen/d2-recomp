/* Authored characterization, no game bytes. GNU ld --wrap observes the
 * outer pthread boundary without replacing winshim/dispatch behavior.
 * A passing test confirms the current reset hole, not product readiness. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"
#include <pthread.h>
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
static void *(*native_entry)(void *);
static void *native_arg;

static void wait_flag(const int *flag) {
    struct timespec due;
    REQUIRE(clock_gettime(CLOCK_REALTIME, &due) == 0);
    due.tv_sec += 5;
    while (!*flag)
        REQUIRE(pthread_cond_timedwait(&changed, &gate, &due) == 0);
}

/* Runs after the real trampoline and dispatcher cleanup, on both normal
 * return and ExitThread. TLS destructors/native termination may follow. */
static void observe_finish(void *unused) {
    (void)unused;
    REQUIRE(d2r_current_cpu() == NULL);
    REQUIRE(d2r_teb_current()->self != teb_address);
    REQUIRE(d2r_mem_is_free(memory, teb_address, 0x1000));
    REQUIRE(d2r_mem_is_free(memory, stack_address, 0x10000));
    REQUIRE(pthread_mutex_lock(&gate) == 0);
    finished = 1;
    REQUIRE(pthread_cond_broadcast(&changed) == 0);
    REQUIRE(pthread_mutex_unlock(&gate) == 0);
}
static void *observed_entry(void *unused) {
    (void)unused;
    void *result;
    pthread_cleanup_push(observe_finish, NULL);
    result = native_entry(native_arg);
    pthread_cleanup_pop(1);
    return result;
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *,
                          void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                          void *(*entry)(void *), void *arg) {
    /* Exactly one worker in each isolated invocation. */
    native_entry = entry;
    native_arg = arg;
    return __real_pthread_create(thread, attr, observed_entry, NULL);
}

static void authored_child(d2r_cpu *cpu) {
    REQUIRE(d2r_current_cpu() == cpu);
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
int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    REQUIRE(strcmp(argv[1], "return") == 0 || strcmp(argv[1], "exit") == 0);
    explicit_exit = strcmp(argv[1], "exit") == 0;
    alarm(12); /* Only this standalone process; bounds reset regressions. */
    memory = d2r_mem_reserve();
    REQUIRE(memory != NULL);
    static const d2r_target targets[] = {{0x00401000u, authored_child}};
    d2r_dispatch_init(memory, targets, 1);
    uint32_t handle = d2r_CreateThread(memory, 0, 0x10000, targets[0].addr,
                                      0, 0, 0);
    REQUIRE(handle != 0);
    REQUIRE(pthread_mutex_lock(&gate) == 0);
    wait_flag(&entered);
    REQUIRE(!finished);
    REQUIRE(pthread_mutex_unlock(&gate) == 0);
    REQUIRE(d2r_CloseHandle(handle) == 1);
    REQUIRE(d2r_WaitForObject(memory, handle, 0) == D2R_WAIT_FAILED);
    REQUIRE(d2r_GetExitCodeThread(memory, handle, 0) == 0);
    d2r_registry_reset();
    REQUIRE(pthread_mutex_lock(&gate) == 0);
    REQUIRE(!released && !finished);
    REQUIRE(d2r_mem_is_mapped(memory, teb_address, 0x1000));
    REQUIRE(d2r_mem_is_mapped(memory, stack_address, 0x10000));
    puts("CONFIRMED: reset returned with detached child held live; TEB/stack mapped");
    released = 1;
    REQUIRE(pthread_cond_broadcast(&changed) == 0);
    wait_flag(&finished);
    REQUIRE(pthread_mutex_unlock(&gate) == 0);
    printf("PASS: %s cleanup unbound TEB, unmapped stack/TEB, restored CPU\n", argv[1]);
    /* No public join remains. Retain arena/dispatch until process teardown;
     * the observation is not a native join or guest-wide product barrier. */
    return 0;
}
