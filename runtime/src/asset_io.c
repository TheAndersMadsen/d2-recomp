/* asset_io.c — native MPQ overlay with file handles (host-side).
 *
 * See d2r/asset_io.h for the contract. Layout:
 *   1. errors
 *   2. lock + handle encoding
 *   3. vfs lifetime, mount table (setup phase)
 *   4. lookup (stat/open)
 *   5. handle operations
 *
 * Handle encoding: low 12 bits = slot index + 1 (1..4095, so a handle is
 * never 0), high 20 bits = slot generation (1..0xFFFFF, bumped on every
 * close). A stale handle validates only after 2^20 - 1 reuses of the same
 * slot; this is a diagnostic aid, not a security boundary.
 */
#include "d2r/asset_io.h"
#include "d2r/mpq.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * 1. Errors
 * ------------------------------------------------------------------ */

const char *d2r_asset_errstr(int err) {
    switch (err) {
    case D2R_ASSET_OK: return "ok";
    case D2R_ASSET_ERR_ARG: return "invalid argument";
    case D2R_ASSET_ERR_NOT_FOUND: return "file not found in any mounted archive";
    case D2R_ASSET_ERR_ARCHIVE: return "archive error (see origin)";
    case D2R_ASSET_ERR_BAD_HANDLE: return "invalid, closed or stale handle";
    case D2R_ASSET_ERR_SEEK: return "seek target outside [0, size]";
    case D2R_ASSET_ERR_FROZEN: return "mount table is frozen";
    case D2R_ASSET_ERR_NOT_FROZEN: return "vfs not frozen yet";
    case D2R_ASSET_ERR_LIMIT: return "handle or mount table full";
    case D2R_ASSET_ERR_NOMEM: return "out of memory";
    default: return "unknown asset error";
    }
}

/* ------------------------------------------------------------------ *
 * 2. Lock + handle encoding
 * ------------------------------------------------------------------ */

#define IDX_BITS 12u
#define IDX_MASK ((1u << IDX_BITS) - 1u)
#define GEN_MAX  (0xFFFFFFFFu >> IDX_BITS)

typedef struct asset_mount {
    uint32_t id;
    int32_t priority;
    uint64_t seq;            /* mount order; later wins on equal priority */
    d2r_mpq_archive *archive;
} asset_mount;

typedef struct asset_slot {
    uint32_t gen;            /* current generation (never 0)             */
    int in_use;
    uint32_t mount_id;
    uint8_t *data;           /* decoded file (mpq-owned malloc buffer)   */
    uint64_t size;
    uint64_t pos;
} asset_slot;

struct d2r_asset_vfs {
    atomic_flag lock;        /* guards slots/free_stack/open_count       */
    atomic_int frozen;
    /* Mount table, sorted lookup order: priority desc, then seq desc. */
    asset_mount mounts[D2R_ASSET_MAX_MOUNTS];
    unsigned mount_count;
    uint32_t next_mount_id;
    uint64_t next_seq;
    /* Handle table. */
    unsigned max_handles;
    asset_slot *slots;
    uint32_t *free_stack;    /* free slot indices                        */
    unsigned free_top;
    unsigned open_count;
};

static void vfs_lock(d2r_asset_vfs *v) {
    while (atomic_flag_test_and_set_explicit(&v->lock, memory_order_acquire))
        ;
}

static void vfs_unlock(d2r_asset_vfs *v) {
    atomic_flag_clear_explicit(&v->lock, memory_order_release);
}

static d2r_asset_handle encode_handle(uint32_t idx, uint32_t gen) {
    return (gen << IDX_BITS) | (idx + 1u);
}

/* Caller holds the lock. Returns the live slot or NULL. */
static asset_slot *slot_of(d2r_asset_vfs *v, d2r_asset_handle h) {
    uint32_t low = h & IDX_MASK;
    if (low == 0 || low > v->max_handles)
        return NULL;
    asset_slot *s = &v->slots[low - 1u];
    if (!s->in_use || s->gen != (h >> IDX_BITS))
        return NULL;
    return s;
}

static void set_origin(d2r_asset_origin *o, uint32_t mount_id, int mpq_err) {
    if (o) {
        o->mount_id = mount_id;
        o->mpq_err = mpq_err;
    }
}

/* ------------------------------------------------------------------ *
 * 3. VFS lifetime and mount table
 * ------------------------------------------------------------------ */

