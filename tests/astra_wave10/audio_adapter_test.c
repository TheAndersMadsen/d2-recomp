/* Synthetic guest COM calls only; no game bytes/assets. */
#include "d2r/dsound_adapters.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include <math.h>
#include <pthread.h>
#ifdef D2R_AUDIO_TEST_SDL
#include "sdl_audio.h"
#include <stdatomic.h>
static _Atomic unsigned sdl_frames, sdl_nonzero;
static d2r_dsound_output_render_fn sdl_target;
static void sdl_render(void *user,float *out,uint32_t frames) {
    sdl_target(user,out,frames);
    atomic_fetch_add(&sdl_frames,frames);
    for(uint32_t i=0;i<frames*2;++i)
        if(out[i]!=0)atomic_fetch_add(&sdl_nonzero,1);
}
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DATA 0x10000000u
#define DESC DATA
#define FMT (DATA+0x100u)
#define OUT (DATA+0x200u)
#define RET 0x00401000u
#define INVALID 0x80070057u
static d2r_cpu cpu;
static d2r_memory *mem;
static int failures, checks, enum_calls;
#define CHECK(x) do { ++checks; if (!(x)) {fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); ++failures;} } while(0)
static void wr(uint32_t a,uint32_t v) {d2r_store32(mem,a,v,0);}
static uint32_t rd(uint32_t a) {return d2r_load32(mem,a,0);}
static uint32_t invoke(uint32_t target,const uint32_t *a,unsigned n) {
    uint32_t top=D2R_MAIN_ESP, esp=top-4*(n+1);
    wr(esp,RET);
    for (unsigned i=0;i<n;++i) wr(esp+4+4*i,a[i]);
    d2r_reg_put(&cpu,D2R_REG_ESP,4,esp);
    d2r_dispatch(&cpu,target,RET);
    CHECK(d2r_reg_get(&cpu,D2R_REG_ESP,4)==top);
    CHECK(d2r_reg_get(&cpu,D2R_REG_EIP,4)==RET);
    return (uint32_t)d2r_reg_get(&cpu,D2R_REG_EAX,4);
}
static uint32_t com(uint32_t o,unsigned slot,const uint32_t *args,unsigned n) {
    uint32_t a[8]={o};
    if(n) memcpy(a+1,args,n*sizeof *args);
    return invoke(rd(rd(o)+4*slot),a,n+1);
}
static uint32_t one(uint32_t o,unsigned slot,uint32_t value) {return com(o,slot,&value,1);}
static void format(unsigned channels,unsigned bits,uint32_t rate) {
    d2r_store16(mem,FMT,1,0); d2r_store16(mem,FMT+2,(uint16_t)channels,0);
    wr(FMT+4,rate); wr(FMT+8,rate*channels*(bits/8));
    d2r_store16(mem,FMT+12,(uint16_t)(channels*(bits/8)),0);
    d2r_store16(mem,FMT+14,(uint16_t)bits,0); d2r_store16(mem,FMT+16,0,0);
}
static uint32_t device(void) {
    uint32_t args[]={0,OUT,0};
    CHECK(invoke(D2R_DSOUND_CREATE_VA,args,3)==0);
    CHECK(rd(OUT)!=0); return rd(OUT);
}
static uint32_t buffer(uint32_t dev,uint32_t bytes,uint32_t flags) {
    wr(DESC,20); wr(DESC+4,flags); wr(DESC+8,bytes); wr(DESC+12,0);
    wr(DESC+16,(flags&1)?0:FMT);
    uint32_t args[]={DESC,OUT,0};
    CHECK(com(dev,3,args,3)==0); CHECK(rd(OUT)!=0); return rd(OUT);
}
static uint32_t lock(uint32_t o,uint32_t offset,uint32_t bytes,uint32_t flags) {
    uint32_t args[]={offset,bytes,OUT,OUT+4,OUT+8,OUT+12,flags};
    return com(o,11,args,7);
}
static uint32_t unlock(uint32_t o) {
    uint32_t args[]={rd(OUT),rd(OUT+4),rd(OUT+8),rd(OUT+12)};
    return com(o,19,args,4);
}
static void fill(uint32_t o,const int16_t *samples,unsigned n) {
    CHECK(lock(o,0,n*2,0)==0);
    CHECK(rd(OUT+4)==n*2 && rd(OUT+8)==0 && rd(OUT+12)==0);
    uint32_t p=rd(OUT);
    for(unsigned i=0;i<n;++i) d2r_store16(mem,p+2*i,(uint16_t)samples[i],0);
    CHECK(unlock(o)==0);
}
static uint32_t play(uint32_t o,int loop) {
    uint32_t args[]={0,0,(uint32_t)loop}; return com(o,12,args,3);
}
static uint32_t position(uint32_t o) {
    uint32_t args[]={OUT+32,OUT+36}; CHECK(com(o,4,args,2)==0); return rd(OUT+32);
}
static uint32_t status(uint32_t o) {CHECK(one(o,9,OUT+40)==0);return rd(OUT+40);}
static void near(float a,float b) {CHECK(fabsf(a-b)<0.00002f);}
static void drop(uint32_t o) {CHECK(com(o,2,NULL,0)==0);}
static void enum_callback(d2r_cpu *c) {
    uint32_t esp=(uint32_t)d2r_reg_get(c,D2R_REG_ESP,4);
    CHECK(rd(esp+4)==0);CHECK(rd(esp+16)==0x12345678);
    CHECK(d2r_load8(mem,rd(esp+8),0)=='D');
    ++enum_calls;
    d2r_reg_put(c,D2R_REG_EAX,4,0);
    d2r_reg_put(c,D2R_REG_EIP,4,rd(esp));
    d2r_reg_put(c,D2R_REG_ESP,4,esp+20);
}
static void le16(FILE *f,uint32_t v) {fputc((int)(v&255),f);fputc((int)((v>>8)&255),f);}
static void le32(FILE *f,uint32_t v) {le16(f,v);le16(f,v>>16);}
static void wav(const char *path,const float *s,uint32_t frames) {
    FILE *f=fopen(path,"wb"); CHECK(f!=NULL); if(!f)return;
    fwrite("RIFF",1,4,f);le32(f,36+frames*4);fwrite("WAVEfmt ",1,8,f);
    le32(f,16);le16(f,1);le16(f,2);le32(f,48000);le32(f,192000);le16(f,4);le16(f,16);
    fwrite("data",1,4,f);le32(f,frames*4);
    for(uint32_t i=0;i<frames*2;++i) {
        float v=s[i]*32768;
        int32_t n=v>=32767?32767:v<=-32768?-32768:(int32_t)(v+(v<0?-0.5f:0.5f));
        le16(f,(uint16_t)n);
    }
    CHECK(fclose(f)==0);
}
static void basic(const char *path) {
    uint32_t dev=device();
    format(1,16,48000);
    uint32_t o=buffer(dev,8,0xe0);
    int16_t pcm[]={8192,16384,-8192,-16384};
    fill(o,pcm,4); CHECK(play(o,0)==0); CHECK(status(o)==1);
    float out[12]; d2r_dsound_render(out,2);
    near(out[0],0.25f);near(out[1],0.25f);near(out[2],0.5f);near(out[3],0.5f);
    CHECK(position(o)==4);CHECK(com(o,18,NULL,0)==0);CHECK(status(o)==0);
    d2r_dsound_render(out+4,2);near(out[4],0);CHECK(position(o)==4);
    CHECK(play(o,0)==0);d2r_dsound_render(out+4,4);
    near(out[4],-0.25f);near(out[6],-0.5f);near(out[8],0);near(out[10],0);
    CHECK(position(o)==0);CHECK(status(o)==0);
    CHECK(play(o,1)==0);CHECK(status(o)==5);d2r_dsound_render(out,6);
    for(unsigned i=0;i<6;++i){near(out[2*i],(float)pcm[i%4]/32768);near(out[2*i+1],out[2*i]);}
    CHECK(position(o)==4);
    wav(path,out,6);
    CHECK(one(o,13,2)==0);CHECK(position(o)==2);d2r_dsound_render(out,1);near(out[0],0.5f);
    CHECK(one(o,13,8)==INVALID);CHECK(one(o,15,1)==INVALID);CHECK(one(o,16,10001)==INVALID);
    CHECK(one(o,17,99)==INVALID);CHECK(one(o,17,0)==0);
    CHECK(one(o,15,0xffffd8f0u)==0); /* -10000 */
    d2r_dsound_render(out,1);near(out[0],0);near(out[1],0);
    CHECK(one(o,15,0)==0);CHECK(one(o,16,10000)==0);CHECK(one(o,13,0)==0);
    d2r_dsound_render(out,1);near(out[0],0);near(out[1],0.25f);
    CHECK(one(o,16,0)==0);CHECK(one(o,15,(uint32_t)-2000)==0);CHECK(one(o,13,0)==0);
    d2r_dsound_render(out,1);near(out[0],0.025f);
    CHECK(one(o,15,0)==0);CHECK(one(o,17,24000)==0);CHECK(one(o,13,0)==0);
    d2r_dsound_render(out,4);near(out[0],0.25f);near(out[2],0.375f);near(out[4],0.5f);near(out[6],0.125f);
    CHECK(position(o)==4);
    CHECK(one(o,17,96000)==0);CHECK(one(o,13,0)==0);
    d2r_dsound_render(out,3);near(out[0],0.25f);near(out[2],-0.25f);near(out[4],0.25f);
    drop(o);drop(dev);
}
static void wrapping(void) {
    uint32_t dev=device();format(1,16,48000);uint32_t o=buffer(dev,8,0xe0);
    CHECK(lock(o,6,4,0)==0);uint32_t p1=rd(OUT),p2=rd(OUT+8);
    CHECK(rd(OUT+4)==2);CHECK(rd(OUT+12)==2);CHECK(p1==p2+6);
    d2r_store16(mem,p1,16384,0);d2r_store16(mem,p2,8192,0);
    uint32_t bad[]={p1,3,p2,2};CHECK(com(o,19,bad,4)==INVALID);
    CHECK(unlock(o)==0);CHECK(unlock(o)==INVALID);
    CHECK(one(o,13,6)==0);CHECK(play(o,1)==0);
    float out[4];d2r_dsound_render(out,2);near(out[0],0.5f);near(out[2],0.25f);
    CHECK(lock(o,7,99,2)==0);CHECK(rd(OUT+4)==1);CHECK(rd(OUT+12)==7);CHECK(unlock(o)==0);
    CHECK(lock(o,8,1,0)==INVALID);CHECK(lock(o,0,9,0)==INVALID);CHECK(lock(o,0,2,4)==INVALID);
    uint32_t args[]={6,4,OUT,OUT+4,0,0,0};CHECK(com(o,11,args,7)==0);CHECK(rd(OUT+4)==2);
    uint32_t u[]={rd(OUT),rd(OUT+4),0,0};CHECK(com(o,19,u,4)==0);
    (void)position(o);CHECK(lock(o,0,2,1)==0);CHECK(rd(OUT)==p2+rd(OUT+36));CHECK(unlock(o)==0);
    drop(o);drop(dev);
}
static void primary_and_interfaces(void) {
    uint32_t dev=device();format(2,16,22050);uint32_t p=buffer(dev,0,1);
    CHECK(one(p,14,FMT)==0x88780046u);
    uint32_t coop[]={1,2};CHECK(com(dev,6,coop,2)==0);CHECK(one(p,14,FMT)==0);
    CHECK(play(p,0)==INVALID);CHECK(play(p,1)==0);CHECK(one(p,13,0)==0x88780032u);
    uint32_t a[]={DATA+0x300,OUT};
    for(unsigned i=0;i<16;++i)d2r_store8(mem,a[0]+i,0,0);
    CHECK(com(p,0,a,2)==0x80004002u);CHECK(rd(OUT)==0);
    static const uint8_t unknown[]={0,0,0,0,0,0,0,0,0xc0,0,0,0,0,0,0,0x46};
    for(unsigned i=0;i<16;++i)d2r_store8(mem,a[0]+i,unknown[i],0);
    CHECK(com(p,0,a,2)==0);CHECK(rd(OUT)==p);CHECK(com(p,2,NULL,0)==1);
    uint32_t g[]={OUT,18,OUT+24};CHECK(com(p,5,g,3)==0);CHECK(rd(OUT+24)==18);CHECK(rd(OUT+4)==22050);
    uint32_t b=buffer(dev,8,0);CHECK(one(b,15,0)==0x8878001eu);drop(b);
    wr(DESC+4,0x10);wr(DESC+8,8);wr(DESC+16,FMT);
    uint32_t create_args[]={DESC,OUT,0};CHECK(com(dev,3,create_args,3)==0x8878001eu);CHECK(rd(OUT)==0);
    drop(p);drop(dev);
}
static void stereo_u8_duplicate(void) {
    uint32_t dev=device();format(2,8,48000);uint32_t o=buffer(dev,4,0xe0);
    CHECK(lock(o,0,4,0)==0);uint32_t p=rd(OUT);
    d2r_store8(mem,p,192,0);d2r_store8(mem,p+1,64,0);d2r_store8(mem,p+2,128,0);d2r_store8(mem,p+3,255,0);
    CHECK(unlock(o)==0);uint32_t args[]={o,OUT+60};CHECK(com(dev,5,args,2)==0);uint32_t copy=rd(OUT+60);
    CHECK(play(copy,0)==0);float out[4];d2r_dsound_render(out,2);
    near(out[0],0.5f);near(out[1],-0.5f);near(out[2],0);near(out[3],127.0f/128);
    CHECK(lock(o,0,1,0)==0);d2r_store8(mem,rd(OUT),160,0);CHECK(unlock(o)==0);
    drop(o);CHECK(play(copy,0)==0);d2r_dsound_render(out,1);near(out[0],0.25f);
    drop(copy);drop(dev);
}
static void mixing(void) {
    uint32_t dev=device();format(1,16,48000);uint32_t a=buffer(dev,4,0xe0),b=buffer(dev,4,0xe0);
    int16_t samples[]={4096,8192};fill(a,samples,2);fill(b,samples,2);
    CHECK(play(a,1)==0);CHECK(play(b,1)==0);float out[4];d2r_dsound_render(out,2);
    near(out[0],0.25f);near(out[2],0.5f);drop(a);drop(b);drop(dev);
}
static void long_render(void) {
    uint32_t dev=device();format(1,16,48000);uint32_t o=buffer(dev,4,0xe0);
    int16_t samples[]={8192,-8192};fill(o,samples,2);CHECK(play(o,1)==0);
    float out[600];d2r_dsound_render(out,300);
    for(unsigned i=0;i<300;++i)near(out[2*i],i%2?-0.25f:0.25f);
    CHECK(position(o)==0);drop(o);drop(dev);
}
static void every_method_abi(void) {
    /* Independent SDK arities INCLUDE this. Invalid arguments still require
     * exact callee cleanup. AddRef balances the Release invocation below. */
    static const unsigned device_n[]={3,1,1,4,2,3,3,1,2,2,2};
    static const unsigned buffer_n[]={3,1,1,2,3,4,2,2,2,2,3,8,4,2,2,2,2,2,1,5,1};
    uint32_t dev=device();format(1,16,48000);uint32_t b=buffer(dev,8,0xe0), zero[7]={0};
    for(unsigned i=0;i<11;++i)(void)com(dev,i,zero,device_n[i]-1);
    for(unsigned i=0;i<21;++i)(void)com(b,i,zero,buffer_n[i]-1);
    drop(b);drop(dev);
}
static uint8_t pe_bytes[0x600];
static void pe16(unsigned p,uint16_t v) {pe_bytes[p]=(uint8_t)v;pe_bytes[p+1]=(uint8_t)(v>>8);}
static void pe32(unsigned p,uint32_t v) {pe16(p,(uint16_t)v);pe16(p+2,(uint16_t)(v>>16));}
static void imported_calls(void) {
    /* Authored PE fixture with DSOUND ordinal imports only. */
    const uint32_t base=0x00600000u;
    memset(pe_bytes,0,sizeof pe_bytes);pe_bytes[0]='M';pe_bytes[1]='Z';pe32(0x3c,0x40);
    memcpy(pe_bytes+0x40,"PE\0\0",4);pe16(0x44,0x14c);pe16(0x46,1);
    pe16(0x54,224);pe16(0x56,0x102);pe16(0x58,0x10b);
    pe32(0x58+28,base);pe32(0x58+32,0x1000);pe32(0x58+36,0x200);
    pe32(0x58+56,0x2000);pe32(0x58+60,0x200);pe16(0x58+68,3);pe32(0x58+92,16);
    pe32(0x58+104,0x1000);pe32(0x58+108,40);
    memcpy(pe_bytes+0x138,".rdata",6);pe32(0x138+8,0x400);pe32(0x138+12,0x1000);
    pe32(0x138+16,0x400);pe32(0x138+20,0x200);pe32(0x138+36,0x40000040);
    pe32(0x200,0x1060);pe32(0x20c,0x1040);pe32(0x210,0x1080);
    memcpy(pe_bytes+0x240,"DSOUND.dll",11);
    pe32(0x260,0x80000001);pe32(0x264,0x80000002);
    pe32(0x280,0x80000001);pe32(0x284,0x80000002);
    d2r_pe_image *image=NULL;int rc=d2r_pe_load(mem,pe_bytes,sizeof pe_bytes,0,&image);
    if(rc)fprintf(stderr,"synthetic audio PE: %s\n",d2r_pe_last_error());
    CHECK(rc==0 && image);if(!image)return;
    CHECK(d2r_dispatch_add_image(image)==0);
    static const d2r_import_contract contracts[]={
        {"dsound.dll",NULL,1,D2R_CONTRACT_STDCALL,12},
        {"dsound.dll",NULL,2,D2R_CONTRACT_STDCALL,8}
    };
    d2r_dispatch_set_contracts(contracts,2);
    uint32_t args[]={0,OUT,0};CHECK(invoke(rd(base+0x1080),args,3)==0);uint32_t dev=rd(OUT);
    CHECK(dev!=0);drop(dev);
    uint32_t enumeration[]={0x00402000u,0x12345678u};
    CHECK(invoke(rd(base+0x1084),enumeration,2)==0);CHECK(enum_calls==2);
    d2r_dispatch_set_contracts(NULL,0);CHECK(d2r_dispatch_remove_image(image)==0);
    CHECK(d2r_pe_destroy(image)==0);
}
static void *render_worker(void *unused) {
    (void)unused;float out[64];
    for(unsigned i=0;i<200;++i)d2r_dsound_render(out,32);
    return NULL;
}
static void concurrent_controls(void) {
    uint32_t dev=device();format(1,16,48000);uint32_t o=buffer(dev,16,0xe0);
    int16_t samples[]={8192,8192,8192,8192,8192,8192,8192,8192};fill(o,samples,8);
    CHECK(play(o,1)==0);pthread_t thread;
    int rc=pthread_create(&thread,NULL,render_worker,NULL);CHECK(rc==0);
    for(unsigned i=0;i<200;++i) {
        CHECK(one(o,13,(i%8)*2)==0);CHECK(one(o,16,(i%2)?10000:0)==0);
        CHECK(lock(o,0,2,0)==0);d2r_store16(mem,rd(OUT),(uint16_t)i,0);CHECK(unlock(o)==0);
    }
    if(!rc)CHECK(pthread_join(thread,NULL)==0);
    drop(o);drop(dev);
}
static void proof(const char *path) {
    uint32_t dev=device();format(1,16,48000);uint32_t o=buffer(dev,96,0xe0);
    int16_t pcm[48];for(unsigned i=0;i<48;++i)pcm[i]=i<24?4096:-4096;
    fill(o,pcm,48);CHECK(play(o,1)==0);float out[9600];d2r_dsound_render(out,4800);
    for(unsigned i=0;i<4800;++i){near(out[2*i],i%48<24?0.125f:-0.125f);near(out[2*i+1],out[2*i]);}
    wav(path,out,4800);drop(o);drop(dev);
}
/* Backend hooks exercise failure cleanup and join-before-COM-teardown.
 * The close worker renders while close waits, detecting mutex/join deadlocks. */
