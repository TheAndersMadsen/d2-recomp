/* Authored benign contract regressions; no game bytes.
 * Link with emitted contracts.c, dispatch.c and address_space.c, -pthread -lm.
 * Reuse the standalone dispatcher test's synthetic PE and TEB doubles. */
#define main frozen_baseline_main
#include "../../runtime/src/dispatch_test.c"
#undef main
#include <pthread.h>
extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;
static unsigned cases;
static uint32_t counted_calls;
static uint32_t counted(d2r_cpu *c, const uint32_t *a) {
    CHECK(d2r_current_cpu() == c);
    counted_calls++;
    return a[0] + a[1] + a[2];
}
static void attempt(d2r_cpu *c, uint32_t target, int pop, const char *label) {
    uint32_t s = D2R_MAIN_ESP - 128;
    uint32_t words[] = {0xcafe0123, 0x401234, 11, 22, 33, 0xfeed5678};
    for (unsigned i=0;i<6;i++) d2r_store32(c->mem,s-4+4*i,words[i],0);
    d2r_reg_put(c,D2R_REG_ESP,4,s);
    d2r_reg_put(c,D2R_REG_EIP,4,0x409999);
    d2r_reg_put(c,D2R_REG_EBX,4,0xbaaabbbb);
    ntraps=0;
    d2r_dispatch(c,target,0x401000);
    CHECK(ntraps == (pop < 0 ? 1 : 0));
    CHECK(esp_of(c) == s + (pop < 0 ? 0 : 4u+(uint32_t)pop));
    CHECK(d2r_reg_get(c,D2R_REG_EIP,4) == (pop < 0 ? 0x409999u : 0x401234u));
    CHECK(d2r_reg_get(c,D2R_REG_EBX,4) == 0xbaaabbbb);
    for (unsigned i=0;i<6;i++) CHECK(d2r_load32(c->mem,s-4+4*i,0)==words[i]);
    CHECK(d2r_current_cpu()==NULL);
    printf("CASE %s: traps=%d esp_delta=%u eax=%u\n",label,ntraps,esp_of(c)-s,(unsigned)d2r_reg_get(c,D2R_REG_EAX,4));
    cases++;
}
struct worker { d2r_teb teb; uint32_t code; int restored; };
static void *worker_entry(void *arg) {
    struct worker *w=arg;
    d2r_teb_install(&w->teb);
    w->code=d2r_thread_entry_hook(0x401300,0x1234);
    w->restored=d2r_current_cpu()==NULL;
    d2r_teb_install(NULL);
    return NULL;
}
int main(int argc,char **argv) {
    if(argc>1 && !strcmp(argv[1],"baseline")) return frozen_baseline_main();
    d2r_cpu_set_trap(count_trap,NULL);
    d2r_pe_reset_thunk_region();
    d2r_memory *mem=d2r_mem_reserve(); CHECK(mem);
    d2r_pe_image *img=NULL;
    uint32_t len=build_pe();
    memset(pe+0x792,0,14);memcpy(pe+0x792,"HeapCreate",11);
    CHECK(d2r_pe_load(mem,pe,len,0,&img)==0);
    if(!img) return 1;
    d2r_dispatch_init(mem,targets,sizeof targets/sizeof targets[0]);
    CHECK(d2r_dispatch_add_image(img)==0);
    d2r_cpu c; CHECK(d2r_thread_setup_main(&c,mem)==0);
    d2r_dispatch_set_contracts(g_d2r_import_contracts,g_d2r_import_contract_count);
    uint32_t mul=d2r_load32(mem,IAT_K32+4,0),tick=d2r_load32(mem,IAT_K32,0);
    CHECK(d2r_register_shim("kernel32.DLL","HeapCreate",counted,3,D2R_CONV_STDCALL)==0);
    attempt(&c,mul,12,"generated_stdcall_12"); CHECK(counted_calls==1);
    CHECK(d2r_reg_get(&c,D2R_REG_EAX,4)==66);
    CHECK(d2r_register_shim("USER32.dll","wsprintfA",shim_ticks,2,D2R_CONV_CDECL)==0);
    attempt(&c,d2r_load32(mem,IAT_U32,0),0,"generated_cdecl_caller_cleanup");
    CHECK(d2r_register_shim_ordinal("WS2_32.dll",9,shim_htons,1,D2R_CONV_STDCALL)==0);
    attempt(&c,d2r_load32(mem,IAT_WS2,0),4,"generated_ordinal_9");
    attempt(&c,d2r_load32(mem,IAT_K32+8,0),-1,"verified_contract_without_adapter");
    CHECK(strstr(last_trap,"no registered shim"));
    CHECK(d2r_register_shim("kernel32.dll","GetTickCount",shim_ticks,0,D2R_CONV_STDCALL)==0);
    attempt(&c,tick,0,"prime_cached_registration");
    CHECK(d2r_register_shim("kernel32.dll","GetTickCount",shim_ticks2,0,D2R_CONV_STDCALL)==0);
    attempt(&c,tick,0,"replacement_invalidates_cache"); CHECK(d2r_reg_get(&c,D2R_REG_EAX,4)==5678);
    d2r_reg_put(&c,D2R_REG_ESP,4,D2R_MAIN_ESP);
    ntraps=0;CHECK(d2r_call_guest(&c,0x401200,NULL,0)==5678);CHECK(!ntraps);CHECK(esp_of(&c)==D2R_MAIN_ESP);
    puts("CASE generated_contract_tail_jump: PASS");cases++;
    d2r_import_contract k={"kernel32.dll","HeapCreate",0,D2R_CONTRACT_UNKNOWN,-1};
    d2r_dispatch_set_contracts(&k,1);
    attempt(&c,mul,-1,"unknown_rejects_previously_cached_binding");
    CHECK(strstr(last_trap,"unverified calling convention (contract unknown)"));
    attempt(&c,tick,-1,"missing_contract_rejected");
    k.conv=D2R_CONTRACT_STDCALL;k.stack_bytes=8;d2r_dispatch_set_contracts(&k,1);
    attempt(&c,mul,-1,"wrong_stack_bytes_rejected");
    k.stack_bytes=-1;d2r_dispatch_set_contracts(&k,1);
    attempt(&c,mul,-1,"negative_stdcall_bytes_rejected");
    k.stack_bytes=10;d2r_dispatch_set_contracts(&k,1);
    attempt(&c,mul,-1,"unaligned_stdcall_bytes_rejected");
    k.conv=D2R_CONTRACT_CDECL;k.stack_bytes=12;d2r_dispatch_set_contracts(&k,1);
    attempt(&c,mul,-1,"cdecl_stdcall_mismatch_rejected");
    k.conv=255;d2r_dispatch_set_contracts(&k,1);
    attempt(&c,mul,-1,"invalid_enum_255_rejected");
    CHECK(strstr(last_trap,"invalid calling convention (contract 255)"));
    CHECK(counted_calls==1);
    d2r_dispatch_set_contracts(g_d2r_import_contracts,g_d2r_import_contract_count);
    attempt(&c,mul,12,"restored_catalogue_rebinds");
    attempt(&c,mul+1,-1,"unaligned_thunk_rejected");
    d2r_shim_reset();attempt(&c,mul,-1,"reset_rejects_stale_binding");
    CHECK(d2r_register_shim("kernel32.dll","HeapCreate",counted,3,D2R_CONV_STDCALL)==0);
    attempt(&c,mul,12,"reregister_after_reset");
    CHECK(d2r_register_shim_ordinal("WS2_32.dll",9,shim_htons,1,D2R_CONV_STDCALL)==0);
    struct worker w[2]={0};pthread_t th[2];
    for(unsigned i=0;i<2;i++) {
        uint32_t b=0x10000000+i*0x10000;
        CHECK(d2r_mem_map(mem,b,0x10000,D2R_PROT_READ|D2R_PROT_WRITE)==0);
        w[i].teb.self=0x7ffd4000-i*0x1000;
        w[i].teb.stack_limit=b;w[i].teb.stack_base=b+0x10000;
    }
    /* Freeze registries/maps before both threads begin; join before reset. */
    for(unsigned i=0;i<2;i++) CHECK(pthread_create(&th[i],NULL,worker_entry,&w[i])==0);
    for(unsigned i=0;i<2;i++) {CHECK(pthread_join(th[i],NULL)==0);CHECK(w[i].code==0x3413);CHECK(w[i].restored);}
    CHECK(d2r_current_cpu()==NULL);
    puts("CASE frozen_registry_two_thread_return_and_tls: PASS");cases++;
    d2r_dispatch_set_contracts(NULL,0);d2r_shim_reset();
    d2r_pe_destroy(img);d2r_set_unresolved_hook(NULL);d2r_set_targets(NULL,0);d2r_mem_destroy(mem);
    printf("RESULT cases=%u failures=%d known_defects=0\n",cases,failures);
    return failures?1:0;
}
