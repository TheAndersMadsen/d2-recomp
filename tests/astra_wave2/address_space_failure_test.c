#define _DEFAULT_SOURCE 1
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
static long test_page;
static int model, fail_map, alloc_call, fail_alloc, live_alloc, live_map;
static int protect_call, fail_protect, persistent, traps;
static unsigned char host_permissions[1048576];
static uintptr_t arena_base;
static void *r_calloc(size_t n,size_t s) {
 if (++alloc_call==fail_alloc) return NULL;
 void *p=calloc(n,s); if(p) live_alloc++; return p;
}
static void *r_malloc(size_t s) {
 if (++alloc_call==fail_alloc) return NULL;
 void *p=malloc(s); if(p) live_alloc++; return p;
}
static void r_free(void *p) {if(p) live_alloc--; free(p);}
static void *r_mmap(void *p,size_t n,int prot,int flags,int fd,off_t off) {
 assert(!(prot & PROT_EXEC));
 if(fail_map) {errno=ENOMEM;return MAP_FAILED;}
 void *v=mmap(p,n,model?(PROT_READ|PROT_WRITE):prot,flags,fd,off);
 if(v!=MAP_FAILED) {live_map++; arena_base=(uintptr_t)v; memset(host_permissions,0,sizeof host_permissions);}
 return v;
}
static int r_munmap(void *p,size_t n) {int rc=munmap(p,n);if(!rc) live_map--;return rc;}
static int r_mprotect(void *p,size_t n,int prot) {
 assert(!(prot & PROT_EXEC));
 assert(((uintptr_t)p-arena_base)%(size_t)test_page==0 && n==(size_t)test_page);
 protect_call++;
 if(fail_protect && (protect_call==fail_protect || (persistent && protect_call>=fail_protect))) {errno=ENOMEM;return -1;}
 int rc=model?0:mprotect(p,n,prot);
 if(!rc) host_permissions[((uintptr_t)p-arena_base)/(size_t)test_page]=(unsigned char)prot;
 return rc;
}
#ifndef NEGATIVE_CONTROL
static int r_madvise(void *p,size_t n,int advice) {
 /* A 4KiB model on a 16KiB kernel must model discard too: the real kernel
  * rounds advice to native pages and would erase live modeled neighbors. */
 return model ? 0 : madvise(p,n,advice);
}
#endif
static long r_sysconf(int n) {assert(n==_SC_PAGESIZE);return test_page;}
#define calloc r_calloc
#define malloc r_malloc
#define free r_free
#define mmap r_mmap
#define munmap r_munmap
#define mprotect r_mprotect
#define sysconf r_sysconf
#define madvise r_madvise
#undef _POSIX_C_SOURCE
#include "../../runtime/src/address_space.c"
#undef calloc
#undef malloc
#undef free
#undef mmap
#undef munmap
#undef mprotect
#undef sysconf
#undef madvise
static void trap_counter(const d2r_trap_info *i,void *u) {(void)i;(void)u;traps++;}
static void reset_faults(void) {fail_alloc=alloc_call=protect_call=fail_protect=persistent=fail_map=0;}
static void clean(void) {assert(!live_alloc && !live_map);reset_faults();}
static void verify_union(d2r_memory *m,uint32_t addr,uint32_t size) {
 for(uint32_t h=addr/m->host_page;h<(addr+size)/m->host_page;h++) {
  int p=host_prot_of(m,h), expected=((p&D2R_PROT_READ)?PROT_READ:0)|((p&D2R_PROT_WRITE)?PROT_WRITE:0);
  assert(host_permissions[h]==expected);
 }
}
static void semantics(void) {
 d2r_memory *m=d2r_mem_reserve(); assert(m);d2r_mem_set_trap(m,trap_counter,NULL);
 const uint32_t a=0x10000; const int rw=D2R_PROT_READ|D2R_PROT_WRITE;
 assert(!d2r_mem_map(m,a,4096,D2R_PROT_READ|D2R_PROT_EXEC));
 assert(!d2r_mem_map(m,a+4096,4096,rw));
 d2r_store32(m,a+4096,0xabc123,0); traps=0;
 d2r_store8(m,a,5,0); (void)d2r_load8(m,a+8192,0);d2r_store32(m,a+8190,5,0);
 assert(traps==3 && d2r_load32(m,a+4096,0)==0xabc123);
 assert(!d2r_mem_unmap(m,a,4096));verify_union(m,a,16384);
 assert(!d2r_mem_map(m,a,4096,D2R_PROT_READ));
 assert(d2r_load32(m,a,0)==0 && d2r_load32(m,a+4096,0)==0xabc123);
 assert(!d2r_mem_protect(m,a+4096,4096,D2R_PROT_READ));verify_union(m,a,16384);
 assert(!d2r_mem_map(m,0xfffff000u,4096,rw)); d2r_store8(m,UINT32_MAX,77,0);
 assert(d2r_load8(m,UINT32_MAX,0)==77); traps=0;(void)d2r_load32(m,UINT32_MAX-1,0);assert(traps==1);
 d2r_mem_destroy(m);clean();puts("PASS guest 4KiB permissions, neighbor retention, zero remap, cross-page atomic rejection, 4GiB boundary, no host EXEC");
}
static void failures(void) {
 for(int i=1;i<=3;i++){reset_faults();fail_alloc=i;assert(!d2r_mem_reserve());clean();}
 fail_map=1;assert(!d2r_mem_reserve());clean();
 for(int op=0;op<3;op++) for(int k=1;k<=(op==0?4:2);k++) {
  d2r_memory *m=d2r_mem_reserve();assert(m);uint32_t a=0x10000,n=2*(uint32_t)test_page;
  if(op) {assert(!d2r_mem_map(m,a,n,3));d2r_store32(m,a,123,0);}
  protect_call=0;fail_protect=k;
  int rc=op==0?d2r_mem_map(m,a,n,1):op==1?d2r_mem_protect(m,a,n,1):d2r_mem_unmap(m,a,n);
  assert(rc==-1);reset_faults();verify_union(m,a,n);
  if(op) assert(d2r_load32(m,a,0)==123); else assert(d2r_mem_is_free(m,a,n));
  d2r_mem_destroy(m);clean();
 }
 for(int op=0;op<3;op++) {
  d2r_memory *m=d2r_mem_reserve();assert(m);uint32_t a=0x10000,n=(uint32_t)test_page;
  if(op) assert(!d2r_mem_map(m,a,n,3));
  alloc_call=0;fail_alloc=1;
  int rc=op==0?d2r_mem_map(m,a,n,1):op==1?d2r_mem_protect(m,a,n,1):d2r_mem_unmap(m,a,n);
  assert(rc==-1);reset_faults();verify_union(m,a,n);d2r_mem_destroy(m);clean();
 }
 puts("PASS reservation/metadata/snapshot allocation failures and every single mprotect failure across two host pages: no allocation/reservation leaks; rollback union restored");
 for(int op=0;op<3;op++) {
  d2r_memory *m=d2r_mem_reserve();assert(m);uint32_t a=0x10000,n=2*(uint32_t)test_page;
  d2r_mem_set_trap(m,trap_counter,NULL);
  if(op) assert(!d2r_mem_map(m,a,n,3));
  protect_call=0;fail_protect=2;persistent=1;
  int rc=op==0?d2r_mem_map(m,a,n,1):op==1?d2r_mem_protect(m,a,n,1):d2r_mem_unmap(m,a,n);
  assert(rc==-2);
#ifndef NEGATIVE_CONTROL
  assert(d2r_mem_failed(m));
#endif
  assert(!d2r_mem_is_mapped(m,a,n) && !d2r_mem_is_free(m,a,n));
  assert(!d2r_mem_host_ptr(m,a,1));
  traps=0;d2r_store32(m,a,7,0);assert(d2r_load32(m,a,0)==0);assert(traps==2);
  reset_faults();assert(d2r_mem_map(m,a,n,3)==-2);
  assert(d2r_mem_protect(m,a,n,3)==-2 && d2r_mem_unmap(m,a,n)==-2);
  d2r_mem_destroy(m);clean();
 }
 puts("PASS persistent map/protect/unmap rollback failures: terminal status, blocked access/queries/mutations");
}
static void residency(void) {
 if(model) return;
 d2r_memory *m=d2r_mem_reserve();assert(m);uint32_t a=0x100000,n=8*1024*1024;
 size_t pages=n/(size_t)test_page;unsigned char *v=calloc(pages,1);assert(v);
 assert(!mincore(m->data+a,n,v));size_t before=0,after=0,unmapped=0;
 for(size_t i=0;i<pages;i++) before+=(v[i]&1)!=0;
 assert(!d2r_mem_map(m,a,n,3));assert(!mincore(m->data+a,n,v));
 for(size_t i=0;i<pages;i++) after+=(v[i]&1)!=0;
 assert(!d2r_mem_unmap(m,a,n));assert(!mincore(m->data+a,n,v));
 for(size_t i=0;i<pages;i++) unmapped+=(v[i]&1)!=0;
 printf("RESIDENCY Linux %zu-byte pages: reserve=%zu map=%zu unmap=%zu of %zu pages (8MiB); observation, not Darwin footprint proof\n",(size_t)test_page,before,after,unmapped,pages);
 assert(unmapped==0);
 free(v);d2r_mem_destroy(m);clean();
}
int main(int argc,char **argv) {
 assert(argc==2);test_page=strtol(argv[1],NULL,10);assert(test_page==4096 || test_page==16384);
 long native=sysconf(_SC_PAGESIZE);model=test_page!=native;
 printf("MODE host=%ld requested=%ld %s\n",native,test_page,model?"MODEL mprotect (not kernel validation)":"NATIVE mmap/mprotect");
 semantics();failures();residency();puts("address_space_failure PASS");return 0;
}
