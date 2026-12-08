/* Authored PCM only. Link with --wrap=SDL_PutAudioStreamData for the SDL
 * submission oracle; see docs/fleet/AUDIO_INTEGRATION_GAPS.md for the recipe. */
#include "d2r/dsound_adapters.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "apple_audio.h"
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
static void seek(uint32_t b, uint32_t bytes) { CHECK(com(b,13,&bytes,1)==0); }
static void play(uint32_t b, uint32_t loop) {
    uint32_t a[]={0,0,loop}; CHECK(com(b,12,a,3)==0);
}
static uint32_t position(uint32_t b) {
    uint32_t a[]={OUT+32,OUT+36}; CHECK(com(b,4,a,2)==0); return rd(OUT+32);
}
static uint32_t status(uint32_t b) {
    uint32_t a=OUT+40; CHECK(com(b,9,&a,1)==0); return rd(a);
}
static void stop(uint32_t b) { CHECK(com(b,18,NULL,0)==0); }
static void drop(uint32_t b) { CHECK(com(b,2,NULL,0)==0); }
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
typedef struct capture {
    d2r_dsound_output_render_fn render;
    void *user;
    unsigned starts, closes;
    int active;
} capture;
static void *capture_open(void *user, d2r_dsound_output_render_fn render, void *ctx) {
    capture *c=user; c->render=render; c->user=ctx; return c;
}
static int capture_start(void *user, void *stream) {
    capture *c=user; CHECK(stream==c); c->active=1; ++c->starts; return 0;
}
static void capture_close(void *user, void *stream) {
    capture *c=user; CHECK(stream==c); c->active=0; ++c->closes;
}
static const d2r_dsound_output_hooks capture_hooks={capture_open,capture_start,capture_close};
/* Independent integer sample oracle, including both distinct stereo channels.
 * 513 frames crosses two adapter CHUNK boundaries and circular-buffer wraps. */
