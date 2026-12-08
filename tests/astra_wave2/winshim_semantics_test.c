/* Authored fixtures only. Run with an existing PRIVATE output directory.
 * Link winshim, address_space, dispatch, cpu, pe_image; -pthread -lm. */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#define D2R_NO_WIN32_ALIASES 1
#include "d2r/winshim.h"
#include "d2r/dispatch.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "fixture failed: %s\n", #x); exit(2); } } while (0)
static const uint32_t rw = D2R_PAGE_READWRITE;
static const uint32_t both = D2R_MEM_RESERVE | D2R_MEM_COMMIT;

static void memory_cases(void) {
    d2r_memory *m = d2r_mem_reserve(); REQUIRE(m);
    d2r_SetLastError(0x1234);
    uint32_t p = d2r_VirtualAlloc(m, 0x30000000, 1, D2R_MEM_COMMIT, rw);
    CHECK(p == 0); CHECK(d2r_GetLastError() == 487);
    if (p) REQUIRE(d2r_VirtualFree(m, p, 0, D2R_MEM_RELEASE));
    p = d2r_VirtualAlloc(m, 0, 1, both, rw); REQUIRE(p);
    CHECK((p & 0xffff) == 0);
    CHECK(d2r_mem_is_mapped(m, p, 0x1000));
    CHECK(d2r_mem_is_free(m, p + 0x1000, 0x1000));
    d2r_store32(m, p, 0xabcdef01, 0);
    CHECK(d2r_VirtualAlloc(m, p, 1, D2R_MEM_COMMIT, rw) == p);
    CHECK(d2r_load32(m, p, 0) == 0xabcdef01);
    d2r_SetLastError(0x1234);
    CHECK(d2r_VirtualAlloc(m, p + 0x1000, 1, D2R_MEM_COMMIT, rw) == 0);
    CHECK(d2r_GetLastError() == 487);
    REQUIRE(d2r_VirtualFree(m, p, 0, D2R_MEM_RELEASE));
    p = d2r_VirtualAlloc(m, 0x3100ffff, 2, both, rw); REQUIRE(p);
    CHECK(p == 0x31000000);
    CHECK(d2r_mem_is_mapped(m, p, 0x11000));
    CHECK(d2r_mem_is_free(m, p + 0x11000, 0x1000));
    REQUIRE(d2r_VirtualFree(m, p, 0, D2R_MEM_RELEASE));
    const uint32_t invalid_types[] = {both | 0x80000, both | 0x200000, 0};
    for (unsigned i = 0; i < sizeof invalid_types / sizeof *invalid_types; i++) {
        p = d2r_VirtualAlloc(m, 0x32000000, 1, invalid_types[i], rw);
        CHECK(p == 0);
        if (p) REQUIRE(d2r_VirtualFree(m, p, 0, D2R_MEM_RELEASE));
        CHECK(d2r_mem_is_free(m, 0x32000000, 0x10000));
    }
    const uint32_t invalid_prot[] = {D2R_PAGE_WRITECOPY, D2R_PAGE_EXECUTE_WRITECOPY};
    for (unsigned i = 0; i < sizeof invalid_prot / sizeof *invalid_prot; i++) {
        p = d2r_VirtualAlloc(m, 0, 1, both, invalid_prot[i]);
        CHECK(p == 0);
        if (p) REQUIRE(d2r_VirtualFree(m, p, 0, D2R_MEM_RELEASE));
    }
    CHECK(d2r_VirtualAlloc(m, 0, UINT32_MAX, both, rw) == 0);
    d2r_registry_reset(); d2r_mem_destroy(m);
}

