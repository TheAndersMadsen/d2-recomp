/* Authored synthetic white-box schedules; compile this translation unit
 * instead of separately compiling kernel32_sync_adapters.c. The production
 * dispatcher/ABI path is covered by claude_wave4/kernel32_sync_test.c.
 * Including the implementation lets us stop precisely between a raw wait's
 * consumption and its bookkeeping, without production hooks or timing luck. */
#include "../../runtime/src/kernel32_sync_adapters.c"

#include <assert.h>

#define ROUNDS 1000u
static _Atomic unsigned phase;
static d2r_memory *arena;
static uint32_t auto_handle;
static void await_phase(unsigned n) {
    while (atomic_load_explicit(&phase, memory_order_acquire) < n) sched_yield();
}
static void *resignal(void *unused) {
    (void)unused;
    d2r_cpu c = {0};
    c.mem = arena;
    for (unsigned i = 0; i < ROUNDS; i++) {
        await_phase(2 * i + 1);
        assert(a_SetEvent(&c, &auto_handle) == 1);
        atomic_store_explicit(&phase, 2 * i + 2, memory_order_release);
    }
    return NULL;
}

static _Atomic unsigned epoch, done;
static uint32_t handles_addr;
static uint32_t outcomes[2];
static void *compete(void *arg) {
    unsigned id = (unsigned)(uintptr_t)arg;
    d2r_cpu c = {0};
    c.mem = arena;
    for (unsigned i = 1; i <= ROUNDS; i++) {
        while (atomic_load_explicit(&epoch, memory_order_acquire) < i) sched_yield();
        uint32_t a[] = {2, handles_addr, 1, 0};
        uint32_t single[] = {auto_handle, 0};
        outcomes[id] = id ? a_WaitForMultipleObjects(&c, a)
                          : a_WaitForSingleObject(&c, single);
        atomic_fetch_add_explicit(&done, 1, memory_order_release);
    }
    return NULL;
}

static void *locked_increment(void *arg) {
    d2r_cpu c = {0};
    c.mem = arena;
    uint32_t a[] = {0x500100u};
    for (unsigned i = 0; i < 20000; i++) {
        if (arg) d2r_k32sync_InterlockedIncrement(&c, a);
        else {
            /* Same bracket emitted for guest LOCK-prefixed operations. */
            d2r_lock_begin();
            uint32_t v = d2r_load32(arena, a[0], 0);
            d2r_store32(arena, a[0], v + 1, 0);
            d2r_lock_end();
        }
    }
    return NULL;
}

