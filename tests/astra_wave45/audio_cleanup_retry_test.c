/* Authored Wave45 repair regression, real runtime/session/audio ownership.
 * No guest game execution or physical audio backend. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "game_runtime_session.h"
#include "game_audio_binding.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <math.h>
#include <stdlib.h>

static int fail_create, fail_worker, fail_audio, audio_unmaps, output_closes;
static int fail_pcm_malloc, fail_rollback, rollback_count;
static uint32_t rollback_maps[2];
void *__real_malloc(size_t);
void *__wrap_malloc(size_t n) {
    if (fail_pcm_malloc && n==64) return NULL;
    return __real_malloc(n);
}
static uint32_t fail_allocation;
static int allocation_unmaps;
static uint32_t worker_maps[2], worker_spans[2];
static int map_count, producer_calls, media_calls, resource_calls;
static d2r_memory *memory;
static d2r_game_runtime *runtime_view;
static d2r_game_runtime_session *owner;
static d2r_game_audio_binding *binding;
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a,
                          void *(*fn)(void *), void *u) {
    if (fail_create) return EAGAIN;
    return __real_pthread_create(t, a, fn, u);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if (fail_rollback) {
        assert(rollback_count<2); rollback_maps[rollback_count++]=a; return -1;
    }
    if (a == fail_allocation && a) { ++allocation_unmaps; return -1; }
    if (a == D2R_DSOUND_REGION) {
        ++audio_unmaps;
        if (fail_audio) return -1;
    } else if (fail_worker) {
        int i;
        for (i=0; i<map_count && worker_maps[i]!=a; ++i) {}
        if (i==map_count) {
            assert(map_count<2);
            worker_maps[map_count]=a; worker_spans[map_count++]=n;
        }
        return -1;
    }
    return __real_d2r_mem_unmap(m,a,n);
}
static void inert(d2r_cpu *cpu) { (void)cpu; }
static int surface(void *u, uint32_t w, uint32_t h) { (void)u; (void)w; (void)h; return 1; }
static void surface_close(void *u, int h) { (void)u; (void)h; }
static void palette(void *u, const d2r_palette *p) { (void)u; (void)p; }
static void upload(void *u, int h, const uint32_t *p, uint32_t pitch, const d2r_rect *r) {
    (void)u; (void)h; (void)p; (void)pitch; (void)r;
}
static void present(void *u, int h) { (void)u; (void)h; }
static const d2r_video_backend dst = {"review", NULL, surface, surface_close, palette, upload, present};
static unsigned char pe[0x600];
static void put16(unsigned off, unsigned v) { pe[off]=(unsigned char)v; pe[off+1]=(unsigned char)(v>>8); }
static void put32(unsigned off, unsigned v) { put16(off,v); put16(off+2,v>>16); }
static void image_init(void) {
    memcpy(pe,"MZ",2); put32(0x3c,0x80); memcpy(pe+0x80,"PE\0\0",4);
    put16(0x84,0x14c); put16(0x86,1); put16(0x94,224); put16(0x96,0x102);
    put16(0x98,0x10b); put32(0xa8,0x1000); put32(0xb4,0x400000);
    put32(0xb8,0x1000); put32(0xbc,0x200); put16(0xc0,4); put16(0xc8,4);
    put32(0xd0,0x2000); put32(0xd4,0x400); put16(0xdc,3); put32(0xf4,16);
    memcpy(pe+0x178,".text",5); put32(0x180,0x1000); put32(0x184,0x1000);
    put32(0x188,0x200); put32(0x18c,0x400); put32(0x19c,0x60000020);
    pe[0x400]=0xc3; /* authored inert image; never executed */
}

