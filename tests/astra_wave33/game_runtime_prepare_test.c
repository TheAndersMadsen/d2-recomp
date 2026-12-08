/* Authored PE + real production runtime. GNU ld --wrap injects failures at
 * actual mutation boundaries; no replacement implementation of the runtime. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "game_runtime.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/teb.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>

static unsigned group_begins, group_ends, native_joins;
static uint64_t last_group;
static int fail_join;
static unsigned media_closes;
static atomic_int fail_child_unmap;
static unsigned arena_unmaps;
int __real_d2r_thread_group_begin(d2r_memory *, uint64_t *);
int __wrap_d2r_thread_group_begin(d2r_memory *m, uint64_t *token) {
    int rc = __real_d2r_thread_group_begin(m, token);
    if (rc == D2R_THREAD_GROUP_COMPLETE) {
        ++group_begins;
        last_group = *token;
    }
    return rc;
}
int __real_d2r_thread_group_end(uint64_t);
int __wrap_d2r_thread_group_end(uint64_t token) {
    int rc = __real_d2r_thread_group_end(token);
    if (rc == D2R_THREAD_GROUP_COMPLETE) ++group_ends;
    return rc;
}
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t t, void **value) {
    ++native_joins;
    if (fail_join) { fail_join = 0; return EINVAL; }
    return __real_pthread_join(t, value);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t addr, uint32_t size) {
    if (atomic_load(&fail_child_unmap)) return -1;
    return __real_d2r_mem_unmap(m, addr, size);
}
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_key_t tail_key;
static int entered, released, finished;
static uint32_t child_teb, child_stack;
static void wait_flag(const int *flag) {
    struct timespec due;
    assert(clock_gettime(CLOCK_REALTIME, &due) == 0);
    due.tv_sec += 5;
    while (!*flag) assert(pthread_cond_timedwait(&changed, &gate, &due) == 0);
}
static void child_tail(void *unused) {
    (void)unused;
    assert(pthread_mutex_lock(&gate) == 0);
    finished = 1;
    assert(pthread_cond_broadcast(&changed) == 0);
    assert(pthread_mutex_unlock(&gate) == 0);
}
static void authored_child(d2r_cpu *cpu) {
    assert(d2r_current_cpu() == cpu);
    assert(pthread_setspecific(tail_key, (void *)1) == 0);
    assert(pthread_mutex_lock(&gate) == 0);
    child_teb = d2r_teb_current()->self;
    child_stack = d2r_teb_current()->stack_limit;
    entered = 1;
    assert(pthread_cond_broadcast(&changed) == 0);
    wait_flag(&released);
    assert(pthread_mutex_unlock(&gate) == 0);
    uint32_t esp = (uint32_t)d2r_reg_get(cpu, D2R_REG_ESP, 4);
    d2r_reg_put(cpu, D2R_REG_EIP, 4, d2r_load32(cpu->mem, esp, 0));
    d2r_reg_put(cpu, D2R_REG_ESP, 4, esp + 8);
    d2r_reg_put(cpu, D2R_REG_EAX, 4, 73);
}

static int fail_image, fail_registry, fail_unmap, fail_cwd;
static int fail_lane = -1, current_lane = -1, calls, injected, next_lane;
static unsigned registrations;
#define WRAP_LANE(name, index) \
    int __real_d2r_register_##name(void); \
    int __wrap_d2r_register_##name(void) { \
        assert(next_lane++ == index); current_lane = index; calls = 0; \
        int rc = __real_d2r_register_##name(); current_lane = -1; return rc; \
    }
WRAP_LANE(kernel32_memory, D2R_GAME_LANE_MEMORY)
WRAP_LANE(kernel32_process, D2R_GAME_LANE_PROCESS)
WRAP_LANE(kernel32_files, D2R_GAME_LANE_FILES)
WRAP_LANE(kernel32_sync, D2R_GAME_LANE_SYNC)
WRAP_LANE(kernel32_text, D2R_GAME_LANE_TEXT)
WRAP_LANE(advapi, D2R_GAME_LANE_ADVAPI)
WRAP_LANE(user32, D2R_GAME_LANE_USER32)
WRAP_LANE(gdi32, D2R_GAME_LANE_GDI32)
WRAP_LANE(misc, D2R_GAME_LANE_MISC)
WRAP_LANE(audio_stubs, D2R_GAME_LANE_AUDIO_STUB)
WRAP_LANE(import_gap, D2R_GAME_LANE_IMPORT_GAP)
WRAP_LANE(kernel32_boot, D2R_GAME_LANE_BOOT)
WRAP_LANE(socket_stubs, D2R_GAME_LANE_SOCKET_STUB)
WRAP_LANE(winsock, D2R_GAME_LANE_WINSOCK)

static int registration_failure(void) {
    ++registrations;
    if (current_lane >= 0 && ++calls == 2 && current_lane == fail_lane) {
        ++injected;
        return 1;
    }
    return 0;
}
int __real_d2r_register_shim(const char *, const char *, d2r_shim_fn,
                             uint32_t, d2r_conv);
int __wrap_d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                             uint32_t n, d2r_conv conv) {
    if (registration_failure()) return -1;
    return __real_d2r_register_shim(dll, name, fn, n, conv);
}
int __real_d2r_register_shim_ordinal(const char *, uint32_t, d2r_shim_fn,
                                     uint32_t, d2r_conv);
int __wrap_d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
                                     d2r_shim_fn fn, uint32_t n, d2r_conv conv) {
    if (registration_failure()) return -1;
    return __real_d2r_register_shim_ordinal(dll, ordinal, fn, n, conv);
}
int __real_d2r_register_shim_ex(const char *, const char *, d2r_shim_fn,
                                uint32_t, d2r_conv, const char *, const char *,
                                d2r_shim_level);
int __wrap_d2r_register_shim_ex(const char *dll, const char *name, d2r_shim_fn fn,
                                uint32_t n, d2r_conv conv, const char *lane,
                                const char *reason, d2r_shim_level level) {
    if (registration_failure()) return -1;
    return __real_d2r_register_shim_ex(dll, name, fn, n, conv, lane, reason, level);
}
int __real_d2r_register_shim_ordinal_ex(const char *, uint32_t, d2r_shim_fn,
                                        uint32_t, d2r_conv, const char *,
                                        const char *, d2r_shim_level);
int __wrap_d2r_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
                                        d2r_shim_fn fn, uint32_t n, d2r_conv conv,
                                        const char *lane, const char *reason,
                                        d2r_shim_level level) {
    if (registration_failure()) return -1;
    return __real_d2r_register_shim_ordinal_ex(dll, ordinal, fn, n, conv, lane, reason, level);
}
int __real_d2r_dispatch_add_image(const d2r_pe_image *);
int __wrap_d2r_dispatch_add_image(const d2r_pe_image *image) {
    int rc = __real_d2r_dispatch_add_image(image);
    return fail_image ? -1 : rc; /* deliberately fail AFTER the real mutation */
}
int __real_d2r_registry_import(const char *, uint32_t, const uint8_t *, uint32_t);
int __wrap_d2r_registry_import(const char *p, uint32_t t, const uint8_t *d,
                              uint32_t n) {
    int rc = __real_d2r_registry_import(p, t, d, n);
    return fail_registry && --fail_registry == 0 ? 0 : rc;
}
int __real_d2r_kernel32_files_set_current_directory(const char *);
int __wrap_d2r_kernel32_files_set_current_directory(const char *p) {
    int rc = __real_d2r_kernel32_files_set_current_directory(p);
    return fail_cwd ? -1 : rc;
}
int __real_munmap(void *, size_t);
int __wrap_munmap(void *p, size_t n) {
    ++arena_unmaps;
    if (fail_unmap) { fail_unmap = 0; errno = EBUSY; return -1; }
    return __real_munmap(p, n);
}

