/* Authored synthetic fixture; GNU/LLVM --wrap hooks, no production hooks.
 * Optional argv "4096" or "16384" selects a modeled host grouping when
 * different from the kernel. Modeled mmap is RW, mprotect/madvise simulated;
 * this checks guest permission logic, NOT kernel or Apple SDK behavior.
 * The default uses real native mmap/mprotect. All guest accesses guarded.
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "d2r/winshim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static unsigned checks, failures, traps, hits, maps, protects, unmaps, host_calls;
static long model_page;
static int modeled;
enum fault { NONE, MALLOC, REALLOC, MAP, PROTECT, UNMAP, HOST };
static enum fault fault;
static unsigned remaining;
#define CHECK(x) do { checks++; if (!(x)) { failures++; \
    fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); } } while (0)
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "fixture: %s\n", #x); exit(2); } } while (0)
static int fail(enum fault f) {
    if (fault != f) return 0;
    hits++;
    if (--remaining == 0) fault = NONE;
    return 1;
}
static void arm(enum fault f, unsigned n) { fault = f; remaining = n; hits = 0; }
void *__real_malloc(size_t);
void *__real_realloc(void *, size_t);
void *__wrap_malloc(size_t n) { return fail(MALLOC) ? NULL : __real_malloc(n); }
void *__wrap_realloc(void *p, size_t n) { return fail(REALLOC) ? NULL : __real_realloc(p,n); }
long __real_sysconf(int);
long __wrap_sysconf(int n) {
    return n == _SC_PAGESIZE && model_page ? model_page : __real_sysconf(n);
}
int __real_mprotect(void *, size_t, int);
void *__real_mmap(void *, size_t, int, int, int, off_t);
void *__wrap_mmap(void *p, size_t n, int prot, int flags, int fd, off_t off) {
    CHECK(!(prot & PROT_EXEC));
    return __real_mmap(p,n,modeled ? PROT_READ|PROT_WRITE : prot,flags,fd,off);
}
int __real_madvise(void *, size_t, int);
int __wrap_madvise(void *p, size_t n, int advice) {
    /* Native discard could erase neighboring modeled 4 KiB pages. */
    return modeled ? 0 : __real_madvise(p,n,advice);
}
int __wrap_mprotect(void *p, size_t n, int prot) {
    host_calls++;
    CHECK(!(prot & PROT_EXEC));
    return fail(HOST) ? -1 : modeled ? 0 : __real_mprotect(p,n,prot);
}
int __real_d2r_mem_map(d2r_memory *, uint32_t, uint32_t, int);
int __real_d2r_mem_protect(d2r_memory *, uint32_t, uint32_t, int);
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_map(d2r_memory *m, uint32_t a, uint32_t n, int p) {
    maps++; return fail(MAP) ? -1 : __real_d2r_mem_map(m,a,n,p);
}
int __wrap_d2r_mem_protect(d2r_memory *m, uint32_t a, uint32_t n, int p) {
    protects++; return fail(PROTECT) ? -1 : __real_d2r_mem_protect(m,a,n,p);
}
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    unmaps++; return fail(UNMAP) ? -1 : __real_d2r_mem_unmap(m,a,n);
}
uint32_t d2r_thread_entry_hook(uint32_t a, uint32_t b) { (void)a; (void)b; return 0; }
static void trap(const d2r_trap_info *i, void *u) { (void)i; (void)u; traps++; }
#define SCRATCH 0x00500000u
#define R D2R_MEM_RESERVE
#define C D2R_MEM_COMMIT
#define RW D2R_PAGE_READWRITE
#define NA D2R_PAGE_NOACCESS
static d2r_memory *arena(void) {
    d2r_memory *m = d2r_mem_reserve(); REQUIRE(m);
    d2r_mem_set_trap(m, trap, NULL);
    REQUIRE(d2r_mem_map(m, SCRATCH, 4096, D2R_PROT_READ|D2R_PROT_WRITE) == 0);
    return m;
}
static void cleanup(d2r_memory *m) {
    /* Explicitly quiescent, no worker/TEB/dispatch references in this fixture. */
    d2r_registry_reset(); CHECK(d2r_mem_destroy(m) == 0);
}
static uint32_t field(d2r_memory *m, uint32_t off) { return d2r_load32(m,SCRATCH+off,0); }
static void query(d2r_memory *m, uint32_t a, uint32_t base, uint32_t allocation,
                  uint32_t size, uint32_t state, uint32_t allocprot) {
    CHECK(d2r_VirtualQuery(m,a,SCRATCH,D2R_MBI_SIZE) == D2R_MBI_SIZE);
    CHECK(field(m,0) == base); CHECK(field(m,4) == allocation);
    CHECK(field(m,8) == allocprot); CHECK(field(m,12) == size);
    CHECK(field(m,16) == state); CHECK(field(m,24) == D2R_MEM_PRIVATE);
    /* Protect is undefined for MEM_RESERVE; do not impose a Windows value. */
    if (state == C) CHECK(field(m,20) == RW);
}
static void denied(d2r_memory *m, uint32_t a) {
    unsigned before = traps;
    CHECK(d2r_mem_host_ptr(m,a,1) == NULL);
    CHECK(d2r_load8(m,a,0) == 0); d2r_store8(m,a,0x77,0);
    CHECK(traps == before+2);
}
static void lifecycle(d2r_memory *m, uint32_t p, uint32_t ap) {
    query(m,p,p,p,65536,R,ap);
    CHECK(d2r_mem_is_free(m,p,65536)); denied(m,p); denied(m,p+65535);
    CHECK(d2r_VirtualAlloc(m,p,4096,R,NA) == 0);
    CHECK(d2r_VirtualAlloc(m,p+0x1fff,2,C,RW) == p+0x1000);
    query(m,p,p,p,4096,R,ap);
    query(m,p+4096,p+4096,p,8192,C,ap);
    query(m,p+12288,p+12288,p,65536-12288,R,ap);
    denied(m,p); denied(m,p+12288);
    unsigned before = traps;
    for (uint32_t i=4096;i<12288;i++) CHECK(d2r_load8(m,p+i,0) == 0);
    d2r_store32(m,p+4096,0xabcdef01,0); CHECK(traps == before);
    CHECK(d2r_VirtualAlloc(m,p+4096,4096,C,RW) == p+4096);
    CHECK(d2r_load32(m,p+4096,0) == 0xabcdef01);
    CHECK(d2r_VirtualAlloc(m,p+65535,2,C,RW) == 0);
    CHECK(d2r_VirtualFree(m,p+4096,8192,D2R_MEM_DECOMMIT));
    query(m,p,p,p,65536,R,ap); denied(m,p+4096);
    CHECK(d2r_VirtualAlloc(m,p+4096,4096,C,RW) == p+4096);
    CHECK(d2r_load32(m,p+4096,0) == 0);
    /* A read-only neighbor shares a modeled 16 KiB host page with RW. */
    CHECK(d2r_VirtualAlloc(m,p,4096,C,D2R_PAGE_READONLY) == p);
    before = traps; d2r_store8(m,p,1,0); CHECK(traps == before+1);
    CHECK(d2r_load8(m,p,0) == 0); denied(m,p+8192);
    CHECK(!d2r_VirtualFree(m,p+4096,0,D2R_MEM_RELEASE));
    CHECK(!d2r_VirtualFree(m,p,1,D2R_MEM_RELEASE));
    CHECK(d2r_VirtualFree(m,p,0,D2R_MEM_RELEASE));
    CHECK(d2r_mem_is_free(m,p,65536)); denied(m,p+4096);
    CHECK(d2r_VirtualQuery(m,p,SCRATCH,D2R_MBI_SIZE) == D2R_MBI_SIZE);
    CHECK(field(m,16) == D2R_MEM_FREE); CHECK(field(m,4) == 0);
}
static void controls(d2r_memory *m) {
    const uint32_t badp[] = {0,3,5,0x100,0x101,0x204,0x404,0xffffffff,
        D2R_PAGE_WRITECOPY,D2R_PAGE_EXECUTE_WRITECOPY};
    const uint32_t badt[] = {0,0x4000,0x8000,0x80000,R|0x100000,R|0x200000};
    for (unsigned i=0;i<sizeof badp/sizeof *badp;i++) {
        CHECK(d2r_VirtualAlloc(m,0x30000000,4096,R,badp[i]) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    }
    for (unsigned i=0;i<sizeof badt/sizeof *badt;i++) {
        CHECK(d2r_VirtualAlloc(m,0x30000000,4096,badt[i],NA) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    }
    CHECK(d2r_VirtualAlloc(m,0x30000000,0,R,NA) == 0);
    CHECK(d2r_VirtualAlloc(m,0,UINT32_MAX,R,NA) == 0);
    CHECK(d2r_VirtualAlloc(m,0xfffff000,0x1001,R,NA) == 0);
    CHECK(d2r_VirtualAlloc(m,SCRATCH,4096,R,NA) == 0);
    const uint32_t unsupported[] = {NA,D2R_PAGE_EXECUTE};
    for (unsigned i=0;i<2;i++) {
        CHECK(d2r_VirtualAlloc(m,0,65536,R|C,unsupported[i]) == 0);
        REQUIRE(d2r_VirtualAlloc(m,0x30000000,65536,R,unsupported[i]) == 0x30000000);
        CHECK(d2r_VirtualAlloc(m,0x30000000,4096,C,unsupported[i]) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
        CHECK(!d2r_VirtualProtect(m,0x30000000,4096,RW,0));
        CHECK(d2r_mem_is_free(m,0x30000000,65536));
        REQUIRE(d2r_VirtualFree(m,0x30000000,0,D2R_MEM_RELEASE));
    }
    CHECK(d2r_VirtualAlloc(m,0x3100ffff,2,R,NA) == 0x31000000);
    query(m,0x31000000,0x31000000,0x31000000,0x11000,R,NA);
    CHECK(d2r_VirtualAlloc(m,0x31010000,4096,R,NA) == 0);
    CHECK(d2r_VirtualAlloc(m,0x3100f000,0x2000,C,RW) == 0x3100f000);
    REQUIRE(d2r_VirtualFree(m,0x31000000,0,D2R_MEM_RELEASE));
    uint32_t p=d2r_VirtualAlloc(m,0,4097,R,NA); REQUIRE(p);
    query(m,p,p,p,8192,R,NA);
    CHECK(d2r_VirtualAlloc(m,p+8192,1,C,RW) == 0);
    REQUIRE(d2r_VirtualFree(m,p,0,D2R_MEM_RELEASE));
    const uint32_t valid[] = {NA,D2R_PAGE_READONLY,RW,D2R_PAGE_EXECUTE,
        D2R_PAGE_EXECUTE_READ,D2R_PAGE_EXECUTE_READWRITE};
    for (unsigned i=0;i<sizeof valid/sizeof *valid;i++) {
        unsigned before=maps+protects+unmaps+host_calls;
        REQUIRE(d2r_VirtualAlloc(m,0x34000000,65536,R,valid[i]) == 0x34000000);
        CHECK(maps+protects+unmaps+host_calls == before);
        query(m,0x34000000,0x34000000,0x34000000,65536,R,valid[i]);
        denied(m,0x34000000);
        REQUIRE(d2r_VirtualFree(m,0x34000000,0,D2R_MEM_RELEASE));
    }
}
static void failures_case(void) {
    d2r_memory *m=arena();
    arm(REALLOC,1);
    CHECK(d2r_VirtualAlloc(m,0x32000000,65536,R,NA) == 0);
    CHECK(hits == 1); CHECK(d2r_mem_is_free(m,0x32000000,65536));
    REQUIRE(d2r_VirtualAlloc(m,0x32000000,65536,R,NA) == 0x32000000);
    enum fault fs[] = {MALLOC,REALLOC,MAP,HOST};
    for (unsigned i=0;i<4;i++) {
        arm(fs[i],1);
        CHECK(d2r_VirtualAlloc(m,0x32001000,4096,C,RW) == 0);
        CHECK(hits == 1); CHECK(!d2r_mem_failed(m));
        query(m,0x32000000,0x32000000,0x32000000,65536,R,NA);
        denied(m,0x32001000);
        CHECK(d2r_VirtualAlloc(m,0x32000000,65536,R,NA) == 0);
    }
    REQUIRE(d2r_VirtualAlloc(m,0x32001000,4096,C,RW) == 0x32001000);
    d2r_store32(m,0x32001000,0x12345678,0);
    arm(PROTECT,1);
    CHECK(d2r_VirtualAlloc(m,0x32001000,4096,C,D2R_PAGE_READONLY) == 0);
    CHECK(hits == 1); CHECK(d2r_load32(m,0x32001000,0) == 0x12345678);
    query(m,0x32001000,0x32001000,0x32000000,4096,C,NA);
    arm(UNMAP,1); CHECK(!d2r_VirtualFree(m,0x32000000,0,D2R_MEM_RELEASE));
    CHECK(hits == 1); CHECK(d2r_load32(m,0x32001000,0) == 0x12345678);
    CHECK(d2r_VirtualAlloc(m,0x32000000,65536,R,NA) == 0);
    arm(UNMAP,1); CHECK(!d2r_VirtualFree(m,0x32001000,4096,D2R_MEM_DECOMMIT));
    CHECK(hits == 1); CHECK(d2r_load32(m,0x32001000,0) == 0x12345678);
    REQUIRE(d2r_VirtualFree(m,0x32000000,0,D2R_MEM_RELEASE));
    CHECK(d2r_VirtualAlloc(m,0x32000000,65536,R,NA) == 0x32000000);
    REQUIRE(d2r_VirtualFree(m,0x32000000,0,D2R_MEM_RELEASE));
    cleanup(m);
}
static void terminal_case(void) {
    d2r_memory *m=arena();
    REQUIRE(d2r_VirtualAlloc(m,0x33000000,65536,R,NA) == 0x33000000);
    /* First mprotect and its rollback both fail, without touching host bytes. */
    arm(HOST,2);
    CHECK(d2r_VirtualAlloc(m,0x33001000,4096,C,RW) == 0);
    CHECK(hits == 2); CHECK(d2r_mem_failed(m));
    CHECK(d2r_VirtualAlloc(m,0,65536,R,NA) == 0);
    CHECK(d2r_VirtualAlloc(m,0x33000000,65536,R,NA) == 0);
    CHECK(d2r_VirtualAlloc(m,0x33001000,4096,C,RW) == 0);
    CHECK(!d2r_VirtualFree(m,0x33000000,0,D2R_MEM_RELEASE));
    CHECK(!d2r_VirtualFree(m,0x33000000,0,D2R_MEM_DECOMMIT));
    CHECK(!d2r_VirtualProtect(m,0x33001000,4096,RW,0));
    unsigned before=traps;
    CHECK(!d2r_VirtualQuery(m,0x33000000,SCRATCH,D2R_MBI_SIZE));
    CHECK(traps == before); denied(m,0x33001000);
    CHECK(d2r_mem_failed(m)); cleanup(m);
}
int main(int argc, char **argv) {
    if (argc > 1) {
        REQUIRE(!strcmp(argv[1],"16384") || !strcmp(argv[1],"4096"));
        model_page=strtol(argv[1],NULL,10);
        modeled=model_page != __real_sysconf(_SC_PAGESIZE);
    }
    printf("host page=%ld; modeled group=%ld; guest page=4096\n",
           __real_sysconf(_SC_PAGESIZE), model_page ? model_page : __real_sysconf(_SC_PAGESIZE));
    d2r_memory *m=arena();
    unsigned before=maps+protects+unmaps+host_calls;
    uint32_t p=d2r_VirtualAlloc(m,0,65536,R,NA);
    CHECK(p != 0); CHECK((p & 65535) == 0);
    CHECK(maps+protects+unmaps+host_calls == before);
    if (!p) { cleanup(m); puts("reserve regression: baseline rejection"); return 1; }
    lifecycle(m,p,NA);
    CHECK(d2r_VirtualAlloc(m,0x30000000,65536,R,D2R_PAGE_EXECUTE) == 0x30000000);
    lifecycle(m,0x30000000,D2R_PAGE_EXECUTE);
    controls(m); cleanup(m);
    failures_case(); terminal_case();
    printf("virtualalloc reserve: %u checks, %u failures\n",checks,failures);
    return failures ? 1 : 0;
}
