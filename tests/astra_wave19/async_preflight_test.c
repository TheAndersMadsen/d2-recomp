/* Authored socketpair regression for async ReadFile buffer preflight.
 * Standalone: link winshim.c + address_space.c with -pthread.
 * Mappings remain stable until worker teardown; no lifetime-race claim. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/winshim.h"
#include <stdatomic.h>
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
static void run_case(const char *name, int prot, uint32_t buffer,
                     uint32_t length, int reject, unsigned suppressed,
                     int cancel) {
    int sv[2];
    d2r_iocp_reset(); /* quiescent, joins all prior worker/event activity */
    atomic_store(&traps, 0); atomic_store(&events, 0);
    atomic_store(&last_event, 0);
    d2r_memory *m = d2r_mem_reserve();
    CHECK(m != NULL);
    if (!m) return;
    CHECK(d2r_mem_map(m, OV, 0x4000, RW) == 0);
    d2r_mem_set_trap(m, trap, NULL);
    init_ov(m, suppressed);
    d2r_mem_write_proto_seed(m, BUF, "zzzz", 4, 0);
    CHECK(d2r_mem_protect(m, BUF, 0x1000, prot) == 0);
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    fd = sv[0];
    d2r_overlapped_set_socket_resolver(resolve);
    d2r_overlapped_set_event_hook(signal_event);
    uint32_t port = d2r_CreateIoCompletionPort(SOCK, 0, KEY, 0);
    CHECK(port != 0);
    if (!cancel) CHECK(send(sv[1], "abcd", 4, 0) == 4);
    d2r_SetLastError(0x1234);
    uint32_t rc = d2r_overlapped_start(m, SOCK, 0, buffer, length, OV);
    CHECK(d2r_GetLastError() == 0x1234); /* raw API returns its error */
    if (reject) {
        /* On the inherited engine, wait for the actual incorrect completion
         * before inspecting it. No protected mapping changes during I/O. */
        if (rc == D2R_ERROR_IO_PENDING) {
            uint32_t n = 0, key = 0, ov = 0;
            int completed = d2r_GetQueuedCompletionStatus(port, &n, &key, &ov, 2000);
            await_event();
            char peek[4];
            ssize_t left = recv(fd, peek, sizeof peek, MSG_PEEK | MSG_DONTWAIT);
            printf("%s: rc=%u completion=%d bytes=%u traps=%u remaining=%ld events=%u\n",
                   name, rc, completed, n, atomic_load(&traps), (long)left,
                   atomic_load(&events));
            CHECK(rc == D2R_ERROR_INVALID_PARAMETER);
            goto cleanup;
        }
        CHECK(rc == D2R_ERROR_INVALID_PARAMETER);
        CHECK(d2r_overlapped_pending() == 0);
        CHECK(d2r_load32(m, OV, 0) == 0x11223344u);
        CHECK(d2r_load32(m, OV + 4, 0) == 0x55667788u);
        CHECK(d2r_load32(m, OV + 8, 0) == 0x99aabbccu);
        CHECK(d2r_load32(m, OV + 12, 0) == 0xddeeff00u);
        CHECK(d2r_load32(m, OV + 16, 0) == (EVENT | suppressed));
        empty_queue(port);
        CHECK(atomic_load(&events) == 0 && atomic_load(&traps) == 0);
        char peek[4];
        CHECK(recv(fd, peek, sizeof peek, MSG_PEEK | MSG_DONTWAIT) == 4);
        CHECK(memcmp(peek, "abcd", 4) == 0);
        /* Reuse the rejected OVERLAPPED and unchanged association. */
        CHECK(d2r_mem_protect(m, BUF, 0x1000, RW) == 0);
        CHECK(d2r_load32(m, BUF, 0) == 0x7a7a7a7au);
        buffer = BUF; length = 4;
        rc = d2r_overlapped_start(m, SOCK, 0, buffer, length, OV);
        printf("%s: rejected before I/O, status/event/queue unchanged, 4 bytes retained\n", name);
    }
    CHECK(rc == D2R_ERROR_IO_PENDING);
    if (cancel) {
        CHECK(d2r_overlapped_pending() == 1);
        d2r_overlapped_cancel_handle(SOCK);
    }
    if (!suppressed) {
        uint32_t n = 99, key = 0, ov = 0;
        int ok = d2r_GetQueuedCompletionStatus(port, &n, &key, &ov, 2000);
        CHECK(ok == !cancel);
        if (cancel) CHECK(d2r_GetLastError() == D2R_ERROR_OPERATION_ABORTED);
        CHECK(n == (cancel ? 0u : length) && key == KEY && ov == OV);
    }
    await_event();
    CHECK(d2r_overlapped_pending() == 0);
    CHECK(d2r_load32(m, OV, 0) == (cancel ? D2R_STATUS_CANCELLED : D2R_STATUS_SUCCESS));
    CHECK(d2r_load32(m, OV + 4, 0) == (cancel ? 0u : length));
    CHECK(atomic_load(&traps) == 0);
    if (!cancel && length) {
        /* Safe only after event delivery: worker has finished guest access. */
        CHECK(d2r_mem_protect(m, BUF, 0x1000, RW) == 0);
        CHECK(d2r_load32(m, buffer, 0) == 0x64636261u);
    }
    empty_queue(port); /* no duplicate, or low-bit suppression */
cleanup:
    d2r_iocp_reset();
    d2r_overlapped_set_socket_resolver(NULL);
    d2r_overlapped_set_event_hook(NULL);
    fd = -1;
    close(sv[0]); close(sv[1]);
    CHECK(d2r_mem_destroy(m) == 0);
}
int main(void) {
    run_case("read-only", D2R_PROT_READ, BUF, 4, 1, 0, 0);
    run_case("execute-only", D2R_PROT_EXEC, BUF, 4, 1, 0, 0);
    run_case("protected-tail", D2R_PROT_READ, BUF - 2, 4, 1, 0, 0);
    run_case("protected-low-event-bit", D2R_PROT_READ, BUF, 4, 1, 1, 0);
    run_case("unmapped", RW, 0x7000, 4, 1, 0, 0);
    run_case("wrapped", RW, 0xfffffffeu, 4, 1, 0, 0);
    run_case("null", RW, 0, 4, 1, 0, 0);
    run_case("write-only-output", D2R_PROT_WRITE, BUF, 4, 0, 0, 0);
    run_case("zero-length", D2R_PROT_EXEC, 0, 0, 0, 0, 0);
    run_case("cancel", RW, BUF, 4, 0, 0, 1);
    run_case("cancel-low-event-bit", RW, BUF, 4, 0, 1, 1);
    printf("async_preflight_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
