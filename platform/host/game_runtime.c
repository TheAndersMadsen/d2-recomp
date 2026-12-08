#define D2R_NO_WIN32_ALIASES 1
#include "game_runtime.h"
#include "d2r/kernel32_memory_adapters.h"
#include "d2r/kernel32_process_adapters.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/kernel32_sync_adapters.h"
#include "d2r/kernel32_text_adapters.h"
#include "d2r/advapi_adapters.h"
#include "d2r/user32_adapters.h"
#include "d2r/gdi32_adapters.h"
#include "d2r/misc_adapters.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/import_gap_adapters.h"
#include "d2r/kernel32_boot_adapters.h"
#include "d2r/socket_stub_adapters.h"
#include "d2r/winsock_adapters.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct d2r_game_runtime {
    pthread_t owner;
    uint64_t thread_group;
    d2r_guest_session *guest_session;
    int owns_guest_session;
    d2r_memory *memory;
    d2r_pe_image *image;
    d2r_game_launch_spec spec;
    d2r_game_runtime_ledger ledger;
    d2r_game_registry_seed *seeds;
    uint32_t arguments[D2R_SHIM_MAX_ARGS];
    d2r_user32_backend input;
    char command_line[1024], module[512], cwd[260], root[512];
    char pe_digest[65], closure_digest[65];
};
static atomic_flag process_token = ATOMIC_FLAG_INIT;

