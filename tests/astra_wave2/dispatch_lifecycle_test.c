/* Benign, authored PE lifecycle regression; no recovered code or game data.
 * Link production address_space/cpu/dispatch/pe_image/winshim, -pthread -lm,
 * with --wrap=calloc,malloc,realloc,free,mmap,mprotect,munmap (one flag each).
 * Failure controls are armed only while guest workers are quiescent.
 */
#define _DEFAULT_SOURCE 1
#define D2R_NO_WIN32_ALIASES 1
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>

static _Atomic int live_alloc;
static int alloc_call, fail_alloc, fail_map, live_map, unmap_calls;
static int fail_release, fail_protect, persistent;
void *__real_calloc(size_t, size_t);
void *__real_malloc(size_t);
void *__real_realloc(void *, size_t);
void __real_free(void *);
void *__wrap_calloc(size_t n, size_t z) {
    if (++alloc_call == fail_alloc) return NULL;
    void *p = __real_calloc(n, z); if (p) live_alloc++; return p;
}
void *__wrap_malloc(size_t n) {
    void *p = __real_malloc(n); if (p) live_alloc++; return p;
}
void *__wrap_realloc(void *p, size_t n) {
    int fresh = p == NULL; assert(n);
    void *q = __real_realloc(p, n); if (q && fresh) live_alloc++; return q;
}
void __wrap_free(void *p) { if (p) live_alloc--; __real_free(p); }
void *__real_mmap(void *, size_t, int, int, int, off_t);
void *__wrap_mmap(void *p, size_t n, int prot, int flags, int fd, off_t off) {
    assert(!(prot & PROT_EXEC));
    if (fail_map) { errno = ENOMEM; return MAP_FAILED; }
    void *q = __real_mmap(p, n, prot, flags, fd, off);
    if (q != MAP_FAILED) live_map++;
    return q;
}
int __real_munmap(void *, size_t);
int __wrap_munmap(void *p, size_t n) {
    unmap_calls++;
    if (fail_release) { fail_release = 0; errno = ENOMEM; return -1; }
    int rc = __real_munmap(p, n); if (!rc) live_map--; return rc;
}
int __real_mprotect(void *, size_t, int);
int __wrap_mprotect(void *p, size_t n, int prot) {
    assert(!(prot & PROT_EXEC));
    if (fail_protect) {
        if (!persistent) fail_protect = 0;
        errno = ENOMEM; return -1;
    }
    return __real_mprotect(p, n, prot);
}

#define BASE 0x400000u
#define SIZE 0x4000u
static unsigned char pe[0xa00];
static void w16(unsigned p, unsigned v) { pe[p]=(unsigned char)v; pe[p+1]=(unsigned char)(v>>8); }
static void w32(unsigned p, unsigned v) { w16(p,v); w16(p+2,v>>16); }
static void dir(unsigned i,unsigned r,unsigned n) { w32(0x98+96+8*i,r); w32(0x98+100+8*i,n); }
static void section(unsigned p,const char *name,unsigned vs,unsigned rva,unsigned raw,unsigned ptr,unsigned flags) {
    memcpy(pe+p,name,strlen(name)); w32(p+8,vs); w32(p+12,rva); w32(p+16,raw); w32(p+20,ptr); w32(p+36,flags);
}
static void fixture(void) {
    memset(pe,0,sizeof pe); pe[0]='M'; pe[1]='Z'; w32(0x3c,0x80); pe[0x80]='P'; pe[0x81]='E';
    w16(0x84,0x14c); w16(0x86,3); w16(0x94,224); w16(0x96,0x2102); w16(0x98,0x10b);
    w32(0x98+16,0x1000); w32(0x98+28,BASE); w32(0x98+32,0x1000); w32(0x98+36,0x200);
    w32(0x98+56,SIZE); w32(0x98+60,0x200); w32(0x98+92,16);
    section(0x178,".text",0x180,0x1000,0x200,0x200,0x60000020);
    section(0x1a0,".data",0x900,0x2000,0x400,0x400,0xc0000040);
    section(0x1c8,".reloc",0x200,0x3000,0x200,0x800,0x42000040);
    /* Import table, names, source table and IAT. */
    dir(1,0x2000,40); w32(0x400,0x2080); w32(0x40c,0x2060); w32(0x410,0x20a0);
    memcpy(pe+0x460,"fixture.dll",12); w32(0x480,0x20c0); w32(0x484,0x80000007);
    memcpy(pe+0x4c2,"BenignCall",11);
    w32(0x4a0,0x20c0); w32(0x4a4,0x80000007);
    /* Four kinds, including ABSOLUTE padding; data words only. */
    dir(5,0x3000,16); w32(0x800,0x2000); w32(0x804,16);
    w16(0x808,0x3100); w16(0x80a,0x1104); w16(0x80c,0x2106); w16(0x80e,0);
    w32(0x500,BASE+0x1234); w16(0x504,0x1234); w16(0x506,0xf234);
    pe[0x3ff]=0x5a; pe[0x7ff]=0xa5;
}
static d2r_pe_image *load(d2r_memory *m,unsigned base) {
    d2r_pe_image *i=NULL; int rc=d2r_pe_load(m,pe,sizeof pe,base,&i);
    if(rc) fprintf(stderr,"unexpected error: %s\n",d2r_pe_last_error());
    assert(rc==0 && i); return i;
}