int main(void) {
    arena = d2r_mem_reserve();
    assert(arena);
    assert(d2r_mem_map(arena, 0x500000u, 0x1000u,
                       D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_cpu c = {0};
    c.mem = arena;
    uint32_t ac[] = {0, 0, 1, 0}, mc[] = {0, 1, 1, 0};
    auto_handle = a_CreateEventA(&c, ac);
    uint32_t manual = a_CreateEventA(&c, mc);
    assert(auto_handle && manual);
    ev_entry *ae = ev_ref(arena, auto_handle), *me = ev_ref(arena, manual);
    assert(ae && me);
    handles_addr = 0x500000u;
    d2r_store32(arena, handles_addr, auto_handle, 0);
    d2r_store32(arena, handles_addr + 4, manual, 0);
    uint32_t all[] = {2, handles_addr, 1, 0};
    wait_obj objs[] = {{auto_handle, ae}, {manual, me}};

    pthread_t producer;
    assert(pthread_create(&producer, NULL, resignal, NULL) == 0);
    for (unsigned i = 0; i < ROUNDS; i++) {
        assert(a_SetEvent(&c, &auto_handle) == 1);
        assert(d2r_WaitForSingleObject(ae->ev, 0) == D2R_WAIT_OBJECT_0);
        /* Exact F1 schedule: consume -> concurrent SetEvent -> note. */
        atomic_store_explicit(&phase, 2 * i + 1, memory_order_release);
        await_phase(2 * i + 2);
        ev_note_consumed(ae);
        pthread_mutex_lock(&g_mu);
        assert(ae->signaled == 1); /* do not mask stale mirror via refresh */
        pthread_mutex_unlock(&g_mu);
        assert(a_WaitForMultipleObjects(&c, all) == D2R_WAIT_OBJECT_0);
        assert(d2r_kernel32_sync_event_signaled(auto_handle) == 0);
    }
    assert(pthread_join(producer, NULL) == 0);
    puts("sync_adapter_test: 1000 deterministic consume/SetEvent/note schedules passed");

    assert(a_SetEvent(&c, &auto_handle) == 1);
    assert(scan_all_ready(arena, objs, 2) == 1);
    assert(a_ResetEvent(&c, &manual) == 1);
    assert(wait_all_acquire(objs, 2) == 0);
    assert(d2r_kernel32_sync_event_signaled(auto_handle) == 1);
    assert(d2r_kernel32_sync_event_signaled(manual) == 0);

    /* A later auto event stolen after scan must not consume an earlier
     * ready auto event, nor resurrect the stolen event via rollback. */
    uint32_t second = a_CreateEventA(&c, ac);
    ev_entry *se = ev_ref(arena, second);
    assert(se);
    wait_obj autos[] = {{auto_handle, ae}, {second, se}};
    assert(scan_all_ready(arena, autos, 2) == 1);
    assert(d2r_WaitForSingleObject(se->ev, 0) == D2R_WAIT_OBJECT_0);
    assert(wait_all_acquire(autos, 2) == 0);
    assert(d2r_kernel32_sync_event_signaled(auto_handle) == 1);
    assert(d2r_kernel32_sync_event_signaled(second) == 0);
    assert(a_SetEvent(&c, &second) == 1);
    wait_obj reversed[] = {{second, se}, {auto_handle, ae}};
    assert(wait_all_acquire(reversed, 2) == 1);
    assert(d2r_kernel32_sync_event_signaled(auto_handle) == 0);
    assert(d2r_kernel32_sync_event_signaled(second) == 0);
    puts("sync_adapter_test: manual reset recheck, failed acquisition preservation, reversed handles passed");

    d2r_store32(arena, handles_addr + 4, second, 0);
    pthread_t contenders[2];
    for (unsigned i = 0; i < 2; i++)
        assert(pthread_create(&contenders[i], NULL, compete, (void *)(uintptr_t)i) == 0);
    unsigned single_wins = 0, all_wins = 0;
    for (unsigned i = 1; i <= ROUNDS; i++) {
        assert(a_ResetEvent(&c, &second) == 1);
        assert(a_SetEvent(&c, &auto_handle) == 1);
        assert(a_SetEvent(&c, &second) == 1);
        atomic_store_explicit(&epoch, i, memory_order_release);
        while (atomic_load_explicit(&done, memory_order_acquire) < 2 * i) sched_yield();
        assert((outcomes[0] == D2R_WAIT_OBJECT_0 && outcomes[1] == D2R_WAIT_TIMEOUT) ||
               (outcomes[1] == D2R_WAIT_OBJECT_0 && outcomes[0] == D2R_WAIT_TIMEOUT));
        single_wins += outcomes[0] == D2R_WAIT_OBJECT_0;
        all_wins += outcomes[1] == D2R_WAIT_OBJECT_0;
        assert(d2r_kernel32_sync_event_signaled(auto_handle) == 0);
        assert(d2r_kernel32_sync_event_signaled(second) ==
               (outcomes[0] == D2R_WAIT_OBJECT_0));
    }
    for (unsigned i = 0; i < 2; i++) assert(pthread_join(contenders[i], NULL) == 0);
    printf("sync_adapter_test: 1000 competing waits passed (single=%u all=%u)\n", single_wins, all_wins);

    pthread_t il[2];
    for (unsigned i = 0; i < 2; i++)
        assert(pthread_create(&il[i], NULL, locked_increment, (void *)(uintptr_t)i) == 0);
    for (unsigned i = 0; i < 2; i++) assert(pthread_join(il[i], NULL) == 0);
    assert(d2r_load32(arena, 0x500100u, 0) == 40000);
    puts("sync_adapter_test: Interlocked/shared LOCK bracket 40000 increments passed");
    ev_unref(ae); ev_unref(me); ev_unref(se);
    assert(d2r_kernel32_sync_close_handle(auto_handle) == 1);
    assert(d2r_kernel32_sync_close_handle(manual) == 1);
    assert(d2r_kernel32_sync_close_handle(second) == 1);
    assert(d2r_kernel32_sync_get_stats().events_live == 0);
    d2r_kernel32_sync_reset();
    d2r_shim_reset();
    d2r_mem_destroy(arena);
    puts("sync_adapter_test: PASS");
    return 0;
}
