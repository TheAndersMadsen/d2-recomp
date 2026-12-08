/* asset_view.h — d2r_view: first real Diablo II pixels through our pipeline.
 *
 * Loads DC6/DCC assets (+ .dat/.pl2 palettes) either straight from the
 * user's own MPQ archives (native reader, runtime/src/mpq.c) or from a
 * directory of pre-extracted files that mirrors the MPQ namespace, decodes
 * them with the runtime decoders, blits into the indexed d2r_surface and
 * presents through the d2r_video_backend ABI — the exact path the
 * recompiled game will use (Mode A: indices -> palette LUT -> upload).
 *
 * This is an integration test harness, not game code: one thread, no
 * Win32 message loop (the full shell lives in host_main.c).
 */
#ifndef D2R_ASSET_VIEW_H
#define D2R_ASSET_VIEW_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ *
 * Asset source: MPQ archive stack or a directory tree.
 *
 * Names use the MPQ namespace ("data\global\ui\FrontEnd\TitleScreen.DC6");
 * '/' and '\\' are equivalent and lookups are case-insensitive in both
 * backends. --mpq-dir mounts every *.mpq in DIR Storm-style (patch_d2
 * last so it wins); --from-dir resolves names under ROOT.
 * ------------------------------------------------------------------ */
typedef struct d2r_asset_fs d2r_asset_fs;

/* Mount every *.mpq in `dir` (priority: patch_d2 > d2exp > d2data > rest,
 * alphabetical within the rest). */
int d2r_asset_fs_open_mpq_dir(d2r_asset_fs **out, const char *dir);

/* Resolve names under a directory tree that mirrors the MPQ layout
 * (ROOT/data/global/...). Extract with tools/mpq.py. */
int d2r_asset_fs_open_root(d2r_asset_fs **out, const char *root);

void d2r_asset_fs_close(d2r_asset_fs *fs);

/* Read and fully decode `name` (malloc'd buffer + NUL, free() it). */
int d2r_asset_fs_read(d2r_asset_fs *fs, const char *name, uint8_t **data,
                      uint64_t *len);

/* ------------------------------------------------------------------ *
 * Entry point (parses argv itself; see docs/platform/ASSET_VIEW.md
 * for the flags). Returns a process exit code. Runs its own SDL loop:
 * call from main() only.
 * ------------------------------------------------------------------ */
int d2r_view_run(int argc, char **argv);

#ifdef __cplusplus
}
#endif
#endif /* D2R_ASSET_VIEW_H */
