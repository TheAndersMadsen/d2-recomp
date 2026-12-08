#include "game_primary_host.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* This body and its sole import form the entire admitted closure. The loop
 * has no native blocking primitive; stop publication itself is its wake path. */
static void authored_entry(d2r_cpu *c) {
    uint32_t sp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t mode = d2r_load32(c->mem, sp + 4, 0);
    uint32_t value = d2r_load32(c->mem, sp + 8, 0);
    if (mode == 1) {
        uint32_t ignored;
        (void)d2r_call_guest_ex(c, D2R_PE_THUNK_BASE, &value, 1, &ignored);
        return; /* certified ExitProcess always publishes STOPPED */
    }
    if (mode == 2) {
        while (!d2r_guest_stopped(c)) { /* ordinary cooperative poll */ }
        return;
    }
    if (d2r_guest_stopped(c)) return;
    d2r_reg_put(c, D2R_REG_EAX, 4, value);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, sp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, sp + 4);
}
const d2r_target d2r_game_primary_host_target = {0x401000, authored_entry};
const d2r_guest_certificate d2r_game_primary_host_certificate = {
    authored_entry, D2R_COOPERATIVE_ABI};
const d2r_import_contract d2r_game_primary_host_contract = {
    "KERNEL32.dll", "ExitProcess", 0, D2R_CONTRACT_STDCALL, 4};
static const d2r_guest_certificate *const certificates[] = {
    &d2r_game_primary_host_certificate};
struct d2r_game_primary_host {
    pthread_t thread;
    d2r_memory *arena;
    d2r_pe_image *image; /* disabled alias after take_arena */
    d2r_game_runtime *runtime, *runtime_borrow;
    d2r_guest_session *guest;
    d2r_apple_session *session; /* pre-adoption only */
    d2r_game_runtime_session *composition;
    d2r_game_primary *primary;
    d2r_u32_host *input_host;
    d2r_game_primary_host_result result;
    atomic_int returned;
    int aborting, driving, transferred, released, notified;
    int owner_stop, stop_at_return;
};
static int owner(d2r_game_primary_host *h) {
    return h && pthread_equal(h->thread, pthread_self());
}
static int report(char *e, size_t n, int rc, const char *s) {
    if (e && n) snprintf(e, n, "%s", s);
    return rc;
}
static int admitted(const d2r_game_launch_spec *s, d2r_pe_image *image) {
    d2r_pe_tls tls;
    if (!s || !s->targets || s->target_count != 1 ||
        s->targets[0].addr != d2r_game_primary_host_target.addr ||
        s->targets[0].fn != authored_entry || s->entry != 0x401000 ||
        !s->contracts || s->contract_count != 1 ||
        !s->contracts[0].dll || !s->contracts[0].name ||
        strcmp(s->contracts[0].dll, "KERNEL32.dll") ||
        strcmp(s->contracts[0].name, "ExitProcess") ||
        s->contracts[0].ordinal || s->contracts[0].conv != D2R_CONTRACT_STDCALL ||
        s->contracts[0].stack_bytes != 4 || s->guest_session ||
        !s->guest_certificates || s->guest_certificate_count != 1 ||
        s->guest_certificates[0] != &d2r_game_primary_host_certificate ||
        s->argument_count != 2 || !s->arguments || s->arguments[0] > 2 ||
        s->input || s->registry_count || s->registry_save || s->registry_context ||
        d2r_pe_thunk_count(image) != 1 || d2r_pe_tls_info(image, &tls)) return 0;
    const d2r_pe_thunk *t = d2r_pe_thunk_at(image, 0);
    return t && t->thunk_addr == D2R_PE_THUNK_BASE && !t->by_ordinal &&
        !strcmp(t->dll, "KERNEL32.dll") && !strcmp(t->name, "ExitProcess");
}
/* No API exposes the Apple session or admits external media/producer hooks.
 * The sole body/import cannot create any. READY applies only to this scope. */