typedef struct fake_output {
    d2r_dsound_output_render_fn render;
    void *render_user;
    int opens, starts, closes, fail_open, fail_start;
    float last[2];
} fake_output;
static void *fake_open(void *user,d2r_dsound_output_render_fn render,void *render_user) {
    fake_output *f=user; f->opens++; f->render=render; f->render_user=render_user;
    return f->fail_open ? NULL : f;
}
static int fake_start(void *user,void *stream) {
    fake_output *f=user; CHECK(stream==f); f->starts++;
    return f->fail_start ? -1 : 0;
}
static void *final_render(void *user) {
    fake_output *f=user; f->render(f->render_user,f->last,1); return NULL;
}
static void fake_close(void *user,void *stream) {
    fake_output *f=user; CHECK(stream==f); f->closes++;
    CHECK(d2r_mem_is_mapped(mem,D2R_DSOUND_REGION,4096));
    pthread_t worker; int rc=pthread_create(&worker,NULL,final_render,f);
    CHECK(rc==0); if(!rc)CHECK(pthread_join(worker,NULL)==0);
}
static const d2r_dsound_output_hooks fake_hooks={fake_open,fake_start,fake_close};
static void output_lifecycle(void) {
    fake_output f={0}; d2r_dsound_output_hooks invalid=fake_hooks;
    CHECK(d2r_dsound_output_open(NULL,&f)==-1);
    invalid.close=NULL; CHECK(d2r_dsound_output_open(&invalid,&f)==-1);
    invalid=fake_hooks; invalid.open=NULL; CHECK(d2r_dsound_output_open(&invalid,&f)==-1);
    invalid=fake_hooks; invalid.start=NULL; CHECK(d2r_dsound_output_open(&invalid,&f)==-1);
    CHECK(f.opens==0);
    f.fail_open=1; CHECK(d2r_dsound_output_open(&fake_hooks,&f)==-1);
    CHECK(f.opens==1 && f.starts==0 && f.closes==0);
    f.fail_open=0; f.fail_start=1;
    CHECK(d2r_dsound_output_open(&fake_hooks,&f)==-1);
    CHECK(f.opens==2 && f.starts==1 && f.closes==1);
    d2r_dsound_output_close(); CHECK(f.closes==1);
    f.fail_start=0;
    uint32_t dev=device(); format(1,16,48000); uint32_t b=buffer(dev,8,0xe0);
    int16_t pcm[]={8192,8192,8192,8192}; fill(b,pcm,4);
    uint32_t args[]={b,OUT+60}; CHECK(com(dev,5,args,2)==0); uint32_t dup=rd(OUT+60);
    CHECK(com(dev,2,NULL,0)==2); /* buffers keep device alive */
    CHECK(com(b,1,NULL,0)==2); /* shutdown must also discard extra COM refs */
    CHECK(play(dup,1)==0);
    d2r_dsound_output_hooks copied=fake_hooks;
    CHECK(d2r_dsound_output_open(&copied,&f)==0); copied.close=NULL;
    CHECK(d2r_dsound_output_open(&fake_hooks,&f)==-1); CHECK(f.opens==3);
    d2r_dsound_set_paused(1); d2r_dsound_output_close();
    near(f.last[0],0); CHECK(position(dup)==0); CHECK(status(dup)==5);
    CHECK(d2r_dsound_output_open(&fake_hooks,&f)==0);
    d2r_dsound_output_close(); near(f.last[0],0); CHECK(position(dup)==0);
    d2r_dsound_set_paused(0);
    CHECK(d2r_dsound_output_open(&fake_hooks,&f)==0);
    CHECK(lock(b,0,2,0)==0); /* shared storage remains locked during teardown */
    uint32_t pcm_guest=rd(OUT);
    d2r_dsound_shutdown(); near(f.last[0],0.25f); near(f.last[1],0.25f);
    CHECK(f.closes==4);
    CHECK(d2r_mem_is_free(mem,D2R_DSOUND_REGION,4096));
    CHECK(d2r_mem_is_free(mem,b,4)); CHECK(d2r_mem_is_free(mem,dup,4));
    CHECK(d2r_mem_is_free(mem,dev,4)); CHECK(d2r_mem_is_free(mem,pcm_guest,2));
    d2r_dsound_shutdown(); d2r_dsound_output_close(); CHECK(f.closes==4);
    CHECK(d2r_dsound_output_open(&fake_hooks,&f)==-1); CHECK(f.opens==5);
    float out[2]={1,1}; d2r_dsound_render(out,1); near(out[0],0); near(out[1],0);
    CHECK(d2r_dsound_init(mem,D2R_DSOUND_MIX)==0);
}
#ifdef D2R_AUDIO_TEST_SDL
static void *sdl_open_hook(void *user,d2r_dsound_output_render_fn render,void *render_user) {
    (void)user; sdl_target=render;
    return d2r_sdl_audio_open_renderer(sdl_render,render_user);
}
static int sdl_start_hook(void *user,void *stream) {
    (void)user; SDL_Delay(30); CHECK(atomic_load(&sdl_frames)==0);
    return d2r_sdl_audio_start(stream);
}
static void sdl_close_hook(void *user,void *stream) {
    (void)user; d2r_sdl_audio_close(stream);
}
static void sdl_proof(void) {
    uint32_t dev=device();format(1,16,48000);uint32_t o=buffer(dev,4,0xe0);
    int16_t pcm[]={4096,4096};fill(o,pcm,2);CHECK(play(o,1)==0);
    CHECK(d2r_sdl_audio_init()==0);
    const d2r_dsound_output_hooks hooks={sdl_open_hook,sdl_start_hook,sdl_close_hook};
    int rc=d2r_dsound_output_open(&hooks,NULL); CHECK(rc==0);
    if(!rc) {
        SDL_Delay(200);
        d2r_dsound_shutdown(); /* joins real SDL callback with live COM objects */
        unsigned frames=atomic_load(&sdl_frames);
        SDL_Delay(30); CHECK(atomic_load(&sdl_frames)==frames);
        CHECK(frames>0); CHECK(atomic_load(&sdl_nonzero)>0);
        printf("SDL3 callback: %u frames, %u nonzero samples\n",
               frames,atomic_load(&sdl_nonzero));
        CHECK(d2r_mem_is_free(mem,o,4)); CHECK(d2r_mem_is_free(mem,dev,4));
        CHECK(d2r_dsound_init(mem,D2R_DSOUND_MIX)==0);
    } else { drop(o); drop(dev); }
    d2r_sdl_audio_quit();
}
#endif
int main(int argc,char **argv) {
    if(argc!=2){fprintf(stderr,"usage: %s OUTPUT.wav\n",argv[0]);return 2;}
    mem=d2r_mem_reserve();CHECK(mem!=NULL);if(!mem)return 1;
    CHECK(d2r_mem_map(mem,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    uint32_t n;const d2r_target *targets=d2r_dsound_targets(&n);
    d2r_target combined[64];CHECK(n+1<=64);
    combined[0]=(d2r_target){0x00402000u,enum_callback};
    memcpy(combined+1,targets,n*sizeof *targets);
    d2r_dispatch_init(mem,combined,n+1);CHECK(d2r_thread_setup_main(&cpu,mem)==0);
    CHECK(d2r_dsound_init(mem,D2R_DSOUND_MIX)==0);CHECK(d2r_register_dsound_adapters()==0);
    uint32_t en[]={0x00402000u,0x12345678u};
    CHECK(invoke(D2R_DSOUND_ENUMERATE_VA,en,2)==0);CHECK(enum_calls==1);
    imported_calls();basic(argv[1]);wrapping();primary_and_interfaces();stereo_u8_duplicate();mixing();long_render();every_method_abi();concurrent_controls();proof(argv[1]);output_lifecycle();
#ifdef D2R_AUDIO_TEST_SDL
    sdl_proof();
#endif
    d2r_dsound_shutdown();CHECK(d2r_dsound_init(mem,D2R_DSOUND_SILENT)==0);
    fake_output unused={0}; CHECK(d2r_dsound_output_open(&fake_hooks,&unused)==-1);
    uint32_t d=device();format(1,16,48000);uint32_t b=buffer(d,8,0xe0);
    int16_t pcm[]={8192,8192,8192,8192};fill(b,pcm,4);CHECK(play(b,1)==0);
    float out[4];d2r_dsound_render(out,2);near(out[0],0);near(out[3],0);CHECK(position(b)==4);
    d2r_dsound_set_paused(1);d2r_dsound_render(out,2);CHECK(position(b)==4);
    d2r_dsound_set_paused(0);d2r_dsound_render(out,2);CHECK(position(b)==0);
    drop(b);drop(d);d2r_dsound_shutdown();CHECK(d2r_dsound_init(mem,D2R_DSOUND_DISABLED)==0);
    CHECK(d2r_dsound_output_open(&fake_hooks,&unused)==-1); CHECK(unused.opens==0);
    uint32_t a[]={0,OUT,0};CHECK(invoke(D2R_DSOUND_CREATE_VA,a,3)==0x88780078u);CHECK(rd(OUT)==0);
    d2r_dsound_shutdown();d2r_teb_install(NULL);d2r_dispatch_shutdown();memset(&cpu,0,sizeof cpu);
    CHECK(d2r_mem_destroy(mem)==0);
    printf("audio adapters: %s (%d checks, %d failures)\n",failures?"FAIL":"PASS",checks,failures);
    return failures?1:0;
}
