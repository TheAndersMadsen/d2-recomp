/* Optional PE-data preparation; does not initialize or start a game. */
#ifndef D2R_APPLE_RESOURCES_H
#define D2R_APPLE_RESOURCES_H
#include "apple_assets.h"
#include "d2r/pe_image.h"
#ifdef __cplusplus
extern "C" {
#endif
#define D2R_APPLE_RESOURCE_PE_LIMIT (64u * 1024u * 1024u)
typedef enum d2r_apple_resources_state {
    D2R_APPLE_RESOURCES_EMPTY = 0,
    D2R_APPLE_RESOURCES_PREPARED,
    D2R_APPLE_RESOURCES_CLEANUP_REQUIRED
} d2r_apple_resources_state;
typedef struct d2r_apple_resources {
    d2r_apple_resources_state state;
    d2r_memory *memory;
    d2r_pe_image *image;
    d2r_apple_asset_report assets;
    /* Private preparation provenance. Never write this or relocate a live owner. */
    const struct d2r_apple_resources *owner_identity;
} d2r_apple_resources;
/* Verify the exact bytes subsequently mapped, e.g. against generated-library
 * identity. Required; return 1 to accept, 0 to reject. Bytes are borrowed only
 * during this call. Do not mutate bytes or reenter resource/PE operations. */
typedef int (*d2r_apple_resources_verify)(const void *bytes, size_t length,
    void *user, char *error, size_t capacity);
/* Zero-initialize once, never copy a live owner. All operations require external
 * serialization (including process-global PE thunk allocation). Root contents
 * must stay stable throughout prepare; scanner validation does not pin MPQs.
 * Success=1, failure=0. Reprepare of a nonempty owner is rejected unchanged.
 * On failure inspect state: CLEANUP_REQUIRED retains arena ownership for retry.
 * EMPTY may retain the last scan report. No MPQs or file descriptors are held.
 * Prepared memory/image are borrowed by callers, never destroyed separately. */
int d2r_apple_resources_prepare(d2r_apple_resources *resources, const char *root,
    d2r_apple_resources_verify verify, void *user, char *error, size_t capacity);
/* Move the sole arena destruction authority, including all attached PE records,
 * out of the original successfully prepared owner. Both output slots must be
 * non-NULL, empty, disjoint from each other and from resources. A copied owner
 * or a struct populated from borrowed memory/image handles cannot authorize a
 * move. Public fields are read-only; provenance is trusted C bookkeeping, not
 * protection against deliberate field forgery or concurrent mutation.
 *
 * Caller must first stop admission, join all users, unbind TEBs and clear all
 * CPU/dispatcher/raw borrows. This function does not establish quiescence.
 * Externally serialize with every resource/arena operation. Only healthy
 * PREPARED resources may move; failed cleanup must retry destroy instead.
 *
 * Returns 1: outputs receive memory and its attached image, source is zeroed
 * (EMPTY, reusable); later source destroy cannot touch the moved arena/image.
 * The recipient must retain unique memory ownership across checked destruction
 * failures; image stays attached, never independently destroy it, and becomes
 * invalid on successful arena destruction. Returns 0: source and outputs are
 * unchanged. Error storage, if provided, must be disjoint from these objects.
 * No allocation, image detach, destruction, guest admission or global reset. */
int d2r_apple_resources_take_arena(d2r_apple_resources *resources,
    d2r_memory **memory, d2r_pe_image **image, char *error, size_t capacity);
/* Requires joined guest children, unbound TEBs and cleared CPU/dispatcher/raw
 * references. Releases arena and attached PE records together. Failure retains
 * pointers but disables use (CLEANUP_REQUIRED). Retry destroy; do not prepare.
 * NULL/empty is successful; success zeros the owner. Never resets global thunks. */
int d2r_apple_resources_destroy(d2r_apple_resources *resources,
    char *error, size_t capacity);
#ifdef __cplusplus
}
#endif
#endif
