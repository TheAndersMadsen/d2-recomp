/* d2r/tbl.c — Diablo II string-table (.tbl) minimal reader.
 *
 * Implements the docs/research/formats.md §6 checklist: 21-byte header,
 * Indices[] map, 17-byte hash nodes at absolute offsets, signed-byte
 * ELF-style hashing with a HashMaxTries probe budget, "#N" record
 * addressing for unnamed ("x"/"X") keys, and active-node iteration.
 *
 * Hardening: every field read is bounds-checked against the borrowed
 * buffer; table geometry is validated up front (21 + 2*node_count +
 * 17*hash_size must fit), so node access never re-checks. Matched
 * nodes' key/value offsets are validated at open. Malformed input =>
 * error code, never UB. No allocation, no globals (see tbl.h).
 */
#include "d2r/tbl.h"

#include <string.h>

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */

const char *d2r_tbl_errstr(int err) {
    switch (err) {
    case D2R_TBL_OK:          return "ok";
    case D2R_TBL_ERR_ARG:     return "bad argument";
    case D2R_TBL_ERR_TRUNCATED: return "truncated tbl";
    case D2R_TBL_ERR_BAD_TABLE: return "absurd hash table size";
    case D2R_TBL_ERR_BAD_OFFSET: return "key/value offset out of range";
    case D2R_TBL_ERR_NOT_FOUND: return "key not found";
    default:                  return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * D2 string hash (W47 original-engine oracle)
 * ------------------------------------------------------------------ */

uint32_t d2r_tbl_hash_name(const char *key) {
    uint32_t h = 0;
    if (key == NULL) return 0;
    while (*key) {
        uint32_t byte = (unsigned char)*key;
        uint32_t high;
        /* Explicit sign extension, independent of host char signedness. */
        h = (h << 4) + (byte < 128u ? byte : byte - 256u);
        high = h & 0xF0000000u;
        h = (h ^ (high >> 24)) & 0x0FFFFFFFu;
        key++;
    }
    return h;
}

/* ------------------------------------------------------------------ *
 * Bounds-checked little-endian field readers
 * ------------------------------------------------------------------ */

static int rd_u16(const uint8_t *d, size_t len, size_t off, uint16_t *out) {
    if (off > len || len - off < 2) return -1;
    *out = (uint16_t)(d[off] | ((uint16_t)d[off + 1] << 8));
    return 0;
}

static int rd_u32(const uint8_t *d, size_t len, size_t off, uint32_t *out) {
    if (off > len || len - off < 4) return -1;
    *out = (uint32_t)d[off] |
           ((uint32_t)d[off + 1] << 8) |
           ((uint32_t)d[off + 2] << 16) |
           ((uint32_t)d[off + 3] << 24);
    return 0;
}

/* NUL-terminated string view starting at absolute offset off. */
static int view_key(const uint8_t *d, size_t len, uint32_t off,
                    const char **out) {
    const void *nul;
    if (off >= len) return -1;
    nul = memchr(d + off, 0, len - off);
    if (nul == NULL) return -1;
    if (out) *out = (const char *)(d + off);
    return 0;
}

/* Value view: ValueLength bytes at absolute offset off, NUL included,
 * caller sees ValueLength-1. */
static int view_value(const uint8_t *d, size_t len, uint32_t off,
                      uint16_t value_len, const char **out,
                      uint32_t *out_len) {
    if (value_len < 1) return -1;
    if ((uint64_t)off + value_len > (uint64_t)len) return -1;
    if (out) *out = (const char *)(d + off);
    if (out_len) *out_len = (uint32_t)value_len - 1u;
    return 0;
}

/* Node field accessors. Callers only reach nodes after d2r_tbl_open has
 * proven 21 + 2*node_count + 17*hash_size <= len, so the node base and
 * hash_size-derived offsets are in range by construction. */
static uint8_t  node_active(const d2r_tbl *t, uint32_t slot) {
    return t->nodes[(size_t)slot * D2R_TBL_NODE_SIZE + 0];
}
static uint16_t node_index(const d2r_tbl *t, uint32_t slot) {
    return (uint16_t)(t->nodes[(size_t)slot * D2R_TBL_NODE_SIZE + 1] |
                      ((uint16_t)t->nodes[(size_t)slot * D2R_TBL_NODE_SIZE + 2] << 8));
}
static uint32_t node_key_off(const d2r_tbl *t, uint32_t slot) {
    size_t b = (size_t)slot * D2R_TBL_NODE_SIZE + 7;
    return (uint32_t)t->nodes[b] | ((uint32_t)t->nodes[b + 1] << 8) |
           ((uint32_t)t->nodes[b + 2] << 16) |
           ((uint32_t)t->nodes[b + 3] << 24);
}
static uint32_t node_val_off(const d2r_tbl *t, uint32_t slot) {
    size_t b = (size_t)slot * D2R_TBL_NODE_SIZE + 11;
    return (uint32_t)t->nodes[b] | ((uint32_t)t->nodes[b + 1] << 8) |
           ((uint32_t)t->nodes[b + 2] << 16) |
           ((uint32_t)t->nodes[b + 3] << 24);
}
static uint16_t node_val_len(const d2r_tbl *t, uint32_t slot) {
    size_t b = (size_t)slot * D2R_TBL_NODE_SIZE + 15;
    return (uint16_t)(t->nodes[b] | ((uint16_t)t->nodes[b + 1] << 8));
}

/* Fetch key+value views for an active node. -1 => malformed payload. */
static int node_payload(const d2r_tbl *t, uint32_t slot, uint32_t *record,
                        const char **key, const char **value,
                        uint32_t *value_len) {
    if (record) *record = node_index(t, slot);
    if (key && view_key(t->data, t->len, node_key_off(t, slot), key) != 0)
        return -1;
    if ((value || value_len) &&
        view_value(t->data, t->len, node_val_off(t, slot),
                   node_val_len(t, slot), value, value_len) != 0)
        return -1;
    return 0;
}

/* ------------------------------------------------------------------ *
 * Open
 * ------------------------------------------------------------------ */

int d2r_tbl_open(d2r_tbl *t, const uint8_t *data, size_t len) {
    uint16_t node_count16;
    uint32_t i, active;

    if (t == NULL) return D2R_TBL_ERR_ARG;
    memset(t, 0, sizeof *t);
    if (data == NULL && len != 0) return D2R_TBL_ERR_ARG;

    if (len < D2R_TBL_HEADER_SIZE) return D2R_TBL_ERR_TRUNCATED;

    {
        uint16_t crc = 0;
        uint32_t hash_size = 0, data_start = 0, max_tries = 0, fsize = 0;
        uint8_t version = 0;
        if (rd_u16(data, len, 0, &crc) != 0 ||
            rd_u16(data, len, 2, &node_count16) != 0 ||
            rd_u32(data, len, 4, &hash_size) != 0 ||
            rd_u32(data, len, 9, &data_start) != 0 ||
            rd_u32(data, len, 13, &max_tries) != 0 ||
            rd_u32(data, len, 17, &fsize) != 0)
            return D2R_TBL_ERR_TRUNCATED;
        version = data[8];
        if (hash_size == 0) return D2R_TBL_ERR_BAD_TABLE;
        /* header + Indices[] + node array must fit in the buffer; u64
         * math so hostile u32 fields cannot overflow. */
        if ((uint64_t)D2R_TBL_HEADER_SIZE +
                2ull * node_count16 +
                (uint64_t)D2R_TBL_NODE_SIZE * hash_size >
            (uint64_t)len)
            return D2R_TBL_ERR_TRUNCATED;

        t->data = data;
        t->len = len;
        t->crc = crc;
        t->node_count = node_count16;
        t->hash_size = hash_size;
        t->version = version;
        t->data_start = data_start;
        t->hash_max_tries = max_tries;
        t->declared_size = fsize;
        t->indices = data + D2R_TBL_HEADER_SIZE;
        t->nodes = t->indices + (size_t)node_count16 * 2u;
    }

    active = 0;
    for (i = 0; i < t->hash_size; i++) {
        if (node_active(t, i) != 1) continue;
        active++;
        /* Validate the full payload of every active node up front so a
         * buffer truncated inside any declared string fails at open
         * (same policy as the save reader), and later lookups never
         * walk offsets that were never proven in-range. */
        if (view_key(t->data, t->len, node_key_off(t, i), NULL) != 0 ||
            view_value(t->data, t->len, node_val_off(t, i),
                       node_val_len(t, i), NULL, NULL) != 0) {
            memset(t, 0, sizeof *t);
            return D2R_TBL_ERR_TRUNCATED;
        }
    }
    t->active_count = active;
    return D2R_TBL_OK;
}

uint32_t d2r_tbl_count(const d2r_tbl *t) {
    return t == NULL ? 0 : t->node_count;
}

/* ------------------------------------------------------------------ *
 * Lookup — "#N" record addressing, then hash + linear probe
 * ------------------------------------------------------------------ */

/* Parse a fully decimal "#N" tail; -1 on garbage/overflow (> u32). */
static int parse_record(const char *s, uint32_t *out) {
    uint64_t v = 0;
    if (*s == '\0') return -1;
    while (*s) {
        if (*s < '0' || *s > '9') return -1;
        v = v * 10u + (uint64_t)(*s - '0');
        if (v > 0xFFFFFFFFull) return -1;
        s++;
    }
    *out = (uint32_t)v;
    return 0;
}

int d2r_tbl_lookup(const d2r_tbl *t, const char *key, uint32_t *record,
                   const char **value, uint32_t *value_len) {
    if (t == NULL || key == NULL) return D2R_TBL_ERR_ARG;

    if (key[0] == '#') {
        uint32_t n, slot;
        if (parse_record(key + 1, &n) != 0 || n >= t->node_count)
            return D2R_TBL_ERR_NOT_FOUND;
        if (record) *record = n;
        /* Indices[n] -> node slot; range checked on access. */
        slot = (uint32_t)t->indices[(size_t)n * 2u] |
               ((uint32_t)t->indices[(size_t)n * 2u + 1] << 8);
        if (slot >= t->hash_size || node_active(t, slot) != 1)
            return D2R_TBL_ERR_NOT_FOUND;
        if (node_payload(t, slot, NULL, NULL, value, value_len) != 0)
            return D2R_TBL_ERR_BAD_OFFSET;
        return D2R_TBL_OK;
    }

    {
        uint32_t h = d2r_tbl_hash_name(key);
        uint32_t tries, slot, budget = t->hash_max_tries;
        if (t->hash_size == 0 || budget == 0) return D2R_TBL_ERR_NOT_FOUND;
        /* A second lap cannot produce a different first match. This
         * bounds hostile budgets and avoids home+tries overflow. */
        if (budget > t->hash_size) budget = t->hash_size;
        slot = h % t->hash_size;
        for (tries = 0; tries < budget;
             tries++, slot = slot == t->hash_size - 1u ? 0u : slot + 1u) {
            if (node_active(t, slot) != 1) continue;
            {
                const char *k;
                if (view_key(t->data, t->len, node_key_off(t, slot), &k) != 0)
                    continue; /* unusable node, keep probing             */
                if (strcmp(k, key) != 0) continue;
            }
            if (node_payload(t, slot, record, NULL, value, value_len) != 0)
                return D2R_TBL_ERR_BAD_OFFSET;
            return D2R_TBL_OK;
        }
    }
    return D2R_TBL_ERR_NOT_FOUND;
}

int d2r_tbl_at(const d2r_tbl *t, uint32_t n, uint32_t *record,
               const char **key, const char **value, uint32_t *value_len) {
    uint32_t slot;
    if (t == NULL || n >= t->node_count) return D2R_TBL_ERR_NOT_FOUND;
    if (record) *record = n;
    slot = (uint32_t)t->indices[(size_t)n * 2u] |
           ((uint32_t)t->indices[(size_t)n * 2u + 1] << 8);
    if (slot >= t->hash_size || node_active(t, slot) != 1)
        return D2R_TBL_ERR_NOT_FOUND;
    if (node_payload(t, slot, NULL, key, value, value_len) != 0)
        return D2R_TBL_ERR_BAD_OFFSET; /* unreachable post-open (open
                                          validated every active node);
                                          defense in depth */
    return D2R_TBL_OK;
}
