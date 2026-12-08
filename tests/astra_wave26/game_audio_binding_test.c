/* Authored PCM/PE fixture; actual runtime + SDL dummy. See fleet report. */
#include "d2r/dsound_adapters.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "game_audio_binding.h"
#include "sdl_audio.h"
#include <math.h>
#include <stdatomic.h>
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
    /* One inert read/write section; named DirectSoundCreate and ordinal 1 imports.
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
    put32(pe + 0x280, 0x10c0); put32(pe + 0x284, 0x80000001);
    put32(pe + 0x2a0, 0x10c0); put32(pe + 0x2a4, 0x80000001);
    memcpy(pe + 0x2c2, "DirectSoundCreate", 18);
    d2r_pe_image *image = NULL;
    CHECK(d2r_pe_load(mem, pe, sizeof pe, base, &image) == 0);
    CHECK(image != NULL);
    CHECK(d2r_dispatch_add_image(image) == 0);
    return image;
}

static unsigned sentinel_calls;
static uint32_t sentinel(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a; ++sentinel_calls; return 0x1234;
}
static void game_target(d2r_cpu *c) { (void)c; }
static _Atomic unsigned submitted, bad_samples;
static int fail_start;
bool SDLCALL __real_SDL_PutAudioStreamData(SDL_AudioStream *, const void *, int);
bool SDLCALL __real_SDL_ResumeAudioStreamDevice(SDL_AudioStream *);
bool SDLCALL __wrap_SDL_ResumeAudioStreamDevice(SDL_AudioStream *s) {
    if (fail_start) return false;
    return __real_SDL_ResumeAudioStreamDevice(s);
}
bool SDLCALL __wrap_SDL_PutAudioStreamData(SDL_AudioStream *s, const void *data, int len) {
    const float *p=data;
    if (len<=0 || len%8) atomic_fetch_add(&bad_samples,1);
    for (int i=0; i<len/(int)sizeof(float); ++i)
        if (!isfinite(p[i]) || fabsf(p[i]-(i%2 ? -0.25f : 0.125f))>0.000001f)
            atomic_fetch_add(&bad_samples,1);
    bool ok=__real_SDL_PutAudioStreamData(s,data,len);
    if (!ok) atomic_fetch_add(&bad_samples,1);
    atomic_fetch_add(&submitted,1);
    return ok;
}
static void merge_test(void) {
    d2r_target base[]={{0x401000,game_target},{0xf0000000,game_target}};
    d2r_target *merged=NULL; uint32_t n=99, an;
    const d2r_target *audio=d2r_dsound_targets(&an);
    CHECK(d2r_game_audio_merge_targets(base,2,&merged,&n)==0);
    CHECK(n==an+2 && merged[0].fn==game_target && merged[n-1].addr==base[1].addr);
    for (uint32_t i=1;i<n;++i) CHECK(merged[i-1].addr<merged[i].addr);
    free(merged); merged=NULL; n=99;
    CHECK(d2r_game_audio_merge_targets(audio,an,&merged,&n)==-1);
    CHECK(merged==NULL && n==99);
    d2r_target bad[]={base[1],base[0]};
    CHECK(d2r_game_audio_merge_targets(bad,2,&merged,&n)==-1);
    CHECK(d2r_game_audio_merge_targets(NULL,1,&merged,&n)==-1);
}
static void cycle(unsigned cycle) {
    atomic_store(&submitted,0); atomic_store(&bad_samples,0);
    mem=d2r_mem_reserve(); CHECK(mem);
    CHECK(d2r_mem_map(mem,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    d2r_target base={0x401000,game_target}, *merged=NULL; uint32_t count;
    CHECK(d2r_game_audio_merge_targets(&base,1,&merged,&count)==0);
    d2r_dispatch_init(mem,merged,count);
    CHECK(d2r_find_target(base.addr)->fn==game_target);
    CHECK(d2r_thread_setup_main(&cpu,mem)==0);
    d2r_pe_image *img=load_image(mem,0x400000,"dsound.dll");
    CHECK(d2r_pe_thunk_count(img)==2);
    CHECK(d2r_register_shim("dsound.dll","DirectSoundCreate",sentinel,3,D2R_CONV_STDCALL)==0);
    CHECK(d2r_register_shim_ordinal("dsound.dll",1,sentinel,3,D2R_CONV_STDCALL)==0);
    uint32_t args[]={0,OUT,0};
    uint32_t named=rd(0x4010a0), ordinal=rd(0x4010a4);
    CHECK(invoke(named,args,3)==0x1234); CHECK(invoke(ordinal,args,3)==0x1234);
    d2r_game_audio_binding *b=d2r_game_audio_init(mem,D2R_DSOUND_MIX); CHECK(b);
    CHECK(d2r_game_audio_init(mem,D2R_DSOUND_MIX)==NULL);
    CHECK(d2r_game_audio_attach_sdl(b)==-1);
    CHECK(d2r_game_audio_register(b,D2R_GAME_AUDIO_REGISTRATION_UNDECIDED)==-1);
    CHECK(invoke(named,args,3)==0x1234); CHECK(invoke(ordinal,args,3)==0x1234);
    CHECK(d2r_game_audio_register(b,D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)==0);
    CHECK(d2r_game_audio_register(b,D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)==-1);
    CHECK(invoke(ordinal,args,3)==0); /* cached ordinal now uses real adapter */
    CHECK(invoke(named,args,3)==0);
    uint32_t dev=rd(OUT), buffer=make_buffer(dev);
    const int16_t pcm[]={4096,-8192,4096,-8192,4096,-8192,4096,-8192};
    spans lock=lock_at(buffer,0,16); write_spans(lock,pcm); unlock(buffer,lock); play(buffer,1);
    CHECK(d2r_game_audio_attach(b,NULL,NULL)==-1);
    /* Failed SDL start must destroy its stream and balance its SDL reference. */
    fail_start=1; CHECK(d2r_game_audio_attach_sdl(b)==-1); fail_start=0;
    CHECK(!!SDL_WasInit(SDL_INIT_AUDIO)==!!cycle);
    CHECK(d2r_game_audio_attach_sdl(b)==0);
    CHECK(d2r_game_audio_attach_sdl(b)==-1);
    Uint64 deadline=SDL_GetTicks()+3000;
    while (atomic_load(&submitted)<2 && SDL_GetTicks()<deadline) SDL_Delay(1);
    CHECK(atomic_load(&submitted)>=2);
    d2r_game_audio_detach(b); d2r_game_audio_detach(b);
    CHECK(!!SDL_WasInit(SDL_INIT_AUDIO)==!!cycle);
    CHECK(d2r_game_audio_attach_sdl(b)==0);
    /* Leave live COM buffers and playing PCM for close to retire. */
    d2r_game_audio_close(&b); CHECK(!b); d2r_game_audio_close(&b);
    unsigned closed_count=atomic_load(&submitted);
    CHECK(atomic_load(&bad_samples)==0);
    CHECK(!!SDL_WasInit(SDL_INIT_AUDIO)==!!cycle);
    CHECK(d2r_mem_is_free(mem,D2R_DSOUND_REGION,4096));
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); free(merged);
    memset(&cpu,0,sizeof cpu); CHECK(d2r_mem_destroy(mem)==0); mem=NULL;
    SDL_Delay(20); CHECK(atomic_load(&submitted)==closed_count);
}
static void nonmix_test(void) {
    mem=d2r_mem_reserve(); CHECK(mem);
    CHECK(d2r_mem_map(mem,D2R_DSOUND_REGION,4096,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    CHECK(d2r_game_audio_init(mem,D2R_DSOUND_MIX)==NULL);
    CHECK(d2r_mem_unmap(mem,D2R_DSOUND_REGION,4096)==0);
    CHECK(d2r_game_audio_init(mem,(d2r_dsound_mode)99)==NULL);
    for (int mode=D2R_DSOUND_SILENT;mode<=D2R_DSOUND_DISABLED;++mode) {
        d2r_game_audio_binding *b=d2r_game_audio_init(mem,(d2r_dsound_mode)mode);
        CHECK(b); CHECK(d2r_game_audio_register(b,D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)==0);
        CHECK(d2r_game_audio_attach_sdl(b)==-1);
        CHECK(!SDL_WasInit(SDL_INIT_AUDIO));
        d2r_game_audio_close(&b); CHECK(!b);
        CHECK(d2r_mem_is_free(mem,D2R_DSOUND_REGION,4096));
        d2r_dispatch_shutdown();
    }
    CHECK(d2r_mem_destroy(mem)==0); mem=NULL;
}
int main(void) {
    CHECK(SDL_setenv_unsafe("SDL_AUDIO_DRIVER","dummy",1)==0);
    merge_test(); nonmix_test();
    CHECK(d2r_game_audio_init(NULL,D2R_DSOUND_MIX)==NULL);
    cycle(0);
    CHECK(SDL_InitSubSystem(SDL_INIT_AUDIO)); cycle(1);
    CHECK(SDL_WasInit(SDL_INIT_AUDIO)); SDL_QuitSubSystem(SDL_INIT_AUDIO);
    CHECK(sentinel_calls==8);
    printf("game audio binding: PASS merge, explicit cached import precedence, SDL failure/retry, PCM, close/reopen, two arena cycles (%u checks)\n",checks);
    return 0;
}