int d2r_asset_vfs_create(d2r_asset_vfs **out, unsigned max_handles) {
    if (!out)
        return D2R_ASSET_ERR_ARG;
    *out = NULL;
    if (max_handles == 0)
        max_handles = D2R_ASSET_DEFAULT_MAX_HANDLES;
    if (max_handles > D2R_ASSET_MAX_HANDLES_LIMIT)
        return D2R_ASSET_ERR_ARG;

    d2r_asset_vfs *v = calloc(1, sizeof *v);
    if (!v)
        return D2R_ASSET_ERR_NOMEM;
    atomic_flag_clear(&v->lock);
    atomic_init(&v->frozen, 0);
    v->next_mount_id = 1;
    v->max_handles = max_handles;
    v->slots = calloc(max_handles, sizeof *v->slots);
    v->free_stack = malloc(max_handles * sizeof *v->free_stack);
    if (!v->slots || !v->free_stack) {
        free(v->slots);
        free(v->free_stack);
        free(v);
        return D2R_ASSET_ERR_NOMEM;
    }
    /* Pop order hands out slot 0 first (cosmetic, keeps handles small). */
    for (unsigned i = 0; i < max_handles; i++) {
        v->slots[i].gen = 1;
        v->free_stack[i] = max_handles - 1u - i;
    }
    v->free_top = max_handles;
    *out = v;
    return D2R_ASSET_OK;
}

void d2r_asset_vfs_destroy(d2r_asset_vfs *v) {
    if (!v)
        return;
    for (unsigned i = 0; i < v->max_handles; i++)
        if (v->slots[i].in_use)
            free(v->slots[i].data);
    for (unsigned i = 0; i < v->mount_count; i++)
        d2r_mpq_close(v->mounts[i].archive);
    free(v->slots);
    free(v->free_stack);
    free(v);
}

/* Lookup order: higher priority first; equal priority -> later mount. */
static int mount_before(const asset_mount *a, const asset_mount *b) {
    if (a->priority != b->priority)
        return a->priority > b->priority;
    return a->seq > b->seq;
}

int d2r_asset_vfs_mount(d2r_asset_vfs *v, const char *path, int32_t priority,
                        uint32_t *mount_id_out, d2r_asset_origin *origin) {
    if (mount_id_out)
        *mount_id_out = 0;
    set_origin(origin, 0, D2R_MPQ_OK);
    if (!v || !path)
        return D2R_ASSET_ERR_ARG;
    if (atomic_load(&v->frozen))
        return D2R_ASSET_ERR_FROZEN;
    if (v->mount_count >= D2R_ASSET_MAX_MOUNTS)
        return D2R_ASSET_ERR_LIMIT;

    d2r_mpq_archive *a = NULL;
    int rc = d2r_mpq_open(&a, path);
    if (rc != D2R_MPQ_OK) {
        set_origin(origin, 0, rc);
        return rc == D2R_MPQ_ERR_NOMEM ? D2R_ASSET_ERR_NOMEM
                                       : D2R_ASSET_ERR_ARCHIVE;
    }

    asset_mount m = {.id = v->next_mount_id++,
                     .priority = priority,
                     .seq = v->next_seq++,
                     .archive = a};
    unsigned pos = 0;
    while (pos < v->mount_count && mount_before(&v->mounts[pos], &m))
        pos++;
    memmove(&v->mounts[pos + 1], &v->mounts[pos],
            (v->mount_count - pos) * sizeof m);
    v->mounts[pos] = m;
    v->mount_count++;
    if (mount_id_out)
        *mount_id_out = m.id;
    set_origin(origin, m.id, D2R_MPQ_OK);
    return D2R_ASSET_OK;
}

int d2r_asset_vfs_unmount(d2r_asset_vfs *v, uint32_t mount_id) {
    if (!v || mount_id == 0)
        return D2R_ASSET_ERR_ARG;
    if (atomic_load(&v->frozen))
        return D2R_ASSET_ERR_FROZEN;
    for (unsigned i = 0; i < v->mount_count; i++) {
        if (v->mounts[i].id != mount_id)
            continue;
        d2r_mpq_close(v->mounts[i].archive);
        memmove(&v->mounts[i], &v->mounts[i + 1],
                (v->mount_count - i - 1u) * sizeof v->mounts[0]);
        v->mount_count--;
        return D2R_ASSET_OK;
    }
    return D2R_ASSET_ERR_ARG;
}

int d2r_asset_vfs_mount_count(const d2r_asset_vfs *v) {
    return v ? (int)v->mount_count : 0;
}

