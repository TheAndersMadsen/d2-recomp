/* Executes production probe entry + its actual pre-entry owner. Authored PE,
 * real runtime/group/binding/gfx; wrappers inject failures at API boundaries. */
#define D2R_NO_WIN32_ALIASES 1
#define D2R_BOOT_MEDIA_PREFLIGHT 1
#define main boot_probe_entry
#include "../../platform/host/boot_probe.c"
#undef main
#include <assert.h>

static int guest_calls, legacy_lanes, opens, closes, starts;
static int fail_open, fail_start, fail_registration, fail_create;
static int fail_audio_unmap, fail_worker_unmap, fail_arena, fail_close;
static int fail_image, fail_runtime, gfx_uninstalls, arena_attempts;
static int watchdog_joins;
static boot_media *active;
static const d2r_target *borrowed_union;
static uint32_t union_count;
static void never_run(d2r_cpu *cpu) { (void)cpu; ++guest_calls; }
const d2r_target g_d2r_targets[] = {{0x401000, never_run}};
const uint32_t g_d2r_target_count = 1;
const d2r_import_contract g_d2r_import_contracts[] = {
    {"kernel32.dll", "GetCurrentProcessId", 0, D2R_CONTRACT_STDCALL, 0}
};
const uint32_t g_d2r_import_contract_count = 1;
static int legacy_register(d2r_memory *m) { (void)m; ++legacy_lanes; return 0; }
const d2r_boot_lane g_d2r_boot_lanes[] = {{"sentinel", "linked", legacy_register}};
const uint32_t g_d2r_boot_lane_count = 1;

