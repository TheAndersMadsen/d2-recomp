/* Authored PE; actual media/binding/runtime/session/dispatch/worker modules.
 * Link wrappers inject individual failures, never replace lifecycle contracts. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#include "game_media_session.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fail_unmap, fail_close, fail_registration, fail_create, fail_runtime;
static int unmaps, registrations, fail_worker_unmap, worker_unmaps;
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if (a == D2R_DSOUND_REGION) {
        ++unmaps;
        if (fail_unmap) return -1;
    }
    if (a != D2R_DSOUND_REGION && fail_worker_unmap) {
        ++worker_unmaps;
        return -1;
    }
    return __real_d2r_mem_unmap(m,a,n);
}
int __real_d2r_game_audio_try_close(d2r_game_audio_binding **);
int __wrap_d2r_game_audio_try_close(d2r_game_audio_binding **b) {
    /* Foreign handle is impossible without violating opacity. Exercise that
     * defensive -1 mapping once, then use the real checked close on retries. */
    if (fail_close) { fail_close=0; return -1; }
    return __real_d2r_game_audio_try_close(b);
}
int __real_d2r_register_shim_ordinal(const char *, uint32_t, d2r_shim_fn,
                                   uint32_t, d2r_conv);
int __wrap_d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
    d2r_shim_fn fn, uint32_t n, d2r_conv conv) {
    if (!strcmp(dll,"dsound.dll")) {
        ++registrations;
        if (fail_registration && ordinal==2) return -1;
    }
    return __real_d2r_register_shim_ordinal(dll,ordinal,fn,n,conv);
}
int __real_d2r_register_shim_ordinal_ex(const char *, uint32_t, d2r_shim_fn,
                                        uint32_t, d2r_conv, const char *,
                                        const char *, d2r_shim_level);
