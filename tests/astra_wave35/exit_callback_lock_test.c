/* Authored boundary probe; no game bytes. GNU ld wrappers observe locks and
 * capture the real registered ExitProcess adapter, without replacing bodies.
 * Each case runs in a disposable process: pthread_exit deliberately leaves
 * today's USER32 lock owned by a dead thread. Never use this as a runtime fix. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/kernel32_process_adapters.h"
#include "d2r/user32_adapters.h"
#include "d2r/user32shim.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static d2r_shim_fn exit_adapter;
static d2r_memory *mem;
static d2r_cpu cpu;
static pthread_mutex_t *callback_lock;
static _Thread_local pthread_mutex_t *last_lock;
static _Thread_local int held;
static int exit_thread, destroy_case, armed, hook_calls, traps, continued;
static int cleanup_seen, current_cleared;
static uint32_t hwnd, esp_after;

int __real_pthread_mutex_lock(pthread_mutex_t *m);
int __real_pthread_mutex_unlock(pthread_mutex_t *m);
int __wrap_pthread_mutex_lock(pthread_mutex_t *m) {
    int r = __real_pthread_mutex_lock(m);
    if (!r) { last_lock = m; held++; }
    return r;
}
int __wrap_pthread_mutex_unlock(pthread_mutex_t *m) {
    int r = __real_pthread_mutex_unlock(m);
    if (!r) held--;
    return r;
}
int __real_d2r_register_shim(const char *, const char *, d2r_shim_fn,
                           uint32_t, d2r_conv);
int __wrap_d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                           uint32_t nargs, d2r_conv conv) {
    if (!strcmp(name, "ExitProcess")) exit_adapter = fn;
    return __real_d2r_register_shim(dll, name, fn, nargs, conv);
}
static void trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    assert(strstr(what, "exit hook returned"));
    traps++;
}
static void exit_hook(uint32_t code, void *user) {
    (void)user;
    assert(code == 73 && held > 0 && last_lock);
    assert(d2r_current_cpu() == &cpu);
    callback_lock = last_lock;
    hook_calls++;
    if (exit_thread) pthread_exit(NULL);
    /* Deliberate contract violation to prove returning is not termination. */
}
static void guest_ret(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4);
    d2r_reg_put(c, D2R_REG_EAX, 4, 0);
}
static void wndproc(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t msg = d2r_load32(mem, esp + 8, 0);
    if (armed && msg == (destroy_case ? D2R_WM_DESTROY : D2R_WM_ACTIVATE)) {
        uint32_t code = 73;
        exit_adapter(c, &code);
        continued++;
    }
    guest_ret(c);
}
static void entry(d2r_cpu *c) {
    d2r_store32(mem, 0x104, 0x2000, 0);
    d2r_store32(mem, 0x124, 0x10180, 0);
    d2r_store32(mem, 0x10180, 'W', 0);
    static uint32_t atom;
    if (!atom) atom = d2r_RegisterClassA(mem, 0x100);
    assert(atom);
    hwnd = d2r_CreateWindowExA(mem, 0, atom, 0, 0, 0, 0, 100, 100,
                             0, 0, 0, 0);
    assert(hwnd);
    armed = 1;
    if (destroy_case) assert(d2r_DestroyWindow(hwnd));
    else (void)d2r_ShowWindow(hwnd, D2R_SW_SHOW);
    armed = 0;
    guest_ret(c);
}
static void observe_cleanup(void *unused) {
    (void)unused;
    cleanup_seen++;
    current_cleared = d2r_current_cpu() == NULL;
    esp_after = (uint32_t)d2r_reg_get(&cpu, D2R_REG_ESP, 4);
}
static void *worker(void *unused) {
    (void)unused;
    pthread_cleanup_push(observe_cleanup, NULL);
    (void)d2r_call_guest(&cpu, 0x1000, NULL, 0);
    pthread_cleanup_pop(1);
    return NULL;
}
static void run_case(void) {
    alarm(10);
    static const d2r_target targets[] = {{0x1000, entry}, {0x2000, wndproc}};
    mem = d2r_mem_create(0x20000);
    assert(mem);
    d2r_cpu_init(&cpu, mem);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, 0xf000);
    d2r_dispatch_init(mem, targets, 2);
    d2r_cpu_set_trap(trap, NULL);
    assert(d2r_register_kernel32_process() == 0 && exit_adapter);
    d2r_kernel32_process_set_exit_hook(exit_hook, NULL);
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, worker, NULL));
    assert(!pthread_join(thread, NULL));
    uint32_t code = 0;
    assert(d2r_kernel32_process_exit_requested(&code) && code == 73);
    assert(hook_calls == 1 && cleanup_seen == 1 && current_cleared);
    int lock_rc = pthread_mutex_trylock(callback_lock);
    if (exit_thread) {
        assert(lock_rc == EBUSY && !traps && !continued);
        assert(esp_after != 0xf000);
    } else {
        assert(!lock_rc && traps == 1 && continued == 1);
        assert(!__real_pthread_mutex_unlock(callback_lock));
        assert(esp_after == 0xf000);
        assert(d2r_IsWindow(hwnd) == !destroy_case);
        /* A later callback must start at depth 1 after normal returns. */
        d2r_user32_adapter_reset_stats();
        (void)d2r_call_guest(&cpu, 0x1000, NULL, 0);
        assert(d2r_user32_adapter_get_stats().max_depth == 1);
    }
    printf("%s/%s: held-at-hook=1 current-cpu-cleared=1 lock=%s esp=%s continuation=%d\n",
           destroy_case ? "DestroyWindow" : "ShowWindow",
           exit_thread ? "pthread_exit" : "returning-hook",
           exit_thread ? "EBUSY" : "released",
           exit_thread ? "not-restored" : "restored", exit_thread ? 0 : 1);
    fflush(stdout);
    /* OS disposal only for abandoned-lock case; no unsafe runtime reset. */
}
int main(void) {
    for (destroy_case = 0; destroy_case < 2; destroy_case++) {
        for (exit_thread = 0; exit_thread < 2; exit_thread++) {
            pid_t pid = fork();
            assert(pid >= 0);
            if (!pid) { run_case(); _exit(0); }
            int status;
            assert(waitpid(pid, &status, 0) == pid);
            assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
        }
    }
    puts("PASS: four isolated callback/dispatch boundary probes (no safe unwind claimed)");
    return 0;
}