static d2r_apple_completion_status empty_stage(void *u) {
    return owner(u) ? D2R_APPLE_COMPLETION_READY : D2R_APPLE_COMPLETION_FAILED;
}
static d2r_apple_completion_status release_resources(void *u) {
    d2r_game_primary_host *h = u;
    if (h->released) return D2R_APPLE_COMPLETION_READY;
    if (h->runtime_borrow) {
        d2r_game_runtime_ledger ledger;
        if (!d2r_game_runtime_inspect(h->runtime_borrow, &ledger) ||
            ledger.phase != D2R_GAME_RUNTIME_RETIRED)
            return D2R_APPLE_COMPLETION_FAILED;
    }
    if (!h->result.snapshot_valid) {
        if (h->result.started) {
            if (!d2r_game_primary_result_read(h->primary, &h->result.run,
                                              &h->result.eax))
                return D2R_APPLE_COMPLETION_FAILED;
            h->result.run_valid = 1;
            h->result.eax_valid = h->result.run == D2R_PRIMARY_RETURNED;
        }
        h->result.stop_code_valid = h->guest &&
            d2r_guest_exit_code(h->guest, &h->result.stop_code);
        h->result.snapshot_valid = 1;
    }
    /* Apple detached input and runtime cleared its copied backend first. */
    if (h->input_host) {
        d2r_u32_host_destroy(h->input_host);
        h->input_host = NULL;
    }
    if (h->primary) {
        if (!h->transferred) {
            if (!d2r_game_primary_take_arena(h->primary, &h->arena))
                return D2R_APPLE_COMPLETION_FAILED;
            h->transferred = 1;
        }
        d2r_apple_completion_status rc = d2r_game_primary_release(h->primary);
        if (rc != D2R_APPLE_COMPLETION_READY) return rc;
        h->image = NULL;
        if (!d2r_game_primary_destroy(&h->primary))
            return D2R_APPLE_COMPLETION_FAILED;
    } else if (h->arena) {
        if (d2r_mem_destroy(h->arena)) return D2R_APPLE_COMPLETION_FAILED;
        h->arena = NULL; h->image = NULL;
    }
    h->released = 1;
    return D2R_APPLE_COMPLETION_READY;
}
int d2r_game_primary_host_prepare(d2r_game_primary_host **out,
    d2r_memory **arena, d2r_pe_image **image, const d2r_game_launch_spec *spec,
    const d2r_video_backend *destination, uint32_t max_pixels,
    d2r_apple_lifecycle *lifecycle, d2r_apple_user32_input *input,
    char *error, size_t size) {
    if (error && size) error[0] = 0;
    if (!out || *out || !arena || !*arena || !image || !*image ||
        !d2r_mem_is_arena(*arena) || d2r_mem_failed(*arena) ||
        !lifecycle || !input || !input->controls || input->host ||
        !admitted(spec, *image))
        return report(error, size, 0, "raw ownership/authored scope refused");
    d2r_game_primary_host *h = calloc(1, sizeof *h);
    if (!h) return report(error, size, 0, "host allocation refused");
    h->thread = pthread_self(); atomic_init(&h->returned, 0);
    h->arena = *arena; h->image = *image;
    *arena = NULL; *image = NULL; *out = h;
    d2r_u32_host_config config = {.events=D2R_U32_HOST_EVENTS_PUSHED};
    h->input_host = d2r_u32_host_create(&config, NULL);
    if (!h->input_host) return report(error, size, 0, "input host failed; abort retained owner");
    h->session = d2r_apple_session_create(destination, max_pixels, lifecycle, input);
    if (!h->session) return report(error, size, 0, "Apple session failed; abort retained owner");
    d2r_user32_backend backend;
    d2r_u32_host_backend(h->input_host, &backend);
    d2r_game_launch_spec local = *spec;
    local.targets = &d2r_game_primary_host_target;
    local.contracts = &d2r_game_primary_host_contract;
    local.guest_certificates = certificates;
    local.input = &backend;
    int ok = d2r_game_runtime_prepare(&h->runtime, h->arena, h->image,
                                     &local, error, size);
    h->runtime_borrow = h->runtime;
    h->guest = d2r_game_runtime_guest_session(h->runtime);
    if (!ok) return 0;
    h->primary = d2r_game_primary_create(h->runtime, h->arena);
    if (!h->primary) return report(error, size, 0, "primary creation failed; abort retained owner");
    d2r_game_runtime_session_hooks hooks = {empty_stage, empty_stage, release_resources, h};
    h->composition = d2r_game_runtime_session_adopt(&h->runtime, &h->session, &hooks);
    if (!h->composition) return report(error, size, 0, "adoption failed; abort retained owner");
    h->result.prepared = 1;
    return 1;
}
static int primary_host_run(d2r_apple_session *s, void *u) {
    d2r_game_primary_host *h = u;
    int rc = d2r_game_primary_run(s, h->primary);
    /* Stop publication is atomic in the guest session. This is only origin
     * bookkeeping, not permission to inspect primary EAX or discharge memory. */
    uint32_t ignored;
    h->stop_at_return = d2r_guest_exit_code(h->guest, &ignored);
    atomic_store_explicit(&h->returned, 1, memory_order_release);
    return rc;
}
int d2r_game_primary_host_start(d2r_game_primary_host *h) {
    if (!owner(h) || h->driving || !h->result.prepared || h->aborting ||
        h->result.start_attempted || h->result.complete) return 0;
    h->result.start_attempted = 1;
    h->driving = 1;
    h->result.started = d2r_apple_session_start(
        d2r_game_runtime_session_borrow(h->composition), h->input_host, primary_host_run, h);
    h->driving = 0;
    return h->result.started;
}
/* No native services can block in the admitted body. Publication wakes its
 * polling loop; Apple stop already wakes lifecycle gates. No invented generic
 * wake-success hook certifies arbitrary services. */
