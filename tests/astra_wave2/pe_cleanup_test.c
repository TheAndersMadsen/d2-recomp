/* Independently authored, inert PE fixtures. No guest instructions execute. */
#include "d2r/pe_image.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <errno.h>
#include <unistd.h>
#include <stdlib.h>
/* Count runtime allocations, including retained failed-load records. */
static int live_alloc;
void *__real_calloc(size_t, size_t);
void *__real_malloc(size_t);
void *__real_realloc(void *, size_t);
void __real_free(void *);
void *__wrap_calloc(size_t n, size_t z) {
    void *p=__real_calloc(n,z); if(p) live_alloc++; return p;
}
void *__wrap_malloc(size_t n) {
    void *p=__real_malloc(n); if(p) live_alloc++; return p;
}
void *__wrap_realloc(void *p,size_t n) {
    int fresh=p==NULL; void *q=__real_realloc(p,n);
    assert(n); if(q && fresh) live_alloc++; return q;
}
void __wrap_free(void *p) { if(p) live_alloc--; __real_free(p); }
#define BASE 0x400000u
#define SIZE 0x4000u
static unsigned char pe[0xa00];
static int fail_guard, traps, protect_calls, fail_after, fail_release;
int __real_munmap(void *, size_t);
int __wrap_munmap(void *p,size_t n) {
    if(fail_release) { fail_release=0; errno=ENOMEM;return -1; }
    return __real_munmap(p,n);
}
int __real_mprotect(void *, size_t, int);
int __wrap_mprotect(void *p, size_t n, int prot) {
    if (fail_after && ++protect_calls >= fail_after) {
        errno=ENOMEM; return -1;
    }
    if (fail_guard && prot == PROT_NONE) {
        fail_guard = 0; errno = ENOMEM; return -1;
    }
    return __real_mprotect(p,n,prot);
}
static void trap(const d2r_trap_info *i, void *u) { (void)i; (void)u; traps++; }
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
static void positive(unsigned base, int oft) {
    fixture(); if(!oft) w32(0x400,0);
    d2r_memory *m=d2r_mem_reserve(); assert(m); d2r_mem_set_trap(m,trap,NULL);
    d2r_pe_reset_thunk_region(); d2r_pe_image *i=load(m,base); unsigned delta=base-BASE;
    assert(d2r_pe_entry(i)==base+0x1000);
    assert(d2r_load32(m,base+0x2100,0)==base+0x1234);
    assert(d2r_load16(m,base+0x2104,0)==(unsigned short)(0x1234+(delta>>16)));
    assert(d2r_load16(m,base+0x2106,0)==(unsigned short)(0xf234+delta));
    assert(d2r_load8(m,base+0x11ff,0)==0x5a); /* raw > virtual copied */
    assert(d2r_load8(m,base+0x23ff,0)==0xa5);
    for(unsigned p=0x2400;p<0x3000;p++) assert(d2r_load8(m,base+p,0)==0);
    assert(d2r_pe_thunk_count(i)==2);
    const d2r_pe_thunk *a=d2r_pe_thunk_at(i,0),*b=d2r_pe_thunk_at(i,1);
    assert(strcmp(a->name,"BenignCall")==0 && strcmp(a->dll,"fixture.dll")==0);
    assert(b->by_ordinal && b->ordinal==7);
    assert(d2r_load32(m,base+0x20a0,0)==a->thunk_addr);
    assert(d2r_load32(m,base+0x20a4,0)==b->thunk_addr);
    assert(d2r_load32(m,base+0x20a8,0)==0);
    assert(d2r_pe_thunk_lookup(i,a->thunk_addr)==a);
    assert(!d2r_pe_thunk_lookup(i,a->thunk_addr+1));
    assert(d2r_load32(m,a->thunk_addr,0)==0x4b4e4854);
    assert(d2r_pe_section_at(i,0)->prot==(D2R_PROT_READ|D2R_PROT_EXEC));
    traps=0; d2r_store8(m,base,1,0); d2r_store8(m,base+0x1000,1,0); d2r_store8(m,base+0x3000,1,0); assert(traps==3);
    d2r_store8(m,base+0x2800,0x99,0); assert(traps==3 && d2r_load8(m,base+0x2800,0)==0x99);
    unsigned thunk=a->thunk_addr;
    d2r_pe_destroy(i); assert(d2r_mem_is_free(m,base,SIZE)); assert(d2r_mem_is_mapped(m,thunk,16));
    i=load(m,base); assert(d2r_load8(m,base+0x2800,0)==0); d2r_pe_destroy(i); d2r_mem_destroy(m);
    printf("PASS layout/relocs/IAT/protection/reload base=%08x OFT=%d\n",base,oft);
}
static void cleanup(void) {
    fixture(); d2r_memory *m=d2r_mem_reserve(); assert(m); d2r_pe_reset_thunk_region();
    d2r_pe_image *first=load(m,BASE); unsigned t=d2r_pe_thunk_at(first,0)->thunk_addr;
    /* Valid file with no relocations cannot be loaded at a different base. */
    dir(5,0,0); d2r_pe_image *bad=(void *)1;
    assert(d2r_pe_load(m,pe,sizeof pe,0x600000,&bad)==-1 && !bad);
    assert(d2r_mem_is_free(m,0x600000,SIZE));
    assert(d2r_load32(m,t+8,0)==BASE+0x20a0);
    fixture(); d2r_pe_image *second=load(m,0x600000);
    assert(d2r_pe_thunk_at(second,0)->thunk_addr==t+32);
    d2r_pe_destroy(first); assert(d2r_load32(m,0x6020a0,0)==t+32);
    d2r_pe_destroy(second); d2r_mem_destroy(m);
    puts("PASS load-error cleanup, allocator rollback, shared markers, independent teardown");
}
static void api_boundaries(void) {
    fixture(); d2r_memory *m=d2r_mem_reserve(); assert(m); d2r_pe_image *i=(void *)1;
    assert(d2r_pe_load(m,pe,sizeof pe,0xfffff000,&i)==-1 && !i);
    assert(d2r_pe_load(m,pe,sizeof pe,0x400001,&i)==-1 && !i);
    assert(d2r_pe_load(m,pe,0,0,&i)==-1 && !i);
    assert(d2r_pe_load(m,NULL,sizeof pe,0,&i)==-1 && !i);
    assert(d2r_mem_is_free(m,BASE,SIZE)); d2r_mem_destroy(m);
    puts("PASS API range/overflow/alignment/null/empty rejection");
}
static void no_entry(void) {
    fixture(); w32(0x98+16,0); d2r_memory *m=d2r_mem_reserve(); assert(m);
    d2r_pe_image *i=load(m,BASE); unsigned entry=d2r_pe_entry(i);
    assert(entry==0); puts("PASS absent DLL entrypoint preserved as zero");
    d2r_pe_destroy(i); d2r_mem_destroy(m);
}
static void unmap_failure(int failed_load) {
    fixture(); d2r_memory *m=d2r_mem_reserve(); assert(m); d2r_pe_image *i=NULL;
    int arena_alloc=live_alloc;
    unsigned base=failed_load?0x600000:BASE;
    if(failed_load) { dir(5,0,0); fail_guard=1; assert(d2r_pe_load(m,pe,sizeof pe,base,&i)==-1 && !i); }
    else {
        i=load(m,base); fail_guard=1;
#ifdef NEGATIVE_CONTROL
        d2r_pe_destroy(i);
        /* Identical allocation assertion below detects discarded records. */
#else
        assert(d2r_pe_destroy(i)==-1);
        assert(d2r_pe_base(i)==base);
#endif
    }
    assert(!fail_guard); assert(d2r_mem_is_mapped(m,base,SIZE));
    assert(live_alloc>arena_alloc); /* cleanup records still owned */
    if (!failed_load) {
#ifndef NEGATIVE_CONTROL
        assert(d2r_pe_destroy(i)==0);
        assert(d2r_mem_is_free(m,base,SIZE));
#endif
    } else {
        assert(strstr(d2r_pe_last_error(),"cleanup retained"));
    }
    /* Failed host release must retain both reservation and loader records. */
#ifndef NEGATIVE_CONTROL
    int retained=live_alloc;
    fail_release=1;assert(d2r_mem_destroy(m)==-1);
    assert(live_alloc==retained);
    assert(d2r_mem_destroy(m)==0);
#else
    d2r_mem_destroy(m);
#endif
    assert(live_alloc==0);
    printf("PASS %s retains cleanup ownership on injected unmap failure\n",failed_load?"load-error cleanup":"destroy");
}
static void poisoned_load(void) {
    fixture(); d2r_memory *m=d2r_mem_reserve(); assert(m);
    int arena_alloc=live_alloc;
    d2r_pe_image *i=NULL;
    protect_calls=0;fail_after=2;
    assert(d2r_pe_load(m,pe,sizeof pe,BASE,&i)==-1 && !i);
    fail_after=0;
#ifndef NEGATIVE_CONTROL
    assert(d2r_mem_failed(m));
#endif
    assert(live_alloc>arena_alloc);
    assert(!d2r_mem_is_free(m,BASE,SIZE));
    d2r_mem_destroy(m);assert(live_alloc==0);
    puts("PASS initial-map rollback failure retains image records until arena destruction");
}
int main(int argc, char **argv) {
    if (argc==2) {
        if (!strcmp(argv[1],"entry")) no_entry();
        else if (!strcmp(argv[1],"poison")) poisoned_load();
        else unmap_failure(!strcmp(argv[1],"load"));
        return 0;
    }
    printf("host page size=%ld\n",sysconf(_SC_PAGESIZE));
    positive(BASE,1); positive(0x612000,1); positive(0x2fe000,0);
    positive(0x10000,1); positive(D2R_PE_THUNK_BASE-SIZE,1);
    cleanup(); api_boundaries(); no_entry(); unmap_failure(0); unmap_failure(1); poisoned_load();
    puts("pe_cleanup PASS");
}
