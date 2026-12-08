/* Authored guest callbacks exercising the real USER32 adapter/shim closure.
 * No game input, live activation, or production certificate assembly. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES
#include "d2r/user32_adapters.h"
#include "d2r/user32shim.h"
#include "d2r/teb.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static _Thread_local d2r_teb *teb;
d2r_teb *d2r_teb_current(void) { return teb; }
d2r_teb *d2r_teb_install(d2r_teb *v) {
    d2r_teb *old = teb; teb = v; return old;
}
static unsigned calls, sizes, activate, size_msgs, destroy_msgs, nc_msgs, setfocus_msgs;
static unsigned forbidden, stop_msg, stop_hwnd, action, nested, stopping;
static uint32_t window, child, sibling;
static void ret(d2r_cpu *c, unsigned nargs, uint32_t value) {
    uint32_t sp = d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, sp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, sp + 4 + nargs * 4);
    d2r_reg_put(c, D2R_REG_EAX, 4, value);
}
static uint32_t adapt(d2r_cpu *c, const char *name, const uint32_t *args) {
    uint32_t n;
    const d2r_user32_adapter *t = d2r_user32_adapter_table(&n);
    for (uint32_t i = 0; i < n; i++)
        if (!strcmp(t[i].name, name)) return t[i].fn(c, args);
    t = d2r_user32_adapter_extra_table(&n);
    for (uint32_t i = 0; i < n; i++)
        if (!strcmp(t[i].name, name)) return t[i].fn(c, args);
    assert(0); return 0;
}
static void callee(d2r_cpu *c) {
    assert(d2r_guest_request_stop(c, 73));
    /* STOPPED deliberately leaves EIP/ESP without emulating RET. */
}
static void wndproc(d2r_cpu *c) {
    if (d2r_guest_stopped(c)) return;
    uint32_t sp = d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t hwnd = d2r_load32(c->mem, sp + 4, 0);
    uint32_t msg = d2r_load32(c->mem, sp + 8, 0);
    calls++;
    setfocus_msgs += msg == D2R_WM_SETFOCUS;
    activate += msg == D2R_WM_ACTIVATE;
    size_msgs += msg == D2R_WM_SIZE;
    destroy_msgs += msg == D2R_WM_DESTROY;
    nc_msgs += msg == D2R_WM_NCDESTROY;
    if (stopping && msg == stop_msg && (!stop_hwnd || stop_hwnd == hwnd)) {
        if (nested && msg != 0x500) {
            stop_msg = 0x500;
            uint32_t a[] = {hwnd, 0x500, 0, 0};
            adapt(c, "SendMessageA", a);
        } else {
            d2r_dispatch(c, 0x3000, 0x2000);
        }
        if (d2r_guest_stopped(c)) return;
        forbidden++;
    }
    ret(c, 4, 0);
}
static void set_size(void *u, int w, int h) {
    (void)u; (void)w; (void)h; sizes++;
}
static uint32_t create(d2r_cpu *c, uint32_t parent) {
    uint32_t a[] = {0, 0x10200, 0, parent ? D2R_WS_CHILD : 0,
                     0, 0, 100, 100, parent, 0, 0, 0};
    return adapt(c, "CreateWindowExA", a);
}
static void entry(d2r_cpu *c) {
    uint32_t a[7] = {0x100};
    assert(adapt(c, "RegisterClassA", a));
    unsigned requested = stopping;
    stopping = action == 6 ? requested : 0;
    window = create(c, 0);
    if (d2r_guest_stopped(c)) return;
    assert(window);
    if (action == 1 || action == 2 || action == 3) {
        child = create(c, window); sibling = create(c, window);
        assert(child && sibling);
        assert(d2r_SetTimer(child, 1, 10, 0x2000));
    }
    if (action == 10) {
        child = create(c, window);
        d2r_SetFocus(window);
    }
    if (action == 4) d2r_ShowWindow(window, D2R_SW_SHOW);
    calls = sizes = activate = size_msgs = destroy_msgs = nc_msgs = setfocus_msgs = 0;
    stopping = requested;
    stop_hwnd = action == 2 ? child : 0;
    a[0] = window; a[1] = D2R_SW_SHOW;
    if (action == 0) adapt(c, "ShowWindow", a);
    else if (action <= 3) adapt(c, "DestroyWindow", a);
    else if (action == 4) {
        uint32_t rect[] = {window, 0, 1, 2, 200, 200, 0};
        adapt(c, "SetWindowPos", rect);
    } else if (action == 5) {
        uint32_t send[] = {window, D2R_WM_ACTIVATE, 0, 0};
        adapt(c, "SendMessageA", send);
    } else if (action == 7 || action == 8) {
        d2r_store32(c->mem, 0x400, window, 0);
        d2r_store32(c->mem, 0x404, action == 7 ? D2R_WM_TIMER : D2R_WM_ACTIVATE, 0);
        d2r_store32(c->mem, 0x40c, action == 7 ? 0x2000 : 0, 0);
        a[0] = 0x400;
        adapt(c, "DispatchMessageA", a);
    } else if (action == 10) {
        a[0] = child;
        adapt(c, "SetFocus", a);
    } else if (action == 9) {
        uint32_t proc[] = {0x2000, window, D2R_WM_ACTIVATE, 0, 0};
        adapt(c, "CallWindowProcA", proc);
    }
    if (d2r_guest_stopped(c)) {
        unsigned before = calls, backend = sizes;
        d2r_user32_adapter_stats stats = d2r_user32_adapter_get_stats();
        /* Exercise already-stopped admission while current CPU is still bound. */
        d2r_call_guest_wndproc(0x2000, window, 0, 0, 0);
        d2r_ShowWindow(window, D2R_SW_HIDE);
        d2r_DestroyWindow(window);
        d2r_MoveWindow(window, 1, 1, 300, 300, 0);
        a[0] = window; a[1] = D2R_SW_HIDE;
        adapt(c, "ShowWindow", a);
        assert(calls == before && sizes == backend);
        assert(d2r_user32_adapter_get_stats().callbacks == stats.callbacks);
        assert(d2r_user32_adapter_get_stats().refused == stats.refused + 1);
        return;
    }
    ret(c, 0, 42);
}
static void *probe_lock(void *unused) {
    (void)unused;
    (void)d2r_IsWindow(window); /* must acquire lock on a DIFFERENT thread */
    return NULL;
}
static const d2r_target targets[] = {{0x1000, entry}, {0x2000, wndproc}, {0x3000, callee}};
static void run(d2r_memory *mem, unsigned op, unsigned stop, unsigned nest, unsigned bound) {
    d2r_user32_reset();
    d2r_user32_adapter_reset_stats();
    d2r_user32_backend backend = {0}; backend.set_window_size = set_size;
    d2r_user32_set_backend(&backend);
    action = op; stopping = stop; nested = nest; child = sibling = 0;
    calls = sizes = activate = size_msgs = destroy_msgs = nc_msgs = forbidden = 0;
    stop_hwnd = 0;
    stop_msg = op == 1 || op == 2 ? D2R_WM_DESTROY : op == 3 ? D2R_WM_NCDESTROY :
               op == 4 ? D2R_WM_WINDOWPOSCHANGED : op == 6 ? D2R_WM_CREATE :
               op == 7 ? D2R_WM_TIMER : op == 10 ? D2R_WM_KILLFOCUS : D2R_WM_ACTIVATE;
    d2r_cpu cpu; d2r_cpu_init(&cpu, mem);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, 0xf000);
    d2r_guest_certificate certs[] = {{entry, 1}, {wndproc, 1}, {callee, 1}};
    const d2r_guest_certificate *ptrs[] = {&certs[0], &certs[1], &certs[2]};
    d2r_guest_session *session = bound ? d2r_guest_session_create(ptrs, 3) : NULL;
    assert(!bound || session);
    d2r_cpu_bind_session(&cpu, session);
    uint32_t eax = 0x12345678;
    d2r_guest_outcome outcome = d2r_call_guest_ex(&cpu, 0x1000, NULL, 0, &eax);
    assert(outcome == (stop ? D2R_GUEST_STOPPED : D2R_GUEST_RETURNED));
    assert(eax == (stop ? 0x12345678u : 42));
    assert(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == 0xf000);
    assert(d2r_current_cpu() == NULL && !forbidden);
    assert(d2r_user32_adapter_get_stats().max_depth == (nest ? 2u : 1u));
    if (stop) {
        uint32_t code; assert(d2r_guest_exit_code(session, &code) && code == 73);
        if (op == 0) assert(activate == 1 && size_msgs == 0 && sizes == 0);
        if (op == 1) assert(destroy_msgs == 1 && nc_msgs == 0);
        if (op == 2) assert(destroy_msgs == 2 && nc_msgs == 0);
        if (op == 4) assert(size_msgs == 0);
        if (op == 10) assert(setfocus_msgs == 0 && d2r_GetFocus() == window);
        if (op >= 1 && op <= 3) {
            assert(!d2r_IsWindow(window) && !d2r_IsWindow(child) && !d2r_IsWindow(sibling));
            assert(!d2r_KillTimer(child, 1));
            assert(!d2r_DestroyWindow(window));
        }
    } else {
        if (op == 0) assert(activate == 1 && size_msgs == 1 && sizes == 1);
        if (op >= 1 && op <= 3) assert(destroy_msgs == 3 && nc_msgs == 3);
        if (op == 4) assert(size_msgs == 1);
        if (op == 10) assert(setfocus_msgs == 1 && d2r_GetFocus() == child);
    }
    pthread_t thread; assert(!pthread_create(&thread, NULL, probe_lock, NULL));
    assert(!pthread_join(thread, NULL));
    d2r_cpu_bind_session(&cpu, NULL);
    d2r_guest_session_destroy(session);
}
int main(void) {
    alarm(20); /* leaked recursive lock must fail, never hang indefinitely */
    d2r_memory *mem = d2r_mem_reserve(); assert(mem);
    assert(!d2r_mem_map(mem, 0, 0x20000, D2R_PROT_READ | D2R_PROT_WRITE));
    d2r_store32(mem, 0x104, 0x2000, 0);
    d2r_store32(mem, 0x124, 0x10200, 0);
    d2r_store8(mem, 0x10200, 'W', 0);
    d2r_dispatch_init(mem, targets, 3);
    for (unsigned op = 0; op < 11; op++) {
        run(mem, op, 0, 0, 1);
        run(mem, op, 1, 0, 1);
        run(mem, op, 0, 0, 0); /* fresh callback also proves depth recovery */
    }
    run(mem, 0, 1, 1, 1);
    run(mem, 1, 1, 1, 1);
    run(mem, 0, 0, 0, 1);
    d2r_user32_reset(); d2r_dispatch_shutdown();
    d2r_mem_destroy(mem);
    puts("PASS: 11 normal + 11 stopped + 11 legacy cases; nested ShowWindow/DestroyWindow; lock/depth recovery");
    return 0;
}