static void *audio_open(void *u, d2r_dsound_output_render_fn f, void *ctx) {
    (void)f; (void)ctx; return u;
}
static int audio_start(void *u, void *stream) { assert(u==stream); return 0; }
static void audio_close(void *u, void *stream) {
    assert(u==stream && producer_calls==1 && media_calls==0);
    ++output_closes;
}
static d2r_apple_completion_status producers(void *u) {
    (void)u;
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(runtime_view,&l));
    assert(l.phase==D2R_GAME_RUNTIME_QUIESCED && l.thread_group_ended);
    for (int i=0;i<map_count;++i)
        assert(d2r_mem_is_free(memory,worker_maps[i],worker_spans[i]));
    ++producer_calls;
    /* No external producers have been admitted in this authored fixture. */
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status media(void *u) {
    (void)u; ++media_calls;
    assert(output_closes==1 && d2r_dispatch_memory()==memory);
    if (media_calls==1) {
        fail_audio=1;
        assert(!d2r_game_audio_try_close(&binding));
        assert(binding && audio_unmaps==1);
        assert(d2r_mem_is_mapped(memory,D2R_DSOUND_REGION,4096));
        d2r_game_audio_close(&binding); /* legacy wrapper retains last handle */
        assert(binding && audio_unmaps==2);
        assert(!d2r_game_audio_init(memory,D2R_DSOUND_MIX));
        puts("PASS media FAILED: checked and legacy close retain owner and arena");
        return D2R_APPLE_COMPLETION_FAILED;
    }
    if (media_calls==2) {
        assert(!d2r_game_audio_try_close(&binding) && binding);
        return D2R_APPLE_COMPLETION_PENDING;
    }
    assert(media_calls==3);
    fail_audio=0;
    assert(d2r_game_audio_try_close(&binding)==1 && !binding);
    assert(audio_unmaps==4 && d2r_mem_is_free(memory,D2R_DSOUND_REGION,4096));
    binding=d2r_game_audio_init(memory,D2R_DSOUND_MIX); assert(binding);
    assert(d2r_game_audio_try_close(&binding)==1 && !binding);
    puts("PASS media recovery: same-arena reinit; output close exactly once");
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status resources(void *u) {
    (void)u; ++resource_calls;
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(runtime_view,&l));
    assert(l.phase==D2R_GAME_RUNTIME_RETIRED && !d2r_dispatch_memory());
    assert(d2r_mem_is_free(memory,D2R_DSOUND_REGION,4096));
    if (resource_calls==1) return D2R_APPLE_COMPLETION_PENDING;
    assert(resource_calls==2 && !d2r_mem_destroy(memory)); memory=NULL;
    return D2R_APPLE_COMPLETION_READY;
}
static void composition(void) {
    image_init();
    memory=d2r_mem_reserve(); assert(memory);
    d2r_pe_image *image=NULL;
    assert(!d2r_pe_load(memory,pe,sizeof pe,0,&image));
    static const d2r_target targets[]={{0x401000,inert}};
    static const d2r_import_contract contracts[]={
        {"kernel32.dll","GetCurrentProcessId",0,D2R_CONTRACT_STDCALL,0}};
    static const char digest[]="0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    d2r_game_launch_spec spec={.targets=targets,.target_count=1,
        .contracts=contracts,.contract_count=1,.identity={digest,digest,0x400000,0x2000},
        .entry=0x401000,.command_line="Game.exe -ns",.module_path="C:\\Game.exe",
        .current_directory="C:\\",.sandbox_root="/tmp"};
    d2r_game_runtime *runtime=NULL;
    assert(d2r_game_runtime_prepare(&runtime,memory,image,&spec,NULL,0));
    runtime_view=runtime;
    d2r_apple_lifecycle *life=d2r_apple_lifecycle_create(NULL,NULL); assert(life);
    d2r_apple_controls controls;
    d2r_apple_user32_input input;
    d2r_apple_user32_input_init(&input,&controls,NULL,NULL,NULL);
    d2r_apple_session *session=d2r_apple_session_create(&dst,1,life,&input); assert(session);
    binding=d2r_game_audio_init(memory,D2R_DSOUND_MIX); assert(binding);
    static const d2r_dsound_output_hooks output={audio_open,audio_start,audio_close};
    assert(d2r_apple_session_open_audio(session,&output,&controls));
    d2r_game_runtime_session_hooks hooks={producers,media,resources,NULL};
    owner=d2r_game_runtime_session_adopt(&runtime,&session,&hooks);
    assert(owner && !runtime && !session);
    fail_create=fail_worker=1;
    assert(!d2r_CreateThread(memory,0,0x10000,0x401000,0,D2R_CREATE_SUSPENDED,0));
    assert(d2r_GetLastError()==D2R_ERROR_NOT_ENOUGH_MEMORY && map_count==2);
    fail_create=0;
    char error[200];
    for (int retry=0;retry<2;++retry) {
        assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==-2);
        d2r_game_runtime_ledger l;
        assert(d2r_game_runtime_inspect(runtime_view,&l));
        assert(l.thread_group_result==D2R_THREAD_GROUP_INCOMPLETE);
        assert(l.child_admission_closed && !l.children_joined && !l.thread_group_ended);
        assert(!l.tables_retired && !l.retired_lanes && d2r_game_runtime_spec(runtime_view));
        assert(d2r_dispatch_memory()==memory && binding);
        assert(!producer_calls && !media_calls && !resource_calls && !output_closes);
        for (int i=0;i<map_count;++i)
            assert(d2r_mem_is_mapped(memory,worker_maps[i],worker_spans[i]));
        assert(!d2r_game_runtime_session_destroy(&owner) && owner);
    }
    puts("PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks");
    fail_worker=0;
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==-2);
    assert(media_calls==1 && !resource_calls && d2r_dispatch_memory()==memory);
    assert(!d2r_game_runtime_session_destroy(&owner));
    puts("PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup");
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==0);
    assert(media_calls==2 && !resource_calls && binding);
    assert(d2r_dispatch_memory()==memory && !d2r_game_runtime_session_destroy(&owner));
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==0);
    assert(resource_calls==1 && memory && !d2r_game_runtime_session_destroy(&owner));
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==1);
    assert(!memory && producer_calls==1 && media_calls==3 && resource_calls==2 && output_closes==1);
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==1);
    assert(d2r_game_runtime_session_destroy(&owner) && !owner);
    d2r_apple_lifecycle_destroy(life);
    puts("PASS resource PENDING: granular audio cleanup completed before arena release");
}

