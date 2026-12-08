/* Authored fixtures reused from the accepted resource and host recipes. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1
#define pe legacy_pe
#define main legacy_resources_main
#include "../../platform/apple/checks/resources_test.c"
#undef main
#undef pe
#include "apple_primary_host.h"
#include "apple_primary_host_fixture.h"
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>

static int allocation_countdown, fail_input, fail_release, fail_runtime;
static int image_frees, joins, started, releases, cases;
static uintptr_t tracked_image;
static d2r_mem_owner marker;
static d2r_apple_primary_host *active;
void *__real_calloc(size_t, size_t);
void *__wrap_calloc(size_t n, size_t z) {
    if (allocation_countdown && !--allocation_countdown) return NULL;
    return __real_calloc(n, z);
}
void __real_free(void *);
void __wrap_free(void *p) {
    if (tracked_image && (uintptr_t)p == tracked_image) ++image_frees;
    __real_free(p);
}
int __real_munmap(void *, size_t);
int __wrap_munmap(void *p, size_t n) {
    if (n == (UINT64_C(1) << 32) && fail_release) {
        --fail_release; errno = EBUSY; return -1;
    }
    return __real_munmap(p, n);
}
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_join(pthread_t t, void **r) {
    int rc = __real_pthread_join(t, r);
    if (!rc) ++joins;
    return rc;
}
d2r_u32_host *__real_d2r_u32_host_create(const d2r_u32_host_config *, const d2r_u32_host_services *);
d2r_u32_host *__wrap_d2r_u32_host_create(const d2r_u32_host_config *c, const d2r_u32_host_services *s) {
    if (fail_input) { fail_input = 0; return NULL; }
    return __real_d2r_u32_host_create(c, s);
}
int __real_d2r_game_runtime_destroy(d2r_game_runtime **);
int __wrap_d2r_game_runtime_destroy(d2r_game_runtime **r) {
    if (r && *r && fail_runtime) { --fail_runtime; return 0; }
    return __real_d2r_game_runtime_destroy(r);
}
static void released(d2r_mem_owner *m) {
    assert(m == &marker && !d2r_dispatch_memory());
    assert(!started || joins == 1);
    ++releases;
    /* A release callback cannot reenter the bridge while it drives cleanup. */
    assert(!d2r_apple_primary_host_start(active));
    assert(!d2r_apple_primary_host_stop(active, 2));
    assert(d2r_apple_primary_host_abort_unstarted(active, NULL, NULL, 0) == -1);
    d2r_apple_primary_host *alias = active;
    assert(!d2r_apple_primary_host_destroy(&alias, NULL) && alias == active);
}
static int verify_authored(const void *b, size_t n, void *u, char *e, size_t z) {
    (void)u; (void)e; (void)z;
    return n == sizeof pe && !memcmp(b, pe, n);
}
static const d2r_guest_certificate *const certs[] = {&d2r_game_primary_host_certificate};
static int surface(void *u, uint32_t w, uint32_t h) { (void)u; (void)w; (void)h; assert(0); return 0; }
static void drop(void *u, int h) { (void)u; (void)h; assert(0); }
static void palette(void *u, const d2r_palette *p) { (void)u; (void)p; assert(0); }
static void upload(void *u, int h, const uint32_t *p, uint32_t n, const d2r_rect *r) {
    (void)u; (void)h; (void)p; (void)n; (void)r; assert(0);
}
static void present(void *u, int h) { (void)u; (void)h; assert(0); }
static const d2r_video_backend destination = {"unused", NULL, surface, drop, palette, upload, present};
static void *wrong_thread(void *unused) {
    (void)unused;
    assert(!d2r_apple_primary_host_start(active));
    assert(!d2r_apple_primary_host_stop(active, 9));
    assert(d2r_apple_primary_host_poll(active, 0, NULL, NULL, 0) == -1);
    assert(d2r_apple_primary_host_abort_unstarted(active, NULL, NULL, 0) == -1);
    d2r_apple_primary_host *alias = active;
    assert(!d2r_apple_primary_host_destroy(&alias, NULL) && alias == active);
    return NULL;
}
/* 0 return, 1 guest stop, 2 owner stop, 3 prepared abort, 4 bad spec,
 * 5 host allocation refusal, 6 input creation failure after host acquisition,
 * 7 session failure, 8 runtime failure, 9 bridge allocation refusal,
 * 10 moved raw release retries, 11 running arena retries,
 * 12 running runtime-destroy retries, 13 abort runtime-destroy retries. */
