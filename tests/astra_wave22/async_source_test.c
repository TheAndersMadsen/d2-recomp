/* Authored socketpair regression for async WriteFile source preflight.
 * Standalone: link winshim.c + address_space.c with -pthread.
 * Mappings remain stable until worker teardown; no lifetime-race claim. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/winshim.h"
#include <stdatomic.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define SOCK 0x534B0004u
#define OV 0x1000u
#define BUF 0x3000u
#define KEY 0x77u
#define EVENT 0x2468u
#define RW (D2R_PROT_READ | D2R_PROT_WRITE)
static int fd = -1, checks, failures;
static _Atomic unsigned traps, events, last_event;
#define CHECK(x) do { checks++; if (!(x)) { failures++; \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); } } while (0)
uint32_t d2r_thread_entry_hook(uint32_t start, uint32_t arg) {
    (void)start; (void)arg;
    CHECK(0); /* This fixture never starts guest threads. */
    return 0;
}
static int resolve(uint32_t h) { return h == SOCK ? fd : -1; }
static int signal_event(uint32_t h) {
    atomic_store(&last_event, h);
    atomic_fetch_add(&events, 1);
    return 1;
}
static void trap(const d2r_trap_info *info, void *user) {
    (void)info; (void)user;
    atomic_fetch_add(&traps, 1);
}
static void init_ov(d2r_memory *m, unsigned suppressed) {
    d2r_store32(m, OV, 0x11223344u, 0);
    d2r_store32(m, OV + 4, 0x55667788u, 0);
    d2r_store32(m, OV + 8, 0x99aabbccu, 0);
    d2r_store32(m, OV + 12, 0xddeeff00u, 0);
    d2r_store32(m, OV + 16, EVENT | suppressed, 0);
}
static void empty_queue(uint32_t port) {
    uint32_t n = 0, key = 0, ov = 99;
    CHECK(!d2r_GetQueuedCompletionStatus(port, &n, &key, &ov, 0));
    CHECK(ov == 0 && d2r_GetLastError() == D2R_WAIT_TIMEOUT);
}
static void await_event(void) {
    for (int i = 0; i < 2000 && !atomic_load(&events); i++) d2r_Sleep(1);
    CHECK(atomic_load(&events) == 1);
    CHECK(atomic_load(&last_event) == EVENT);
}
/* Optional linker wrappers prove rejected submissions do not allocate. */
#ifdef D2R_ASYNC_SOURCE_FAULT_TESTS
static _Atomic unsigned watch_allocations, allocations;
void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t size);
void *__wrap_malloc(size_t n) {
    if (atomic_load(&watch_allocations)) atomic_fetch_add(&allocations, 1);
    return __real_malloc(n);
}
void *__wrap_calloc(size_t n, size_t size) {
    if (atomic_load(&watch_allocations)) atomic_fetch_add(&allocations, 1);
    return __real_calloc(n, size);
}
#endif
static void peer_empty(int peer) {
    char byte;
    CHECK(recv(peer, &byte, 1, MSG_DONTWAIT) == -1);
    CHECK(errno == EAGAIN || errno == EWOULDBLOCK);
}
static void run_case(const char *name, int prot, uint32_t buffer,
                     uint32_t length, int reject, unsigned suppressed) {
    int sv[2];
    d2r_iocp_reset();
    atomic_store(&traps, 0); atomic_store(&events, 0);
    atomic_store(&last_event, 0);
    d2r_memory *m = d2r_mem_reserve();
    CHECK(m != NULL);
    if (!m) return;
    CHECK(d2r_mem_map(m, OV, 0x4000, RW) == 0);
    d2r_mem_set_trap(m, trap, NULL);
    init_ov(m, suppressed);
    d2r_mem_write_proto_seed(m, BUF - 2, "ababcd", 6, 0);
    CHECK(d2r_mem_protect(m, BUF, 0x1000, prot) == 0);
    int pair_ok = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    CHECK(pair_ok == 0);
    if (pair_ok != 0) { CHECK(d2r_mem_destroy(m) == 0); return; }
    fd = sv[0];
    d2r_overlapped_set_socket_resolver(resolve);
    d2r_overlapped_set_event_hook(signal_event);
    uint32_t port = d2r_CreateIoCompletionPort(SOCK, 0, KEY, 0);
    CHECK(port != 0);
    d2r_SetLastError(0x1234);
#ifdef D2R_ASYNC_SOURCE_FAULT_TESTS
    atomic_store(&allocations, 0);
    atomic_store(&watch_allocations, reject != 0);
#endif
    uint32_t rc = d2r_overlapped_start(m, SOCK, 1, buffer, length, OV);
#ifdef D2R_ASYNC_SOURCE_FAULT_TESTS
    atomic_store(&watch_allocations, 0);
    if (reject) CHECK(atomic_load(&allocations) == 0);
#endif
    CHECK(d2r_GetLastError() == 0x1234);
    if (reject) {
        CHECK(rc == D2R_ERROR_INVALID_PARAMETER);
        if (rc != D2R_ERROR_INVALID_PARAMETER) goto cleanup;
        CHECK(d2r_overlapped_pending() == 0);
        CHECK(d2r_load32(m, OV, 0) == 0x11223344u);
        CHECK(d2r_load32(m, OV + 4, 0) == 0x55667788u);
        CHECK(d2r_load32(m, OV + 8, 0) == 0x99aabbccu);
        CHECK(d2r_load32(m, OV + 12, 0) == 0xddeeff00u);
        CHECK(d2r_load32(m, OV + 16, 0) == (EVENT | suppressed));
        empty_queue(port);
        CHECK(atomic_load(&events) == 0 && atomic_load(&traps) == 0);
        peer_empty(sv[1]);
        /* Retry the same OVERLAPPED/association with a readable source. */
        CHECK(d2r_mem_protect(m, BUF, 0x1000, D2R_PROT_READ) == 0);
        CHECK(d2r_load32(m, BUF, 0) == 0x64636261u);
        buffer = BUF; length = 4;
        rc = d2r_overlapped_start(m, SOCK, 1, buffer, length, OV);
        printf("%s: rejected before I/O, status/event/queue unchanged, peer empty\n", name);
    }
    CHECK(rc == D2R_ERROR_IO_PENDING);
    if (rc != D2R_ERROR_IO_PENDING) goto cleanup;
    if (!suppressed) {
        uint32_t n = 99, key = 0, ov = 0;
        CHECK(d2r_GetQueuedCompletionStatus(port, &n, &key, &ov, 2000));
        CHECK(n == length && key == KEY && ov == OV);
    }
    await_event();
    CHECK(d2r_overlapped_pending() == 0);
    CHECK(d2r_load32(m, OV, 0) == D2R_STATUS_SUCCESS);
    CHECK(d2r_load32(m, OV + 4, 0) == length);
    CHECK(atomic_load(&traps) == 0);
    if (length) {
        char received[4];
        CHECK(recv(sv[1], received, sizeof received, MSG_DONTWAIT) == 4);
        CHECK(memcmp(received, buffer == BUF - 2 ? "abab" : "abcd", 4) == 0);
        CHECK(d2r_load32(m, buffer, 0) ==
              (buffer == BUF - 2 ? 0x62616261u : 0x64636261u));
    }
    peer_empty(sv[1]);
    empty_queue(port);
cleanup:
    d2r_iocp_reset();
    d2r_overlapped_set_socket_resolver(NULL);
    d2r_overlapped_set_event_hook(NULL);
    fd = -1;
    close(sv[0]); close(sv[1]);
    CHECK(d2r_mem_destroy(m) == 0);
}
int main(void) {
    run_case("write-only", D2R_PROT_WRITE, BUF, 4, 1, 0);
    run_case("execute-only", D2R_PROT_EXEC, BUF, 4, 1, 0);
    run_case("write-execute", D2R_PROT_WRITE | D2R_PROT_EXEC, BUF, 4, 1, 0);
    run_case("protected-tail", D2R_PROT_WRITE, BUF - 2, 4, 1, 0);
    run_case("inaccessible-tail", D2R_PROT_EXEC, BUF - 2, 4, 1, 0);
    run_case("protected-low-event-bit", D2R_PROT_WRITE, BUF, 4, 1, 1);
    run_case("unmapped", RW, 0x7000, 4, 1, 0);
    run_case("wrapped", RW, 0xfffffffeu, 4, 1, 0);
    run_case("null", RW, 0, 4, 1, 0);
    run_case("read-only", D2R_PROT_READ, BUF, 4, 0, 0);
    run_case("read-write", RW, BUF, 4, 0, 0);
    run_case("read-execute", D2R_PROT_READ | D2R_PROT_EXEC, BUF, 4, 0, 0);
    run_case("readable-tail", D2R_PROT_READ, BUF - 2, 4, 0, 0);
    run_case("readable-low-event-bit", D2R_PROT_READ, BUF, 4, 0, 1);
    run_case("zero-null", D2R_PROT_EXEC, 0, 0, 0, 0);
    run_case("zero-protected", D2R_PROT_WRITE, BUF, 0, 0, 0);
    run_case("zero-unmapped", RW, 0x7000, 0, 0, 0);
    run_case("zero-high-low-event-bit", RW, 0xffffffffu, 0, 0, 1);
    printf("async_source_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