int __wrap_d2r_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
    d2r_shim_fn fn, uint32_t n, d2r_conv conv, const char *lane,
    const char *reason, d2r_shim_level level) {
    if (!strcmp(dll,"dsound.dll")) {
        ++registrations;
        if (fail_registration && ordinal==2) return -1;
    }
    return __real_d2r_register_shim_ordinal_ex(dll,ordinal,fn,n,conv,lane,reason,level);
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a,
                         void *(*fn)(void *), void *u) {
    if (fail_create) return EAGAIN;
    return __real_pthread_create(t,a,fn,u);
}
int __real_d2r_dispatch_add_image(d2r_pe_image *);
int __wrap_d2r_dispatch_add_image(d2r_pe_image *image) {
    if (fail_runtime) return -1;
    return __real_d2r_dispatch_add_image(image);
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


typedef struct fixture {
    d2r_memory *memory;
    d2r_pe_image *image;
    d2r_apple_lifecycle *life;
    d2r_apple_controls controls;
    d2r_apple_user32_input input;
    d2r_u32_host *host;
    d2r_game_media_session *owner;
    d2r_game_launch_spec launch;
    d2r_game_media_session_config config;
    const d2r_target *union_view;
    uint32_t union_count;
    int opens, starts, closes, fences, media, resources;
    int fail_open, fail_start, pending_fence, pending_media, pending_resources;
} fixture;
static void *audio_open(void *u, d2r_dsound_output_render_fn render, void *ctx) {
    fixture *f=u;
    assert(registrations==2 && !fail_registration);
    assert(d2r_dispatch_memory()==f->memory);
    assert(d2r_mem_is_mapped(f->memory,D2R_DSOUND_REGION,4096));
    assert(render); (void)ctx;
    ++f->opens;
    return f->fail_open ? NULL : f;
}
static int audio_start(void *u, void *stream) {
    fixture *f=u; assert(u==stream); ++f->starts;
    return f->fail_start ? -1 : 0;
}
static void audio_close(void *u, void *stream) {
    fixture *f=u; assert(u==stream);
    assert(f->fail_start || f->fences==1);
    ++f->closes;
}
static const d2r_dsound_output_hooks output={audio_open,audio_start,audio_close};
static d2r_apple_completion_status producers(void *u) {
    fixture *f=u;
    if (f->pending_fence) { --f->pending_fence; return D2R_APPLE_COMPLETION_PENDING; }
    ++f->fences;
    assert(!f->media && !f->resources);
    return D2R_APPLE_COMPLETION_READY; /* No external producers admitted. */
}
static void check_union(fixture *f) {
    if (!f->union_view) return;
    assert(f->union_count>1 && f->union_view[0].addr==0x401000);
    assert(f->union_view[0].fn==inert);
    for (uint32_t i=1;i<f->union_count;++i)
        assert(f->union_view[i-1].addr<f->union_view[i].addr && f->union_view[i].fn);
}
static d2r_apple_completion_status other_media(void *u) {
    fixture *f=u; ++f->media;
    assert(f->fences==1 && !f->resources);
    assert(d2r_mem_is_free(f->memory,D2R_DSOUND_REGION,4096));
    check_union(f);
    if (f->pending_media) { --f->pending_media; return D2R_APPLE_COMPLETION_PENDING; }
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status resources(void *u) {
    fixture *f=u; ++f->resources;
    assert(f->fences==1 && f->media && !d2r_dispatch_memory());
    assert(d2r_mem_is_free(f->memory,D2R_DSOUND_REGION,4096));
    check_union(f); /* Union still owned even after dispatch retirement. */
    if (f->pending_resources) { --f->pending_resources; return D2R_APPLE_COMPLETION_PENDING; }
    assert(!d2r_pe_destroy(f->image)); f->image=NULL;
    assert(!d2r_mem_destroy(f->memory)); f->memory=NULL;
    d2r_u32_host_destroy(f->host); f->host=NULL;
    return D2R_APPLE_COMPLETION_READY;
}
static void init(fixture *f) {
    memset(f,0,sizeof *f);
    fail_unmap=fail_close=fail_registration=fail_create=fail_runtime=0;
    unmaps=registrations=fail_worker_unmap=worker_unmaps=0;
    f->memory=d2r_mem_reserve(); assert(f->memory);
    assert(!d2r_pe_load(f->memory,pe,sizeof pe,0,&f->image));
    f->life=d2r_apple_lifecycle_create(NULL,NULL); assert(f->life);
    d2r_apple_user32_input_init(&f->input,&f->controls,NULL,NULL,NULL);
    d2r_u32_host_config hc={D2R_U32_HOST_EVENTS_PUSHED,D2R_U32_HOST_TEXT_SYNTH,0,0};
    f->host=d2r_u32_host_create(&hc,NULL); assert(f->host);
    static const d2r_target targets[]={{0x401000,inert}};
    static const d2r_import_contract contracts[]={
        {"kernel32.dll","GetCurrentProcessId",0,D2R_CONTRACT_STDCALL,0}};
    static const char digest[]="0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    f->launch=(d2r_game_launch_spec){.targets=targets,.target_count=1,
        .contracts=contracts,.contract_count=1,.identity={digest,digest,0x400000,0x2000},
        .entry=0x401000,.command_line="Authored.exe",.module_path="C:\\Authored.exe",
        .current_directory="C:\\",.sandbox_root="/tmp"};
    f->config=(d2r_game_media_session_config){.memory=f->memory,.image=f->image,
        .launch=&f->launch,.destination=&dst,.max_pixels=1,.lifecycle=f->life,
        .input=&f->input,.approval=D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED,
        .output=&output,.output_user=f,.hooks={producers,other_media,resources,f}};
}
static int prepare(fixture *f) {
    char error[200];
    int rc=d2r_game_media_session_prepare(&f->owner,&f->config,error,sizeof error);
    if (rc) {
        const d2r_game_launch_spec *s=d2r_game_media_session_spec(f->owner);
        assert(s && s->targets!=f->launch.targets);
        f->union_view=s->targets; f->union_count=s->target_count; check_union(f);
    } else assert(error[0]);
    return rc;
}
static int abort_session(fixture *f) {
    return d2r_game_media_session_abort_unstarted(f->owner,NULL,0);
}
static void finished(fixture *f) {
    assert(!f->memory && !f->image && !f->host);
    assert(d2r_game_media_session_destroy(&f->owner) && !f->owner);
    assert(d2r_game_media_session_destroy(&f->owner));
    d2r_apple_lifecycle_destroy(f->life);
}
static void retry_case(void) {
    fixture f; init(&f); assert(prepare(&f));
    assert(f.opens==1 && f.starts==1 && registrations==2);
    assert(!d2r_game_audio_init(f.memory,D2R_DSOUND_MIX));
    assert(!prepare(&f)); /* Non-NULL output refuses reprepare, no side effects. */
    assert(f.opens==1 && registrations==2);
    assert(!d2r_game_media_session_destroy(&f.owner));
    f.pending_fence=1;
    assert(abort_session(&f)==0 && !f.closes && !f.fences);
    assert(!d2r_game_media_session_borrow(f.owner));
    fail_close=1;
    assert(abort_session(&f)==-2 && f.fences==1 && !f.closes && !f.media);
    fail_unmap=1;
    for (int i=0;i<2;++i) {
        assert(abort_session(&f)==0 && f.closes==1 && f.fences==1);
        assert(unmaps==i+1 && !f.media && !f.resources);
        assert(d2r_dispatch_memory()==f.memory);
        assert(d2r_mem_is_mapped(f.memory,D2R_DSOUND_REGION,4096));
        assert(!d2r_game_audio_init(f.memory,D2R_DSOUND_MIX));
        assert(!d2r_game_media_session_destroy(&f.owner));
        check_union(&f);
    }
    fail_unmap=0; f.pending_media=1; f.pending_resources=1;
    assert(abort_session(&f)==0 && f.media==1 && !f.resources && unmaps==3);
    assert(abort_session(&f)==0 && f.media==2 && f.resources==1 && f.memory);
    assert(!d2r_dispatch_memory() && f.closes==1 && unmaps==3);
    assert(abort_session(&f)==1 && f.resources==2 && unmaps==3);
    assert(abort_session(&f)==1 && f.resources==2 && f.closes==1);
    finished(&f);
    puts("PASS close FAILED/PENDING/READY: fence once, close once, union/arena retained, reinit refused");
}
static void child_barrier_case(void) {
    fixture f; init(&f); assert(prepare(&f));
    fail_create=fail_worker_unmap=1;
    assert(!d2r_CreateThread(f.memory,0,0x10000,0x401000,0,D2R_CREATE_SUSPENDED,0));
    assert(d2r_GetLastError()==D2R_ERROR_NOT_ENOUGH_MEMORY && worker_unmaps);
    fail_create=0;
    for (int i=0;i<2;++i) {
        assert(abort_session(&f)==-2);
        assert(!f.fences && !f.closes && !f.media && !f.resources);
        assert(d2r_dispatch_memory()==f.memory);
        assert(d2r_mem_is_mapped(f.memory,D2R_DSOUND_REGION,4096));
        assert(!d2r_game_media_session_destroy(&f.owner));
    }
    fail_worker_unmap=0;
    assert(abort_session(&f)==1 && f.fences==1 && f.closes==1);
    finished(&f);
    puts("PASS actual child rollback barrier: incomplete worker cleanup precedes every release hook");
}
static int primary(d2r_apple_session *s, void *u) {
    fixture *f=u; (void)s;
    assert(f->opens==1 && f->starts==1 && registrations==2);
    check_union(f);
    return 77; /* Native inert worker; no guest/game code executed. */
}
static void start_case(int fail) {
    fixture f; init(&f); assert(prepare(&f));
    d2r_apple_session *s=d2r_game_media_session_borrow(f.owner); assert(s);
    fail_create=fail;
    assert(d2r_apple_session_start(s,f.host,primary,&f)==!fail);
    fail_create=0;
    if (fail) {
        assert(!f.closes); /* Apple owns no output; composition fences it. */
        fail_unmap=1;
        assert(abort_session(&f)==0 && f.closes==1 && f.memory);
        fail_unmap=0;
        assert(abort_session(&f)==1);
    } else {
        assert(abort_session(&f)==-1); /* Started session cannot be aborted. */
        int result=-9, rc;
        struct timespec pause={0,1000000};
        do {
            rc=d2r_game_media_session_poll(f.owner,&result,NULL,0);
            if (!rc) { assert(result==-9); nanosleep(&pause,NULL); }
        } while (!rc);
        assert(rc==1 && result==77);
        assert(d2r_game_media_session_poll(f.owner,&result,NULL,0)==1 && result==77);
    }
    assert(f.closes==1 && f.fences==1 && f.media==1 && f.resources==1);
    finished(&f);
    puts(fail ? "PASS failed primary launch: checked rollback retains arena until audio completes" :
                "PASS real primary session: registration/attach before entry, single output close");
}
static void startup_failures(void) {
    for (int kind=0;kind<4;++kind) {
        fixture f; init(&f);
        if (kind==0) fail_registration=1;
        if (kind==1) f.fail_open=1;
        if (kind==2) f.fail_start=1;
        if (kind==3) fail_runtime=1;
        assert(!prepare(&f) && f.owner);
        assert(!d2r_game_media_session_borrow(f.owner));
        assert(d2r_game_media_session_poll(f.owner,NULL,NULL,0)==-1);
        assert(!d2r_game_media_session_destroy(&f.owner));
        if (kind!=3) {
            fail_unmap=1;
            assert(abort_session(&f)==0 && f.memory && !f.resources);
            assert(d2r_dispatch_memory()==f.memory);
            fail_unmap=0;
        }
        assert(abort_session(&f)==1 && !d2r_dispatch_memory());
        assert(f.closes==(kind==2) && f.fences==1);
        finished(&f);
    }
    puts("PASS partial registration, output open/start and runtime prepare failures: retained abort ownership");
}
static void early_rejection(void) {
    fixture f; init(&f);
    uint32_t n; const d2r_target *audio=d2r_dsound_targets(&n); assert(n);
    d2r_target collision={audio[0].addr,inert};
    f.launch.targets=&collision;
    assert(!prepare(&f) && !f.owner && !d2r_dispatch_memory());
    assert(!registrations && !f.opens && !f.resources);
    f.config.approval=D2R_GAME_AUDIO_REGISTRATION_UNDECIDED;
    assert(!prepare(&f) && !f.owner);
    assert(d2r_mem_is_free(f.memory,D2R_DSOUND_REGION,4096));
    assert(!d2r_pe_destroy(f.image)); assert(!d2r_mem_destroy(f.memory));
    d2r_u32_host_destroy(f.host); d2r_apple_lifecycle_destroy(f.life);
    init(&f); f.launch.entry=0; /* Refusal before runtime ownership transfer. */
    assert(!prepare(&f) && !f.owner && !f.resources && !d2r_dispatch_memory());
    assert(!d2r_pe_destroy(f.image)); assert(!d2r_mem_destroy(f.memory));
    d2r_u32_host_destroy(f.host); d2r_apple_lifecycle_destroy(f.life);
    init(&f); f.config.output=NULL;
    assert(prepare(&f) && !f.opens && !f.starts);
    assert(abort_session(&f)==1 && !f.closes); finished(&f);
    puts("PASS union collision/undecided approval rejected without activation; NULL output has no backend effects");
}
int main(void) {
    alarm(20); image_init();
    retry_case(); child_barrier_case(); start_case(1); start_case(0); startup_failures(); early_rejection();
    puts("game media session: PASS (authored portable composition; no game/device activation)");
    return 0;
}