static int saves;
static void saved(const char *p, uint32_t t, const uint8_t *v, uint32_t n, void *u) {
    (void)p; (void)t; (void)v; (void)n; (void)u; ++saves;
}
static void registry_cases(void) {
    d2r_registry_reset(); d2r_registry_set_persist(saved, NULL, NULL);
    uint32_t key = 0, disp = 0, root = D2R_HKEY_CURRENT_USER;
    REQUIRE(d2r_RegCreateKeyExA(root, "Fixture", 0, NULL, 0, 0, NULL, &key, &disp) == 0);
    CHECK(disp == 1);
    REQUIRE(d2r_RegCreateKeyExA(root, "Fixture", 0, NULL, 0, 0, NULL, &key, &disp) == 0);
    CHECK(disp == 2);
    char name[129], prefix[128], path[160];
    memset(name, 'x', 128); name[128] = 0;
    memcpy(prefix, name, 127); prefix[127] = 0;
    uint8_t old = 7, fresh = 9, got = 0; uint32_t n = 1;
    REQUIRE(d2r_RegSetValueExA(key, prefix, 0, D2R_REG_BINARY, &old, 1) == 0);
    int before = saves;
    CHECK(d2r_RegSetValueExA(key, name, 0, D2R_REG_BINARY, &fresh, 1) != 0);
    CHECK(saves == before);
    REQUIRE(d2r_RegQueryValueExA(key, prefix, NULL, NULL, &got, &n) == 0);
    CHECK(got == old);
    uint32_t result = 0xfeed, outdisp = 0xface;
    snprintf(path, sizeof path, "Untouched\\%s", name);
    CHECK(d2r_RegCreateKeyExA(root, path, 0, NULL, 0, 0, NULL, &result, &outdisp) != 0);
    CHECK(result == 0xfeed && outdisp == 0xface);
    CHECK(d2r_RegOpenKeyExA(root, "Untouched", 0, 0, &result) != 0);
    CHECK(!d2r_registry_import("HKCUgarbage\\Bad\\v", D2R_REG_BINARY, &old, 1));
    CHECK(d2r_RegOpenKeyExA(root, "Bad", 0, 0, &result) != 0);
    snprintf(path, sizeof path, "HKCU\\ImportNew\\%s", name);
    CHECK(!d2r_registry_import(path, D2R_REG_BINARY, &old, 1));
    CHECK(d2r_RegOpenKeyExA(root, "ImportNew", 0, 0, &result) != 0);
    char huge[600]; memset(huge, 'z', sizeof huge); huge[599] = 0;
    CHECK(!d2r_registry_import(huge, D2R_REG_BINARY, &old, 1));
    CHECK(d2r_RegCreateKeyExA(root, huge, 0, NULL, 0, 0, NULL, &result, NULL) != 0);
    REQUIRE(d2r_registry_import("HKCU\\Valid\\v", D2R_REG_BINARY, &old, 1));
    REQUIRE(d2r_RegOpenKeyExA(root, "Valid", 0, 0, &result) == 0);
    n = 1; REQUIRE(d2r_RegQueryValueExA(result, "v", NULL, NULL, &got, &n) == 0);
    CHECK(got == old);
    d2r_registry_reset();
}

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static unsigned phase;
static uint32_t slot, observed, direct, worker_teb;
static void guest_worker(d2r_cpu *c) {
    worker_teb = d2r_teb_current()->self;
    REQUIRE(d2r_TlsSetValue(slot, (void *)(uintptr_t)0xaabbccdd));
    pthread_mutex_lock(&mu); phase = 1; pthread_cond_broadcast(&cv);
    while (phase != 2) pthread_cond_wait(&cv, &mu);
    pthread_mutex_unlock(&mu);
    observed = (uint32_t)(uintptr_t)d2r_TlsGetValue(slot);
    direct = d2r_load32(c->mem, worker_teb + D2R_TEB_OFF_TLS_SLOTS + slot * 4, 0);
    uint32_t sp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EAX, 4, 7);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, sp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, sp + 8);
}
static void *native_teb(void *arg) {
    (void)arg; d2r_TlsSetValue(slot, (void *)(uintptr_t)77); return NULL;
}
#define FILTER_THREADS 4
#define FILTER_N 100
static uint32_t previous[FILTER_THREADS * FILTER_N];
static void *filter_exchange(void *arg) {
    unsigned start = (unsigned)(uintptr_t)arg * FILTER_N;
    for (unsigned i = start; i < start + FILTER_N; i++)
        previous[i] = d2r_SetUnhandledExceptionFilter(i + 1);
    return NULL;
}
static void tls_cases(void) {
    d2r_memory *m = d2r_mem_reserve(); REQUIRE(m);
    d2r_cpu c;
    const d2r_target targets[] = {{0x401000, guest_worker}};
    d2r_dispatch_init(m, targets, 1); REQUIRE(d2r_thread_setup_main(&c, m) == 0);
    slot = d2r_TlsAlloc(); REQUIRE(slot < 64);
    uint32_t h = d2r_CreateThread(m, 0, 0, 0x401000, 0, 0, 0); REQUIRE(h);
    pthread_mutex_lock(&mu); while (phase != 1) pthread_cond_wait(&cv, &mu);
    REQUIRE(d2r_TlsFree(slot)); REQUIRE(d2r_TlsAlloc() == slot);
    CHECK(d2r_TlsGetValue(slot) == NULL);
    phase = 2; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu);
    REQUIRE(d2r_WaitForObject(m, h, 5000) == 0); REQUIRE(d2r_CloseHandle(h));
    CHECK(observed == 0); CHECK(direct == 0);
    CHECK(d2r_mem_is_free(m, worker_teb, 0x1000));
    /* Exited native defaults must not remain in the live list. */
    for (unsigned i = 0; i < 8; i++) {
        pthread_t t; REQUIRE(pthread_create(&t, NULL, native_teb, NULL) == 0);
        REQUIRE(pthread_join(t, NULL) == 0);
        REQUIRE(d2r_TlsFree(slot)); CHECK(d2r_TlsAlloc() == slot);
    }
    d2r_teb external = {0}; d2r_teb *prev = d2r_teb_install(&external);
    REQUIRE(d2r_TlsSetValue(slot, (void *)(uintptr_t)44));
    REQUIRE(d2r_TlsFree(slot)); CHECK(d2r_TlsAlloc() == slot);
    CHECK(external.tls_slots[slot] == 0); d2r_teb_install(prev);
    d2r_SetUnhandledExceptionFilter(0);
    pthread_t threads[FILTER_THREADS];
    for (unsigned i = 0; i < FILTER_THREADS; i++)
        REQUIRE(pthread_create(&threads[i], NULL, filter_exchange, (void *)(uintptr_t)i) == 0);
    for (unsigned i = 0; i < FILTER_THREADS; i++) REQUIRE(pthread_join(threads[i], NULL) == 0);
    unsigned seen[FILTER_THREADS * FILTER_N + 1] = {0};
    uint32_t final = d2r_SetUnhandledExceptionFilter(0);
    REQUIRE(final <= FILTER_THREADS * FILTER_N); ++seen[final];
    for (unsigned i = 0; i < FILTER_THREADS * FILTER_N; i++) {
        REQUIRE(previous[i] <= FILTER_THREADS * FILTER_N); ++seen[previous[i]];
    }
    for (unsigned i = 0; i <= FILTER_THREADS * FILTER_N; i++) CHECK(seen[i] == 1);
    CHECK(d2r_SetUnhandledExceptionFilter(0x401100) == 0);
    CHECK(d2r_SetUnhandledExceptionFilter(0x401200) == 0x401100);
    d2r_registry_reset(); CHECK(d2r_SetUnhandledExceptionFilter(0) == 0);
    /* Caller owns arena binding and CPU/dispatch wiring. */
    d2r_teb_install(NULL); d2r_dispatch_init(NULL, NULL, 0); d2r_mem_destroy(m);
}

