/* Giving Game.exe the time the patcher stamped on it.
 *
 * When the game logs on to Battle.net it reports its own file's date and
 * size ("Game.exe 05/31/16 19:02:24 3618792" for Lord of Destruction 1.14d).
 * The 1.14d patcher stamps that date on the file; a copy that lost it (some
 * transfer tools drop file times) would report another. So the host stamps
 * the retail time on Game.exe — but only when the file's bytes are that
 * retail build, which it checks with SHA-256. Nothing else about the file
 * changes.
 */
#ifndef D2R_APPLE_RETAIL_TIME_H
#define D2R_APPLE_RETAIL_TIME_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The digest of the retail Lord of Destruction 1.14d Game.exe
 * (3,618,792 bytes) and the FILETIME the patcher stamps on it
 * (PatchHeader.filetime in LODPatch_114d.exe: 2016-05-31 19:02:24.807 UTC).
 * The same values are pinned in tools/first_run/restore_game_data.py. */
#define D2R_RETAIL_114D_GAME_EXE_SHA256 \
    "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
#define D2R_RETAIL_114D_GAME_EXE_FILETIME UINT64_C(0x01D1BB6EF7C416A0)

typedef enum d2r_retail_time_result {
    D2R_RETAIL_TIME_SET = 1,        /* the file now carries the time */
    D2R_RETAIL_TIME_ALREADY = 0,    /* it carried it; nothing was written */
    D2R_RETAIL_TIME_OTHER = -1,     /* not the expected bytes; untouched */
    D2R_RETAIL_TIME_FAILED = -2,    /* the right bytes, but the time could not be set */
    D2R_RETAIL_TIME_BAD_ARGS = -3
} d2r_retail_time_result;

/**
 * Gives the regular file at `path` the last-write time `filetime` (a Windows
 * FILETIME) when the file's own content has the SHA-256
 * `expected_sha256_hex` (64 hex characters) and the file does not already
 * carry that time. The host reads the file to check; it never writes the
 * file's content. `note`, when given, receives one sentence saying what
 * happened.
 */
d2r_retail_time_result d2r_apple_stamp_file_time(const char *path, const char *expected_sha256_hex,
                                                 uint64_t filetime, char *note, size_t note_size);

/* The same for the retail Lord of Destruction 1.14d Game.exe at `path`. */
d2r_retail_time_result d2r_apple_stamp_retail_game_exe(const char *path, char *note, size_t note_size);

#ifdef __cplusplus
}
#endif
#endif /* D2R_APPLE_RETAIL_TIME_H */