static void scenario(const char *root, int kind) {
    image_frees = joins = started = releases = 0;
    d2r_pe_reset_thunk_region(); /* Previous scenario fully destroyed. */
    d2r_apple_resources source = {0};
    assert(d2r_apple_resources_prepare(&source, root, verify_authored, NULL, NULL, 0));
    d2r_apple_controls controls;
    d2r_apple_controls_init(&controls, NULL);
    d2r_apple_user32_input input;
    d2r_apple_user32_input_init(&input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *life = d2r_apple_lifecycle_create(NULL, NULL); assert(life);
    uint32_t args[2] = {(kind == 1) ? 1u : (kind == 2) ? 2u : 0u, 73};
    d2r_game_launch_spec spec = {.targets=&d2r_game_primary_host_target, .target_count=1,
        .contracts=&d2r_game_primary_host_contract, .contract_count=1,
        .identity={D2R_TEST_PE_SHA256,D2R_TEST_CLOSURE_SHA256,0x400000,0x2000},
        .entry=0x401000, .arguments=args, .argument_count=2, .command_line="authored.exe",
        .module_path="C:\\authored.exe", .current_directory="C:\\", .sandbox_root=root,
        .guest_certificates=certs, .guest_certificate_count=1};
    active = NULL;
    /* Checked move rejection: empty and copied sources leave original intact. */
    d2r_apple_resources empty = {0}, copy = source;
    assert(!d2r_apple_primary_host_prepare(&active, &empty, &spec, &destination, 1, life, &input, NULL, 0));
    assert(!active);
    assert(!d2r_apple_primary_host_prepare(&active, &copy, &spec, &destination, 1, life, &input, NULL, 0));
    assert(!active && !memcmp(&copy, &source, sizeof copy));
    tracked_image = (uintptr_t)source.image;
    marker = (d2r_mem_owner){.release=released};
    d2r_mem_attach_owner(source.memory, &marker);
    if (kind == 4 || kind == 10) spec.entry = 1;
    if (kind == 5) allocation_countdown = 2;
    if (kind == 6) fail_input = 1;
    if (kind == 8) spec.identity.pe_sha256 = "invalid";
    if (kind == 9) allocation_countdown = 1;
    char error[256];
    int ok = d2r_apple_primary_host_prepare(&active, &source, &spec,
        kind == 7 ? NULL : &destination, 1, life, &input, error, sizeof error);
    if (kind == 9) {
        assert(!ok && !active && !memcmp(&source, &copy, sizeof copy));
        /* Retry before move is legitimate; no authority has left source. */
        assert(d2r_apple_primary_host_prepare(&active, &source, &spec, &destination, 1, life, &input, error, sizeof error));
    } else assert(ok == !((kind >= 4 && kind <= 8) || kind == 10));
    assert(active && !memcmp(&source, &empty, sizeof source));
    assert(d2r_apple_resources_destroy(&source, NULL, 0));
    assert(!releases && !image_frees);
    /* Occupied output rejection must leave even a new source untouched. */
    d2r_apple_primary_host *saved = active;
    assert(!d2r_apple_primary_host_prepare(&active, &source, &spec, &destination, 1, life, &input, NULL, 0));
    assert(active == saved);
    pthread_t t; assert(!pthread_create(&t, NULL, wrong_thread, NULL));
    assert(!__real_pthread_join(t, NULL));
    assert(!d2r_apple_primary_host_destroy(&active, NULL) && active == saved);
    d2r_game_primary_host_result result = {0};
    int run = kind <= 2 || kind == 11 || kind == 12;
    if (kind == 10 || kind == 11 || kind == 6) fail_release = 2;
    if (kind == 12 || kind == 13) fail_runtime = 2;
    if (run) {
        assert(d2r_apple_primary_host_start(active)); started = 1;
        assert(!d2r_apple_primary_host_start(active));
        assert(d2r_apple_primary_host_abort_unstarted(active, NULL, NULL, 0) == -1);
        if (kind == 2) assert(d2r_apple_primary_host_stop(active, 19));
    }
    int rc, retries = 0;
    do {
        rc = run ? d2r_apple_primary_host_poll(active, 0, &result, error, sizeof error)
                 : d2r_apple_primary_host_abort_unstarted(active, &result, error, sizeof error);
        if (rc == -2) {
            ++retries;
            assert(!result.complete && !d2r_apple_primary_host_destroy(&active, NULL));
            if (kind == 10 || kind == 11 || kind == 6) assert(!releases && !image_frees);
            if (!run) assert(!d2r_apple_primary_host_start(active));
        } else assert(rc == 0 || rc == 1);
        sched_yield();
    } while (rc != 1);
    assert(retries == ((kind == 6 || kind >= 10) ? 2 : 0));
    assert(releases == 1 && image_frees == 1 && !input.host);
    assert(result.complete && result.cleanup_status == 1);
    if (run) {
        assert(joins == 1 && result.snapshot_valid && result.run_valid);
        assert(result.stop_code_valid);
        assert(result.stop_code == (kind == 1 ? 73u : kind == 2 ? 19u : 0u));
        if (kind != 1 && kind != 2) assert(result.eax_valid && result.eax == 73);
    } else assert(!result.started && !joins);
    d2r_game_primary_host_result final = {0};
    assert(d2r_apple_primary_host_destroy(&active, &final) && !active);
    assert(!memcmp(&result, &final, sizeof final));
    assert(d2r_apple_primary_host_destroy(&active, NULL));
    assert(releases == 1 && image_frees == 1);
    tracked_image = 0;
    d2r_apple_lifecycle_destroy(life);
    printf("PASS bridge scenario %d (retries=%d)\n", kind, retries); ++cases;
}
int main(int argc, char **argv) {
    alarm(25);
    assert(argc == 2);
    assert(!legacy_resources_main(argc, argv));
    assert(!d2r_apple_primary_host_destroy(NULL, NULL));
    for (int i = 0; i < 14; ++i) scenario(argv[1], i);
    printf("PASS %d Apple move/primary host scenarios; real joins and exactly-once image/arena release\n", cases);
    return 0;
}