#define DATA 0x10000000u
#define OUT (DATA+256u)
static d2r_cpu cpu;
static uint32_t rd(uint32_t a) { return d2r_load32(memory,a,0); }
static void wr(uint32_t a,uint32_t v) { d2r_store32(memory,a,v,0); }
/* Invoke the actual exported guest ABI entries, without changing the runtime
 * coordinator's installed dispatch table. Stack/scratch are authored data. */
static uint32_t invoke(uint32_t address,const uint32_t *args,unsigned n) {
    uint32_t count, esp=DATA+2048;
    const d2r_target *targets=d2r_dsound_targets(&count);
    wr(esp,0x401000);
    for (unsigned i=0;i<n;++i) wr(esp+4+4*i,args[i]);
    d2r_reg_put(&cpu,D2R_REG_ESP,4,esp);
    unsigned i;
    for (i=0;i<count && targets[i].addr!=address;++i) {}
    assert(i<count); targets[i].fn(&cpu);
    assert(d2r_reg_get(&cpu,D2R_REG_ESP,4)==esp+4+4*n);
    return (uint32_t)d2r_reg_get(&cpu,D2R_REG_EAX,4);
}
static uint32_t com(uint32_t obj,unsigned slot,const uint32_t *args,unsigned n) {
    uint32_t all[8]={obj}; assert(n<8);
    if (n) memcpy(all+1,args,n*sizeof *args);
    return invoke(rd(rd(obj)+4*slot),all,n+1);
}
static uint32_t device, buffer, pcm, duplicate;
static void make_sound(void) {
    uint32_t create[]={0,OUT,0};
    assert(!invoke(D2R_DSOUND_CREATE_VA,create,3)); device=rd(OUT);
    wr(DATA,20); wr(DATA+4,0xe0); wr(DATA+8,64); wr(DATA+12,0); wr(DATA+16,DATA+64);
    d2r_store16(memory,DATA+64,1,0); d2r_store16(memory,DATA+66,1,0);
    wr(DATA+68,48000); wr(DATA+72,96000);
    d2r_store16(memory,DATA+76,2,0); d2r_store16(memory,DATA+78,16,0);
    uint32_t desc[]={DATA,OUT,0}; assert(!com(device,3,desc,3)); buffer=rd(OUT);
    uint32_t lock[]={0,64,OUT,OUT+4,OUT+8,OUT+12,0}; assert(!com(buffer,11,lock,7));
    uint32_t unlock[]={rd(OUT),rd(OUT+4),rd(OUT+8),rd(OUT+12)};
    pcm=unlock[0]; assert(unlock[1]==64);
    for (unsigned i=0;i<32;++i) d2r_store16(memory,pcm+2*i,8192,0);
    assert(!com(buffer,19,unlock,4));
    uint32_t dup[]={buffer,OUT}; assert(!com(device,5,dup,2)); duplicate=rd(OUT);
    uint32_t play[]={0,0,1}; assert(!com(buffer,12,play,3));
}
typedef struct output_probe {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    pthread_t thread;
    d2r_dsound_output_render_fn render;
    void *ctx;
    int entered, stop, closes, opens, starts, fail_open, fail_start, final_silent;
} output_probe;
static void *renderer(void *u) {
    output_probe *p=u;
    float samples[32]; p->render(p->ctx,samples,16);
    for (unsigned i=0;i<32;++i) assert(fabsf(samples[i]-0.25f)<0.00001f);
    assert(!pthread_mutex_lock(&p->mutex));
    p->entered=1; assert(!pthread_cond_broadcast(&p->cond));
    while (!p->stop) assert(!pthread_cond_wait(&p->cond,&p->mutex));
    assert(!pthread_mutex_unlock(&p->mutex));
    /* Closing callbacks retain PCM unless guest Release removed the voices. */
    p->render(p->ctx,samples,16);
    for (unsigned i=0;i<32;++i)
        assert(fabsf(samples[i]-(p->final_silent ? 0.0f : 0.25f))<0.00001f);
    return NULL;
}
static void *probe_open(void *u,d2r_dsound_output_render_fn fn,void *ctx) {
    output_probe *p=u; ++p->opens; p->render=fn; p->ctx=ctx;
    return p->fail_open ? NULL : p;
}
static int probe_start(void *u,void *stream) {
    output_probe *p=u; assert(stream==p); ++p->starts;
    assert(!pthread_create(&p->thread,NULL,renderer,p));
    assert(!pthread_mutex_lock(&p->mutex));
    while (!p->entered) assert(!pthread_cond_wait(&p->cond,&p->mutex));
    assert(!pthread_mutex_unlock(&p->mutex));
    return p->fail_start ? -1 : 0;
}
static void probe_close(void *u,void *stream) {
    output_probe *p=u; assert(stream==p && !p->closes); ++p->closes;
    assert(!pthread_mutex_lock(&p->mutex)); p->stop=1;
    assert(!pthread_cond_broadcast(&p->cond)); assert(!pthread_mutex_unlock(&p->mutex));
    assert(!pthread_join(p->thread,NULL));
}
static const d2r_dsound_output_hooks probe_hooks={probe_open,probe_start,probe_close};
static void allocation_case(int kind,int early_release,int output_failure) {
    memory=d2r_mem_reserve(); assert(memory);
    assert(!d2r_mem_map(memory,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE));
    memset(&cpu,0,sizeof cpu); cpu.mem=memory;
    binding=d2r_game_audio_init(memory,D2R_DSOUND_MIX); assert(binding);
    assert(!d2r_game_audio_register(binding,D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED));
    make_sound();
    output_probe p={.mutex=PTHREAD_MUTEX_INITIALIZER,.cond=PTHREAD_COND_INITIALIZER,
                    .fail_open=output_failure==1,.fail_start=output_failure==2};
    int attached=d2r_game_audio_attach(binding,&probe_hooks,&p);
    assert(attached==(output_failure ? -1 : 0));
    assert(p.opens==1 && p.starts==(output_failure!=1));
    assert(p.closes==(output_failure==2));
    fail_allocation=kind==1 ? buffer : kind==2 ? pcm : device;
    uint32_t failed=fail_allocation;
    allocation_unmaps=0; audio_unmaps=0;
    if (early_release) {
        p.final_silent=1;
        assert(!com(buffer,2,NULL,0));
        assert(!com(duplicate,2,NULL,0));
        assert(!com(device,2,NULL,0));
        assert(allocation_unmaps==1); /* failure before shutdown is retained */
    }
    assert(!d2r_game_audio_try_close(&binding) && binding);
    assert(allocation_unmaps==1+early_release && audio_unmaps==0);
    assert(p.closes==(output_failure!=1));
    assert(d2r_mem_is_mapped(memory,failed,4));
    assert(!d2r_game_audio_init(memory,D2R_DSOUND_MIX));
    assert(d2r_dsound_init(memory,D2R_DSOUND_MIX)==-1);
    assert(d2r_game_audio_attach(binding,&probe_hooks,&p)==-1);
    assert(d2r_dsound_output_open(&probe_hooks,&p)==-1);
    uint32_t create[]={0,OUT,0}; assert(invoke(D2R_DSOUND_CREATE_VA,create,3)!=0);
    float silence[16]; d2r_dsound_set_paused(0); d2r_dsound_render(silence,8);
    for (unsigned i=0;i<16;++i) assert(silence[i]==0);
    d2r_game_audio_close(&binding); assert(binding);
    assert(allocation_unmaps==2+early_release && !audio_unmaps);
    fail_allocation=0; fail_audio=1;
    assert(!d2r_game_audio_try_close(&binding) && binding);
    assert(d2r_mem_is_free(memory,failed,4096) && audio_unmaps==1);
    d2r_game_audio_close(&binding); assert(binding && audio_unmaps==2);
    fail_audio=0;
    assert(d2r_game_audio_try_close(&binding)==1 && !binding && audio_unmaps==3);
    assert(d2r_game_audio_try_close(&binding)==1 && audio_unmaps==3);
    assert(p.closes==(output_failure!=1));
    binding=d2r_game_audio_init(memory,D2R_DSOUND_MIX); assert(binding);
    assert(d2r_game_audio_try_close(&binding)==1 && !binding);
    assert(!pthread_cond_destroy(&p.cond)); assert(!pthread_mutex_destroy(&p.mutex));
    assert(!d2r_mem_destroy(memory)); memory=NULL;
    printf("PASS allocation kind=%d early_release=%d output_failure=%d: retained retries, joined once, same-arena reinit\n",
           kind,early_release,output_failure);
}
static void creation_rollback(void) {
    memory=d2r_mem_reserve(); assert(memory);
    assert(!d2r_mem_map(memory,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE));
    memset(&cpu,0,sizeof cpu); cpu.mem=memory;
    binding=d2r_game_audio_init(memory,D2R_DSOUND_MIX); assert(binding);
    make_sound(); /* supplies a valid buffer descriptor */
    fail_pcm_malloc=fail_rollback=1; rollback_count=0;
    uint32_t desc[]={DATA,OUT,0}; assert(com(device,3,desc,3)==0x8007000eu);
    assert(!rd(OUT) && rollback_count==2);
    fail_pcm_malloc=fail_rollback=0;
    for (int i=0;i<2;++i) assert(d2r_mem_is_mapped(memory,rollback_maps[i],4));
    assert(d2r_game_audio_try_close(&binding)==1 && !binding);
    for (int i=0;i<2;++i) assert(d2r_mem_is_free(memory,rollback_maps[i],4096));
    assert(!d2r_mem_destroy(memory)); memory=NULL;
    puts("PASS creation rollback: failed object/PCM frees survive native PCM allocation failure");
}
static void legacy_direct(void) {
    memory=d2r_mem_reserve(); assert(memory);
    assert(!d2r_mem_map(memory,DATA,4096,D2R_PROT_READ|D2R_PROT_WRITE));
    memset(&cpu,0,sizeof cpu); cpu.mem=memory;
    assert(!d2r_dsound_init(memory,D2R_DSOUND_MIX)); make_sound();
    output_probe p={.mutex=PTHREAD_MUTEX_INITIALIZER,.cond=PTHREAD_COND_INITIALIZER};
    assert(!d2r_dsound_output_open(&probe_hooks,&p));
    fail_audio=1; audio_unmaps=0;
    d2r_dsound_shutdown(); assert(audio_unmaps==1 && p.closes==1);
    assert(d2r_dsound_init(memory,D2R_DSOUND_MIX)==-1);
    assert(!d2r_dsound_try_shutdown() && audio_unmaps==2 && p.closes==1);
    fail_audio=0; assert(d2r_dsound_try_shutdown()==1 && audio_unmaps==3);
    assert(d2r_dsound_try_shutdown()==1 && audio_unmaps==3 && p.closes==1);
    assert(!d2r_dsound_init(memory,D2R_DSOUND_MIX)); d2r_dsound_shutdown();
    assert(!pthread_cond_destroy(&p.cond)); assert(!pthread_mutex_destroy(&p.mutex));
    assert(!d2r_mem_destroy(memory)); memory=NULL;
    puts("PASS direct legacy shutdown retains retry authority and joins callback once");
}
int main(void) {
    alarm(20);
    composition();
    for (int kind=0;kind<3;++kind)
        for (int early=0;early<2;++early) allocation_case(kind,early,0);
    allocation_case(2,0,1); allocation_case(1,0,2);
    creation_rollback();
    legacy_direct();
    return 0;
}
