/* d2r/asset_io.h — native MPQ overlay with file handles (host-side).
 *
 * A small virtual file layer on top of the accepted whole-file MPQ API
 * (d2r/mpq.h). It adds what the archive reader deliberately lacks:
 *
 *   - mount priority: each archive is mounted with a signed priority;
 *     higher priority wins lookups, equal priority -> later mount wins
 *   - stable opaque handles: 32-bit, never 0, generation-tagged so a
 *     closed (or reused) slot never validates an old handle value
 *   - per-handle read cursor with short reads at EOF, and seek bounds
 *     (target must lie in [0, size]; failed seeks leave the cursor alone)
 *   - close releases the decoded buffer; destroy releases everything
 *   - error propagation: only NOT_FOUND falls through to lower-priority
 *     archives. Any other archive error (codec, truncation, unsupported
 *     patch file, ...) stops the search and is reported with the mount
 *     that produced it. There is NO fallback on codec error.
 *
 * Scope / non-goals:
 *   - This is NOT a Storm replacement. No original Storm addresses, ordinals
 *     or calling conventions are claimed or implemented here. Wiring it into
 *     the recompiled game (boot/VFS adapters) is a separate, unproven step;
 *     see docs/reversing/ASSET_IO.md.
 *   - Files are decoded whole at open (d2r_mpq_read_file); large streams
 *     (videos, music) cost their full size in host memory while open.
 *   - No write, no directory enumeration, no loose-file (disk) overlay.
 *
 * Threading: mount/unmount happen during single-threaded process setup.
 * d2r_asset_vfs_freeze() ends setup; after it, the mount list is read-only
 * and open/read/seek/tell/size/close may be called from any thread (handle
 * table guarded by a C11 atomic_flag spinlock; decoding happens outside it).
 * Concurrent operations on the SAME handle are serialized but share one
 * cursor, like a shared Win32 file handle. Destroy requires exclusive
 * ownership (no concurrent callers).
 */
#ifndef D2R_ASSET_IO_H
#define D2R_ASSET_IO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    D2R_ASSET_OK = 0,
    D2R_ASSET_ERR_ARG = 1,     /* NULL/out-arg misuse, bad whence          */
    D2R_ASSET_ERR_NOT_FOUND,   /* no mounted archive has the name          */
    D2R_ASSET_ERR_ARCHIVE,     /* archive error; see d2r_asset_origin       */
    D2R_ASSET_ERR_BAD_HANDLE,  /* zero, unknown, closed or stale handle     */
    D2R_ASSET_ERR_SEEK,        /* target before 0 or beyond EOF, overflow   */
    D2R_ASSET_ERR_FROZEN,      /* mount/unmount after freeze                */
    D2R_ASSET_ERR_NOT_FROZEN,  /* stat/open before freeze                   */
    D2R_ASSET_ERR_LIMIT,       /* handle or mount table full                */
    D2R_ASSET_ERR_NOMEM,
};

const char *d2r_asset_errstr(int err);

typedef uint32_t d2r_asset_handle;   /* 0 is never a valid handle */

#define D2R_ASSET_SEEK_SET 0
#define D2R_ASSET_SEEK_CUR 1
#define D2R_ASSET_SEEK_END 2

/* Default handle-table capacity (max simultaneously open files). */
#define D2R_ASSET_DEFAULT_MAX_HANDLES 256u
#define D2R_ASSET_MAX_HANDLES_LIMIT   4095u
#define D2R_ASSET_MAX_MOUNTS          64u

/* Where a lookup ended. mount_id is 0 when no archive was involved. */
typedef struct d2r_asset_origin {
    uint32_t mount_id;  /* mount that served the file or raised the error */
    int      mpq_err;   /* D2R_MPQ_* code from that archive (0 on success) */
} d2r_asset_origin;

typedef struct d2r_asset_vfs d2r_asset_vfs;

/* max_handles 0 selects the default; values above the limit are rejected. */
int  d2r_asset_vfs_create(d2r_asset_vfs **out, unsigned max_handles);
void d2r_asset_vfs_destroy(d2r_asset_vfs *v);

/* Open `path` with d2r_mpq_open and add it to the overlay. *mount_id_out
 * (nullable) receives a nonzero id unique within this vfs. Archive open
 * failures return ERR_ARCHIVE with origin->mpq_err set (origin nullable). */
int d2r_asset_vfs_mount(d2r_asset_vfs *v, const char *path, int32_t priority,
                        uint32_t *mount_id_out, d2r_asset_origin *origin);
/* Setup-only; since opens require a frozen vfs, no handle can reference
 * an unmounted archive. */
int d2r_asset_vfs_unmount(d2r_asset_vfs *v, uint32_t mount_id);
int d2r_asset_vfs_mount_count(const d2r_asset_vfs *v);
/* Ends setup. Idempotent. */
int d2r_asset_vfs_freeze(d2r_asset_vfs *v);

/* Resolve without decoding: OK + origin->mount_id, NOT_FOUND, or the first
 * non-NOT_FOUND archive error (ERR_ARCHIVE). Metadata only: name lookup and
 * the block-table size. It does NOT validate readability: a patch-flagged
 * entry, an entry whose bytes run past the archive, or a codec error can
 * return OK here and first fail at open. Requires frozen. */
int d2r_asset_stat(const d2r_asset_vfs *v, const char *name,
                   uint64_t *size_out, d2r_asset_origin *origin);

/* Resolve and decode `name`; on success *out is a new handle with cursor 0.
 * On failure *out is 0. origin is nullable. Requires a frozen vfs. */
int d2r_asset_open(d2r_asset_vfs *v, const char *name, d2r_asset_handle *out,
                   d2r_asset_origin *origin);

/* Copy up to `len` bytes from the cursor; *got_out (required) receives the
 * byte count. At EOF this succeeds with *got_out == 0. */
int d2r_asset_read(d2r_asset_vfs *v, d2r_asset_handle h, void *buf,
                   size_t len, size_t *got_out);
/* New position = base(whence) + offset; must be within [0, size]. On
 * success *pos_out (nullable) receives it; on failure nothing changes. */
int d2r_asset_seek(d2r_asset_vfs *v, d2r_asset_handle h, int64_t offset,
                   int whence, uint64_t *pos_out);
int d2r_asset_tell(d2r_asset_vfs *v, d2r_asset_handle h, uint64_t *pos_out);
int d2r_asset_size(d2r_asset_vfs *v, d2r_asset_handle h, uint64_t *size_out);
/* Which mount served this handle. */
int d2r_asset_handle_mount(d2r_asset_vfs *v, d2r_asset_handle h,
                           uint32_t *mount_id_out);
int d2r_asset_close(d2r_asset_vfs *v, d2r_asset_handle h);
/* Number of currently open handles (diagnostics/leak checks). */
unsigned d2r_asset_open_count(d2r_asset_vfs *v);

#ifdef __cplusplus
}
#endif
#endif /* D2R_ASSET_IO_H */
