/* Authored ordinal -> generated catalogue -> real binding -> COM -> PCM.
 * No guest game code, physical output, or shutdown/quiescence acceptance.
 * Small PE/COM helpers adapted from the project's wave-29 authored fixture.
 * Link contracts.c emitted by the real build_game.emit_contracts().
 */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dsound_adapters.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "game_audio_binding.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/winshim.h"
#include <unistd.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DATA 0x10000000u
#define FMT (DATA + 128u)
#define OUT (DATA + 256u)
#define RET 0x00401000u
static d2r_cpu cpu;
static d2r_memory *mem;
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); \
} } while (0)
static void wr(uint32_t a, uint32_t v) { d2r_store32(mem,a,v,0); }
static uint32_t rd(uint32_t a) { return d2r_load32(mem,a,0); }
static uint32_t invoke(uint32_t target, const uint32_t *args, unsigned n) {
    uint32_t esp = D2R_MAIN_ESP - 4 * (n + 1);
    wr(esp,RET);
    for (unsigned i=0; i<n; ++i) wr(esp+4+4*i,args[i]);
    d2r_reg_put(&cpu,D2R_REG_ESP,4,esp);
    d2r_dispatch(&cpu,target,RET);
    CHECK(d2r_reg_get(&cpu,D2R_REG_ESP,4)==D2R_MAIN_ESP);
    CHECK(d2r_reg_get(&cpu,D2R_REG_EIP,4)==RET);
    return (uint32_t)d2r_reg_get(&cpu,D2R_REG_EAX,4);
}
static uint32_t com(uint32_t obj, unsigned slot, const uint32_t *args, unsigned n) {
    uint32_t all[8]={obj};
    CHECK(n<8);
    if (n) memcpy(all+1,args,n*sizeof *args);
    return invoke(rd(rd(obj)+4*slot),all,n+1);
}
static void play(uint32_t b, uint32_t loop) {
    uint32_t a[]={0,0,loop}; CHECK(com(b,12,a,3)==0);
}
/* Retain the returned lock tuple outside guest scratch overwritten by COM. */
typedef struct spans { uint32_t p[4]; } spans;
static spans lock_at(uint32_t b, uint32_t off, uint32_t bytes) {
    uint32_t a[]={off,bytes,OUT,OUT+4,OUT+8,OUT+12,0};
    CHECK(com(b,11,a,7)==0);
    spans s={{rd(OUT),rd(OUT+4),rd(OUT+8),rd(OUT+12)}}; return s;
}
static void write_spans(spans s, const int16_t *pcm) {
    unsigned k=0;
    for (unsigned part=0; part<4; part+=2)
        for (uint32_t j=0; j<s.p[part+1]; j+=2)
            d2r_store16(mem,s.p[part]+j,(uint16_t)pcm[k++],0);
}
static void unlock(uint32_t b, spans s) { CHECK(com(b,19,s.p,4)==0); }
static uint32_t make_buffer(uint32_t dev) {
    d2r_store16(mem,FMT,1,0); d2r_store16(mem,FMT+2,2,0);
    wr(FMT+4,48000); wr(FMT+8,192000);
    d2r_store16(mem,FMT+12,4,0); d2r_store16(mem,FMT+14,16,0);
    d2r_store16(mem,FMT+16,0,0);
    wr(DATA,20); wr(DATA+4,0xe0); wr(DATA+8,16); wr(DATA+12,0); wr(DATA+16,FMT);
    uint32_t a[]={DATA,OUT,0}; CHECK(com(dev,3,a,3)==0); return rd(OUT);
}
static void put16(unsigned char *p, unsigned n) {
    p[0] = (unsigned char)n; p[1] = (unsigned char)(n >> 8);
}
static void put32(unsigned char *p, uint32_t n) {
    put16(p, n); put16(p + 2, n >> 16);
}
static d2r_pe_image *load_image(d2r_memory *mem, uint32_t base,
                                const char *dll) {
    /* Two authored ordinal imports in an inert read/write section.
     * Preferred base equals requested base, so no relocation is needed. */
    unsigned char pe[0x600] = {0};
    pe[0] = 'M'; pe[1] = 'Z'; put32(pe + 0x3c, 0x80);
    pe[0x80] = 'P'; pe[0x81] = 'E';
    put16(pe + 0x84, 0x14c); put16(pe + 0x86, 1);
    put16(pe + 0x94, 224); put16(pe + 0x96, 0x2102);
    unsigned char *opt = pe + 0x98;
    put16(opt, 0x10b); put32(opt + 28, base);
    put32(opt + 32, 0x1000); put32(opt + 36, 0x200);
    put32(opt + 56, 0x2000); put32(opt + 60, 0x200);
    put32(opt + 92, 16); put32(opt + 104, 0x1000);
    put32(opt + 108, 40);
    unsigned char *section = pe + 0x178;
    memcpy(section, ".data", 5); put32(section + 8, 0x400);
    put32(section + 12, 0x1000); put32(section + 16, 0x400);
    put32(section + 20, 0x200); put32(section + 36, 0xc0000040);
    put32(pe + 0x200, 0x1080); put32(pe + 0x20c, 0x1060);
    put32(pe + 0x210, 0x10a0);
    CHECK(strlen(dll) < 32);
    strcpy((char *)pe + 0x260, dll);
    put32(pe + 0x280, 0x80000001); put32(pe + 0x284, 0x80000002);
    put32(pe + 0x2a0, 0x80000001); put32(pe + 0x2a4, 0x80000002);
    d2r_pe_image *image = NULL;
    CHECK(d2r_pe_load(mem, pe, sizeof pe, base, &image) == 0);
    CHECK(image != NULL);
    CHECK(d2r_dispatch_add_image(image) == 0);
    return image;
}

extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;
#define CALLBACK 0x403000u
static unsigned callbacks;
static void enum_callback(d2r_cpu *c) {
    CHECK(c == &cpu && d2r_current_cpu() == c);
    uint32_t esp = (uint32_t)d2r_reg_get(c,D2R_REG_ESP,4);
    CHECK(rd(esp+4)==0); /* default device GUID pointer */
    CHECK(d2r_mem_host_ptr(mem,rd(esp+8),1));
    CHECK(d2r_mem_host_ptr(mem,rd(esp+12),1));
    CHECK(rd(esp+16)==0xabc123);
    ++callbacks;
    d2r_reg_put(c,D2R_REG_EAX,4,0); /* stop enumeration after default device */
    d2r_reg_put(c,D2R_REG_EIP,4,rd(esp));
    d2r_reg_put(c,D2R_REG_ESP,4,esp+20); /* stdcall callback, four arguments */
}
static void sample(void) {
    float pcm[8];
    d2r_dsound_render(pcm,4); /* no output attached: one synchronous consumer */
    for (unsigned i=0;i<8;++i)
        CHECK(isfinite(pcm[i]) && fabsf(pcm[i]-(i%2 ? -0.25f : 0.125f))<0.000001f);
}
int main(int argc, char **argv) {
    int late=argc==2 && !strcmp(argv[1],"--late-stub");
    CHECK(argc==1 || late);
    mem=d2r_mem_reserve(); CHECK(mem);
    CHECK(d2r_mem_map(mem,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    d2r_target base={CALLBACK,enum_callback}, *merged=NULL;
    uint32_t count=0;
    CHECK(d2r_game_audio_merge_targets(&base,1,&merged,&count)==0);
    d2r_dispatch_init(mem,merged,count);
    CHECK(d2r_thread_setup_main(&cpu,mem)==0);
    d2r_pe_image *image=load_image(mem,0x500000,"DSOUND.dll");
    CHECK(d2r_pe_thunk_count(image)==2);
    d2r_dispatch_set_contracts(g_d2r_import_contracts,g_d2r_import_contract_count);
    unsigned matched=0;
    for (uint32_t i=0;i<g_d2r_import_contract_count;++i) {
        const d2r_import_contract *p=&g_d2r_import_contracts[i];
        if (strcmp(p->dll,"dsound.dll")) continue;
        CHECK(!p->name && p->ordinal>=1 && p->ordinal<=2);
        CHECK(p->conv==D2R_CONTRACT_STDCALL);
        CHECK(p->stack_bytes==(p->ordinal==1 ? 12 : 8)); ++matched;
    }
    CHECK(matched==2);
    uint32_t create=rd(0x5010a0), enumerate=rd(0x5010a4);
    uint32_t ca[]={0,OUT,0}, ea[]={CALLBACK,0xabc123};
    CHECK(d2r_register_audio_stubs()==0);
    CHECK(d2r_register_audio_stub_dsound_ordinals(1,2)==0);
    wr(OUT,0xdeadbeef);
    CHECK(invoke(create,ca,3)==D2R_AUDIO_DSERR_NODRIVER && rd(OUT)==0);
    CHECK(invoke(enumerate,ea,2)==D2R_AUDIO_DSERR_NODRIVER && callbacks==0);
    d2r_game_audio_binding *binding=d2r_game_audio_init(mem,D2R_DSOUND_MIX);
    CHECK(binding);
    CHECK(d2r_game_audio_register(binding,D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)==0);
    /* Broad lane does not register DSOUND ordinals; opt-in competitor does. */
    CHECK(d2r_register_audio_stubs()==0);
    if (late) CHECK(d2r_register_audio_stub_dsound_ordinals(1,2)==0);
    CHECK(invoke(enumerate,ea,2)==0 && callbacks==1);
    CHECK(invoke(create,ca,3)==0 && rd(OUT)!=0);
    uint32_t dev=rd(OUT), buffer=make_buffer(dev);
    const int16_t pcm[]={4096,-8192,4096,-8192,4096,-8192,4096,-8192};
    spans lock=lock_at(buffer,0,16); write_spans(lock,pcm); unlock(buffer,lock);
    play(buffer,1); sample();
    /* Real high-bit HRESULT and stdcall recovery with installed catalogue. */
    ca[2]=1; wr(OUT,0xdeadbeef);
    CHECK(invoke(create,ca,3)==0x80040110u && rd(OUT)==0);
    sample();
    CHECK(com(buffer,2,NULL,0)==0);
    CHECK(com(dev,2,NULL,0)==0);
    d2r_game_audio_close(&binding); CHECK(!binding);
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); free(merged);
    d2r_pe_destroy(image);
    CHECK(d2r_mem_destroy(mem)==0);
    printf("PASS audio activation: generated DSOUND ordinals, cached replacement, stdcall callback, real COM PCM, HRESULT (%u checks)\n",checks);
    return 0;
}