static int fail(char *error, size_t size, const char *message) {
    if (error && size) snprintf(error, size, "%s", message);
    return 0;
}
static int bounded(const char *s, size_t cap) {
    if (!s || !*s) return 0;
    for (size_t i = 0; i < cap; ++i) if (!s[i]) return 1;
    return 0;
}
static int digest(const char *s) {
    if (!bounded(s, 65) || strlen(s) != 64) return 0;
    for (size_t i = 0; i < 64; ++i)
        if (!((s[i] >= '0' && s[i] <= '9') ||
              (s[i] >= 'a' && s[i] <= 'f'))) return 0;
    return 1;
}
static int windows_absolute(const char *s) {
    return strlen(s) >= 3 &&
        ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) &&
        s[1] == ':' && s[2] == '\\';
}
/* Match winshim's import representation before acquiring global state. */
static int registry_path(const char *path) {
    if (!bounded(path, 520)) return 0;
    const char *sep = strchr(path, '\\');
    if (!sep) return 0;
    size_t root = (size_t)(sep - path);
    if (!((root == 4 && (!memcmp(path, "HKCU", 4) ||
                        !memcmp(path, "HKLM", 4) ||
                        !memcmp(path, "HKCR", 4) ||
                        !memcmp(path, "HKCC", 4))) ||
          (root == 3 && !memcmp(path, "HKU", 3)))) return 0;
    const char *last = strrchr(sep + 1, '\\');
    if (last && (size_t)(last - sep - 1) >= 512) return 0;
    size_t component = 0;
    for (const char *p = sep + 1; *p; ++p) {
        if (*p == '\\') component = 0;
        else if (++component >= 128) return 0;
    }
    return 1;
}
static int validate(d2r_memory *mem, d2r_pe_image *img,
                    const d2r_game_launch_spec *s) {
    if (!mem || !img || !s || !d2r_mem_is_arena(mem) || d2r_mem_failed(mem) ||
        (s->guest_session && (s->guest_certificates || s->guest_certificate_count)) ||
        (!!s->guest_certificates != !!s->guest_certificate_count) ||
        !s->targets || !s->target_count ||
        !s->contracts || !s->contract_count ||
        s->argument_count > D2R_SHIM_MAX_ARGS ||
        (s->argument_count && !s->arguments) ||
        (s->registry_count && !s->registry) || s->registry_count > 4096 ||
        !digest(s->identity.pe_sha256) || !digest(s->identity.closure_sha256) ||
        s->identity.image_base != d2r_pe_base(img) ||
        s->identity.image_size != d2r_pe_size_of_image(img) ||
        s->entry != d2r_pe_entry(img) || !s->entry ||
        !d2r_mem_host_ptr(mem, s->entry, 1) ||
        !bounded(s->command_line, 1024) || !bounded(s->module_path, 512) ||
        !bounded(s->current_directory, 260) || !bounded(s->sandbox_root, 512) ||
        !windows_absolute(s->module_path) ||
        !windows_absolute(s->current_directory) || s->sandbox_root[0] != '/')
        return 0;
    int entry_found = 0;
    for (uint32_t i = 0; i < s->target_count; ++i) {
        if (!s->targets[i].fn || !s->targets[i].addr ||
            (i && s->targets[i-1].addr >= s->targets[i].addr)) return 0;
        if (s->targets[i].addr == s->entry) entry_found = 1;
    }
    for (uint32_t i = 0; i < s->contract_count; ++i) {
        const d2r_import_contract *c = &s->contracts[i];
        if (!bounded(c->dll, 256) || (c->name && !bounded(c->name, 256)) ||
            (!c->name && !c->ordinal) || (c->name && c->ordinal) ||
            c->conv > D2R_CONTRACT_UNKNOWN || c->stack_bytes < -1 ||
            (c->stack_bytes >= 0 && c->stack_bytes % 4)) return 0;
    }
    for (uint32_t i = 0; i < s->registry_count; ++i) {
        const d2r_game_registry_seed *r = &s->registry[i];
        if (!registry_path(r->path) || r->type > 11 ||
            (!r->data && r->size)) return 0;
    }
    return entry_found;
}
static void free_config(d2r_game_runtime *r) {
    if (r->seeds) {
        for (uint32_t i = 0; i < r->spec.registry_count; ++i) {
            free((void *)r->seeds[i].path);
            free((void *)r->seeds[i].data);
        }
        free(r->seeds);
        r->seeds = NULL;
    }
    memset(&r->spec, 0, sizeof r->spec);
    memset(&r->input, 0, sizeof r->input);
}
static int copy_config(d2r_game_runtime *r, const d2r_game_launch_spec *s) {
    r->spec = *s;
    /* Certificate storage need only survive prepare; session_create copies it. */
    r->spec.guest_certificates = NULL;
    r->spec.guest_certificate_count = 0;
#define COPY(field, buffer) do { strcpy(r->buffer, s->field); \
                                r->spec.field = r->buffer; } while (0)
    COPY(command_line, command_line);
    COPY(module_path, module);
    COPY(current_directory, cwd);
    COPY(sandbox_root, root);
    COPY(identity.pe_sha256, pe_digest);
    COPY(identity.closure_sha256, closure_digest);