/* Compile the pre-change dispatcher using its old public cleanup sequence.
 * Assertions below are unchanged; these controls must fail at runtime. */
#ifdef NEGATIVE_CONTROL
static void old_shutdown(void) {
    d2r_shim_reset(); d2r_dispatch_set_contracts(NULL, 0);
    d2r_dispatch_init(NULL, NULL, 0);
}
static int old_remove(const d2r_pe_image *img) { (void)img; return 0; }
#define d2r_dispatch_shutdown old_shutdown
#define d2r_dispatch_remove_image old_remove
#endif

static unsigned calls, callback_calls, traps;
static char last_trap[512];
static void trap_cpu(const char *s, uint32_t pc, void *u) {
    (void)pc; (void)u; traps++; snprintf(last_trap, sizeof last_trap, "%s", s);
}
static uint32_t shim(d2r_cpu *c, const uint32_t *args) {
    (void)args; assert(d2r_current_cpu() == c); calls++; return 42;
}
static void guest_return(d2r_cpu *c) {
    uint32_t sp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, sp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, sp + 8);
    d2r_reg_put(c, D2R_REG_EAX, 4, 19);
}
static void callback(d2r_cpu *c) { callback_calls++; guest_return(c); }
static void worker_guest(d2r_cpu *c) {
    assert(d2r_current_cpu() == c);
    uint32_t arg = 0;
    assert(d2r_call_guest(c, BASE + 0x1100, &arg, 1) == 19);
    assert(d2r_current_cpu() == c);
    guest_return(c);
}
static const d2r_target targets[] = {
    {BASE + 0x1000, worker_guest}, {BASE + 0x1100, callback}
};
static void *worker(void *arg) {
    d2r_memory *m = arg;
    d2r_teb *teb = d2r_mem_host_ptr(m, 0x800000, sizeof *teb);
    assert(teb); memset(teb, 0, sizeof *teb);
    teb->self = 0x800000; teb->stack_limit = 0x900000; teb->stack_base = 0x910000;
    d2r_teb_install(teb);
    assert(d2r_thread_entry_hook(BASE + 0x1000, 0) == 19);
    assert(d2r_current_cpu() == NULL);
    assert(d2r_teb_install(NULL) == teb);
    return NULL;
}
static uint32_t register_image(d2r_memory *m, d2r_pe_image **img) {
    fixture(); *img = load(m, BASE);
    assert(d2r_dispatch_add_image(*img) == 0);
    return d2r_pe_thunk_at(*img, 0)->thunk_addr;
}
static void no_import(uint32_t thunk) {
    char desc[200]; d2r_dispatch_describe(thunk, desc, sizeof desc);
    assert(strstr(desc, "no import"));
}
static void shutdown_main(d2r_cpu *cpu, void **raw) {
    /* All workers joined and callback producers stopped before this point.
     * No later guest execution is permitted, including on destructor failure. */
    d2r_teb *old = d2r_mem_host_ptr(cpu->mem, D2R_MAIN_TEB, sizeof *old);
    assert(d2r_teb_install(NULL) == old);
    assert(d2r_teb_current() != old);
    d2r_dispatch_shutdown();
    memset(cpu, 0, sizeof *cpu); *raw = NULL;
    assert(!cpu->mem && !*raw && !d2r_current_cpu());
    assert(!d2r_dispatch_memory());
    assert(!d2r_find_target(BASE + 0x1000));
    assert(!d2r_nearest_target(BASE + 0x1100));
}
static void restart(int mode) {
    d2r_pe_reset_thunk_region();
    d2r_memory *m = d2r_mem_reserve(); assert(m);
    d2r_dispatch_init(m, targets, 2);
    d2r_pe_image *img;
    uint32_t thunk = register_image(m, &img);
    d2r_cpu cpu; assert(d2r_thread_setup_main(&cpu, m) == 0);
    void *raw = d2r_mem_host_ptr(m, D2R_MAIN_TEB, 4); assert(raw);
    d2r_import_contract *contracts = malloc(sizeof *contracts); assert(contracts);
    *contracts = (d2r_import_contract){"fixture.dll", "BenignCall", 0,
                                      D2R_CONTRACT_STDCALL, 0};
    d2r_dispatch_set_contracts(contracts, 1);
    assert(d2r_register_shim("fixture.dll", "BenignCall", shim, 0, D2R_CONV_STDCALL) == 0);
    assert(d2r_call_guest(&cpu, thunk, NULL, 0) == 42);
    assert(d2r_dispatch_get_stats().shim_calls == 1);
    /* One guest worker containing a nested callback, joined before unbind. */
    assert(d2r_mem_map(m, 0x800000, 0x1000, 3) == 0);
    assert(d2r_mem_map(m, 0x900000, 0x10000, 3) == 0);
    pthread_t thread;
    assert(pthread_create(&thread, NULL, worker, m) == 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(callback_calls == 1);
    d2r_cpu_set_trap(trap_cpu, contracts);
    shutdown_main(&cpu, &raw);
    no_import(thunk);
    assert(d2r_dispatch_get_stats().shim_calls == 0);
    if (mode == 0) {
        pid_t pid = fork(); assert(pid >= 0);
        if (!pid) {
            d2r_trap("expected default trap after shutdown", 0);
            _exit(99); /* stale returning hook would reach here */
        }
        int status;
        assert(waitpid(pid, &status, 0) == pid);
        assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    }
    free(contracts); contracts = NULL;
    d2r_cpu_set_trap(trap_cpu, NULL);
    d2r_dispatch(&cpu, thunk, 0);
    assert(traps == 1 && strstr(last_trap, "not lifted")); /* resolver removed */
    assert(d2r_dispatch_get_stats().unresolved == 0);
    d2r_cpu_set_trap(NULL, NULL);

    int retained = live_alloc;
    if (mode) {
        fail_protect = 1; persistent = mode == 2;
        int rc = d2r_pe_destroy(img);
        assert(rc == (mode == 2 ? D2R_MEM_FAILED : -1));
        fail_protect = persistent = 0;
        assert(live_alloc == retained && d2r_pe_base(img) == BASE);
        assert(d2r_mem_failed(m) == (mode == 2));
    }
    fail_release = 1;
    assert(d2r_mem_destroy(m) == -1);
    assert(live_alloc == retained && live_map == 1);
    assert(d2r_pe_base(img) == BASE); /* retained while release failed */
    if (mode == 1) {
        assert(d2r_pe_destroy(img) == 0); img = NULL; /* ordinary retry only */
    }
    if (mode == 2) {
        assert(d2r_mem_failed(m));
        assert(d2r_mem_map(m, BASE, SIZE, 3) == D2R_MEM_FAILED);
        assert(!d2r_mem_host_ptr(m, BASE, 1));
    }
    assert(d2r_mem_destroy(m) == 0);
    /* Successful arena release freed any still-attached record. Never call
     * d2r_pe_destroy(img) or inspect it here. */
    m = NULL; img = NULL;
    assert(live_alloc == 0 && live_map == 0);
    no_import(thunk); /* sanitizer catches stale dispatcher image pointers */
    d2r_dispatch_shutdown(); /* idempotent after release */

    d2r_teb *native = d2r_teb_current();
    d2r_pe_reset_thunk_region();
    m = d2r_mem_reserve(); assert(m);
    d2r_dispatch_init(m, NULL, 0);
    assert(d2r_teb_current() == native); /* init doesn't reinstall main TEB */
    no_import(thunk);
    assert(register_image(m, &img) == thunk); /* deliberate address reuse */
    assert(d2r_thread_setup_main(&cpu, m) == 0);
    raw = d2r_mem_host_ptr(m, D2R_MAIN_TEB, 4);
    char desc[200]; d2r_dispatch_describe(thunk, desc, sizeof desc);
    assert(strstr(desc, "NO SHIM")); /* no stale registration/binding */
    /* Different convention; stale prior contract would reject it. */
    assert(d2r_register_shim("fixture.dll", "BenignCall", shim, 0, D2R_CONV_CDECL) == 0);
    assert(d2r_call_guest(&cpu, thunk, NULL, 0) == 42);
    assert(!d2r_find_target(BASE + 0x1000));
    shutdown_main(&cpu, &raw);
    assert(d2r_mem_destroy(m) == 0); m = NULL; img = NULL;
    assert(live_alloc == 0 && live_map == 0);
    printf("PASS worker/callback join, main unbind, shutdown, release retry, second init mode=%d\n", mode);
}
static void unregister_image(void) {
    d2r_pe_reset_thunk_region();
    d2r_memory *m = d2r_mem_reserve(); assert(m);
    d2r_dispatch_init(m, NULL, 0);
    d2r_pe_image *img; uint32_t thunk = register_image(m, &img);
    assert(d2r_register_shim("fixture.dll", "BenignCall", shim, 0, D2R_CONV_STDCALL) == 0);
    char desc[200]; d2r_dispatch_describe(thunk, desc, sizeof desc);
    assert(strstr(desc, "[shim]")); /* cache populated */
    assert(d2r_dispatch_add_image(img) == 0); /* historical duplicates */
    assert(d2r_dispatch_remove_image(img) == 0);
    no_import(thunk);
    assert(d2r_dispatch_remove_image(img) == -1);
    assert(d2r_dispatch_remove_image(NULL) == -1);
    fail_protect = 1;
    assert(d2r_pe_destroy(img) == -1); no_import(thunk);
    assert(d2r_pe_destroy(img) == 0); img = NULL;
    no_import(thunk);
    d2r_dispatch_shutdown(); assert(d2r_mem_destroy(m) == 0);
    assert(live_alloc == 0 && live_map == 0);
    puts("PASS unregister clears duplicate image references and cached binding before PE retry");
}
static void reserve_failures(void) {
    for (int i = 1; i <= 3; i++) {
        alloc_call = 0; fail_alloc = i; fail_release = 1; unmap_calls = 0;
        assert(d2r_mem_reserve() == NULL);
        assert(live_map == 0 && live_alloc == 0 && unmap_calls == 0);
        fail_alloc = fail_release = 0;
    }
    fail_map = 1;
    assert(!d2r_mem_reserve()); fail_map = 0;
    assert(live_map == 0 && live_alloc == 0);
    puts("PASS reserve metadata allocation failures require no munmap, reservation failure frees metadata");
}
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "reserve")) reserve_failures();
    else if (argc == 2 && !strcmp(argv[1], "unregister")) unregister_image();
    else {
        printf("host page size=%ld\n", sysconf(_SC_PAGESIZE));
        for (int mode = 0; mode < 3; mode++) {
            calls = callback_calls = traps = 0; restart(mode); assert(calls == 2);
        }
        unregister_image(); reserve_failures();
    }
    puts("dispatch_lifecycle PASS");
    return 0;
}
