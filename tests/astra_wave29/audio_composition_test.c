/* Authored composition fixture, not production ABI or media acceptance.
 * Real dispatch/COM/gfx/Bink binding; explicit synchronous output and codec
 * contract backends. See docs/fleet/AUDIO_COMPOSITION.md. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dsound_adapters.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "game_audio_binding.h"
#include "cine_binding.h"
#include "d2r/d2gfx_driver.h"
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
                                const char *dll, const char *first, const char *second) {
    /* Two authored named imports in an inert read/write section.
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
    put32(pe + 0x280, 0x10c0); put32(pe + 0x284, 0x1100);
    put32(pe + 0x2a0, 0x10c0); put32(pe + 0x2a4, 0x1100);
    CHECK(strlen(first)<60 && strlen(second)<60);
    strcpy((char *)pe+0x2c2,first);
    strcpy((char *)pe+0x302,second);
    d2r_pe_image *image = NULL;
    CHECK(d2r_pe_load(mem, pe, sizeof pe, base, &image) == 0);
    CHECK(image != NULL);
    CHECK(d2r_dispatch_add_image(image) == 0);
    return image;
}

static unsigned sentinel_calls, game_calls;
static uint32_t sentinel(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a; ++sentinel_calls; return 0x1234;
}
static void game_target(d2r_cpu *c) {
    ++game_calls;
    uint32_t esp=(uint32_t)d2r_reg_get(c,D2R_REG_ESP,4);
    d2r_reg_put(c,D2R_REG_EIP,4,rd(esp));
    d2r_reg_put(c,D2R_REG_ESP,4,esp+4);
    d2r_reg_put(c,D2R_REG_EAX,4,0x5678);
}
#define CINE 0x42000000u
static const uint8_t movie[]={'a','u','t','h','o','r','e','d'};
static const uint8_t *retained;
static unsigned movie_opens, movie_closes, output_closes;
static int arena_alive;
static int backend_open(void *ctx, const uint8_t *bytes, size_t size,
                        void **session, d2r_cine_binding_info *info) {
    CHECK(ctx==&movie_opens);
    CHECK(size==sizeof movie && !memcmp(bytes,movie,size));
    CHECK(!*session && info->total_frames==0 &&
          info->header_dimension_mode==UINT32_MAX);
    retained=bytes; ++movie_opens; *session=&movie_opens;
    /* Authored positive contract values, not a claim these bytes are Bink. */
    *info=(d2r_cine_binding_info){320,200,19,0};
    return 0;
}
static void backend_close(void *ctx, void *session) {
    CHECK(ctx==&movie_opens && session==ctx && retained);
    CHECK(arena_alive && !memcmp(retained,movie,sizeof movie));
    retained=NULL; ++movie_closes;
}
static d2r_dsound_output_render_fn render;
static void *render_user;
static void sample_output(void) {
    float pcm[8];
    CHECK(render!=NULL); render(render_user,pcm,4);
    for (unsigned i=0;i<8;++i)
        CHECK(isfinite(pcm[i]) && fabsf(pcm[i]-(i%2 ? -0.25f : 0.125f))<0.000001f);
}
static void *output_open(void *ctx, d2r_dsound_output_render_fn fn, void *user) {
    CHECK(ctx==&output_closes && !render);
    render=fn; render_user=user; return ctx;
}
static int output_start(void *ctx, void *stream) {
    CHECK(ctx==stream); sample_output(); return 0;
}
static void output_close(void *ctx, void *stream) {
    CHECK(ctx==&output_closes && stream==ctx && arena_alive);
    CHECK(d2r_mem_is_mapped(mem,D2R_DSOUND_REGION,4096));
    CHECK(rd(DATA+512)==0xabcdef01);
    /* Last synchronous callback must still have the playing buffer. */
    sample_output(); render=NULL; render_user=NULL; ++output_closes;
}
static void audio_targets_present(void) {
    uint32_t n;
    const d2r_target *audio=d2r_dsound_targets(&n);
    for (uint32_t i=0;i<n;++i) {
        const d2r_target *found=d2r_find_target(audio[i].addr);
        CHECK(found && found->fn==audio[i].fn);
    }
}
static void unrelated(uint32_t bink_setup, uint32_t ddraw, uint32_t other) {
    uint32_t sound[]={0,0}, create[]={0,OUT+32,0};
    CHECK(invoke(bink_setup,sound,2)==0);
    wr(OUT+32,0xfeed);
    CHECK(invoke(ddraw,create,3)==D2R_AUDIO_DDERR_NODIRECTDRAWSUPPORT);
    CHECK(rd(OUT+32)==0);
    CHECK(invoke(other,NULL,0)==0x1234);
    CHECK(invoke(0x403000,NULL,0)==0x5678);
}
int main(int argc, char **argv) {
    int wrong_base=argc==2 && !strcmp(argv[1],"--wrong-gfx-base");
    CHECK(argc==1 || wrong_base);
    mem=d2r_mem_reserve(); CHECK(mem); arena_alive=1;
    CHECK(d2r_mem_map(mem,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    CHECK(d2r_mem_map(mem,D2R_D2GFX_MODE_TABLE&~4095u,4096,
                      D2R_PROT_READ|D2R_PROT_WRITE)==0);
    for (unsigned i=0;i<D2R_D2GFX_MODE_COUNT;++i)
        wr(D2R_D2GFX_MODE_TABLE+4*i,0x11000000+4*i);
    wr(DATA+512,0xabcdef01);
    d2r_target base={0x403000,game_target}, *merged=NULL;
    uint32_t count=0, an;
    const d2r_target *audio=d2r_dsound_targets(&an);
    /* Concrete audio address collision: rejected without publishing outputs. */
    uint32_t untouched=0x55;
    CHECK(d2r_game_audio_merge_targets(audio,an,&merged,&untouched)==-1);
    CHECK(!merged && untouched==0x55);
    CHECK(d2r_game_audio_merge_targets(&base,1,&merged,&count)==0);
    CHECK(count==an+1);
    d2r_dispatch_init(mem,merged,count);
    CHECK(d2r_thread_setup_main(&cpu,mem)==0);
    CHECK(d2r_pe_thunk_count(load_image(mem,0x500000,"dsound.dll",
          "DirectSoundCreate","DirectSoundEnumerateA"))==2);
    CHECK(d2r_pe_thunk_count(load_image(mem,0x600000,"binkw32.dll",
          "_BinkOpen@8","_BinkClose@4"))==2);
    CHECK(d2r_pe_thunk_count(load_image(mem,0x800000,"binkw32.dll",
          "_BinkSetSoundSystem@8","_BinkWait@4"))==2);
    CHECK(d2r_pe_thunk_count(load_image(mem,0x900000,"ddraw.dll",
          "DirectDrawCreate","DirectDrawEnumerateA"))==2);
    CHECK(d2r_pe_thunk_count(load_image(mem,0xa00000,"authored.dll",
          "Sentinel","Unused"))==2);
    uint32_t create=rd(0x5010a0), bopen=rd(0x6010a0), bclose=rd(0x6010a4);
    uint32_t setup=rd(0x8010a0), draw=rd(0x9010a0), other=rd(0xa010a0);
    CHECK(d2r_register_audio_stubs()==0);
    CHECK(d2r_register_shim("authored.dll","Sentinel",sentinel,0,D2R_CONV_STDCALL)==0);
    CHECK(d2r_register_shim("dsound.dll","DirectSoundCreate",sentinel,3,D2R_CONV_STDCALL)==0);
    uint32_t args[]={0,OUT,0};
    CHECK(invoke(create,args,3)==0x1234);
    unrelated(setup,draw,other); /* Populate real dispatch import cache. */
    char dir[1024], path[1100];
    const char *tmp=getenv("TMPDIR");
    int len=snprintf(dir,sizeof dir,"%s/d2r-audio-composition-XXXXXX",tmp ? tmp : "/tmp");
    CHECK(len>0 && (size_t)len<sizeof dir);
    CHECK(mkdtemp(dir)!=NULL);
    CHECK(snprintf(path,sizeof path,"%s/movie",dir)>0);
    FILE *f=fopen(path,"wb"); CHECK(f);
    CHECK(fwrite(movie,1,sizeof movie,f)==sizeof movie); CHECK(fclose(f)==0);
    d2r_file_set_root(dir);
    uint32_t file=d2r_CreateFileA("movie",D2R_GENERIC_READ,0,D2R_OPEN_EXISTING,0);
    CHECK(file!=D2R_INVALID_HANDLE);
    d2r_cine_binding_backend backend={&movie_opens,backend_open,backend_close};
    d2r_cine_binding *cine=d2r_cine_binding_create(mem,CINE,4,64,&backend);
    CHECK(cine);
    d2r_bink_lifecycle cb=d2r_cine_binding_callbacks(cine);
    CHECK(d2r_audio_set_bink_lifecycle(&cb)==0);
    uint32_t ba[]={file,0x00800000};
    uint32_t object=invoke(bopen,ba,2); CHECK(object==CINE);
    CHECK(rd(object)==320 && rd(object+4)==200 && rd(object+8)==19 && rd(object+12)==1);
    d2r_game_audio_binding *binding=d2r_game_audio_init(mem,D2R_DSOUND_MIX);
    CHECK(binding);
    CHECK(d2r_game_audio_register(binding,D2R_GAME_AUDIO_REGISTRATION_UNDECIDED)==-1);
    CHECK(invoke(create,args,3)==0x1234);
    CHECK(d2r_game_audio_register(binding,D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)==0);
    CHECK(invoke(create,args,3)==0);
    uint32_t dev=rd(OUT), buffer=make_buffer(dev);
    const int16_t pcm[]={4096,-8192,4096,-8192,4096,-8192,4096,-8192};
    spans lock=lock_at(buffer,0,16); write_spans(lock,pcm); unlock(buffer,lock); play(buffer,1);
    audio_targets_present(); unrelated(setup,draw,other);
    CHECK(d2r_d2gfx_install(mem,wrong_base ? &base : merged,
          wrong_base ? 1 : count,D2R_D2GFX_MODES_DEFAULT)==2);
    audio_targets_present(); /* --wrong-gfx-base must fail HERE. */
    CHECK(invoke(rd(D2R_D2GFX_TABLE_VA),NULL,0)==1);
    d2r_d2gfx_info gi; d2r_d2gfx_get_info(&gi);
    CHECK(gi.installed && gi.slot_calls[0]==1);
    CHECK(com(dev,1,NULL,0)==3); CHECK(com(dev,2,NULL,0)==2);
    unrelated(setup,draw,other);
    /* A gfx collision must not replace the already working composition. */
    d2r_target collision={D2R_D2GFX_CODE_VA,game_target};
    CHECK(d2r_d2gfx_install(mem,&collision,1,D2R_D2GFX_MODES_DEFAULT)==-1);
    audio_targets_present();
    CHECK(invoke(rd(D2R_D2GFX_TABLE_VA),NULL,0)==1);
    CHECK(rd(D2R_D2GFX_MODE_TABLE+4)==D2R_D2GFX_TABLE_VA);
    /* Cached Bink imports must still use the same callbacks after real audio. */
    invoke(bclose,&object,1); CHECK(movie_closes==1 && !retained);
    CHECK(d2r_GetFileType(file)==1);
    CHECK(d2r_SetFilePointer(file,0,NULL,D2R_FILE_BEGIN)==0);
    object=invoke(bopen,ba,2); CHECK(object==CINE+4096 && movie_opens==2);
    const d2r_dsound_output_hooks hooks={output_open,output_start,output_close};
    CHECK(d2r_game_audio_attach(binding,&hooks,&output_closes)==0);
    d2r_d2gfx_uninstall(mem);
    audio_targets_present();
    CHECK(!d2r_find_target(D2R_D2GFX_CODE_VA));
    for (unsigned i=0;i<D2R_D2GFX_MODE_COUNT;++i)
        CHECK(rd(D2R_D2GFX_MODE_TABLE+4*i)==0x11000000+4*i);
    CHECK(com(dev,1,NULL,0)==3); CHECK(com(dev,2,NULL,0)==2);
    unrelated(setup,draw,other);
    d2r_game_audio_close(&binding);
    CHECK(!binding && output_closes==1 && !render);
    CHECK(d2r_mem_is_free(mem,D2R_DSOUND_REGION,4096));
    /* Audio close neither resets the import registry nor retires Bink. */
    unrelated(setup,draw,other);
    invoke(bclose,&object,1); CHECK(movie_closes==2 && !retained);
    CHECK(d2r_audio_set_bink_lifecycle(NULL)==0);
    CHECK(d2r_cine_binding_destroy(cine)==0);
    CHECK(d2r_mem_is_free(mem,CINE,4*4096));
    CHECK(d2r_CloseHandle(file));
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); free(merged);
    memset(&cpu,0,sizeof cpu);
    CHECK(output_closes==1 && movie_closes==2);
    CHECK(d2r_mem_destroy(mem)==0); mem=NULL; arena_alive=0;
    d2r_registry_reset();
    CHECK(unlink(path)==0 && rmdir(dir)==0);
    CHECK(game_calls==5 && sentinel_calls==7);
    printf("audio composition: PASS real dispatch, cached import retention, Bink lifecycle, gfx union/collision/uninstall, PCM and output-before-arena (%u checks)\n",checks);
    return 0;
}
