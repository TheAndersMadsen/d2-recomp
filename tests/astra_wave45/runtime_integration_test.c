/* Wave45 real runtime/session/worker/audio closure, inverted after Wave46
 * independent repair acceptance. Only native launch and selected unmap
 * failures are injected; pending audio cleanup must retain retry ownership. */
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

static int fail_create, fail_worker, fail_audio, audio_unmaps, output_closes;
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
    static d2r_game_audio_binding *retained;
    if (media_calls==1) {
        retained=binding; assert(retained);
        fail_audio=1;
        assert(d2r_game_audio_try_close(&binding)==0);
        assert(binding==retained && audio_unmaps==1);
        assert(d2r_mem_is_mapped(memory,D2R_DSOUND_REGION,4096));
        d2r_game_audio_close(&binding);
        assert(binding==retained && audio_unmaps==2);
        assert(!d2r_game_audio_init(memory,D2R_DSOUND_MIX));
        puts("PASS audio retained: checked/legacy failed retries preserve binding; init refused while pending");
        return D2R_APPLE_COMPLETION_FAILED;
    }
    if (media_calls==2) {
        assert(d2r_game_audio_try_close(&binding)==0);
        assert(binding==retained && audio_unmaps==3);
        assert(d2r_mem_is_mapped(memory,D2R_DSOUND_REGION,4096));
        assert(d2r_game_audio_register(binding,D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)==-1);
        puts("PASS media PENDING: another failed retry retains binding, dispatch and arena");
        return D2R_APPLE_COMPLETION_PENDING;
    }
    assert(media_calls==3 && binding==retained);
    fail_audio=0;
    assert(d2r_game_audio_try_close(&binding)==1 && !binding);
    assert(audio_unmaps==4 && d2r_mem_is_free(memory,D2R_DSOUND_REGION,4096));
    assert(d2r_game_audio_try_close(&binding)==1 && audio_unmaps==4);
    binding=d2r_game_audio_init(memory,D2R_DSOUND_MIX); assert(binding);
    assert(d2r_mem_is_mapped(memory,D2R_DSOUND_REGION,4096));
    assert(d2r_game_audio_try_close(&binding)==1 && !binding);
    assert(audio_unmaps==5 && d2r_mem_is_free(memory,D2R_DSOUND_REGION,4096));
    assert(output_closes==1);
    puts("PASS audio recovery: granular cleanup, idempotent close and same-arena reinitialization before resources");
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status resources(void *u) {
    (void)u; ++resource_calls;
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(runtime_view,&l));
    assert(l.phase==D2R_GAME_RUNTIME_RETIRED && !d2r_dispatch_memory());
    assert(!binding && audio_unmaps==5);
    assert(d2r_mem_is_free(memory,D2R_DSOUND_REGION,4096));
    if (resource_calls==1) return D2R_APPLE_COMPLETION_PENDING;
    assert(resource_calls==2 && !d2r_mem_destroy(memory)); memory=NULL;
    return D2R_APPLE_COMPLETION_READY;
}
int main(void) {
    alarm(20); image_init();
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
    assert(media_calls==1 && !resource_calls && binding && d2r_dispatch_memory()==memory);
    assert(!d2r_game_runtime_session_destroy(&owner));
    puts("PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup");
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==0);
    assert(media_calls==2 && !resource_calls && binding && audio_unmaps==3);
    assert(d2r_dispatch_memory()==memory && !d2r_game_runtime_session_destroy(&owner) && owner);
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(runtime_view,&l));
    assert(l.phase==D2R_GAME_RUNTIME_QUIESCED && l.thread_group_ended);
    assert(!l.tables_retired && !l.retired_lanes && d2r_game_runtime_spec(runtime_view));
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==0);
    assert(resource_calls==1 && memory && !d2r_game_runtime_session_destroy(&owner));
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==1);
    assert(!memory && producer_calls==1 && media_calls==3 && resource_calls==2 && output_closes==1);
    assert(d2r_game_runtime_session_abort_unstarted(owner,error,sizeof error)==1);
    assert(d2r_game_runtime_session_destroy(&owner) && !owner);
    d2r_apple_lifecycle_destroy(life);
    puts("PASS resource PENDING: owner retained after granular audio cleanup; final arena release completes once");
    return 0;
}
