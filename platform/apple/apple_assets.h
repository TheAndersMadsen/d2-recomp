#ifndef D2R_APPLE_ASSETS_H
#define D2R_APPLE_ASSETS_H
#include <stddef.h>
#include <stdint.h>

typedef struct d2r_apple_asset {
    const char *name;
    int required;
} d2r_apple_asset;
/* Complete local LoD install including sound/music; movies are optional.
 * Game.exe is read as PE data by the loader, never executed as x86. */
extern const d2r_apple_asset d2r_apple_assets[];
extern const size_t d2r_apple_asset_count;
typedef struct d2r_apple_asset_report {
    uint32_t present, invalid, missing;
} d2r_apple_asset_report;
/* Optional extra verifier (e.g. exact generated-library PE hash). */
typedef int (*d2r_apple_asset_verify_fn)(const char *path, const char *name,
                                      void *user, char *error, size_t capacity);
int d2r_apple_asset_index(const char *basename);
int d2r_apple_asset_validate(const char *path, const char *name,
                           char *error, size_t capacity);
int d2r_apple_assets_scan(const char *root, d2r_apple_asset_report *report,
                         char *error, size_t capacity);
/* root must already exist. Copies a recognized regular file to a unique
 * staging file, validates and fsyncs it, then atomically renames in root.
 * Failure before rename preserves the existing destination. No directories,
 * symlinks, DLLs or executable loading. Imports are disabled while playing. */
int d2r_apple_asset_import(const char *source, const char *root,
                          d2r_apple_asset_verify_fn verify, void *user,
                          char *error, size_t capacity);
#endif