int d2r_asset_vfs_freeze(d2r_asset_vfs *v) {
    if (!v)
        return D2R_ASSET_ERR_ARG;
    atomic_store(&v->frozen, 1);
    return D2R_ASSET_OK;
}

/* ------------------------------------------------------------------ *
 * 4. Lookup
 * ------------------------------------------------------------------ */

/* Map an archive error from mount `m` to the public result. */
static int archive_fail(const asset_mount *m, int mpq_rc,
                        d2r_asset_origin *origin) {
    set_origin(origin, m->id, mpq_rc);
    return mpq_rc == D2R_MPQ_ERR_NOMEM ? D2R_ASSET_ERR_NOMEM
                                       : D2R_ASSET_ERR_ARCHIVE;
}

int d2r_asset_stat(const d2r_asset_vfs *v, const char *name,
                   uint64_t *size_out, d2r_asset_origin *origin) {
    set_origin(origin, 0, D2R_MPQ_OK);
    if (size_out)
        *size_out = 0;
    if (!v || !name || !size_out)
        return D2R_ASSET_ERR_ARG;
    if (!atomic_load(&v->frozen))
        return D2R_ASSET_ERR_NOT_FROZEN;
    for (unsigned i = 0; i < v->mount_count; i++) {
        const asset_mount *m = &v->mounts[i];
        uint64_t sz = 0;
        int rc = d2r_mpq_file_size(m->archive, name, &sz);
        if (rc == D2R_MPQ_ERR_NOT_FOUND)
            continue;
        if (rc != D2R_MPQ_OK)
            return archive_fail(m, rc, origin);
        *size_out = sz;
        set_origin(origin, m->id, D2R_MPQ_OK);
        return D2R_ASSET_OK;
    }
    set_origin(origin, 0, D2R_MPQ_ERR_NOT_FOUND);
    return D2R_ASSET_ERR_NOT_FOUND;
}

int d2r_asset_open(d2r_asset_vfs *v, const char *name, d2r_asset_handle *out,
                   d2r_asset_origin *origin) {
    set_origin(origin, 0, D2R_MPQ_OK);
    if (out)
        *out = 0;
    if (!v || !name || !out)
        return D2R_ASSET_ERR_ARG;
    if (!atomic_load(&v->frozen))
        return D2R_ASSET_ERR_NOT_FROZEN;

    /* Decode outside the handle lock; the mount list is read-only now. */
    const asset_mount *hit = NULL;
    uint8_t *data = NULL;
    uint64_t size = 0;
    for (unsigned i = 0; i < v->mount_count; i++) {
        const asset_mount *m = &v->mounts[i];
        int rc = d2r_mpq_read_file(m->archive, name, &data, &size);
        if (rc == D2R_MPQ_ERR_NOT_FOUND)
            continue;
        if (rc != D2R_MPQ_OK)
            return archive_fail(m, rc, origin); /* no fallback */
        hit = m;
        break;
    }
    if (!hit) {
        set_origin(origin, 0, D2R_MPQ_ERR_NOT_FOUND);
        return D2R_ASSET_ERR_NOT_FOUND;
    }

    vfs_lock(v);
    if (v->free_top == 0) {
        vfs_unlock(v);
        free(data);
        set_origin(origin, hit->id, D2R_MPQ_OK);
        return D2R_ASSET_ERR_LIMIT;
    }
    uint32_t idx = v->free_stack[--v->free_top];
    asset_slot *s = &v->slots[idx];
    s->in_use = 1;
    s->mount_id = hit->id;
    s->data = data;
    s->size = size;
    s->pos = 0;
    v->open_count++;
    *out = encode_handle(idx, s->gen);
    vfs_unlock(v);

    set_origin(origin, hit->id, D2R_MPQ_OK);
    return D2R_ASSET_OK;
}

/* ------------------------------------------------------------------ *
 * 5. Handle operations
 * ------------------------------------------------------------------ */

int d2r_asset_read(d2r_asset_vfs *v, d2r_asset_handle h, void *buf,
                   size_t len, size_t *got_out) {
    if (got_out)
        *got_out = 0;
    if (!v || !got_out || (!buf && len))
        return D2R_ASSET_ERR_ARG;
    vfs_lock(v);
    asset_slot *s = slot_of(v, h);
    if (!s) {
        vfs_unlock(v);
        return D2R_ASSET_ERR_BAD_HANDLE;
    }
    uint64_t avail = s->size - s->pos; /* pos <= size invariant */
    size_t n = (uint64_t)len < avail ? len : (size_t)avail;
    if (n)
        memcpy(buf, s->data + s->pos, n);
    s->pos += n;
    vfs_unlock(v);
    *got_out = n;
    return D2R_ASSET_OK;
}