static unsigned char pe[0x600];
static void put16(unsigned off, unsigned v) {
    pe[off] = (unsigned char)v; pe[off+1] = (unsigned char)(v >> 8);
}
static void put32(unsigned off, unsigned v) {
    put16(off, v); put16(off+2, v >> 16);
}
static void make_image(void) {
    memcpy(pe, "MZ", 2); put32(0x3c, 0x80); memcpy(pe+0x80, "PE\0\0", 4);
    put16(0x84, 0x14c); put16(0x86, 1); put16(0x94, 224); put16(0x96, 0x102);
    put16(0x98, 0x10b); put32(0xa8, 0x1000); put32(0xb4, 0x400000);
    put32(0xb8, 0x1000); put32(0xbc, 0x200); put16(0xc0, 4); put16(0xc8, 4);
    put32(0xd0, 0x2000); put32(0xd4, 0x400); put16(0xdc, 3); put32(0xf4, 16);
    memcpy(pe+0x178, ".text", 5); put32(0x180, 0x1000); put32(0x184, 0x1000);
    put32(0x188, 0x200); put32(0x18c, 0x400); put32(0x19c, 0x60000020);
    pe[0x400] = 0xc3; /* authored RET byte; never executed */
}
static void never_enter(d2r_cpu *cpu) { (void)cpu; assert(!"guest entry forbidden"); }
static const d2r_target targets[] = {{0x401000, never_enter}};
static const d2r_import_contract contracts[] = {
    {"kernel32.dll", "GetCurrentProcessId", 0, D2R_CONTRACT_STDCALL, 0}
};
static const char digest[] =
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
static uint8_t value[] = {0x78, 0x56, 0x34, 0x12};
static d2r_game_registry_seed seeds[] = {
    {"HKCU\\Software\\D2RPrepareTest\\Value", 4, value, 4},
    {"HKCU\\Software\\D2RPrepareTest\\Second", 4, value, 4}
};
static d2r_teb *host_teb;
static d2r_memory *mem;
static d2r_pe_image *img;
static d2r_game_launch_spec spec;
static char error[160];
static unsigned persisted;
static void save(const char *p, uint32_t t, const uint8_t *d, uint32_t n, void *u) {
    (void)p; (void)t; (void)d; (void)n; assert(u == &persisted); ++persisted;
}
static void setup(void) {
    group_begins = group_ends = native_joins = 0;
    host_teb = d2r_teb_current();
    mem = d2r_mem_reserve(); assert(mem);
    assert(d2r_pe_load(mem, pe, sizeof pe, 0, &img) == 0);
    spec = (d2r_game_launch_spec){
        .targets = targets, .target_count = 1, .contracts = contracts,
        .contract_count = 1, .identity = {digest, digest, 0x400000, 0x2000},
        .entry = 0x401000, .command_line = "Game.exe -w -ns",
        .module_path = "C:\\Diablo II\\Game.exe",
        .current_directory = "C:\\Diablo II", .sandbox_root = "/tmp",
        .registry = seeds, .registry_count = 2,
        .registry_save = save, .registry_context = &persisted
    };
    next_lane = 0; registrations = 0; injected = 0;
}
static void assert_clean(d2r_game_runtime *r) {
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(r, &l));
    assert(l.phase == D2R_GAME_RUNTIME_RETIRED && l.tables_retired);
    assert(l.retired_lanes == l.attempted_lanes);
    assert(l.thread_group_started && l.thread_group_ended);
    assert(l.thread_group_result == D2R_THREAD_GROUP_COMPLETE);
    assert(group_begins == 1 && group_ends == 1);
    assert(d2r_thread_group_join_barrier(last_group) == D2R_THREAD_GROUP_INVALID);
    assert(!d2r_game_runtime_spec(r));
    assert(!d2r_dispatch_memory()); assert(!d2r_find_target(0x401000));
    assert(d2r_dispatch_remove_image(img) == -1);
    assert(!d2r_current_cpu()); assert(d2r_teb_current() == host_teb);
    assert(d2r_mem_host_ptr(mem, 0x401000, 1)); /* borrowed image still alive */
    uint32_t key;
    assert(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER, "Software\\D2RPrepareTest",
                            0, 0, &key) != D2R_ERROR_SUCCESS);
    char cwd[260]; d2r_kernel32_files_get_current_directory(cwd, sizeof cwd);
    assert(strcmp(cwd, "C:\\") == 0);
    assert(d2r_game_runtime_retire(r, error, sizeof error));
    d2r_game_runtime *other = NULL;
    assert(!d2r_game_runtime_prepare(&other, mem, img, &spec, error, sizeof error));
    assert(!other && strstr(error, "token busy"));
}
static void release(d2r_game_runtime **r) {
    assert(d2r_mem_destroy(mem) == 0); mem = NULL; img = NULL;
    assert(d2r_game_runtime_destroy(r) && !*r);
    assert(d2r_game_runtime_destroy(r));
}
static void *wrong_thread(void *p) {
    d2r_game_runtime *r = p;
    char e[80];
    assert(!d2r_game_runtime_quiesce(r, e, sizeof e));
    assert(!d2r_game_runtime_retire(r, e, sizeof e));
    assert(!d2r_game_runtime_destroy(&r));
    assert(!d2r_game_runtime_spec(r));
    d2r_game_runtime *other = NULL;
    assert(!d2r_game_runtime_prepare(&other, mem, img, &spec, e, sizeof e));
    assert(!other && strstr(e, "token busy"));
    return NULL;
}
static void retained(d2r_game_runtime *r, int result, unsigned unmaps) {
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(r, &l));
    assert(l.phase == D2R_GAME_RUNTIME_RETIRING ||
           l.phase == D2R_GAME_RUNTIME_QUIESCING);
    assert(l.thread_group_started && !l.thread_group_ended);
    assert(l.thread_group_result == result);
    assert(!l.retired_lanes && !l.tables_retired);
    assert(group_begins == 1 && group_ends == 0);
    assert(arena_unmaps == unmaps);
    assert(!media_closes);
    assert(d2r_dispatch_memory() == mem && d2r_find_target(0x401000));
    assert(d2r_mem_host_ptr(mem, 0x401000, 1));
    assert(d2r_mem_is_mapped(mem, child_teb, 0x1000));
    assert(d2r_mem_is_mapped(mem, child_stack, 0x10000));
    const d2r_game_launch_spec *owned = d2r_game_runtime_spec(r);
    assert(owned && owned->registry[0].data[0] == 0x78);
    uint32_t key;
    assert(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER, "Software\\D2RPrepareTest",
                            0, 0, &key) == D2R_ERROR_SUCCESS);
    assert(d2r_RegCloseKey(key) == D2R_ERROR_SUCCESS);
    char cwd[260]; d2r_kernel32_files_get_current_directory(cwd, sizeof cwd);
    assert(strcmp(cwd, spec.current_directory) == 0);
    assert(!d2r_game_runtime_destroy(&r));
    d2r_game_runtime *other = NULL;
    assert(!d2r_game_runtime_prepare(&other, mem, img, &spec, error, sizeof error));
    assert(!other && strstr(error, "token busy"));
    uint64_t token = 0;
    assert(d2r_thread_group_begin(mem, &token) == D2R_THREAD_GROUP_BUSY && !token);
    assert(!d2r_CreateThread(mem, 0, 0x10000, 0x401000, 0, 0, 0));
    assert(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
}
/* Authored host orchestration: no primary/non-group callbacks exist here.
 * Cleanup deliberately requires live runtime dependencies, as gfx uninstall
 * does. This is an ordering probe, not a real output/media integration test. */
