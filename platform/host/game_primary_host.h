/* Opt-in authored primary owner; no Apple application activation. */
#ifndef D2R_GAME_PRIMARY_HOST_H
#define D2R_GAME_PRIMARY_HOST_H
#include "game_primary.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct d2r_game_primary_host d2r_game_primary_host;
/* The only admitted compiled closure. PE entry 0x401000, one ExitProcess
 * import at D2R_PE_THUNK_BASE, no TLS. Arguments: {mode, value}; mode 0
 * returns value, 1 calls cooperative ExitProcess(value), 2 polls until stop.
 * No child, native wait, producer, media, callback, or nonlocal exit. These
 * constants bind certification to the actual body, not an address-only claim. */
extern const d2r_target d2r_game_primary_host_target;
extern const d2r_guest_certificate d2r_game_primary_host_certificate;
extern const d2r_import_contract d2r_game_primary_host_contract;
typedef struct d2r_game_primary_host_result {
    int prepared, start_attempted, started;
    int snapshot_valid, run_valid;
    d2r_game_primary_result run;
    int eax_valid;
    uint32_t eax;
    int stop_code_valid;
    uint32_t stop_code;
    int synthesized_stop; /* completion synthesized zero; no prior guest/owner stop */
    int complete, cleanup_status; /* 1 complete, 0 pending, -2 retry, -1 error */
} d2r_game_primary_host_result;
/* Creator/main thread only, externally serialized against legacy globals.
 * Requires unique RAW arena authority with image attached to that arena;
 * apple_resources.memory or any other borrow is forbidden. C cannot validate
 * uniqueness or image-to-arena attachment: these remain ownership contracts.
 * Caller verifies same loaded PE/closure digests; runtime validates syntax only.
 * Pre-acquisition refusal leaves handles unchanged. After acquisition clears
 * both handles and returns *out even on failure: abort/retry then destroy.
 * Only the constants above and owned certificates are admitted. No external
 * backend/registry callbacks or media configuration. Contexts must survive
 * destroy and must not install producers or mutate global runtime configuration.
 * Input must be initialized/unattached. No guest runs during prepare. */
int d2r_game_primary_host_prepare(d2r_game_primary_host **out,
    d2r_memory **arena, d2r_pe_image **image, const d2r_game_launch_spec *spec,
    const d2r_video_backend *destination, uint32_t max_pixels,
    d2r_apple_lifecycle *lifecycle, d2r_apple_user32_input *input,
    char *error, size_t error_size);
int d2r_game_primary_host_start(d2r_game_primary_host *);
/* Publishes via composition before narrow wake policy; first code wins. */
int d2r_game_primary_host_stop(d2r_game_primary_host *, uint32_t code);
/* Every main tick, including background. Copies snapshot only after actual
 * joins and retirement. Snapshot payload is immutable across cleanup retries;
 * cleanup_status/complete advance independently. No internal pointer escapes.
 * 0 pending, -2 retryable retained failure, -1 retained usage/join error. */
int d2r_game_primary_host_poll(d2r_game_primary_host *, int present,
    d2r_game_primary_host_result *, char *error, size_t error_size);
/* Permanent start prohibition; rejected for any successfully started worker. */
int d2r_game_primary_host_abort_unstarted(d2r_game_primary_host *,
    d2r_game_primary_host_result *, char *error, size_t error_size);
/* Refuses incomplete owner. Optionally copies final result before freeing. */
int d2r_game_primary_host_destroy(d2r_game_primary_host **,
    d2r_game_primary_host_result *);
#ifdef __cplusplus
}
#endif
#endif
