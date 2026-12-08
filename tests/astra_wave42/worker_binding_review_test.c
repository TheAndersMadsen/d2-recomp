/* Focused winshim contract review; no guest adapter implementation or game input.
 * Link cpu.c, winshim.c, address_space.c with the three --wrap flags below. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/cpu.h"
#include "d2r/winshim.h"
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); _Exit(1); } } while (0)
static atomic_int fail_unmap, fail_create, joins, entries;
static uint32_t retained[2], spans[2];
static int retained_count, outcome;
static pthread_mutex_t launch_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t launch_cv = PTHREAD_COND_INITIALIZER;
static int hold_launch, launch_pending, launch_release;
static uint32_t raced_handle;
static int close_result;
static d2r_guest_session *session;
static d2r_memory *memory;
static d2r_cpu primary;
static uint64_t owner;

int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if (atomic_load(&fail_unmap)) {
        int found = 0;
        for (int i = 0; i < retained_count; i++) found |= retained[i] == a;
        if (!found) {
            CHECK(retained_count < 2);
            retained[retained_count] = a; spans[retained_count++] = n;
        }
        return -1;
    }
    return __real_d2r_mem_unmap(m, a, n);
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *p) {
    if (atomic_load(&fail_create)) return EAGAIN;
    if (hold_launch) {
        pthread_mutex_lock(&launch_lock);
        launch_pending = 1;
        pthread_cond_broadcast(&launch_cv);
        while (!launch_release) pthread_cond_wait(&launch_cv, &launch_lock);
        pthread_mutex_unlock(&launch_lock);
    }
    return __real_pthread_create(t, a, fn, p);
}
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t t, void **p) {
    atomic_fetch_add(&joins, 1);
    return __real_pthread_join(t, p);
}
/* Never used: no legacy dispatch or guest execution belongs in this review. */
uint32_t d2r_thread_entry_hook(uint32_t a, uint32_t b) {
    (void)a; (void)b; CHECK(0); return 0;
}
static void unused_guest(d2r_cpu *c) { (void)c; CHECK(0); }
static int stopped(void *s, uint32_t *code) {
    CHECK(s == session);
    return d2r_guest_exit_code(s, code);
}
/* Deliberately invalid host capability for death tests only. Valid scenarios
 * must skip this callback at the stopped or cancelled trampoline boundary. */
