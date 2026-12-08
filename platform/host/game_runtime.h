/* Concrete, pre-entry loaded-PE transaction. No guest execution API. */
#ifndef D2R_GAME_RUNTIME_H
#define D2R_GAME_RUNTIME_H
#include "d2r/dispatch.h"
#include "d2r/winshim.h"
#include "d2r/user32shim.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_game_runtime d2r_game_runtime;

typedef struct d2r_game_registry_seed {
    const char *path;
    uint32_t type;
    const uint8_t *data;
    uint32_t size;
} d2r_game_registry_seed;

/* The resource owner verifies these digests against the SAME bytes loaded and
 * the complete generated closure before calling prepare. This module checks
 * format and loaded geometry, NOT cryptographic authenticity or acceptance. */
typedef struct d2r_game_identity {
    const char *pe_sha256;
    const char *closure_sha256;
    uint32_t image_base;
    uint32_t image_size;
} d2r_game_identity;

typedef struct d2r_game_launch_spec {
    const d2r_target *targets;             /* borrowed through retirement */
    uint32_t target_count;
    const d2r_import_contract *contracts;  /* including strings: borrowed */
    uint32_t contract_count;
    d2r_game_identity identity;
    uint32_t entry;
    const uint32_t *arguments;
    uint32_t argument_count;              /* at most D2R_SHIM_MAX_ARGS */
    const char *command_line;
    const char *module_path;
    const char *current_directory;
    const char *sandbox_root;
    const d2r_game_registry_seed *registry;
    uint32_t registry_count;
    d2r_reg_save_fn registry_save;         /* optional domain persistence */
    void *registry_context;               /* borrowed through retirement */
    const d2r_user32_backend *input;       /* copied; context borrowed */
    /* Optional cooperative mode; all zero preserves legacy child entry.
     * Supply EITHER a borrowed session OR certificates for a newly created,
     * runtime-owned session. Never infer certificates from target addresses.
     * Certificates are copied by session_create during prepare; their bodies
     * and all actual import/callback closures require an independent audit.
     * Borrowed session survives runtime destroy and every CPU/callback unwind;
     * caller alone destroys it. Owned session survives retire/resource retries
     * and is destroyed only by runtime_destroy. Borrowed ownership never transfers.
     * A failure after owner acquisition retains the owned session with *out;
     * earlier refusal cleans it up. All primary CPUs independently bind it.
     * The prepared spec exposes the resulting session as a borrow and clears
     * certificate pointer/count; this never changes session ownership. */
    d2r_guest_session *guest_session;
    const d2r_guest_certificate *const *guest_certificates;
    uint32_t guest_certificate_count;
} d2r_game_launch_spec;

typedef enum d2r_game_runtime_phase {
    D2R_GAME_RUNTIME_PREPARING,
    D2R_GAME_RUNTIME_PREPARED,
    D2R_GAME_RUNTIME_RETIRED,
    D2R_GAME_RUNTIME_RETIRING,
    D2R_GAME_RUNTIME_QUIESCING,
    D2R_GAME_RUNTIME_QUIESCED
} d2r_game_runtime_phase;

/* Bits follow the accepted callable order. DSOUND has no primary registrar. */
typedef enum d2r_game_runtime_lane {
    D2R_GAME_LANE_MEMORY, D2R_GAME_LANE_PROCESS, D2R_GAME_LANE_FILES,
    D2R_GAME_LANE_SYNC, D2R_GAME_LANE_TEXT, D2R_GAME_LANE_ADVAPI,
    D2R_GAME_LANE_USER32, D2R_GAME_LANE_GDI32, D2R_GAME_LANE_MISC,
    D2R_GAME_LANE_AUDIO_STUB, D2R_GAME_LANE_IMPORT_GAP,
    D2R_GAME_LANE_BOOT, D2R_GAME_LANE_SOCKET_STUB, D2R_GAME_LANE_WINSOCK,
    D2R_GAME_LANE_COUNT
} d2r_game_runtime_lane;