int d2r_asset_seek(d2r_asset_vfs *v, d2r_asset_handle h, int64_t offset,
                   int whence, uint64_t *pos_out) {
    if (!v)
        return D2R_ASSET_ERR_ARG;
    if (whence != D2R_ASSET_SEEK_SET && whence != D2R_ASSET_SEEK_CUR &&
        whence != D2R_ASSET_SEEK_END)
        return D2R_ASSET_ERR_ARG;
    vfs_lock(v);
    asset_slot *s = slot_of(v, h);
    if (!s) {
        vfs_unlock(v);
        return D2R_ASSET_ERR_BAD_HANDLE;
    }
    uint64_t base = whence == D2R_ASSET_SEEK_SET   ? 0
                    : whence == D2R_ASSET_SEEK_CUR ? s->pos
                                                   : s->size;
    uint64_t target;
    if (offset < 0) {
        /* -(offset + 1) + 1 avoids negating INT64_MIN. */
        uint64_t back = (uint64_t)(-(offset + 1)) + 1u;
        if (back > base) {
            vfs_unlock(v);
            return D2R_ASSET_ERR_SEEK;
        }
        target = base - back;
    } else {
        if ((uint64_t)offset > s->size - base) { /* base <= size */
            vfs_unlock(v);
            return D2R_ASSET_ERR_SEEK;
        }
        target = base + (uint64_t)offset;
    }
    s->pos = target;
    vfs_unlock(v);
    if (pos_out)
        *pos_out = target;
    return D2R_ASSET_OK;
}

/* Shared accessor for tell/size/handle_mount. */
enum { Q_POS, Q_SIZE, Q_MOUNT };

static int query(d2r_asset_vfs *v, d2r_asset_handle h, int what,
                 uint64_t *out) {
    vfs_lock(v);
    asset_slot *s = slot_of(v, h);
    if (!s) {
        vfs_unlock(v);
        return D2R_ASSET_ERR_BAD_HANDLE;
    }
    *out = what == Q_POS ? s->pos : what == Q_SIZE ? s->size : s->mount_id;
    vfs_unlock(v);
    return D2R_ASSET_OK;
}

int d2r_asset_tell(d2r_asset_vfs *v, d2r_asset_handle h, uint64_t *pos_out) {
    if (!v || !pos_out)
        return D2R_ASSET_ERR_ARG;
    return query(v, h, Q_POS, pos_out);
}

int d2r_asset_size(d2r_asset_vfs *v, d2r_asset_handle h, uint64_t *size_out) {
    if (!v || !size_out)
        return D2R_ASSET_ERR_ARG;
    return query(v, h, Q_SIZE, size_out);
}

int d2r_asset_handle_mount(d2r_asset_vfs *v, d2r_asset_handle h,
                           uint32_t *mount_id_out) {
    if (!v || !mount_id_out)
        return D2R_ASSET_ERR_ARG;
    uint64_t id = 0;
    int rc = query(v, h, Q_MOUNT, &id);
    if (rc == D2R_ASSET_OK)
        *mount_id_out = (uint32_t)id;
    return rc;
}

int d2r_asset_close(d2r_asset_vfs *v, d2r_asset_handle h) {
    if (!v)
        return D2R_ASSET_ERR_ARG;
    vfs_lock(v);
    asset_slot *s = slot_of(v, h);
    if (!s) {
        vfs_unlock(v);
        return D2R_ASSET_ERR_BAD_HANDLE;
    }
    uint8_t *data = s->data;
    s->data = NULL;
    s->in_use = 0;
    s->size = s->pos = 0;
    s->mount_id = 0;
    s->gen = s->gen >= GEN_MAX ? 1u : s->gen + 1u;
    v->free_stack[v->free_top++] = (uint32_t)(s - v->slots);
    v->open_count--;
    vfs_unlock(v);
    free(data);
    return D2R_ASSET_OK;
}

unsigned d2r_asset_open_count(d2r_asset_vfs *v) {
    if (!v)
        return 0;
    vfs_lock(v);
    unsigned n = v->open_count;
    vfs_unlock(v);
    return n;
}