static int quiesce_then_media(d2r_game_runtime *r) {
    if (!d2r_game_runtime_quiesce(r, error, sizeof error)) return 0;
    if (media_closes) return 1;
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(r, &l));
    assert(l.phase == D2R_GAME_RUNTIME_QUIESCED && l.thread_group_ended);
    assert(!l.retired_lanes && !l.tables_retired);
    assert(d2r_dispatch_memory() == mem && d2r_find_target(0x401000));
    assert(d2r_game_runtime_spec(r)->registry[0].data[0] == 0x78);
    assert(d2r_mem_is_free(mem, child_teb, 0x1000));
    assert(d2r_mem_is_free(mem, child_stack, 0x10000));
    ++media_closes;
    return 1;
}
static void membership(void) {
    setup();
    d2r_game_runtime *r = NULL;
    uint64_t external = 0;
    assert(d2r_thread_group_begin(mem, &external) == D2R_THREAD_GROUP_COMPLETE);
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(!r && !d2r_dispatch_memory() && strstr(error, "binding refused"));
    assert(d2r_thread_group_join_barrier(external) == D2R_THREAD_GROUP_BUSY);
    assert(d2r_thread_group_close_admission(external) == D2R_THREAD_GROUP_COMPLETE);
    assert(d2r_thread_group_join_barrier(external) == D2R_THREAD_GROUP_COMPLETE);
    assert(d2r_thread_group_end(external) == D2R_THREAD_GROUP_COMPLETE);
    group_begins = group_ends = 0;
    static const d2r_target child_targets[] = {{0x401000, authored_child}};
    spec.targets = child_targets;
    assert(d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(pthread_key_create(&tail_key, child_tail) == 0);
    uint32_t handle = d2r_CreateThread(mem, 0, 0x10000, 0x401000, 0, 0, 0);
    assert(handle);
    assert(pthread_mutex_lock(&gate) == 0);
    wait_flag(&entered);
    assert(pthread_mutex_unlock(&gate) == 0);
    assert(d2r_CloseHandle(handle)); /* real running close retains group member */
    unsigned unmaps = arena_unmaps;
    for (unsigned i = 0; i < 2; ++i) {
        assert(!(i ? d2r_game_runtime_retire(r, error, sizeof error) :
                     quiesce_then_media(r)));
        assert(strstr(error, "busy"));
        retained(r, D2R_THREAD_GROUP_BUSY, unmaps);
        assert(!native_joins);
    }
    atomic_store(&fail_child_unmap, 1);
    assert(pthread_mutex_lock(&gate) == 0);
    released = 1;
    assert(pthread_cond_broadcast(&changed) == 0);
    wait_flag(&finished); /* real trampoline cleanup precedes TLS destructor */
    assert(pthread_mutex_unlock(&gate) == 0);
    fail_join = 1;
    assert(!quiesce_then_media(r));
    retained(r, D2R_THREAD_GROUP_INCOMPLETE, unmaps);
    assert(native_joins == 1); /* failed native join retains joinability */
    for (unsigned i = 0; i < 2; ++i) {
        assert(!quiesce_then_media(r));
        retained(r, D2R_THREAD_GROUP_INCOMPLETE, unmaps);
        assert(native_joins == 2); /* cleanup retry never rejoins */
    }
    atomic_store(&fail_child_unmap, 0);
    assert(quiesce_then_media(r));
    assert(media_closes == 1);
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(r, &l));
    assert(l.phase == D2R_GAME_RUNTIME_QUIESCED);
    assert(l.child_admission_closed && l.children_joined && l.thread_group_ended);
    assert(!l.tables_retired && !l.retired_lanes);
    /* Authored external media cleanup interval: dependencies still callable.
     * This checks ordering, not actual output/cine/native callback fencing. */
    assert(d2r_dispatch_memory() == mem && d2r_find_target(0x401000));
    assert(d2r_game_runtime_spec(r)->registry[0].data[0] == 0x78);
    assert(!d2r_game_runtime_destroy(&r));
    d2r_game_runtime *other = NULL;
    assert(!d2r_game_runtime_prepare(&other, mem, img, &spec, error, sizeof error));
    assert(!other && strstr(error, "token busy"));
    uint32_t key;
    assert(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER, "Software\\D2RPrepareTest",
                            0, 0, &key) == D2R_ERROR_SUCCESS);
    assert(d2r_RegCloseKey(key) == D2R_ERROR_SUCCESS);
    pthread_t t;
    assert(pthread_create(&t, NULL, wrong_thread, r) == 0);
    assert(__real_pthread_join(t, NULL) == 0);
    assert(d2r_game_runtime_quiesce(r, error, sizeof error));
    assert(quiesce_then_media(r) && media_closes == 1);
    assert(group_ends == 1 && native_joins == 2);
    assert(d2r_game_runtime_retire(r, error, sizeof error));
    assert(d2r_game_runtime_quiesce(r, error, sizeof error));
    assert(native_joins == 2);
    assert(d2r_mem_is_free(mem, child_teb, 0x1000));
    assert(d2r_mem_is_free(mem, child_stack, 0x10000));
    assert_clean(r);
    assert(group_ends == 1 && native_joins == 2);
    release(&r);
    assert(pthread_key_delete(tail_key) == 0);
    puts("PASS actual group binding refusal, closed-handle child BUSY retention,");
    puts("     join-error + INCOMPLETE retry, quiesce/media/retire order, one successful join/end");
}
int main(void) {
    alarm(20);
    make_image();
    setup();
    d2r_game_runtime *r = NULL;
    spec.identity.image_size++;
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(!r && !d2r_dispatch_memory()); spec.identity.image_size--;
    spec.argument_count = D2R_SHIM_MAX_ARGS + 1;
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(!r); spec.argument_count = 0;
    const char *valid_path = seeds[0].path;
    seeds[0].path = "INVALID\\Value";
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(!r && !d2r_dispatch_memory()); seeds[0].path = valid_path;
    d2r_dispatch_init(mem, targets, 1);
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(!r && d2r_dispatch_memory() == mem && d2r_find_target(0x401000));
    d2r_dispatch_shutdown();
    fail_image = 1;
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(strstr(error, "add-image")); fail_image = 0;
    assert_clean(r); release(&r);
    puts("PASS validation, legacy exclusion, partially installed image rollback");

    setup(); fail_registry = 2;
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(strstr(error, "registry")); assert_clean(r); release(&r);
    puts("PASS second-seed failure removes imported registry and persistence");

    for (int i = 0; i < D2R_GAME_LANE_COUNT; ++i) {
        setup(); fail_lane = i;
        assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
        assert(injected == 1 && next_lane == i + 1 && registrations >= 2);
        d2r_game_runtime_ledger l; assert(d2r_game_runtime_inspect(r, &l));
        assert(l.attempted_lanes == (1u << (i+1)) - 1);
        assert(l.completed_lanes == (1u << i) - 1);
        assert_clean(r); release(&r);
    }
    fail_lane = -1;
    puts("PASS all 14 actual registrars fail after partial registration and retire");
    setup(); fail_cwd = 1;
    assert(!d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
    assert(strstr(error, "directory")); fail_cwd = 0;
    assert_clean(r); release(&r);
    puts("PASS post-registration cwd mutation rollback");

    for (unsigned round = 0; round < 3; ++round) {
        setup();
        uint32_t args[] = {0x12345678}; char command[] = "Game.exe -w -ns";
        d2r_user32_backend input = {0};
        spec.arguments = args; spec.argument_count = 1;
        spec.command_line = command; spec.input = &input;
        assert(d2r_game_runtime_prepare(&r, mem, img, &spec, error, sizeof error));
        assert(next_lane == D2R_GAME_LANE_COUNT && registrations > 100);
        assert(!d2r_game_runtime_destroy(&r));
        const d2r_game_launch_spec *owned = d2r_game_runtime_spec(r); assert(owned);
        args[0] = 0; command[0] = 'X'; value[0] = 0;
        assert(owned->arguments[0] == 0x12345678 && owned->command_line[0] == 'G');
        assert(owned->registry[0].data[0] == 0x78 && owned->input != &input);
        value[0] = 0x78;
        uint32_t key, type = 0, size = 4; uint8_t readback[4];
        assert(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER, "Software\\D2RPrepareTest",
                                0, 0, &key) == 0);
        assert(d2r_RegQueryValueExA(key, "Value", NULL, &type, readback, &size) == 0);
        assert(type == 4 && size == 4 && memcmp(readback, value, 4) == 0);
        assert(persisted == round); /* import must not notify persistence */
        assert(d2r_RegSetValueExA(key, "Value", 0, 4, value, 4) == 0);
        assert(persisted == round + 1);
        pthread_t t; assert(pthread_create(&t, NULL, wrong_thread, r) == 0);
        assert(pthread_join(t, NULL) == 0);
        d2r_game_runtime *other = NULL;
        assert(!d2r_game_runtime_prepare(&other, mem, img, &spec, error, sizeof error));
        assert(!other && d2r_dispatch_memory() == mem);
        assert(d2r_game_runtime_retire(r, error, sizeof error));
        assert_clean(r);
        fail_unmap = 1;
        assert(d2r_mem_destroy(mem) == -1);
        assert_clean(r); /* retained token even though adapters already retired */
        release(&r);
    }
    puts("PASS 3 sequential prepare/retire cycles, copied config, input, persistence,");
    puts("     owner-thread/token exclusion and retry after actual arena release failure");
    membership();
    return 0;
}
