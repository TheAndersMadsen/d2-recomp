/* Real winshim rollback regression. Link with cpu.c/address_space.c and wrap
 * pthread_create, pthread_join, d2r_mem_unmap. No guest execution or adapter. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/cpu.h"
#include "d2r/winshim.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { STACK = 1, TEB = 2 };
static int fail_mask, fail_launch = 1, transient, launches, joins, queries;
static struct mapping { uint32_t address, span; int calls, released; } maps[8];
static int count;
static d2r_guest_session *session;
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    /* After rollback has been verified, let the independent fresh worker use
     * these same addresses normally. */
    if (!fail_launch) return __real_d2r_mem_unmap(m, a, n);
    int i;
    for (i = 0; i < count && maps[i].address != a; i++) {}
    if (i == count) {
        CHECK(count < 8);
        maps[count++] = (struct mapping){a, n, 0, 0};
    }
    CHECK(!maps[i].released && maps[i].span == n);
    maps[i].calls++;
    if ((fail_mask & (n == 0x1000 ? TEB : STACK)) &&
        (!transient || maps[i].calls == 1)) return -1;
    int rc = __real_d2r_mem_unmap(m, a, n);
    if (!rc) maps[i].released = 1;
    return rc;
}
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a,
                          void *(*fn)(void *), void *p) {
    extern int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
    launches++;
    if (fail_launch) return EAGAIN;
    return __real_pthread_create(t, a, fn, p);
}
int __wrap_pthread_join(pthread_t t, void **p) {
    extern int __real_pthread_join(pthread_t, void **);
    joins++;
    return __real_pthread_join(t, p);
}
uint32_t d2r_thread_entry_hook(uint32_t a, uint32_t b) {
    (void)a; (void)b; CHECK(0); return 0;
}
static void unused_guest(d2r_cpu *cpu) { (void)cpu; CHECK(0); }
static int stopped(void *s, uint32_t *code) {
    CHECK(session && s == session); queries++;
    return d2r_guest_exit_code(s, code);
}
static int unused_entry(void *s, d2r_memory *m, uint32_t a, uint32_t p, uint32_t *eax) {
    (void)s; (void)m; (void)a; (void)p; (void)eax; CHECK(0); return 0;
}
static uint32_t create(d2r_memory *m) {
    return d2r_CreateThread(m, 0, 0x10000, 0x401000, 17, D2R_CREATE_SUSPENDED, 0);
}
int main(int argc, char **argv) {
    CHECK(argc == 2); alarm(15);
    int standalone = !strcmp(argv[1], "standalone");
    int plain = !strcmp(argv[1], "plain-group");
    int multiple = !strcmp(argv[1], "multiple");
    transient = !strcmp(argv[1], "transient");
    fail_mask = !strcmp(argv[1], "stack") ? STACK :
                !strcmp(argv[1], "teb") ? TEB :
                !strcmp(argv[1], "clean") ? 0 : STACK | TEB;
    CHECK(standalone || plain || multiple || transient || !strcmp(argv[1], "both") ||
          !strcmp(argv[1], "stack") || !strcmp(argv[1], "teb") || !strcmp(argv[1], "clean"));
    d2r_memory *m = d2r_mem_reserve(); CHECK(m);
    d2r_cpu cpu; d2r_cpu_init(&cpu, m);
    uint64_t owner = 0;
    if (!standalone && !plain) {
        static const d2r_guest_certificate cert = {unused_guest, D2R_COOPERATIVE_ABI};
        const d2r_guest_certificate *certs[] = {&cert};
        session = d2r_guest_session_create(certs, 1); CHECK(session);
        d2r_cpu_bind_session(&cpu, session);
        d2r_thread_stop_binding b = {D2R_THREAD_STOP_ABI, session, stopped, unused_entry};
        CHECK(d2r_thread_group_begin_stop(m, &b, &owner) == D2R_THREAD_GROUP_COMPLETE);
        memset(&b, 0, sizeof b);
    } else if (plain) CHECK(d2r_thread_group_begin(m, &owner) == D2R_THREAD_GROUP_COMPLETE);
    int attempts = multiple ? 3 : 1;
    for (int i = 0; i < attempts; i++) {
        CHECK(!create(m)); CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
    }
    CHECK(count == attempts * 2 && launches == attempts && joins == 0);
    CHECK(d2r_WaitForObject(m, D2R_THREAD_HANDLE_BASE, 0) == D2R_WAIT_FAILED);
    CHECK(!d2r_CloseHandle(D2R_THREAD_HANDLE_BASE));
    int pending = fail_mask && !transient;
    if (!standalone) {
        uint64_t other = 0;
        CHECK(d2r_thread_group_begin(m, &other) == D2R_THREAD_GROUP_BUSY);
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_BUSY);
        CHECK(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
        if (pending) {
            for (int i = 0; i < 2; i++)
                CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_INCOMPLETE);
            CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_BUSY);
            d2r_registry_reset(); CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
            CHECK(d2r_thread_group_begin(m, &other) == D2R_THREAD_GROUP_BUSY);
            if (session) {
                CHECK(d2r_guest_request_stop(&cpu, 0x87654321));
                uint32_t code = 0;
                CHECK(d2r_guest_exit_code(session, &code) && code == 0x87654321);
            }
            CHECK(!create(m) && d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
            CHECK(launches == attempts);
            /* Recover one allocation class first. Already-released mappings
             * must never be unmapped again on the next barrier. */
            fail_mask &= ~STACK;
            int expected = fail_mask ? D2R_THREAD_GROUP_INCOMPLETE : D2R_THREAD_GROUP_COMPLETE;
            CHECK(d2r_thread_group_join_barrier(owner) == expected);
            for (int i = 0; i < count; i++) {
                if (maps[i].released) {
                    CHECK(d2r_mem_is_free(m, maps[i].address, maps[i].span));
                    CHECK(d2r_mem_map(m, maps[i].address, maps[i].span,
                                     D2R_PROT_READ | D2R_PROT_WRITE) == 0);
                    d2r_store32(m, maps[i].address, 0x12345678, 0);
                }
            }
            fail_mask = 0;
            CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
            for (int i = 0; i < count; i++) {
                if (d2r_mem_is_mapped(m, maps[i].address, maps[i].span)) {
                    CHECK(d2r_load32(m, maps[i].address, 0) == 0x12345678);
                    CHECK(__real_d2r_mem_unmap(m, maps[i].address, maps[i].span) == 0);
                }
            }
        }
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
        for (int i = 0; i < count; i++) CHECK(d2r_mem_is_free(m, maps[i].address, maps[i].span));
        CHECK(joins == 0);
        CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_INVALID);
        if (session) {
            CHECK(queries == attempts);
            d2r_cpu_bind_session(&cpu, NULL);
            d2r_guest_session_destroy(session); session = NULL;
        }
        /* A new unbound group after freeing the old session proves callbacks
         * are not inherited. Old tokens cannot end or drain this group. */
        CHECK(d2r_thread_group_begin(m, &other) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(other != owner);
        CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_INVALID);
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_INVALID);
        fail_launch = 0;
        uint32_t h = create(m); CHECK(h == D2R_THREAD_HANDLE_BASE);
        CHECK(d2r_CloseHandle(h));
        CHECK(d2r_thread_group_close_admission(other) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_join_barrier(other) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(joins == 1);
        CHECK(d2r_thread_group_end(other) == D2R_THREAD_GROUP_COMPLETE);
    } else {
        /* Explicit compatibility: ungrouped failure still leaves persistent
         * rollback mappings for whole-arena teardown; no implicit group. */
        for (int i = 0; i < count; i++) CHECK(d2r_mem_is_mapped(m, maps[i].address, maps[i].span));
        CHECK(queries == 0 && joins == 0);
        CHECK(d2r_thread_group_begin(m, &owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_close_admission(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_COMPLETE);
        CHECK(d2r_thread_group_end(owner) == D2R_THREAD_GROUP_COMPLETE);
    }
    d2r_registry_reset(); CHECK(d2r_mem_destroy(m) == 0);
    printf("PASS %s: failed_launches=%d rollback_joins=0 cleanup=%s\n", argv[1], attempts,
           standalone ? "legacy-arena-teardown" : "complete; fresh-group-joins=1");
    return 0;
}
