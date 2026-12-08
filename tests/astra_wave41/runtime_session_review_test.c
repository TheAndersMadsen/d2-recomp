/* Focused authored review: real runtime/session/audio, no guest activation.
 * Link the wave40 production closure, with --wrap=calloc and pthread_create.
 * Fault injection applies only to the next explicitly armed allocation/create. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "game_runtime_session.h"
#include "game_audio_binding.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fail_alloc, fail_create;
void *__real_calloc(size_t, size_t);
void *__wrap_calloc(size_t n, size_t size) {
    if (fail_alloc) { fail_alloc = 0; return NULL; }
    return __real_calloc(n, size);
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *u) {
    if (fail_create) { fail_create = 0; return EAGAIN; }
    return __real_pthread_create(t, a, fn, u);
}

typedef struct review {
    d2r_memory *mem;
    d2r_game_runtime *runtime;
    d2r_game_runtime_session *owner;
    d2r_apple_session *session;
    d2r_apple_lifecycle *life;
    d2r_apple_controls controls;
    d2r_apple_user32_input input;
    d2r_u32_host *host;
    d2r_game_audio_binding *binding;
    int fence_calls, media_calls, releases, binding_closes, output_closes;
    int prior_fence_calls, media_done, foreign_rc;
    atomic_int foreign_ready, foreign_release;
    d2r_apple_session *foreign_session;
} review;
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
static void init(review *r) {
    memset(r,0,sizeof *r);
    atomic_init(&r->foreign_ready,0); atomic_init(&r->foreign_release,0);
    r->mem=d2r_mem_reserve(); assert(r->mem);
    d2r_pe_image *image=NULL;
    assert(!d2r_pe_load(r->mem,pe,sizeof pe,0,&image));
    static const d2r_target targets[]={{0x401000,inert}};
    static const d2r_import_contract contracts[]={
        {"kernel32.dll","GetCurrentProcessId",0,D2R_CONTRACT_STDCALL,0}};
    static const char digest[]="0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    d2r_game_launch_spec spec={.targets=targets,.target_count=1,
        .contracts=contracts,.contract_count=1,.identity={digest,digest,0x400000,0x2000},
        .entry=0x401000,.command_line="Game.exe -ns",.module_path="C:\\Game.exe",
        .current_directory="C:\\",.sandbox_root="/tmp"};
    assert(d2r_game_runtime_prepare(&r->runtime,r->mem,image,&spec,NULL,0));
    r->life=d2r_apple_lifecycle_create(NULL,NULL); assert(r->life);
    d2r_apple_user32_input_init(&r->input,&r->controls,NULL,NULL,NULL);
    r->session=d2r_apple_session_create(&dst,1,r->life,&r->input); assert(r->session);
    d2r_u32_host_config cfg={D2R_U32_HOST_EVENTS_PUSHED,D2R_U32_HOST_TEXT_SYNTH,0,0};
    r->host=d2r_u32_host_create(&cfg,NULL); assert(r->host);
}
static int primary(d2r_apple_session *s, void *u) { (void)s; (void)u; return 41; }
static d2r_apple_completion_status prior_fence(d2r_apple_session *s, void *u) {
    review *r=u; assert(s==r->session); ++r->prior_fence_calls;
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status producers(void *u) {
    review *r=u; ++r->fence_calls;
    d2r_game_runtime_ledger l;
    assert(d2r_game_runtime_inspect(r->runtime,&l));
    assert(l.phase==D2R_GAME_RUNTIME_QUIESCED && l.thread_group_ended);
    /* This fixture admits no non-group producers. READY is valid for that
     * empty set, not proof of an external application's admission gate. */
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status media(void *u) {
    review *r=u; ++r->media_calls;
    assert(d2r_dispatch_memory()==r->mem && !r->input.host);
    assert(r->output_closes==1 && !r->releases);
    if (r->binding) {
        d2r_game_audio_close(&r->binding);
        assert(!r->binding); ++r->binding_closes;
        return D2R_APPLE_COMPLETION_FAILED; /* real successful partial cleanup */
    }
    if (r->media_calls==2) return D2R_APPLE_COMPLETION_PENDING;
    assert(r->binding_closes==1);
    d2r_u32_host_destroy(r->host); r->host=NULL; r->media_done=1;
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status resources(void *u) {
    review *r=u; assert(r->media_done && !d2r_dispatch_memory());
    assert(!d2r_game_runtime_session_borrow(r->owner));
    assert(!d2r_mem_destroy(r->mem)); r->mem=NULL; ++r->releases;
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_game_runtime_session_hooks hooks(review *r) {
    return (d2r_game_runtime_session_hooks){producers,media,resources,r};
}
static void *foreign(void *u) {
    review *r=u;
    d2r_apple_controls c; d2r_apple_user32_input input;
    d2r_apple_user32_input_init(&input,&c,NULL,NULL,NULL);
    r->foreign_session=d2r_apple_session_create(&dst,1,r->life,&input);
    assert(r->foreign_session);
    atomic_store(&r->foreign_ready,1);
    while (!atomic_load(&r->foreign_release)) sched_yield();
    assert(d2r_apple_session_destroy(r->foreign_session)); return NULL;
}
static void adoption_failures(void) {
    review r; init(&r);
    d2r_game_runtime *runtime=r.runtime;
    d2r_apple_session *session=r.session;
    d2r_game_runtime_session_hooks h=hooks(&r);
    assert(d2r_apple_session_set_completion_fence(session,prior_fence,&r));
    for (int i=0;i<3;++i) {
        d2r_game_runtime_session_hooks missing=h;
        if (i==0) missing.fence_producers=NULL;
        if (i==1) missing.release_media=NULL;
        if (i==2) missing.release_resources=NULL;
        assert(!d2r_game_runtime_session_adopt(&runtime,&session,&missing));
        assert(runtime==r.runtime && session==r.session);
    }
    fail_alloc=1;
    assert(!d2r_game_runtime_session_adopt(&runtime,&session,&h) && !fail_alloc);
    assert(runtime==r.runtime && session==r.session);
    pthread_t t; assert(!pthread_create(&t,NULL,foreign,&r));
    while (!atomic_load(&r.foreign_ready)) sched_yield();
    d2r_apple_session *other=r.foreign_session;
    /* Runtime inspection passes here; the actual foreign-session setter fails. */
    assert(!d2r_game_runtime_session_adopt(&runtime,&other,&h));
    assert(runtime==r.runtime && other==r.foreign_session);
    atomic_store(&r.foreign_release,1); assert(!pthread_join(t,NULL));
    assert(d2r_apple_session_start(session,r.host,primary,&r));
    assert(!d2r_game_runtime_session_adopt(&runtime,&session,&h));
    assert(runtime==r.runtime && session==r.session);
    int result=-1, rc;
    do { rc=d2r_apple_session_poll_completion(session,&result); } while (!rc);
    assert(rc==1 && result==41 && r.prior_fence_calls==1);
    assert(d2r_apple_session_destroy(session));
    /* Non-PREPARED runtime rejection also retains both owners. */
    session=d2r_apple_session_create(&dst,1,r.life,&r.input); assert(session);
    assert(d2r_game_runtime_quiesce(runtime,NULL,0));
    other=session;
    assert(!d2r_game_runtime_session_adopt(&runtime,&session,&h));
    assert(runtime==r.runtime && session==other);
    assert(d2r_apple_session_destroy(session));
    assert(d2r_game_runtime_retire(runtime,NULL,0));
    d2r_u32_host_destroy(r.host); assert(!d2r_mem_destroy(r.mem));
    assert(d2r_game_runtime_destroy(&runtime)); d2r_apple_lifecycle_destroy(r.life);
    puts("PASS adoption: missing hooks/allocation/foreign session/started/phase; handles and prior fence retained");
}
static void *audio_open(void *u, d2r_dsound_output_render_fn fn, void *ctx) {
    (void)fn; (void)ctx; return u;
}
static int audio_start(void *u, void *stream) { assert(u==stream); return 0; }
static void audio_close(void *u, void *stream) {
    review *r=u; assert(u==stream && !r->binding_closes); ++r->output_closes;
}
static void *wrong_thread(void *u) {
    review *r=u; int result=991;
    assert(!d2r_game_runtime_session_borrow(r->owner));
    r->foreign_rc=d2r_game_runtime_session_poll(r->owner,&result,NULL,0);
    assert(result==991);
    assert(d2r_game_runtime_session_abort_unstarted(r->owner,NULL,0)==-1);
    d2r_game_runtime_session *o=r->owner;
    assert(!d2r_game_runtime_session_destroy(&o) && o==r->owner);
    return NULL;
}
static void partial_media(int failed_start) {
    review r; init(&r);
    r.binding=d2r_game_audio_init(r.mem,D2R_DSOUND_MIX); assert(r.binding);
    d2r_game_runtime *runtime=r.runtime; d2r_apple_session *session=r.session;
    d2r_game_runtime_session_hooks h=hooks(&r);
    r.owner=d2r_game_runtime_session_adopt(&runtime,&session,&h);
    assert(r.owner && !runtime && !session);
    /* Hooks must be copied, not borrowed from this mutable aggregate. */
    memset(&h,0,sizeof h);
    static const d2r_dsound_output_hooks output={audio_open,audio_start,audio_close};
    assert(d2r_apple_session_open_audio(r.session,&output,&r));
    if (failed_start) {
        fail_create=1;
        assert(!d2r_apple_session_start(r.session,r.host,primary,&r) && !fail_create);
        assert(r.output_closes==1 && !r.input.host && !r.fence_calls);
    } else assert(d2r_apple_session_start(r.session,r.host,primary,&r));
    int rc, result=991;
    do {
        rc=failed_start ? d2r_game_runtime_session_abort_unstarted(r.owner,NULL,0) :
            d2r_game_runtime_session_poll(r.owner,&result,NULL,0);
    } while (!rc);
    assert(rc==-2 && result==991 && r.binding_closes==1 && r.media_calls==1);
    assert(r.fence_calls==1 && !r.releases && !r.input.host);
    pthread_t t; assert(!pthread_create(&t,NULL,wrong_thread,&r));
    assert(!pthread_join(t,NULL) && r.foreign_rc==-1);
    assert(r.media_calls==1 && r.fence_calls==1 && r.output_closes==1);
    rc=failed_start ? d2r_game_runtime_session_abort_unstarted(r.owner,NULL,0) :
        d2r_game_runtime_session_poll(r.owner,&result,NULL,0);
    assert(rc==0 && result==991 && r.media_calls==2 && !r.releases);
    rc=failed_start ? d2r_game_runtime_session_abort_unstarted(r.owner,NULL,0) :
        d2r_game_runtime_session_poll(r.owner,&result,NULL,0);
    assert(rc==1 && r.media_calls==3 && r.releases==1);
    if (!failed_start) assert(result==41);
    rc=failed_start ? d2r_game_runtime_session_abort_unstarted(r.owner,NULL,0) :
        d2r_game_runtime_session_poll(r.owner,&result,NULL,0);
    assert(rc==1 && r.media_calls==3 && r.releases==1 && r.fence_calls==1);
    assert(r.binding_closes==1 && r.output_closes==1);
    assert(d2r_game_runtime_session_destroy(&r.owner));
    d2r_apple_lifecycle_destroy(r.life);
    printf("PASS partial media mode %d: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation\n",failed_start);
}
int main(void) {
    alarm(20); image_init(); adoption_failures(); partial_media(0); partial_media(1);
    puts("PASS independent runtime/session review (authored host lifetimes only)");
    return 0;
}