typedef struct d2r_game_runtime_ledger {
    d2r_game_runtime_phase phase;
    uint32_t attempted_lanes;
    uint32_t completed_lanes;
    uint32_t retired_lanes;
    int dispatch_attempted;
    int image_attempted;
    int contracts_attempted;
    int process_attempted;
    int cwd_attempted;
    int input_attempted;
    int tables_retired;
    int thread_group_started;
    int thread_group_ended;
    int thread_group_result; /* last close/barrier/end result, D2R_THREAD_GROUP_* */
    int child_admission_closed;
    int children_joined;
} d2r_game_runtime_ledger;

/* All lifecycle operations belong to one host thread. prepare requires proven
 * process quiescence before ANY guest entry, including legacy detached workers.
 * No unrelated global runtime may be active. A process token serializes module
 * owners; legacy users must obey the same external exclusion. prepare binds a
 * real child group, never binds a TEB, and never frees memory/image.
 *
 * Return 1 success, 0 failure. Requires *out == NULL. Binding refusal changes no
 * global configuration and leaves *out NULL. On a later failure rollback runs;
 * *out retains the owner/token. Inspect phase: only RETIRED permits caller
 * resource release followed by destroy; otherwise retain everything and retry
 * retire. Host entry/end/reset must remain externally serialized. */
int d2r_game_runtime_prepare(d2r_game_runtime **out, d2r_memory *memory,
                            d2r_pe_image *image,
                            const d2r_game_launch_spec *spec,
                            char *error, size_t error_size);
/* Owner-thread child barrier only: close admission, join admitted native
 * children (including TLS cleanup), and end the group. Returns 1 on completion,
 * 0 on BUSY/INCOMPLETE/invalid state; inspect thread_group_result and retry.
 * Retains dispatch, adapters, copied configuration and the process token even
 * after success (QUIESCED). No further guest work may begin. The host must
 * separately establish primary-worker and non-group native/callback completion.
 * Only after ALL these fences may external output/binding/gfx/cine cleanup run,
 * while tables/config remain available, followed by retire and resource release.
 * Do not hold locks required by native cleanup or cancel the joining thread.
 * Successful quiesce is idempotent, including after retirement; it never proves
 * caller resource release or primary/native-callback completion. */
int d2r_game_runtime_quiesce(d2r_game_runtime *runtime,
                            char *error, size_t error_size);
/* Close child admission, join admitted native children, then end the group
 * before retiring adapters. Returns 1 only after retirement; 0 retains all
 * dependencies on BUSY/INCOMPLETE/invalid group state (see ledger result).
 * Retry on the owner thread, without locks needed by native cleanup; joins can
 * wait for TLS destructors. Never cancel the joining host thread. This does not
 * stop running children or prove primary-thread/native callback completion:
 * those must already be quiescent by host control, not a caller boolean.
 * The caller must retain arena/image, borrowed config and callback contexts
 * until success. Repeat retirement is idempotent. Void adapter resets still
 * cannot certify resource release; the caller owns that separate operation. */
int d2r_game_runtime_retire(d2r_game_runtime *runtime,
                           char *error, size_t error_size);
/* Only after retirement AND successful caller resource release. On resource
 * release failure retain this handle/token and retry that release, not prepare.
 * No memory pointer is dereferenced here; ownership is an external contract.
 * NULL is idempotent. Returns 0 for a live or wrong-thread owner. */
int d2r_game_runtime_destroy(d2r_game_runtime **runtime);
/* Owner-thread borrow, valid through runtime_destroy (including retirement).
 * Never destroy/unbind another CPU through this pointer. No guest entry API. */
d2r_guest_session *d2r_game_runtime_guest_session(const d2r_game_runtime *runtime);
/* Owner-thread nonblocking publication; first stop code wins. Returns 0 for
 * legacy/retired/wrong-thread owners. Does not join, unblock native calls or
 * resume suspended children; retain dependencies until checked completion. */
int d2r_game_runtime_request_stop(d2r_game_runtime *runtime, uint32_t code);
/* Owner-thread inspection; returned configuration is invalid after retirement. */
const d2r_game_launch_spec *d2r_game_runtime_spec(const d2r_game_runtime *runtime);
int d2r_game_runtime_inspect(const d2r_game_runtime *runtime,
                            d2r_game_runtime_ledger *out);
#ifdef __cplusplus
}
#endif
#endif