static void file_cases(const char *out) {
    char path[2048]; snprintf(path, sizeof path, "%s/semantics-sparse.bin", out);
    FILE *f = fopen(path, "wb"); REQUIRE(f);
    REQUIRE(fwrite("seed", 1, 4, f) == 4); REQUIRE(fclose(f) == 0);
    d2r_file_set_root(out);
    uint32_t h = d2r_CreateFileA("semantics-sparse.bin", D2R_GENERIC_WRITE, 0, D2R_OPEN_EXISTING, 0);
    REQUIRE(h != D2R_INVALID_HANDLE);
    char data[8] = {0}; uint32_t n = 99;
    d2r_SetLastError(0x1234);
    CHECK(!d2r_ReadFile(h, data, 4, &n)); CHECK(n == 0);
    CHECK(d2r_GetLastError() != 0x1234 && d2r_GetLastError() != 0);
    REQUIRE(d2r_CloseHandle(h));
    h = d2r_CreateFileA("semantics-sparse.bin", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    REQUIRE(h != D2R_INVALID_HANDLE);
    REQUIRE(d2r_ReadFile(h, data, 8, &n)); CHECK(n == 4 && !memcmp(data, "seed", 4));
    REQUIRE(d2r_ReadFile(h, data, 8, &n)); CHECK(n == 0);
    REQUIRE(d2r_CloseHandle(h));
    f = fopen(path, "r+b"); REQUIRE(f);
    REQUIRE(ftruncate(fileno(f), INT64_C(4294967303)) == 0); REQUIRE(fclose(f) == 0);
    h = d2r_CreateFileA("semantics-sparse.bin", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    REQUIRE(h != D2R_INVALID_HANDLE);
    uint32_t high = 99; CHECK(d2r_GetFileSize(h, &high) == 7); CHECK(high == 1);
    CHECK(d2r_SetFilePointer(h, 3, NULL, D2R_FILE_BEGIN) == 3);
    CHECK(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_END) == UINT32_MAX);
    CHECK(d2r_GetLastError() != 0);
    CHECK(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT) == 3);
    REQUIRE(d2r_CloseHandle(h));
    f = fopen(path, "r+b"); REQUIRE(f);
    REQUIRE(ftruncate(fileno(f), INT64_C(4294967295)) == 0); REQUIRE(fclose(f) == 0);
    h = d2r_CreateFileA("semantics-sparse.bin", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    REQUIRE(h != D2R_INVALID_HANDLE);
    d2r_SetLastError(0x1234); CHECK(d2r_GetFileSize(h, NULL) == UINT32_MAX);
    CHECK(d2r_GetLastError() == 0);
    int32_t minhi = INT32_MIN;
    CHECK(d2r_SetFilePointer(h, -1, &minhi, D2R_FILE_BEGIN) == UINT32_MAX);
    CHECK(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT) == 0);
    REQUIRE(d2r_CloseHandle(h));
    h = d2r_CreateFileA("semantics-sparse.bin", D2R_GENERIC_WRITE, 0, D2R_CREATE_ALWAYS, 0);
    REQUIRE(h != D2R_INVALID_HANDLE);
    d2r_SetLastError(0x1234); n = 99;
    CHECK(!d2r_ReadFile(h, data, 1, &n)); CHECK(n == 0);
    CHECK(d2r_GetLastError() != 0x1234 && d2r_GetLastError() != 0);
    REQUIRE(d2r_CloseHandle(h)); REQUIRE(unlink(path) == 0);
    n = 99; CHECK(!d2r_ReadFile(D2R_INVALID_HANDLE, data, 1, &n)); CHECK(n == 0);
    d2r_file_set_root(NULL); d2r_registry_reset();
}
int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    memory_cases(); registry_cases(); tls_cases(); file_cases(argv[1]);
    printf("winshim semantics: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