static int invalid_entry(void *s, d2r_memory *m, uint32_t a, uint32_t p, uint32_t *eax) {
    CHECK(s == session && m == memory && a == 0x401000 && p == 17);
    CHECK(d2r_teb_current()->self != 0);
    (void)eax;
    atomic_fetch_add(&entries, 1);
    return outcome;
}
static void setup(void) {
    memory = d2r_mem_reserve(); CHECK(memory);
    static const d2r_guest_certificate cert = {unused_guest, D2R_COOPERATIVE_ABI};
    const d2r_guest_certificate *certs[] = {&cert};
    session = d2r_guest_session_create(certs, 1); CHECK(session);
    d2r_cpu_init(&primary, memory); d2r_cpu_bind_session(&primary, session);
    /* Heap descriptor is really destroyed before creating any worker. */
    d2r_thread_stop_binding *b = malloc(sizeof *b); CHECK(b);
    *b = (d2r_thread_stop_binding){D2R_THREAD_STOP_ABI, session, stopped, invalid_entry};
    CHECK(d2r_thread_group_begin_stop(memory, b, &owner) == D2R_THREAD_GROUP_COMPLETE);
    memset(b, 0, sizeof *b); free(b);
}
static uint32_t create(int suspended) {
    return d2r_CreateThread(memory, 0, 0x10000, 0x401000, 17,
                            suspended ? D2R_CREATE_SUSPENDED : 0, 0);
}
static void finish(void) {
    CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
    d2r_cpu_bind_session(&primary, NULL);
    d2r_guest_session_destroy(session); session = NULL;
    d2r_registry_reset();
    CHECK(d2r_mem_destroy(memory) == 0);
}
static void suspended_case(int close_cancel) {
    setup(); uint32_t h = create(1); CHECK(h);
    CHECK(d2r_guest_request_stop(&primary, 0x87654321));
    CHECK(!create(0) && d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    CHECK(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
    CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_BUSY);
    atomic_store(&fail_unmap, 1);
    if (!close_cancel) {
        CHECK(d2r_ResumeThread(h) == 1);
        CHECK(d2r_WaitForObject(memory, h, 5000) == D2R_WAIT_OBJECT_0);
        CHECK(d2r_mem_map(memory, 0x10000000, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
        CHECK(d2r_GetExitCodeThread(memory, h, 0x10000000));
        CHECK(d2r_load32(memory, 0x10000000, 0) == 0x87654321);
    }
    CHECK(d2r_CloseHandle(h));
    CHECK(d2r_WaitForObject(memory, h, 0) == D2R_WAIT_FAILED);
    CHECK(atomic_load(&joins) == 1 && atomic_load(&entries) == 0);
    CHECK(retained_count == 2);
    for (int i = 0; i < 2; i++) CHECK(d2r_mem_is_mapped(memory, retained[i], spans[i]));
    for (int i = 0; i < 2; i++)
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_INCOMPLETE);
    CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_BUSY);
    atomic_store(&fail_unmap, 0);
    CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
    for (int i = 0; i < 2; i++) CHECK(d2r_mem_is_free(memory, retained[i], spans[i]));
    CHECK(atomic_load(&joins) == 1);
    finish();
    puts(close_cancel ? "PASS close-cancel: copied binding, closed handle retains cleanup retry, one join" :
                        "PASS resume-stop: copied binding, real stop code, zero entry, cleanup retry");
}
static void *creator(void *unused) {
    (void)unused; raced_handle = create(1); return NULL;
}
static void *closer(void *unused) {
    (void)unused;
    close_result = d2r_thread_group_close_admission(owner);
    return NULL;
}
static void admission_case(void) {
    setup(); hold_launch = 1;
    pthread_t a, b;
    CHECK(__real_pthread_create(&a, NULL, creator, NULL) == 0);
    pthread_mutex_lock(&launch_lock);
    while (!launch_pending) pthread_cond_wait(&launch_cv, &launch_lock);
    /* CreateThread already passed its stop query and holds the shim lock;
     * publish real stop before its native launch. This ordering is forced. */
    CHECK(d2r_guest_request_stop(&primary, 0));
    CHECK(__real_pthread_create(&b, NULL, closer, NULL) == 0);
    launch_release = 1; pthread_cond_broadcast(&launch_cv);
    pthread_mutex_unlock(&launch_lock);
    CHECK(__real_pthread_join(a, NULL) == 0);
    CHECK(__real_pthread_join(b, NULL) == 0);
    CHECK(raced_handle && close_result == D2R_THREAD_GROUP_COMPLETE);
    CHECK(!create(0) && d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
    CHECK(d2r_ResumeThread(raced_handle) == 1);
    CHECK(d2r_WaitForObject(memory, raced_handle, 5000) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_CloseHandle(raced_handle));
    CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
    CHECK(atomic_load(&entries) == 0 && atomic_load(&joins) == 1);
    finish();
    puts("PASS admission: stop after admission query but before native launch, closed group retains child");
}
static void death_cases(void) {
    for (int i = 0; i < 2; i++) {
        pid_t p = fork(); CHECK(p >= 0);
        if (!p) {
            struct rlimit r = {0, 0}; CHECK(setrlimit(RLIMIT_CORE, &r) == 0);
            alarm(5); outcome = i ? D2R_THREAD_ENTRY_STOPPED : 37;
            setup(); CHECK(create(0));
            /* A manufactured success would signal instead of aborting. */
            (void)d2r_WaitForObject(memory, D2R_THREAD_HANDLE_BASE, 3000);
            _Exit(2);
        }
        int status; CHECK(waitpid(p, &status, 0) == p);
        CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    }
    puts("PASS outcomes: unknown outcome and STOPPED without publication both SIGABRT");
}
static void rollback_case(void) {
    setup(); atomic_store(&fail_create, 1); atomic_store(&fail_unmap, 1);
    CHECK(!create(1)); CHECK(retained_count == 2);
    CHECK(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
    int before = d2r_thread_group_join_barrier(owner);
    atomic_store(&fail_unmap, 0);
    int after = d2r_thread_group_join_barrier(owner);
    int mapped = 0;
    for (int i = 0; i < 2; i++) mapped += d2r_mem_is_mapped(memory, retained[i], spans[i]);
    printf("OBSERVED rollback: barrier_before=%d barrier_after=%d retained_mappings=%d joins=%d\n",
           before, after, mapped, atomic_load(&joins));
    CHECK(before == D2R_THREAD_GROUP_COMPLETE && after == D2R_THREAD_GROUP_COMPLETE && mapped == 2);
    finish();
    puts("FINDING: failed native launch loses group cleanup retry for stack and TEB (inherited policy)");
}
int main(int argc, char **argv) {
    CHECK(argc == 2); alarm(15);
    if (!strcmp(argv[1], "close-cancel")) suspended_case(1);
    else if (!strcmp(argv[1], "resume-stop")) suspended_case(0);
    else if (!strcmp(argv[1], "admission")) admission_case();
    else if (!strcmp(argv[1], "outcomes")) death_cases();
    else if (!strcmp(argv[1], "rollback")) rollback_case();
    else CHECK(0);
    return 0;
}