int d2r_game_primary_host_stop(d2r_game_primary_host *h, uint32_t code) {
    if (!owner(h) || h->driving || h->aborting || h->result.complete || !h->composition) return 0;
    h->driving = 1;
    int rc = d2r_game_runtime_session_stop(h->composition, code);
    /* Acceptance is not CAS victory. Latch an existing guest publication;
     * either this owner request or an earlier publisher excludes synthesis. */
    if (d2r_guest_exit_code(h->guest, NULL)) h->owner_stop = 1;
    h->driving = 0;
    return rc;
}
static int finish(d2r_game_primary_host *h, int rc, d2r_game_primary_host_result *out) {
    h->result.cleanup_status = rc;
    if (rc == 1) {
        h->result.complete = 1;
        h->runtime_borrow = NULL; h->guest = NULL;
    }
    h->driving = 0;
    if (out) *out = h->result;
    return rc;
}
int d2r_game_primary_host_poll(d2r_game_primary_host *h, int present,
    d2r_game_primary_host_result *out, char *error, size_t size) {
    if (!owner(h) || h->driving || h->aborting || !h->result.started)
        return report(error, size, -1, "invalid poll; ownership retained");
    if (h->result.complete) { if (out) *out = h->result; return 1; }
    h->driving = 1;
    if (!h->notified && atomic_load_explicit(&h->returned, memory_order_acquire)) {
        h->notified = 1;
        int rc = d2r_game_runtime_session_stop(h->composition, 0);
        h->result.synthesized_stop = rc && !h->stop_at_return && !h->owner_stop;
    }
    /* Never cache a session across drive: resource retries may have none. */
    d2r_apple_session *s = d2r_game_runtime_session_borrow(h->composition);
    if (s) {
        /* Forward lifecycle stop before the narrow no-native-waits wake path. */
        if (d2r_apple_session_stopping(s)) {
            (void)d2r_game_runtime_session_stop(h->composition, 0);
            /* The worker may have sampled no stop but not yet published
             * returned. Preserve this earlier lifecycle publication across
             * ticks, just as for explicit host stop. Creator controls are
             * serialized and the closed guest cannot publish after return. */
            if (d2r_guest_exit_code(h->guest, NULL)) h->owner_stop = 1;
        }
        if (d2r_apple_session_pump(s, present) < 0)
            return finish(h, report(error, size, -1, "pump failed; retained"), out);
    }
    /* Do not miss a natural return racing this tick: the next tick must
     * publish stop/wake before composition can retire the runtime. */
    if (!h->notified) return finish(h, 0, out);
    int rc = d2r_game_runtime_session_poll(h->composition, NULL, error, size);
    return finish(h, rc, out);
}
int d2r_game_primary_host_abort_unstarted(d2r_game_primary_host *h,
    d2r_game_primary_host_result *out, char *error, size_t size) {
    if (!owner(h) || h->driving || h->result.started)
        return report(error, size, -1, "started/invalid owner cannot abort");
    if (error && size) error[0] = 0;
    h->aborting = 1;
    if (h->result.complete) { if (out) *out = h->result; return 1; }
    h->driving = 1;
    if (h->composition)
        return finish(h, d2r_game_runtime_session_abort_unstarted(h->composition, error, size), out);
    /* No start capability has ever escaped; no producer/media was admitted. */
    if (h->runtime && !d2r_game_runtime_quiesce(h->runtime, error, size))
        return finish(h, -2, out);
    if (h->session) {
        if (d2r_apple_session_try_join(h->session, NULL) != 1 ||
            !d2r_apple_session_destroy(h->session)) return finish(h, -2, out);
        h->session = NULL;
    }
    if (h->runtime && !d2r_game_runtime_retire(h->runtime, error, size))
        return finish(h, -2, out);
    int rc = release_resources(h);
    if (rc != 1) return finish(h, rc, out);
    if (!d2r_game_runtime_destroy(&h->runtime)) return finish(h, -2, out);
    return finish(h, 1, out);
}
int d2r_game_primary_host_destroy(d2r_game_primary_host **ptr,
    d2r_game_primary_host_result *out) {
    if (!ptr) return 0;
    d2r_game_primary_host *h = *ptr;
    if (!h) return 1;
    if (!owner(h) || h->driving || !h->result.complete) return 0;
    if (h->composition && !d2r_game_runtime_session_destroy(&h->composition)) return 0;
    if (out) *out = h->result;
    free(h); *ptr = NULL;
    return 1;
}