static void expect(capture *c, const int16_t *pcm, unsigned period,
                   unsigned offset, unsigned frames) {
    float out[1026]; CHECK(frames<=513 && c->active);
    for (unsigned i=0; i<frames*2; ++i) out[i]=NAN;
    c->render(c->user,out,frames);
    for (unsigned i=0; i<frames; ++i)
        for (unsigned ch=0; ch<2; ++ch) {
            float want=pcm ? pcm[((offset+i)%period)*2+ch]/32768.0f : 0;
            CHECK(isfinite(out[2*i+ch]) && fabsf(out[2*i+ch]-want)<0.000001f);
        }
}
static _Atomic unsigned submitted, bad_samples, failed_puts;
bool SDLCALL __real_SDL_PutAudioStreamData(SDL_AudioStream *, const void *, int);
bool SDLCALL __wrap_SDL_PutAudioStreamData(SDL_AudioStream *s, const void *data, int len) {
    const float *p=data;
    if (len<=0 || len%(2*(int)sizeof(float))) atomic_fetch_add(&bad_samples,1);
    else {
        for (int i=0; i<len/(int)sizeof(float); ++i) {
            float want=(i%2) ? -0.25f : 0.125f;
            if (!isfinite(p[i]) || fabsf(p[i]-want)>0.000001f)
                atomic_fetch_add(&bad_samples,1);
        }
    }
    bool ok=__real_SDL_PutAudioStreamData(s,data,len);
    if (!ok) atomic_fetch_add(&failed_puts,1);
    atomic_fetch_add(&submitted,1);
    return ok;
}
int main(void) {
    mem=d2r_mem_reserve(); CHECK(mem!=NULL);
    CHECK(d2r_mem_map(mem,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    uint32_t n; const d2r_target *targets=d2r_dsound_targets(&n);
    d2r_dispatch_init(mem,targets,n); CHECK(d2r_thread_setup_main(&cpu,mem)==0);
    CHECK(d2r_dsound_init(mem,D2R_DSOUND_MIX)==0);
    CHECK(d2r_register_dsound_adapters()==0);
    uint32_t args[]={0,OUT,0}; CHECK(invoke(D2R_DSOUND_CREATE_VA,args,3)==0);
    uint32_t dev=rd(OUT), b=make_buffer(dev);
    const int16_t original[]={4096,-8192,8192,-4096,12288,-16384,16384,-12288};
    spans s=lock_at(b,0,16); CHECK(s.p[1]==16 && s.p[2]==0 && s.p[3]==0);
    write_spans(s,original); unlock(b,s);
    capture c={0}; CHECK(d2r_dsound_output_open(&capture_hooks,&c)==0);
    play(b,1); expect(&c,original,4,0,513); CHECK(position(b)==4 && status(b)==5);

    /* Wrapped live refill writes frame 3 then frame 0. Uncommitted writes
     * must remain inaudible; failed Unlock must not publish or lose the lock. */
    s=lock_at(b,12,8); CHECK(s.p[1]==4 && s.p[3]==4);
    const int16_t patch[]={-4096,8192,-8192,4096}; write_spans(s,patch);
    expect(&c,original,4,1,4);
    spans invalid=s; invalid.p[1]+=2;
    CHECK(com(b,19,invalid.p,4)==0x80070057u);
    expect(&c,original,4,1,4); unlock(b,s);
    const int16_t updated[]={-8192,4096,8192,-4096,12288,-16384,-4096,8192};
    expect(&c,updated,4,1,7); CHECK(position(b)==0);
    expect(&c,updated,4,0,1); stop(b); CHECK(position(b)==4 && status(b)==0);
    expect(&c,NULL,1,0,513); CHECK(position(b)==4);
    play(b,1); expect(&c,updated,4,1,3); CHECK(position(b)==0);
    d2r_dsound_set_paused(1); expect(&c,NULL,1,0,17); CHECK(position(b)==0);
    d2r_dsound_set_paused(0); expect(&c,updated,4,0,1);

    stop(b); seek(b,12); play(b,0);
    expect(&c,updated,4,3,1); expect(&c,NULL,1,0,7);
    CHECK(position(b)==0 && status(b)==0);
    uint32_t dup_args[]={b,OUT}; CHECK(com(dev,5,dup_args,2)==0);
    uint32_t dup=rd(OUT);
    /* Publishing via one COM buffer is visible to its storage-sharing peer. */
    s=lock_at(b,0,16); write_spans(s,original); unlock(b,s);
    drop(b); play(dup,1); expect(&c,original,4,0,513);
    CHECK(position(dup)==4); drop(dup); expect(&c,NULL,1,0,513);
    d2r_dsound_output_close(); CHECK(c.starts==1 && c.closes==1);
    d2r_dsound_output_close(); CHECK(c.closes==1);
    puts("audio integration: PASS guest refill/Unlock isolation, wrap/chunks, stop/resume, pause, one-shot, duplicate/release");

    /* Real Apple wrapper -> real SDL backend -> wrapped submission -> real
     * dummy stream. Constant PCM makes the oracle independent of scheduling. */
    b=make_buffer(dev);
    const int16_t constant[]={4096,-8192,4096,-8192,4096,-8192,4096,-8192};
    s=lock_at(b,0,16); write_spans(s,constant); unlock(b,s); play(b,1);
    CHECK(SDL_setenv_unsafe("SDL_AUDIO_DRIVER","dummy",1)==0);
    CHECK(d2r_sdl_audio_init()==0);
    CHECK(d2r_dsound_output_open(d2r_apple_audio_sdl_hooks(),NULL)==0);
    Uint64 deadline=SDL_GetTicks()+3000;
    while (atomic_load(&submitted)<2 && SDL_GetTicks()<deadline) SDL_Delay(1);
    /* close joins callbacks while the adapter, PCM and arena remain alive. */
    d2r_dsound_output_close();
    CHECK(atomic_load(&submitted)>=2);
    CHECK(atomic_load(&bad_samples)==0 && atomic_load(&failed_puts)==0);
    d2r_sdl_audio_quit(); drop(b); drop(dev);
    d2r_dsound_shutdown(); d2r_teb_install(NULL); d2r_dispatch_shutdown();
    memset(&cpu,0,sizeof cpu); CHECK(d2r_mem_destroy(mem)==0);
    printf("audio integration: PASS SDL dummy exact stereo submissions (%u blocks), %u checks\n",
           atomic_load(&submitted),checks);
    return 0;
}