int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a,
                         void *(*fn)(void *), void *u) {
    if (fail_create) return EAGAIN;
    return __real_pthread_create(t,a,fn,u);
}
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t thread, void **result) {
    int watchdog_join = active && active->watchdog_started &&
                        pthread_equal(thread, active->watchdog);
    int rc = __real_pthread_join(thread, result);
    if (!rc && watchdog_join) ++watchdog_joins;
    return rc;
}
int __real_d2r_d2gfx_install(d2r_memory *, const d2r_target *, uint32_t, uint32_t);
int __wrap_d2r_d2gfx_install(d2r_memory *m, const d2r_target *targets,
                            uint32_t count, uint32_t modes) {
    assert(active && active->owner);
    const d2r_game_launch_spec *s = d2r_game_media_session_spec(active->owner);
    assert(s && s->targets == targets && s->target_count == count);
    assert(targets != g_d2r_targets && count > g_d2r_target_count);
    return __real_d2r_d2gfx_install(m, targets, count, modes);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if ((a == D2R_DSOUND_REGION && fail_audio_unmap) ||
        (a != D2R_DSOUND_REGION && fail_worker_unmap)) return -1;
    return __real_d2r_mem_unmap(m,a,n);
}
int __real_d2r_register_shim_ordinal(const char *, uint32_t, d2r_shim_fn, uint32_t, d2r_conv);
int __wrap_d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
    d2r_shim_fn fn, uint32_t n, d2r_conv conv) {
    if (fail_registration && !strcmp(dll,"dsound.dll") && ordinal == 2) return -1;
    return __real_d2r_register_shim_ordinal(dll,ordinal,fn,n,conv);
}
int __real_d2r_dispatch_add_image(d2r_pe_image *);
int __wrap_d2r_dispatch_add_image(d2r_pe_image *image) {
    return fail_runtime ? -1 : __real_d2r_dispatch_add_image(image);
}
int __real_d2r_game_audio_try_close(d2r_game_audio_binding **);
int __wrap_d2r_game_audio_try_close(d2r_game_audio_binding **p) {
    if (fail_close) { --fail_close; return -1; } /* defensive failure mapping */
    return __real_d2r_game_audio_try_close(p);
}
static void check_union(void) {
    if (!borrowed_union) return;
    assert(union_count > 1 && borrowed_union[0].fn == never_run);
    for (uint32_t i=1; i<union_count; ++i)
        assert(borrowed_union[i-1].addr < borrowed_union[i].addr);
}
void __real_d2r_d2gfx_uninstall(d2r_memory *);
void __wrap_d2r_d2gfx_uninstall(d2r_memory *m) {
    assert(active && active->fenced && !active->watchdog_started);
    assert(d2r_dispatch_memory() == m);
    assert(d2r_mem_is_free(m,D2R_DSOUND_REGION,4096));
    check_union();
    ++gfx_uninstalls;
    __real_d2r_d2gfx_uninstall(m);
}
int __real_d2r_pe_destroy(d2r_pe_image *);
int __wrap_d2r_pe_destroy(d2r_pe_image *image) {
    if (active) {
        assert(active->fenced && !active->gfx && !d2r_dispatch_memory());
        check_union();
    }
    return fail_image ? -1 : __real_d2r_pe_destroy(image);
}
int __real_d2r_mem_destroy(d2r_memory *);
int __wrap_d2r_mem_destroy(d2r_memory *m) {
    if (active) {
        assert(active->fenced && !active->watchdog_started && !active->gfx);
        assert(!d2r_dispatch_memory() && !active->image);
        check_union();
        ++arena_attempts;
    }
    return fail_arena ? -1 : __real_d2r_mem_destroy(m);
}
static void *output_open(void *u, d2r_dsound_output_render_fn render, void *ctx) {
    assert(u == active && render); (void)ctx; ++opens;
    return fail_open ? NULL : u;
}
static int output_start(void *u, void *stream) {
    assert(u == stream); ++starts; return fail_start ? -1 : 0;
}
static void output_close(void *u, void *stream) {
    assert(u == stream && u == active);
    /* Failed start closes before any producer was admitted. */
    assert(fail_start || (active->fenced && !active->watchdog_started));
    ++closes;
}
static const d2r_dsound_output_hooks output = {output_open,output_start,output_close};
static const char *image_path, *pe_hash, *closure_hash, *sandbox;
static d2r_game_launch_spec launch;
static void fixture(boot_media *b, int gfx) {
    memset(b,0,sizeof *b); active=b; borrowed_union=NULL;
    opens=closes=starts=gfx_uninstalls=arena_attempts=watchdog_joins=0;
    fail_open=fail_start=fail_registration=fail_create=fail_runtime=0;
    fail_audio_unmap=fail_worker_unmap=fail_arena=fail_close=fail_image=0;
    unsigned char pe[1536]; FILE *f=fopen(image_path,"rb"); assert(f);
    assert(fread(pe,1,sizeof pe,f)==sizeof pe); fclose(f);
    b->memory=d2r_mem_reserve(); assert(b->memory);
    assert(!d2r_pe_load(b->memory,pe,sizeof pe,0,&b->image));
    if (gfx) assert(!d2r_mem_map(b->memory,D2R_D2GFX_MODE_TABLE & ~4095u,
                                4096,D2R_PROT_READ|D2R_PROT_WRITE));
    launch=(d2r_game_launch_spec){.targets=g_d2r_targets,.target_count=1,
        .contracts=g_d2r_import_contracts,.contract_count=1,
        .identity={pe_hash,closure_hash,0x400000,0x2000},.entry=0x401000,
        .command_line="Authored.exe",.module_path="C:\\Authored.exe",
        .current_directory="C:\\",.sandbox_root=sandbox};
}
static int prepare(boot_media *b, int gfx) {
    char error[256]="";
    int rc=boot_media_prepare(b,&launch,&output,b,gfx,60,error,sizeof error);
    if (rc) {
        const d2r_game_launch_spec *s=d2r_game_media_session_spec(b->owner);
        borrowed_union=s->targets; union_count=s->target_count;
        assert(borrowed_union!=g_d2r_targets); check_union();
        assert(b->watchdog_started);
    }
    return rc;
}
static int cleanup(boot_media *b) { return boot_media_abort(b,NULL,0); }
static void complete(boot_media *b) {
    assert(cleanup(b)==1);
    borrowed_union=NULL; /* production owner released it */
    assert(!b->owner && !b->memory && !b->image && !b->life && !b->sync_ready);
    assert(cleanup(b)==1); /* repeat success cannot close twice */
    active=NULL;
}
static void retained_case(void) {
    boot_media b; fixture(&b,1); assert(prepare(&b,1));
    fail_close=1;
    assert(cleanup(&b)==-2 && b.fenced && !b.watchdog_started && !closes);
    assert(b.owner && b.memory && b.gfx && watchdog_joins==1);
    fail_audio_unmap=1;
    for (int i=0; i<2; ++i) {
        assert(cleanup(&b)==0 && closes==1 && b.gfx && !gfx_uninstalls);
        assert(b.memory && b.image && d2r_dispatch_memory()==b.memory);
        assert(!d2r_game_media_session_destroy(&b.owner)); check_union();
    }
    fail_audio_unmap=0; fail_image=1;
    assert(cleanup(&b)==0 && gfx_uninstalls==1 && !b.gfx && b.image && b.memory);
    assert(!d2r_dispatch_memory());
    fail_image=0; fail_arena=1;
    assert(cleanup(&b)==0 && !b.image && b.memory && arena_attempts==1);
    assert(cleanup(&b)==0 && arena_attempts==2 && closes==1);
    fail_arena=0; complete(&b);
    assert(closes==1 && gfx_uninstalls==1 && arena_attempts==3 && watchdog_joins==1);
    puts("PASS production fence joined watchdog; FAILED/PENDING retain union/arena; gfx uninstall before free; close once");
}
static void child_case(void) {
    boot_media b; fixture(&b,0); assert(prepare(&b,0));
    fail_create=fail_worker_unmap=1;
    assert(!d2r_CreateThread(b.memory,0,0x10000,0x401000,0,D2R_CREATE_SUSPENDED,0));
    fail_create=0;
    assert(cleanup(&b)==-2 && !b.fenced && b.watchdog_started && !closes);
    assert(b.memory && b.owner && d2r_dispatch_memory()==b.memory);
    fail_worker_unmap=0; complete(&b); assert(closes==1);
    puts("PASS real child rollback barrier precedes watchdog fence and output close");
}
static void failures(void) {
    for (int kind=0; kind<7; ++kind) {
        boot_media b; fixture(&b,0);
        if (kind==0) fail_open=1;
        if (kind==1) fail_start=1;
        if (kind==2) fail_registration=1;
        if (kind==3) fail_runtime=1;
        if (kind==4) fail_create=1; /* actual watchdog creation failure */
        if (kind==5) launch.identity.pe_sha256="invalid";
        /* kind 6: native gfx install cannot use absent mode table. */
        assert(!prepare(&b,kind==6));
        if (kind==5) assert(!b.owner); else assert(b.owner);
        fail_arena=1;
        assert(cleanup(&b)==0 && b.memory && !b.image);
        if (b.owner) assert(!d2r_game_media_session_destroy(&b.owner));
        fail_arena=0; complete(&b);
        assert(closes==((kind==1 || kind==4 || kind==6) ? 1 : 0));
    }
    puts("PASS production startup failures: output open/start, partial registration, runtime, watchdog, identity, gfx");
}
int main(int argc, char **argv) {
    assert(argc==5); alarm(20);
    image_path=argv[1]; pe_hash=argv[2]; closure_hash=argv[3]; sandbox=argv[4];
    char *entry_argv[]={"probe","--image",argv[1],"--preflight-only",
        "--media-preflight","--media-pe-sha256",argv[2],
        "--media-closure-sha256",argv[3],"--module-path","C:\\Authored.exe",
        "--cwd","C:\\","--root",argv[4],"--timeout","60"};
    assert(!boot_probe_entry((int)(sizeof entry_argv/sizeof *entry_argv),entry_argv));
    assert(!legacy_lanes && !guest_calls && !g_mem && !d2r_dispatch_memory());
    puts("PASS actual probe entry selects exclusive preflight; no legacy lanes or guest entry");
    /* Reject unsafe guest activation before loading/initializing anything. */
    char *unsafe_argv[sizeof entry_argv/sizeof *entry_argv + 2];
    memcpy(unsafe_argv,entry_argv,sizeof entry_argv);
    unsafe_argv[sizeof entry_argv/sizeof *entry_argv]="--entry";
    unsafe_argv[sizeof entry_argv/sizeof *entry_argv + 1]="0x401000";
    assert(boot_probe_entry((int)(sizeof unsafe_argv/sizeof *unsafe_argv),unsafe_argv)==2);
    assert(!d2r_dispatch_memory());
    retained_case(); child_case(); failures();
    assert(!guest_calls && !legacy_lanes);
    puts("audio activation prerequisite: PASS (no guest boot, no native playback)");
    return 0;
}