#undef COPY
    if (s->argument_count)
        memcpy(r->arguments, s->arguments, s->argument_count * sizeof(uint32_t));
    r->spec.arguments = s->argument_count ? r->arguments : NULL;
    if (s->input) { r->input = *s->input; r->spec.input = &r->input; }
    r->spec.registry = NULL;
    if (!s->registry_count) return 1;
    r->seeds = calloc(s->registry_count, sizeof *r->seeds);
    if (!r->seeds) return 0;
    r->spec.registry = r->seeds;
    for (uint32_t i = 0; i < s->registry_count; ++i) {
        const d2r_game_registry_seed *src = &s->registry[i];
        d2r_game_registry_seed *dst = &r->seeds[i];
        dst->type = src->type;
        dst->size = src->size;
        char *path = malloc(strlen(src->path) + 1);
        if (!path) return 0;
        strcpy(path, src->path);
        dst->path = path;
        if (src->size) {
            uint8_t *data = malloc(src->size);
            if (!data) return 0;
            memcpy(data, src->data, src->size);
            dst->data = data;
        }
    }
    return 1;
}
/* Fixed concrete lanes: not supplied by the caller. */
static const struct {
    const char *name;
    int (*register_lane)(void);
} lanes[D2R_GAME_LANE_COUNT] = {
    {"kernel32_memory", d2r_register_kernel32_memory},
    {"kernel32_process", d2r_register_kernel32_process},
    {"kernel32_files", d2r_register_kernel32_files},
    {"kernel32_sync", d2r_register_kernel32_sync},
    {"kernel32_text", d2r_register_kernel32_text},
    {"advapi", d2r_register_advapi},
    {"user32", d2r_register_user32},
    {"gdi32", d2r_register_gdi32},
    {"misc", d2r_register_misc},
    {"audio_stub", d2r_register_audio_stubs},
    {"import_gap", d2r_register_import_gap},
    {"kernel32_boot", d2r_register_kernel32_boot},
    {"socket_stub", d2r_register_socket_stubs},
    {"winsock", d2r_register_winsock}
};
int d2r_game_runtime_quiesce(d2r_game_runtime *r, char *error, size_t size) {
    if (error && size) error[0] = 0;
    if (!r || !pthread_equal(r->owner, pthread_self()))
        return fail(error, size, "invalid or wrong-thread runtime owner");
    if (r->ledger.phase == D2R_GAME_RUNTIME_RETIRED ||
        r->ledger.phase == D2R_GAME_RUNTIME_QUIESCED) return 1;
    if (r->ledger.phase != D2R_GAME_RUNTIME_RETIRING)
        r->ledger.phase = D2R_GAME_RUNTIME_QUIESCING;
    if (r->thread_group) {
        int rc = D2R_THREAD_GROUP_COMPLETE;
        if (!r->ledger.child_admission_closed) {
            rc = d2r_thread_group_close_admission(r->thread_group);
            if (rc == D2R_THREAD_GROUP_COMPLETE)
                r->ledger.child_admission_closed = 1;
        }
        if (rc == D2R_THREAD_GROUP_COMPLETE && !r->ledger.children_joined) {
            rc = d2r_thread_group_join_barrier(r->thread_group);
            if (rc == D2R_THREAD_GROUP_COMPLETE) r->ledger.children_joined = 1;
        }
        r->ledger.thread_group_result = rc;
        if (rc != D2R_THREAD_GROUP_COMPLETE)
            return fail(error, size, rc == D2R_THREAD_GROUP_BUSY ?
                        "thread group busy; runtime retained" :
                        "thread group incomplete or invalid; runtime retained");
        rc = d2r_thread_group_end(r->thread_group);
        r->ledger.thread_group_result = rc;
        if (rc != D2R_THREAD_GROUP_COMPLETE)
            return fail(error, size, "thread group end failed; runtime retained");
        r->thread_group = 0;
        r->ledger.thread_group_ended = 1;
    }
    r->ledger.phase = D2R_GAME_RUNTIME_QUIESCED;
    return 1;
}
int d2r_game_runtime_retire(d2r_game_runtime *r, char *error, size_t size) {
    if (error && size) error[0] = 0;
    if (!r || !pthread_equal(r->owner, pthread_self()))
        return fail(error, size, "invalid or wrong-thread runtime owner");
    if (r->ledger.phase == D2R_GAME_RUNTIME_RETIRED) return 1;
    r->ledger.phase = D2R_GAME_RUNTIME_RETIRING;
    if (!d2r_game_runtime_quiesce(r, error, size)) return 0;
    r->ledger.phase = D2R_GAME_RUNTIME_RETIRING;
    uint32_t bits = r->ledger.attempted_lanes;
    if (r->ledger.input_attempted) d2r_user32_set_backend(NULL);
#define HAS(lane) (bits & (1u << D2R_GAME_LANE_##lane))
    if (HAS(WINSOCK)) d2r_winsock_reset();
    if (HAS(SOCKET_STUB)) d2r_socket_stub_reset();
    if (HAS(BOOT)) d2r_kernel32_boot_reset();
    /* No decoder lifecycle was installed by this baseline. */
    if (HAS(AUDIO_STUB)) (void)d2r_audio_set_bink_lifecycle(NULL);
    if (HAS(MISC)) d2r_misc_reset();
    if (HAS(GDI32) || HAS(USER32)) {
        d2r_user32_reset();
        d2r_user32_set_memory(NULL); /* reset does not clear this pointer */
    }
    if (HAS(ADVAPI)) d2r_advapi_reset();
    if (HAS(TEXT)) d2r_kernel32_text_reset();
    if (HAS(SYNC)) d2r_kernel32_sync_reset();
    if (HAS(FILES)) d2r_kernel32_files_reset();
    if (HAS(PROCESS)) d2r_kernel32_process_reset();
#undef HAS
    r->ledger.retired_lanes = bits;
    if (r->ledger.process_attempted) {
        d2r_registry_reset();
        d2r_file_set_root(NULL);
        d2r_shim_set_module_path("C:\\Game.exe");
        d2r_shim_set_command_line(r->memory, "Game.exe");
    }
    if (r->ledger.dispatch_attempted) {
        d2r_dispatch_shutdown();
        r->ledger.tables_retired = 1;
    }
    /* The caller's arena/trap hook and PE are borrowed, never acquired here. */
    r->memory = NULL;
    r->image = NULL;
    free_config(r);
    r->ledger.phase = D2R_GAME_RUNTIME_RETIRED;
    return 1;
}
int d2r_game_runtime_prepare(d2r_game_runtime **out, d2r_memory *mem,
                            d2r_pe_image *img, const d2r_game_launch_spec *s,
                            char *error, size_t size) {
    if (error && size) error[0] = 0;
    if (!out || *out || !validate(mem, img, s))
        return fail(error, size, "invalid launch specification or loaded image");
    d2r_game_runtime *r = calloc(1, sizeof *r);
    if (!r) return fail(error, size, "runtime allocation failed");
    r->owner = pthread_self();
    if (!copy_config(r, s)) {
        free_config(r); free(r);
        return fail(error, size, "launch configuration allocation failed");
    }
    if (atomic_flag_test_and_set(&process_token)) {
        free_config(r); free(r);
        return fail(error, size, "runtime token busy");
    }
    /* Catch the common legacy dispatcher case; external exclusion is still
     * mandatory for legacy adapter-only users and concurrent global mutation. */
    if (d2r_dispatch_memory()) {
        atomic_flag_clear(&process_token);
        free_config(r); free(r);
        return fail(error, size, "legacy dispatcher is active");
    }
    /* Bind before any dispatcher/configuration mutation or possible entry.
     * Failure must leave an unrelated group and its globals untouched. */
    r->guest_session = s->guest_session;
    if (s->guest_certificates) {
        r->guest_session = d2r_guest_session_create(s->guest_certificates,
                                                   s->guest_certificate_count);
        if (!r->guest_session) {
            atomic_flag_clear(&process_token);
            free_config(r); free(r);
            return fail(error, size, "guest session creation refused");
        }
        r->owns_guest_session = 1;
    }
    r->spec.guest_session = r->guest_session;
    d2r_thread_stop_binding binding;
    int group_rc;
    if (r->guest_session) {
        group_rc = d2r_dispatch_worker_binding(r->guest_session, &binding);
        if (!group_rc)
            group_rc = d2r_thread_group_begin_stop(mem, &binding, &r->thread_group);
    } else {
        group_rc = d2r_thread_group_begin(mem, &r->thread_group);
    }
    if (group_rc != D2R_THREAD_GROUP_COMPLETE) {
        if (r->owns_guest_session) d2r_guest_session_destroy(r->guest_session);
        atomic_flag_clear(&process_token);
        free_config(r); free(r);
        return fail(error, size, "thread group binding refused");
    }
    r->ledger.thread_group_started = 1;
    *out = r;
    r->memory = mem; r->image = img;
    r->ledger.phase = D2R_GAME_RUNTIME_PREPARING;
    r->ledger.dispatch_attempted = 1;
    d2r_dispatch_init(mem, r->spec.targets, r->spec.target_count);
    r->ledger.image_attempted = 1;
    if (d2r_dispatch_add_image(img) < 0) {
        fail(error, size, "dispatch add-image failed"); goto rollback;
    }
    r->ledger.contracts_attempted = 1;
    d2r_dispatch_set_contracts(r->spec.contracts, r->spec.contract_count);
    r->ledger.process_attempted = 1;
    d2r_shim_set_command_line(mem, r->spec.command_line);
    d2r_shim_set_module_path(r->spec.module_path);
    d2r_file_set_root(r->spec.sandbox_root);
    d2r_registry_set_persist(r->spec.registry_save, NULL, r->spec.registry_context);
    for (uint32_t i = 0; i < r->spec.registry_count; ++i) {
        const d2r_game_registry_seed *seed = &r->seeds[i];
        if (!d2r_registry_import(seed->path, seed->type, seed->data, seed->size)) {
            fail(error, size, "registry seed import failed"); goto rollback;
        }
    }
    for (unsigned i = 0; i < D2R_GAME_LANE_COUNT; ++i) {
        r->ledger.attempted_lanes |= 1u << i;
        if (lanes[i].register_lane() < 0) {
            fail(error, size, lanes[i].name); goto rollback;
        }
        r->ledger.completed_lanes |= 1u << i;
    }
    r->ledger.cwd_attempted = 1;
    if (d2r_kernel32_files_set_current_directory(r->spec.current_directory) < 0) {
        fail(error, size, "current directory refused"); goto rollback;
    }
    if (r->spec.input) {
        r->ledger.input_attempted = 1;
        d2r_user32_set_backend(r->spec.input);
    }
    r->ledger.phase = D2R_GAME_RUNTIME_PREPARED;
    return 1;
rollback:
    (void)d2r_game_runtime_retire(r, NULL, 0);
    return 0;
}
int d2r_game_runtime_destroy(d2r_game_runtime **owner) {
    if (!owner) return 0;
    d2r_game_runtime *r = *owner;
    if (!r) return 1;
    if (!pthread_equal(r->owner, pthread_self()) ||
        r->ledger.phase != D2R_GAME_RUNTIME_RETIRED) return 0;
    if (r->owns_guest_session) d2r_guest_session_destroy(r->guest_session);
    free(r);
    *owner = NULL;
    atomic_flag_clear(&process_token);
    return 1;
}
const d2r_game_launch_spec *d2r_game_runtime_spec(const d2r_game_runtime *r) {
    return r && pthread_equal(r->owner, pthread_self()) &&
        (r->ledger.phase == D2R_GAME_RUNTIME_PREPARED ||
         r->ledger.phase == D2R_GAME_RUNTIME_RETIRING ||
         r->ledger.phase == D2R_GAME_RUNTIME_QUIESCING ||
         r->ledger.phase == D2R_GAME_RUNTIME_QUIESCED) ? &r->spec : NULL;
}
int d2r_game_runtime_inspect(const d2r_game_runtime *r,
                            d2r_game_runtime_ledger *out) {
    if (!r || !out || !pthread_equal(r->owner, pthread_self())) return 0;
    *out = r->ledger;
    return 1;
}

d2r_guest_session *d2r_game_runtime_guest_session(const d2r_game_runtime *r) {
    return r && pthread_equal(r->owner, pthread_self()) ? r->guest_session : NULL;
}
int d2r_game_runtime_request_stop(d2r_game_runtime *r, uint32_t code) {
    if (!r || !pthread_equal(r->owner, pthread_self()) || !r->guest_session ||
        r->ledger.phase == D2R_GAME_RUNTIME_RETIRED) return 0;
    /* Existing CPU publication API; this control CPU never enters guest code. */
    d2r_cpu control;
    d2r_cpu_init(&control, NULL);
    d2r_cpu_bind_session(&control, r->guest_session);
    int rc = d2r_guest_request_stop(&control, code);
    d2r_cpu_bind_session(&control, NULL);
    return rc;
}
