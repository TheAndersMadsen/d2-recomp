/* Reuse the authored PE and real-registrar fixture without copying its suite.
 * Only pthread_join failure is injected here; group results are always real.
 * Link with the same --wrap set as game_runtime_prepare_test.c. */
#define main d2r_w37_fixture_main
#define __wrap_pthread_join d2r_w37_counted_join
#include "../astra_wave33/game_runtime_prepare_test.c"
#undef __wrap_pthread_join
#undef main

static unsigned failed_joins;
static int reject_join;
int __wrap_pthread_join(pthread_t thread, void **value) {
    if (reject_join) {
        ++failed_joins;
        return EINVAL; /* Do not consume the native join on injected failure. */
    }
    return d2r_w37_counted_join(thread, value);
}

int main(void) {
    alarm(20);
    make_image();
    setup();
    static const d2r_target child_targets[] = {{0x401000, authored_child}};
    spec.targets = child_targets;
    d2r_game_runtime *runtime = NULL;
    assert(d2r_game_runtime_prepare(&runtime, mem, img, &spec,
                                    error, sizeof error));
    assert(pthread_key_create(&tail_key, child_tail) == 0);
    uint32_t handle = d2r_CreateThread(mem, 0, 0x10000, 0x401000, 0, 0, 0);
    assert(handle);
    assert(pthread_mutex_lock(&gate) == 0);
    wait_flag(&entered);
    assert(pthread_mutex_unlock(&gate) == 0);
    assert(d2r_CloseHandle(handle));
    /* Preserve allocation authority at real child completion so failed joins
     * can be checked for premature cleanup as well as dispatcher reset. */
    atomic_store(&fail_child_unmap, 1);
    unsigned unmaps = arena_unmaps;
    assert(pthread_mutex_lock(&gate) == 0);
    released = 1;
    assert(pthread_cond_broadcast(&changed) == 0);
    wait_flag(&finished);
    assert(pthread_mutex_unlock(&gate) == 0);
    atomic_store(&fail_child_unmap, 0);
    reject_join = 1;
    for (unsigned i = 1; i <= 2; ++i) {
        assert(!d2r_game_runtime_retire(runtime, error, sizeof error));
        retained(runtime, D2R_THREAD_GROUP_INCOMPLETE, unmaps);
        assert(failed_joins == i && native_joins == 0);
    }
    reject_join = 0;
    assert(d2r_game_runtime_retire(runtime, error, sizeof error));
    assert(native_joins == 1 && failed_joins == 2);
    assert(d2r_mem_is_free(mem, child_teb, 0x1000));
    assert(d2r_mem_is_free(mem, child_stack, 0x10000));
    assert_clean(runtime);
    assert(native_joins == 1 && group_ends == 1);
    release(&runtime);
    assert(pthread_key_delete(tail_key) == 0);
    puts("PASS two native join failures retain group, allocations, config and token;");
    puts("     retry performs one real join, cleanup and group end; retire is idempotent");
    return 0;
}
