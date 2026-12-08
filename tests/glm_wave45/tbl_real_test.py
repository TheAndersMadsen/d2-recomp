#!/usr/bin/env python3
"""TBL production verification, updated by W48 after W47 hash recovery.

Authored fixtures cover signed-byte ELF hashing, probe boundaries, duplicate
first-match behavior, byte-exact values and the separate legacy #N policy.
Actual C lookup is checked against an independent probe model for every
one of 24,238 named records in six hash-pinned frozen W45 tables. No assets
are extracted. Historical W44/W45 findings remain in their evidence docs.
Legacy sdbm helpers remain available to importers for historical tests.
Run: python3 tests/glm_wave45/tbl_real_test.py [-v]
Set D2R_TBL_SANITIZE=1 for serial GCC/Clang ASan+UBSan builds.
"""
import hashlib
import itertools
import json
import os
import shutil
import struct
import subprocess
import sys
import time
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
RUN = REPO / "build/w48-tbl-lookup" / ("run-%s-%d" % (time.strftime("%Y%m%d-%H%M%S"), os.getpid()))

HEADER_SIZE, NODE_SIZE = 21, 17
# tbl.h enum order: OK ARG TRUNCATED BAD_TABLE BAD_OFFSET NOT_FOUND
OK, E_ARG, E_TRUNC, E_TABLE, E_OFFSET, E_NOTFOUND = range(6)

MPQ = {
    "d2data": REPO / "build/glm2-asset-sweep/mpq/d2data.mpq",
    "d2exp": REPO / "build/glm2-asset-sweep/mpq/d2exp.mpq",
    "patch_d2_114d": REPO / "priv/game/1.14d/patch_d2.mpq",
}
TOOL = REPO / "tools/mpq.py"
# Budget-capped sample: 6 of the 29-file universe, ~1.7 MiB of the 10 MiB
# wave-44 cap; every entry has a run-001 sha256 to pin identity against.
WANT = [  # (source, lowercase archive name, run-001 sha256)
    ("d2data", r"data\local\lng\eng\string.tbl",
     "d6b177f4d78ef3d3797d308da6ba8e38db6ebf6ca544990bcb5f7d16968946a4"),
    ("d2data", r"data\local\lng\eng\beta\string.tbl",
     "eb738f866985874b6806567f7aa5a6b85ece246f00a7fcdbf0ae2564a5b70fac"),
    ("d2exp", r"data\local\lng\deu\string.tbl",
     "5153387f432c64263961eab39609305f5ee6ddb381329056aa27d5b56f5fda87"),
    ("d2exp", r"data\local\lng\jpn\string.tbl",
     "f7aac76a62e304440f48e9e64ecdf2f823a525c6027ea98ad8c8a54dc4fd396e"),
    ("d2exp", r"data\local\lng\eng\expansionstring.tbl",
     "eb532e9a52dc1c4c6b5d12e9ec8ba98be0066f995be7bb8207ca8ad49be9d428"),
    ("patch_d2_114d", r"data\local\lng\eng\patchstring.tbl",
     "66532d273554747c351f398ec16c0e680395687cfc303b5db9f24f42ca62e21f"),
]
MAX_FILES, MAX_BYTES = 6, 3 * 1024 * 1024

GCC = shutil.which("gcc")
CLANG = shutil.which("clang")

INPUT_PATHS = [REPO / x for x in ("runtime/src/tbl.c", "runtime/include/d2r/tbl.h",
               "runtime/src/tbl_test.c", "tests/glm_wave45/tbl_real_test.py",
               "tests/glm_wave2/tbl_real_verify_test.py")]
INPUT_HASHES = {str(p.relative_to(REPO)): hashlib.sha256(p.read_bytes()).hexdigest()
                for p in INPUT_PATHS}
ARTIFACTS = {}  # run manifest (inputs/outputs), written by tearDownModule


# ------------------------------------------------------------------- #
# Historical sdbm helpers and recovered production ELF hash         #
# ------------------------------------------------------------------- #

def sdbm(b: bytes) -> int:
    """Historical pre-W48 hash; retained for external evidence consumers."""
    h = 0
    for c in b:
        h = (c + h * 65599) & 0xFFFFFFFF
    return h


def tbl_hash(b: bytes) -> int:
    """W47 signed-byte ELF accumulator; independent Python arithmetic."""
    h = 0
    for c in b.split(b"\0", 1)[0]:
        h = (16 * h + (c if c < 128 else c - 256)) & 0xFFFFFFFF
        high = h & 0xF0000000
        h = (h ^ (high >> 24)) & 0x0FFFFFFF
    return h


def find_true_sdbm_collision():
    """Deterministic birthday search for two DISTINCT byte strings with
    the same full 32-bit sdbm. Lex order over 'a'/'b' words, lengths
    1..18 (~5e5 candidates; ~2 expected collisions among 2^17 words).
    Cached: one search per process."""
    cached = getattr(find_true_sdbm_collision, "_pair", None)
    if cached is not None:
        return cached
    seen = {}
    pair = None
    words = itertools.chain.from_iterable(
        itertools.product("ab", repeat=n) for n in range(1, 19))
    for w in words:
        k = "".join(w).encode("ascii")
        h = sdbm(k)
        if h in seen:
            pair = (seen[h], k)
            break
        seen[h] = k
    find_true_sdbm_collision._pair = pair
    return pair


def keys_in_home_bucket(target: int, mod: int, count: int):
    """`count` DISTINCT short keys with tbl_hash(key) % mod == target, in
    deterministic lex enumeration order."""
    out = []
    for w in itertools.chain.from_iterable(
            itertools.product("abcdefghijklmno0123456789", repeat=n) for n in range(1, 6)):
        k = "".join(w).encode("ascii")
        if tbl_hash(k) % mod == target:
            out.append(k)
            if len(out) == count:
                return out
    raise AssertionError("bucket exhausted (pigeonhole guarantees this "
                         "cannot happen for mod < candidate count)")


# ------------------------------------------------------------------- #
# TBL builder + independent parser (formats.md §6 layout facts only)  #
# ------------------------------------------------------------------- #

def build_tbl(records, hash_size, max_tries, slots=None, indices=None,
              node_indices=None, crc=0, version=1):
    """Serialize (key: bytes, value: bytes) records into a string TBL.

    slots[n]:        explicit hash slot (default: first-free probe from
                     tbl_hash(key) % hash_size, tbl.c placement)
    indices[n]:      Indices[n] entry (default: n's slot)
    node_indices[n]: node.Index field (default: n)
    ValueLength includes the trailing NUL; values may contain NULs.
    """
    n_rec = len(records)
    if slots is None:
        slots = []
        taken = [False] * hash_size
        for key, _ in records:
            s = tbl_hash(key) % hash_size
            while taken[s]:
                s = (s + 1) % hash_size
            taken[s] = True
            slots.append(s)
    if indices is None:
        indices = list(slots)
    if node_indices is None:
        node_indices = list(range(n_rec))
    blob_off = HEADER_SIZE + 2 * n_rec + NODE_SIZE * hash_size
    blob = bytearray()
    nodes = bytearray(NODE_SIZE * hash_size)
    for n, (key, val) in enumerate(records):
        kb, vb = key + b"\0", val + b"\0"
        key_off = blob_off + len(blob)
        blob += kb
        val_off = blob_off + len(blob)
        blob += vb
        base = slots[n] * NODE_SIZE
        nodes[base] = 1  # Active
        struct.pack_into("<HIIIH", nodes, base + 1, node_indices[n],
                         tbl_hash(key), key_off, val_off, len(vb))
    head = struct.pack("<HHIBIII", crc, n_rec, hash_size, version,
                       blob_off, max_tries, 0)
    out = bytearray(head + struct.pack(f"<{n_rec}H", *indices) + nodes + blob)
    struct.pack_into("<I", out, 17, len(out))  # declared FileSize
    return bytes(out)


def cstr(data: bytes, off: int) -> bytes:
    end = data.index(b"\0", off)
    return data[off:end]


def parse_tbl(data: bytes):
    """Independent string-TBL parser (formats.md §6). Returns
    {'header fields..., nodes: [per-slot tuples], records: [per-record
    dicts], exact_fit: bool} or {'error': rc-estimate} for garbage."""
    if len(data) < HEADER_SIZE:
        return {"error": E_TRUNC}
    crc, node_count = struct.unpack_from("<HH", data, 0)
    hash_size, = struct.unpack_from("<I", data, 4)
    version = data[8]
    data_start, max_tries, fsize = struct.unpack_from("<III", data, 9)
    if hash_size == 0:
        return {"error": E_TABLE}
    need = HEADER_SIZE + 2 * node_count + NODE_SIZE * hash_size
    if need > len(data):
        return {"error": E_TRUNC}
    # data_start (the writer's string-blob start) should equal the end of
    # the node array; recorded as exact_fit, never relied on.
    nodes_end = HEADER_SIZE + 2 * node_count + NODE_SIZE * hash_size
    nodes = []
    off = HEADER_SIZE + 2 * node_count
    for _ in range(hash_size):
        active = data[off]
        idx, stored, koff, voff = struct.unpack_from("<HIII", data, off + 1)
        vlen, = struct.unpack_from("<H", data, off + 15)
        nodes.append((active, idx, stored, koff, voff, vlen))
        off += NODE_SIZE
    indices = list(struct.unpack_from(f"<{node_count}H", data, HEADER_SIZE))
    records = []
    for n in range(node_count):
        slot = indices[n]
        if slot >= hash_size:
            records.append({"slot": slot, "active": False})
            continue
        active, idx, stored, koff, voff, vlen = nodes[slot]
        rec = {"slot": slot, "active": active == 1, "index": idx,
               "stored_hash": stored, "key_off": koff, "val_off": voff,
               "val_len": vlen}
        if active == 1 and vlen >= 1 and koff < len(data) and voff + vlen <= len(data):
            try:
                rec["key"] = cstr(data, koff)
                rec["value"] = data[voff:voff + vlen - 1]
            except ValueError:
                rec["active"] = False
        records.append(rec)
    return {"crc": crc, "node_count": node_count, "hash_size": hash_size,
            "version": version, "data_start": data_start,
            "max_tries": max_tries, "fsize": fsize, "indices": indices,
            "nodes": nodes, "records": records,
            "exact_fit": data_start == nodes_end, "data": data}


def parse_record_tail(key: bytes):
    """tbl.c parse_record: full-decimal '#N' tail -> N or None."""
    if not key:
        return None
    v = 0
    for c in key:
        if not 0x30 <= c <= 0x39:
            return None
        v = v * 10 + (c - 0x30)
        if v > 0xFFFFFFFF:
            return None
    return v


def ref_lookup(p, key: bytes, budget=None):
    """Reference lookup replicating tbl.c semantics (incl. '#N'
    record-addressing precedence). Returns (rc, record, value)."""
    key = key.split(b"\0", 1)[0]
    if key.startswith(b"#"):
        n = parse_record_tail(key[1:])
        if n is None or n >= p["node_count"]:
            return (E_NOTFOUND, None, None)
        slot = p["indices"][n]
        if slot >= p["hash_size"]:
            return (E_NOTFOUND, None, None)
        active, _idx, _h, _koff, voff, vlen = p["nodes"][slot]
        if active != 1:
            return (E_NOTFOUND, None, None)
        if vlen < 1 or voff + vlen > len(p["data"]):
            return (E_OFFSET, None, None)
        return (OK, n, p["data"][voff:voff + vlen - 1])
    h = tbl_hash(key)
    mt = p["max_tries"] if budget is None else budget
    if mt == 0:
        return (E_NOTFOUND, None, None)
    for t in range(min(mt, p["hash_size"])):
        slot = (h % p["hash_size"] + t) % p["hash_size"]
        active, idx, stored, koff, voff, vlen = p["nodes"][slot]
        if active != 1:
            continue
        if cstr(p["data"], koff) != key:
            continue
        if vlen < 1 or voff + vlen > len(p["data"]):
            return (E_OFFSET, None, None)
        return (OK, idx, p["data"][voff:voff + vlen - 1])
    return (E_NOTFOUND, None, None)


def named_keys(p):
    """Wave-44 methodology: all keys except empty and 'x'/'X' unnamed."""
    return [r["key"] for r in p["records"]
            if r.get("active") and r.get("key") not in (b"", b"x", b"X")]


# ------------------------------------------------------------------- #
# C harness (build artifact): drives the public d2r/tbl.h API.        #
# Generated into build/ so no C source is tracked.                    #
# ------------------------------------------------------------------- #

HARNESS_C = r"""/* w45-tbl_verify run artifact (untracked): drives the public
 * d2r/tbl.h API over one .tbl buffer. Commands on stdin, TSV on stdout.
 * Line protocol:
 *   open   -> open<TAB>rc<TAB>count<TAB>active<TAB>hash_size<TAB>version
 *             <TAB>max_tries<TAB>crc
 *   at N   -> at<TAB>N<TAB>rc<TAB>record<TAB>vlen<TAB>hexkey<TAB>hexval
 *             (rc != 0: at<TAB>N<TAB>rc)
 *   lookup <hexkey> -> lookup<TAB>hex<TAB>rc<TAB>record<TAB>vlen<TAB>hexval
 *   hash   <hexkey> -> hash<TAB>hex<TAB><u32>
 */
#include "d2r/tbl.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned hexval(int c) {
    if (c >= '0' && c <= '9') return (unsigned)(c - '0');
    if (c >= 'a' && c <= 'f') return (unsigned)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (unsigned)(c - 'A' + 10);
    return 0x100u;
}

static unsigned char *unhex(const char *s, size_t *out_len) {
    size_t n = strlen(s), i;
    unsigned char *buf;
    if (n % 2 != 0) return NULL;
    buf = malloc(n / 2 + 1);
    if (buf == NULL) exit(2);
    for (i = 0; i < n; i += 2) {
        unsigned hi = hexval((unsigned char)s[i]);
        unsigned lo = hexval((unsigned char)s[i + 1]);
        if (hi > 0xFu || lo > 0xFu) { free(buf); return NULL; }
        buf[i / 2] = (unsigned char)(hi * 16u + lo);
    }
    *out_len = n / 2;
    return buf;
}

static void phex(const unsigned char *p, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) printf("%02x", p[i]);
}

static char *hex2cstr(const char *hex) {
    size_t n = 0;
    unsigned char *raw;
    char *s;
    if (hex == NULL) hex = ""; /* empty argument = empty key */
    raw = unhex(hex, &n);
    if (raw == NULL) exit(2);
    s = malloc(n + 1);
    if (s == NULL) exit(2);
    memcpy(s, raw, n);
    s[n] = '\0';
    free(raw);
    return s;
}

int main(int argc, char **argv) {
    FILE *f;
    long sz;
    unsigned char *buf;
    d2r_tbl t;
    int rc, opened;
    char line[65536];

    if (argc != 2) { fprintf(stderr, "usage: harness <tbl>\n"); return 2; }
    f = fopen(argv[1], "rb");
    if (f == NULL) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc(sz > 0 ? (size_t)sz : 1);
    if (buf == NULL) return 2;
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) return 2;
    fclose(f);

    rc = d2r_tbl_open(&t, buf, (size_t)sz);
    opened = (rc == D2R_TBL_OK);
    printf("open\t%d\t%" PRIu32 "\t%" PRIu32 "\t%" PRIu32 "\t%u\t%"
           PRIu32 "\t%u\n", rc, t.node_count, t.active_count, t.hash_size,
           (unsigned)t.version, t.hash_max_tries, (unsigned)t.crc);

    while (fgets(line, sizeof line, stdin) != NULL) {
        char *cmd = strtok(line, " \t\n");
        if (cmd == NULL) continue;
        if (strcmp(cmd, "at") == 0) {
            char *arg = strtok(NULL, " \t\n");
            uint32_t n, rec, vlen;
            const char *key, *val;
            if (arg == NULL) arg = "";
            if (!opened) { printf("at\t%s\t-1\n", arg); continue; }
            n = (uint32_t)strtoul(arg, NULL, 10);
            rc = d2r_tbl_at(&t, n, &rec, &key, &val, &vlen);
            if (rc != D2R_TBL_OK) { printf("at\t%s\t%d\n", arg, rc); continue; }
            printf("at\t%s\t0\t%" PRIu32 "\t%" PRIu32 "\t", arg, rec, vlen);
            phex((const unsigned char *)key, strlen(key));
            putchar('\t');
            phex((const unsigned char *)val, vlen);
            putchar('\n');
        } else if (strcmp(cmd, "lookup") == 0) {
            char *arg = strtok(NULL, " \t\n");
            char *key = hex2cstr(arg);
            uint32_t rec, vlen;
            const char *val;
            if (arg == NULL) arg = "";
            if (!opened) { printf("lookup\t%s\t-1\n", arg); free(key); continue; }
            rc = d2r_tbl_lookup(&t, key, &rec, &val, &vlen);
            if (rc != D2R_TBL_OK) {
                printf("lookup\t%s\t%d\n", arg, rc);
            } else {
                printf("lookup\t%s\t0\t%" PRIu32 "\t%" PRIu32 "\t", arg,
                       rec, vlen);
                phex((const unsigned char *)val, vlen);
                putchar('\n');
            }
            free(key);
        } else if (strcmp(cmd, "hash") == 0) {
            char *arg = strtok(NULL, " \t\n");
            char *key = hex2cstr(arg);
            if (arg == NULL) arg = "";
            printf("hash\t%s\t%" PRIu32 "\n", arg, d2r_tbl_hash_name(key));
            free(key);
        }
    }
    free(buf);
    return 0;
}
"""

_BINS = None


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, check=True,
                          **kw)


def compile_harness():
    """gcc AND clang, serially, nice -n 10, -Wall -Wextra -Werror
    -pedantic (fleet rule 6). Returns {label: binary path}; cached."""
    global _BINS
    if _BINS:
        return _BINS
    src = RUN / "harness.c"
    src.parent.mkdir(parents=True, exist_ok=True)
    src.write_text(HARNESS_C)
    ARTIFACTS["harness_c_sha256"] = hashlib.sha256(
        src.read_bytes()).hexdigest()
    _BINS = {}
    for label, cc in (("gcc", GCC), ("clang", CLANG)):
        if cc is None:
            continue
        out = RUN / ("harness_" + label)
        extra = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g"] if os.environ.get("D2R_TBL_SANITIZE") == "1" else []
        run(["nice", "-n", "10", cc, *extra, "-std=c11", "-Wall", "-Wextra",
             "-Werror", "-pedantic", "-I", str(REPO / "runtime/include"),
             "-o", str(out), str(src), str(REPO / "runtime/src/tbl.c")])
        _BINS[label] = out
    return _BINS


def drive(binary, tbl_path, cmds):
    """Run harness commands against one table; returns (open_fields,
    rows) with rows = output fields per command line."""
    proc = subprocess.run(["nice", "-n", "10", str(binary), str(tbl_path)],
                          input="\n".join(cmds) + "\n" if cmds else "",
                          capture_output=True, text=True, check=True, timeout=60)
    lines = proc.stdout.splitlines()
    assert lines and lines[0].startswith("open\t"), proc.stdout
    open_fields = lines[0].split("\t")
    rows = [ln.split("\t") for ln in lines[1:] if ln]
    return open_fields, rows


# ------------------------------------------------------------------- #
# Authored corpus (documented layout, no Blizzard bytes)              #
# ------------------------------------------------------------------- #

def unicode_fixture():
    """High-byte keys, embedded-NUL / empty / high-byte values, plus the
    '#'-edge keys and a duplicate pair."""
    records = [
        (b"", b"empty key"),                    # tbl_hash("") == 0, home slot 0
        (b"caf\xe9 attach\xe9", b"latin-1 \xe9\xfc"),
        (b"\xc3\xa9lite", b"utf-8 \xc3\xa9"),
        (b"\x80\x81\xff", b"high bytes only"),
        (b"normal_key", b"A\x00B"),             # embedded NUL in value
        (b"empty_value", b""),
        (b"x", b"unnamed x"),                   # unnamed conventions
        (b"X", b"unnamed X"),
        (b"#5", b"literal hash-five key"),      # shadowed by addressing
        (b"#abc", b"literal hash-abc key"),     # unreachable by name
        (b"dup", b"first wins"),
        (b"dup", b"shadowed copy"),
        (b"ger\xe4t", b"cp1252 both sides \xf6\xe4\xfc"),
    ]
    return build_tbl(records, hash_size=37, max_tries=37), records


def collision_fixture():
    """Pinned ELF collision aq/ba (1665) + unrelated filler."""
    ka, kb = b"aq", b"ba"
    assert tbl_hash(ka) == 1665
    assert ka is not None and ka != kb and tbl_hash(ka) == tbl_hash(kb)
    records = [(ka, b"collision A"), (kb, b"collision B"),
               (b"filler1", b"f1"), (b"filler2", b"f2")]
    return build_tbl(records, hash_size=11, max_tries=11), records


def chain_fixture(max_tries):
    """4 keys home-bucketed to slot 15 of a 16-slot table, explicitly
    placed at slots 15,0,1,2 -> lookup depths 1..4 WITH wrap-around."""
    ks = keys_in_home_bucket(15, 16, 4)
    others = keys_in_home_bucket(3, 16, 2)
    records = [(others[0], b"o0"), (ks[0], b"c0"), (ks[1], b"c1"),
               (ks[2], b"c2"), (ks[3], b"c3"), (others[1], b"o1")]
    slots = [4, 15, 0, 1, 2, 5]  # chain wraps 15 -> 0,1,2
    return build_tbl(records, hash_size=16, max_tries=max_tries,
                     slots=slots), records, ks


def index_mismatch_fixture():
    """Record 1's node carries Index=42: at()/#N report n, named lookup
    reports node.Index (tbl.c semantic split)."""
    records = [(b"alpha", b"va"), (b"beta", b"vb")]
    return build_tbl(records, hash_size=5, max_tries=5,
                     node_indices=[0, 42]), records


def broken_indices_fixture():
    """Open-time validation covers active-node payloads only; Indices[]
    entries are resolved lazily: inactive / out-of-range slots are
    NOT_FOUND at lookup time, open still succeeds."""
    records = [(b"k0", b"v0"), (b"k1", b"v1"), (b"k2", b"v2")]
    data = bytearray(build_tbl(records, hash_size=8, max_tries=8))
    p = parse_tbl(bytes(data))
    inactive = [s for s in range(8) if not p["nodes"][s][0]]
    assert inactive, "3 records in 8 slots must leave inactive slots"
    struct.pack_into("<H", data, HEADER_SIZE + 0, inactive[0])
    struct.pack_into("<H", data, HEADER_SIZE + 2, 0xFFFF)
    return bytes(data), records


FIXTURES = {}  # name -> dict, populated lazily


def fixtures():
    if FIXTURES:
        return FIXTURES
    u, u_rec = unicode_fixture()
    c, c_rec = collision_fixture()
    im, im_rec = index_mismatch_fixture()
    bi, bi_rec = broken_indices_fixture()
    FIXTURES.update({
        "unicode": {"data": u, "records": u_rec},
        "collision": {"data": c, "records": c_rec},
        "index_mismatch": {"data": im, "records": im_rec},
        "broken_indices": {"data": bi, "records": bi_rec},
    })
    for budget in (0, 1, 2, 3, 4, 16):
        ch, ch_rec, ch_ks = chain_fixture(budget)
        FIXTURES["chain%d" % budget] = {"data": ch, "records": ch_rec,
                                        "chain": ch_ks}
    return FIXTURES


def malformed_cases():
    """(name, data, expected open rc) — tbl.c must fail closed, never
    crash, on every one."""
    good, _ = unicode_fixture()
    rec0_node = HEADER_SIZE + 2 * 13 + NODE_SIZE * (
        parse_tbl(good)["indices"][0])
    vl0 = bytearray(good)  # active node with ValueLength = 0
    struct.pack_into("<H", vl0, rec0_node + 15, 0)
    badkey = bytearray(good)  # KeyOffset past EOF
    struct.pack_into("<I", badkey, rec0_node + 7, len(good) + 1000)
    hs0 = bytearray(build_tbl([(b"a", b"b")], hash_size=3, max_tries=3))
    struct.pack_into("<I", hs0, 4, 0)  # HashTableSize = 0
    return [
        ("empty", b"", E_TRUNC),
        ("header-20", good[:20], E_TRUNC),
        ("indices-cut", good[:HEADER_SIZE + 2 * 13 - 1], E_TRUNC),
        ("nodes-cut", good[:HEADER_SIZE + 26 + NODE_SIZE * 37 - 1], E_TRUNC),
        ("blob-cut", good[:len(good) - 4], E_TRUNC),
        ("hash-size-0", bytes(hs0), E_TABLE),
        ("value-len-0", bytes(vl0), E_TRUNC),
        ("key-off-past-eof", bytes(badkey), E_TRUNC),
    ]


# ------------------------------------------------------------------- #
# Frozen real-file reuse (no extraction)             #
# ------------------------------------------------------------------- #

REAL = {}  # populated by extract_real_sample()


def mpq_listing(mpq: Path):
    out = run([sys.executable, str(TOOL), "list", str(mpq)]).stdout
    rows = []
    for line in out.splitlines():
        parts = line.split(None, 5)
        if len(parts) < 6 or not parts[0].isdigit():
            continue
        rows.append((parts[5].strip(), int(parts[3].replace(",", ""))))
    return rows


FROZEN = REPO / "build/w45-tbl_verify/run-20261008-090916-337425/real"


def extract_real_sample():
    """Compatibility entry point: reuse six frozen files, never extract."""
    if REAL:
        return REAL
    rows = []
    for src, name, expected in WANT:
        local = FROZEN / (src + "__" + name.replace("\\", "__").lower())
        data = local.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        assert sha == expected, ("DRIFT", local, sha, expected)
        rows.append({"source": src, "name": name, "size": len(data),
                     "sha256": sha, "run001_sha256": expected,
                     "identity": True, "path": local, "parsed": parse_tbl(data)})
    REAL["files"] = rows
    return REAL


# ------------------------------------------------------------------- #
# Test classes                                                        #
# ------------------------------------------------------------------- #

class AuthoredSemanticsTest(unittest.TestCase):
    """Pure-stdlib semantics on the authored corpus (independent parser
    + reference probe; no C)."""

    def test_collision_search_is_real(self):
        ka, kb = b"aq", b"ba"
        self.assertIsNotNone(ka)
        self.assertNotEqual(ka, kb)
        self.assertEqual(tbl_hash(ka), tbl_hash(kb))

    def test_unicode_fixture_roundtrip(self):
        p = parse_tbl(fixtures()["unicode"]["data"])
        self.assertTrue(p["exact_fit"])
        recs = {r["key"]: r for r in p["records"] if r.get("active")}
        self.assertEqual(recs[b"caf\xe9 attach\xe9"]["value"],
                         b"latin-1 \xe9\xfc")
        self.assertEqual(recs[b"ger\xe4t"]["value"],
                         b"cp1252 both sides \xf6\xe4\xfc")
        self.assertEqual(recs[b"normal_key"]["value"], b"A\x00B")  # NUL kept
        self.assertEqual(recs[b"normal_key"]["val_len"], 4)
        self.assertEqual(recs[b"empty_value"]["value"], b"")
        self.assertEqual(recs[b"empty_value"]["val_len"], 1)
        self.assertIn(b"", recs)  # empty key present exactly once

    def test_hash_is_signed_byte_semantics(self):
        for key, raw in [(b"", 0), (b"Alpha", 4732641),
                         (b"alpha", 6829793), (b"abcdefghi", 162245225),
                         (b"\x80", 268435312), (b"\xff", 268435215),
                         (b"caf\xe9", 431945), (b"\x80\x81\xff", 268396543),
                         (b"A\0tail", 65)]:
            self.assertEqual(tbl_hash(key), raw)

    def test_named_paths_on_authored_corpus(self):
        for name in ("unicode", "collision", "chain16", "index_mismatch",
                     "broken_indices"):
            p = parse_tbl(fixtures()[name]["data"])
            seen = set()
            for key, want in fixtures()[name]["records"]:
                if key in (b"x", b"X") or key.startswith(b"#"):
                    continue  # unnamed / '#'-prefix addressing edges are
                    # covered by their dedicated tests
                if key in seen:
                    continue  # duplicate keys: first wins (dedicated test)
                seen.add(key)
                rc, _rec, val = ref_lookup(p, key)
                self.assertEqual((rc, val), (OK, want), (name, key))

    def test_true_collision_keys_resolve_to_own_values(self):
        ka, kb = b"aq", b"ba"
        p = parse_tbl(fixtures()["collision"]["data"])
        self.assertEqual(ref_lookup(p, ka), (OK, 0, b"collision A"))
        self.assertEqual(ref_lookup(p, kb), (OK, 1, b"collision B"))

    def test_duplicate_key_first_wins_and_at_bypasses(self):
        p = parse_tbl(fixtures()["unicode"]["data"])
        self.assertEqual(ref_lookup(p, b"dup"), (OK, 10, b"first wins"))
        self.assertEqual((p["records"][11]["key"],
                          p["records"][11]["value"]),
                         (b"dup", b"shadowed copy"))
        self.assertEqual(ref_lookup(p, b"#11"), (OK, 11, b"shadowed copy"))

    def test_hash_prefix_precedence(self):
        p = parse_tbl(fixtures()["unicode"]["data"])
        # b"#5" exists as a literal key, but record addressing wins:
        self.assertEqual(ref_lookup(p, b"#5")[2],
                         p["records"][5]["value"])
        self.assertNotEqual(ref_lookup(p, b"#5")[2],
                            b"literal hash-five key")
        # b"#abc" exists as a literal key but is unreachable by name:
        self.assertEqual(ref_lookup(p, b"#abc")[0], E_NOTFOUND)
        self.assertEqual(ref_lookup(p, b"##5")[0], E_NOTFOUND)
        self.assertEqual(ref_lookup(p, b"#4294967296")[0], E_NOTFOUND)
        self.assertEqual(ref_lookup(p, b"#4294967295")[0], E_NOTFOUND)

    def test_wraparound_chain_depths(self):
        p = parse_tbl(fixtures()["chain16"]["data"])
        for depth, k in enumerate(fixtures()["chain16"]["chain"]):
            rc, rec, val = ref_lookup(p, k)
            self.assertEqual((rc, val), (OK, b"c%d" % depth))
            self.assertEqual(rec, depth + 1)

    def test_probe_budget_boundaries(self):
        for budget in (0, 1, 2, 3, 4):
            p = parse_tbl(fixtures()["chain%d" % budget]["data"])
            for depth, k in enumerate(fixtures()["chain%d" % budget]["chain"]):
                rc, _, _ = ref_lookup(p, k)
                self.assertEqual(rc, OK if depth < budget else E_NOTFOUND,
                                 (budget, depth))
        # budget 0 kills the hash path but NOT record addressing:
        p0 = parse_tbl(fixtures()["chain0"]["data"])
        self.assertEqual(ref_lookup(p0, b"#4"), (OK, 4, b"c3"))

    def test_index_mismatch_semantic_split(self):
        p = parse_tbl(fixtures()["index_mismatch"]["data"])
        self.assertEqual(ref_lookup(p, b"#1"), (OK, 1, b"vb"))     # reports n
        self.assertEqual(ref_lookup(p, b"beta"), (OK, 42, b"vb"))  # node.Index

    def test_broken_indices_open_ok_lookup_notfound(self):
        p = parse_tbl(fixtures()["broken_indices"]["data"])
        self.assertFalse(p["records"][0]["active"])
        self.assertFalse(p["records"][1]["active"])
        self.assertEqual(ref_lookup(p, b"#0")[0], E_NOTFOUND)
        self.assertEqual(ref_lookup(p, b"#1")[0], E_NOTFOUND)
        self.assertEqual(ref_lookup(p, b"k2"), (OK, 2, b"v2"))


@unittest.skipUnless(GCC, "no C compiler on PATH")
class CHarnessCorpusTest(unittest.TestCase):
    """The real C reader (gcc + clang builds of runtime/src/tbl.c) over
    the authored corpus: every result must match the independent Python
    expectations byte-for-byte, and gcc output == clang output."""

    @classmethod
    def setUpClass(cls):
        cls.bins = compile_harness()

    def cmds_for(self, p, keys):
        """at-all (+ out-of-range) + every named lookup + #N lookups
        (+ 2 out-of-range) + hash samples."""
        cmds = ["at %d" % n for n in range(p["node_count"])]
        cmds += ["at %d" % p["node_count"], "at 4294967295"]
        cmds += ["lookup " + k.hex() for k in keys]
        cmds += ["lookup " + ("#%d" % n).encode().hex()
                 for n in range(p["node_count"] + 2)]
        cmds += ["hash " + k.hex() for k in keys[:6]]
        return cmds

    def check_corpus(self, name):
        fx = fixtures()[name]
        p = parse_tbl(fx["data"])
        tbl = RUN / (name + ".tbl")
        tbl.write_bytes(fx["data"])
        keys = [k for k, _ in fx["records"]]
        cmds = self.cmds_for(p, keys)
        per_bin = {}
        open_fields = None
        for label, binp in self.bins.items():
            open_fields, per_bin[label] = drive(binp, tbl, cmds)
        rows = list(per_bin.values())[0]
        for label, rws in per_bin.items():  # gcc == clang, byte for byte
            self.assertEqual(rws, rows, (name, label))
        # open line reflects the parsed header
        self.assertEqual(int(open_fields[1]), OK, name)
        self.assertEqual(int(open_fields[2]), p["node_count"], name)
        # open() counts ACTIVE NODES (slot iteration), not records that
        # resolve through Indices — they differ for broken_indices.
        self.assertEqual(int(open_fields[3]),
                         sum(1 for nd in p["nodes"] if nd[0] == 1), name)
        self.assertEqual(int(open_fields[4]), p["hash_size"], name)
        self.assertEqual(int(open_fields[5]), p["version"], name)
        self.assertEqual(int(open_fields[6]), p["max_tries"], name)

        ats = [r for r in rows if r[0] == "at"]
        lks = {bytes.fromhex(r[1]): r for r in rows if r[0] == "lookup"}
        hsh = {bytes.fromhex(r[1]): int(r[2])
               for r in rows if r[0] == "hash"}
        self.assertEqual(len(ats), p["node_count"] + 2)
        # at(): record == n, key/value byte-exact, vlen == ValueLength
        for n in range(p["node_count"]):
            r = p["records"][n]
            row = ats[n]
            if not r.get("active"):
                self.assertEqual(row[2], str(E_NOTFOUND), (name, n))
                continue
            self.assertEqual(row[2], "0", (name, n))
            self.assertEqual(row[3], str(n), (name, n))
            self.assertEqual(row[4], str(r["val_len"] - 1), (name, n))
            self.assertEqual(bytes.fromhex(row[5]), r["key"], (name, n))
            self.assertEqual(bytes.fromhex(row[6]), r["value"], (name, n))
        self.assertEqual(ats[p["node_count"]][2], str(E_NOTFOUND))
        self.assertEqual(ats[p["node_count"] + 1][2], str(E_NOTFOUND))
        # lookup(): full reference agreement, incl. '#'-edges/NOT_FOUND
        # (duplicate keys deduped keep-first: name path returns the
        # first probe match, per the documented duplicate-key policy)
        seen = set()
        for key, want in fx["records"]:
            if key in seen:
                continue
            seen.add(key)
            erc, erec, ev = ref_lookup(p, key)
            row = lks[key]
            self.assertEqual(row[2], str(erc), (name, key))
            if erc == OK:
                self.assertEqual(row[3], str(erec), (name, key))
                self.assertEqual(row[4], str(len(ev)), (name, key))
                self.assertEqual(bytes.fromhex(row[5]), ev)
                if not key.startswith(b"#"):
                    self.assertEqual(bytes.fromhex(row[5]), want)
        # #N lookups for every record (+2 out of range)
        for n in range(p["node_count"] + 2):
            key = ("#%d" % n).encode()
            erc, _erec, ev = ref_lookup(p, key)
            row = lks[key]
            self.assertEqual(row[2], str(erc), (name, key))
            if erc == OK:
                self.assertEqual(bytes.fromhex(row[5]), ev)
        # hash_name: signed-byte ELF on every sampled key
        for k, h in hsh.items():
            self.assertEqual(h, tbl_hash(k), (name, k))

    def test_unicode_corpus_through_c_reader(self):
        self.check_corpus("unicode")

    def test_collision_corpus_through_c_reader(self):
        self.check_corpus("collision")

    def test_chain_corpus_through_c_reader(self):
        for budget in (0, 1, 2, 3, 4, 16):
            self.check_corpus("chain%d" % budget)

    def test_index_mismatch_corpus_through_c_reader(self):
        self.check_corpus("index_mismatch")

    def test_broken_indices_corpus_through_c_reader(self):
        self.check_corpus("broken_indices")

    def test_recovered_edge_cases(self):
        # Pinned expected results, independent of ref_lookup.
        records = [(b"o", b"ignored active2"), (b"o", b"first"),
                   (b"o", b"second"), (b"\x80", b"signed"),
                   (b"", b"empty"), (b"#5", b"literal")]
        data = bytearray(build_tbl(records, 8, 8, slots=[7, 0, 1, 2, 3, 4],
                                   node_indices=[99, 42, 43, 44, 45, 46]))
        base = HEADER_SIZE + 2 * len(records)
        data[base + 7 * NODE_SIZE] = 2
        # Active=2 payload is deliberately invalid and must not be read.
        struct.pack_into("<I", data, base + 7 * NODE_SIZE + 7, 0xFFFFFFFF)
        for slot in (0, 1, 2, 3, 4):
            struct.pack_into("<I", data, base + slot * NODE_SIZE + 3, 0xFFFFFFFF)
        commands = ["lookup " + k.hex() for k in
                    (b"o", b"o\0tail", b"O", b"\x80", b"", b"#5", b"#0",
                     b"#abc", b"#4294967296", b"#0001", b"missing")]
        expected = [(OK, 42, b"first"), (OK, 42, b"first"), None,
                    (OK, 44, b"signed"), (OK, 45, b"empty"),
                    (OK, 5, b"literal"), None, None, None,
                    (OK, 1, b"first"), None]
        for budget in (8, 0xFFFFFFFF):
            struct.pack_into("<I", data, 13, budget)
            path = RUN / ("recovered-%d.tbl" % budget)
            path.write_bytes(data)
            for label, binary in self.bins.items():
                opened, rows = drive(binary, path, commands)
                self.assertEqual((int(opened[1]), int(opened[3])), (OK, 5))
                self.assertEqual(len(rows), len(expected))
                for row, want in zip(rows, expected):
                    if want is None:
                        self.assertEqual(int(row[2]), E_NOTFOUND)
                    else:
                        self.assertEqual((int(row[2]), int(row[3]), bytes.fromhex(row[5])), want)
        path = RUN / "vectors.tbl"
        path.write_bytes(build_tbl([], 1, 0))
        vectors = [(b"", 0), (b"Alpha", 4732641), (b"alpha", 6829793),
                   (b"abcdefghi", 162245225), (b"\x80", 268435312),
                   (b"\xff", 268435215), (b"caf\xe9", 431945),
                   (b"\x80\x81\xff", 268396543), (b"A\0tail", 65)]
        for binary in self.bins.values():
            _, rows = drive(binary, path, ["hash " + k.hex() for k, _ in vectors])
            self.assertEqual([int(r[2]) for r in rows], [v for _, v in vectors])

    def test_open_rejects_every_malformed_case(self):
        good, _ = unicode_fixture()
        node = HEADER_SIZE + 26 + NODE_SIZE * parse_tbl(good)["indices"][0]
        more = []
        for name, field, value, fmt in [
                ("key-u32-max", 7, 0xFFFFFFFF, "<I"),
                ("value-u32-max", 11, 0xFFFFFFFF, "<I"),
                ("value-overspan", 15, 0xFFFF, "<H")]:
            bad = bytearray(good)
            struct.pack_into(fmt, bad, node + field, value)
            more.append((name, bytes(bad), E_TRUNC))
        bad = bytearray(good)
        struct.pack_into("<I", bad, node + 7, len(bad) - 1)
        bad[-1] = 65
        more.append(("unterminated-key", bytes(bad), E_TRUNC))
        bad = bytearray(good)
        struct.pack_into("<I", bad, 4, 0xFFFFFFFF)
        more.append(("geometry-u32-max", bytes(bad), E_TRUNC))
        for label, binary in self.bins.items():
            for i, (name, data, want_rc) in enumerate(malformed_cases() + more):
                with self.subTest(compiler=label, case=name):
                    tbl = RUN / ("mal-%d.tbl" % i)
                    tbl.write_bytes(data)
                    open_fields, _ = drive(binary, tbl, [])
                    self.assertEqual(open_fields[0], "open")
                    self.assertEqual(int(open_fields[1]), want_rc, name)
                    self.assertEqual([int(v) for v in open_fields[2:]], [0] * 6)


@unittest.skipUnless(FROZEN.exists(), "six frozen W45 tables absent")
class RealLanguageTablesTest(unittest.TestCase):
    """Frozen real files; sha256 identity vs wave-44
    run-001; C reader vs independent parser over EVERY record."""

    @classmethod
    def setUpClass(cls):
        cls.bins = compile_harness()
        cls.real = extract_real_sample()
        ARTIFACTS["real_files"] = [
            {k: v for k, v in row.items() if k not in ("path", "parsed")}
            for row in cls.real["files"]]

    def test_budget_respected(self):
        self.assertLessEqual(len(self.real["files"]), MAX_FILES)
        self.assertLessEqual(sum(f["size"] for f in self.real["files"]),
                             MAX_BYTES)

    def test_sha256_identity_with_run001(self):
        for f in self.real["files"]:
            self.assertTrue(
                f["identity"],
                "DRIFT: %s %s sha256 %s != run-001 %s" %
                (f["source"], f["name"], f["sha256"], f["run001_sha256"]))

    def test_eng_string_tbl_known_facts(self):
        f = next(f for f in self.real["files"]
                 if f["name"].lower().endswith(r"lng\eng\string.tbl"))
        if not f["identity"]:
            self.skipTest("sha256 drifted from run-001")
        # Documented wave-44 headline facts for THIS exact payload:
        self.assertEqual(f["size"], 390570)
        self.assertEqual(f["parsed"]["node_count"], 5391)
        self.assertEqual(f["parsed"]["version"], 1)

    def test_reader_identity_per_file(self):
        for f in self.real["files"]:
            with self.subTest(tbl=f["name"]):
                p = f["parsed"]
                cmds = (["at %d" % n for n in range(p["node_count"])] +
                        ["lookup " + ("#%d" % n).encode().hex()
                         for n in range(p["node_count"])])
                per_bin, open_fields = {}, None
                for label, binp in self.bins.items():
                    open_fields, per_bin[label] = drive(binp, f["path"],
                                                        cmds)
                rows = list(per_bin.values())[0]
                for label, rws in per_bin.items():
                    self.assertEqual(rws, rows, (f["name"], label))
                self.assertEqual(int(open_fields[1]), OK, f["name"])
                self.assertEqual(int(open_fields[2]), p["node_count"],
                                 f["name"])
                self.assertEqual(int(open_fields[4]), p["hash_size"],
                                 f["name"])
                self.assertEqual(len(rows), 2 * p["node_count"])
                ats = [r for r in rows if r[0] == "at"]
                nk = [r for r in rows if r[0] == "lookup"]
                active, violations = 0, []
                for n, r in enumerate(p["records"]):
                    row = ats[n]
                    if not r.get("active"):
                        self.assertEqual(row[2], str(E_NOTFOUND),
                                         (f["name"], n))
                        continue
                    active += 1
                    self.assertEqual(row[2], "0", (f["name"], n))
                    self.assertEqual(row[3], str(n), (f["name"], n))
                    self.assertEqual(row[4], str(r["val_len"] - 1),
                                     (f["name"], n))
                    self.assertEqual(bytes.fromhex(row[5]), r["key"],
                                     (f["name"], n))
                    self.assertEqual(bytes.fromhex(row[6]), r["value"],
                                     (f["name"], n, "value bytes"))
                    # node.Index == record position on real files
                    self.assertEqual(r["index"], n, (f["name"], n))
                    # stored HashValue >= hash_size: REPORTED, not
                    # asserted — wave-44's 'always < hash_size' claim
                    # has a documented counterexample (see
                    # test_stored_hash_home_slot_bound)
                    if r["stored_hash"] >= p["hash_size"]:
                        violations.append((f["name"], n, r["stored_hash"]))
                # #N agrees with at() for every record
                for n in range(p["node_count"]):
                    self.assertEqual(nk[n][2], ats[n][2],
                                     (f["name"], n))
                ARTIFACTS.setdefault("real_summary", []).append(
                    {"name": f["name"], "records": p["node_count"],
                     "active": active, "hash_size": p["hash_size"],
                     "max_tries": p["max_tries"],
                     "crc": p["crc"], "version": p["version"],
                     "exact_fit": p["exact_fit"]})
                ARTIFACTS["real_stored_hash_violations"] = violations

    def test_stored_hash_home_slot_bound(self):
        """Wave-44 reported node stored-HashValue < hash_size for every
        one of its 60,809 sampled records. My sha256-identical sample
        REFINES that claim: the bound holds on all five base-game
        tables but is violated by EXACTLY ONE active node in the 1.14d
        patch_d2 ENG patchstring.tbl (record 959, slot 1063, stored
        1966795 >= hash_size 1181). Verified on raw node bytes; all
        other fields of that node are coherent. tbl.c never relies on
        the bound (all access paths ignore the stored hash). W48 now
        verifies that the corrected named path resolves this record.
        Pinned exactly so a different MPQ set fails loudly here."""
        viol = []
        for f in self.real["files"]:
            p = f["parsed"]
            for n, r in enumerate(p["records"]):
                if r.get("active") and r["stored_hash"] >= p["hash_size"]:
                    viol.append((f["name"], n, r["stored_hash"]))
        self.assertEqual(viol, [(r"data\local\lng\eng\patchstring.tbl",
                                 959, 1966795)])

    def test_all_real_names_through_c(self):
        named = 0
        mismatches = []
        for f in self.real["files"]:
            p = f["parsed"]
            keys = named_keys(p)
            expected = [ref_lookup(p, key) for key in keys]
            self.assertTrue(all(rc == OK for rc, _, _ in expected))
            for label, binary in self.bins.items():
                opened, rows = drive(binary, f["path"],
                                     ["lookup " + k.hex() for k in keys])
                self.assertEqual(int(opened[1]), OK)
                self.assertEqual(len(rows), len(keys))
                for n, (row, (rc, idx, value)) in enumerate(zip(rows, expected)):
                    self.assertEqual((int(row[2]), int(row[3]), int(row[4]),
                                      bytes.fromhex(row[5])),
                                     (rc, idx, len(value), value),
                                     (label, f["name"], n))
            named += len(keys)
            for r in p["records"]:
                if r.get("active") and r.get("key") not in (b"", b"x", b"X"):
                    if r["stored_hash"] != tbl_hash(r["key"]) % p["hash_size"]:
                        mismatches.append(r["index"])
        self.assertEqual(named, 24238)
        self.assertEqual(sorted(mismatches), [382, 660, 661, 959, 1005])
        ARTIFACTS["real_hash_path"] = {"named": named, "hits": named,
                                      "builds": list(self.bins),
                                      "stored_hash_mismatch_indices": mismatches}
        sys.stderr.write("C named lookup: 24238 / 24238 per build; "
                         "five patch stored-hash exceptions PASS\n")

    def test_unicode_content_actually_exercised(self):
        high = 0
        for f in self.real["files"]:
            for r in f["parsed"]["records"]:
                if not r.get("active"):
                    continue
                high += any(b >= 0x80 for b in r["key"])
                high += any(b >= 0x80 for b in r["value"])
        ARTIFACTS["real_high_byte_records"] = high
        self.assertGreater(high, 0,
                           "expected real non-ASCII content in the "
                           "DEU/JPN sample — check extraction")


# ------------------------------------------------------------------- #
# Run manifest: frozen input/output hashes (drift = report)           #
# ------------------------------------------------------------------- #

def _sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def tearDownModule():
    current = {str(p.relative_to(REPO)): _sha(p) for p in INPUT_PATHS}
    assert current == INPUT_HASHES, "DRIFT: implementation/test inputs changed during run"
    for row in REAL.get("files", []):
        assert _sha(row["path"]) == row["sha256"], "DRIFT: frozen real table"
    ARTIFACTS["frozen_inputs"] = INPUT_HASHES
    sys.stderr.write("FROZEN: implementation/tests and real-table hashes; drift none\n")
    try:
        ARTIFACTS["inputs"] = {
            "runtime/src/tbl.c": _sha(REPO / "runtime/src/tbl.c"),
            "runtime/include/d2r/tbl.h":
                _sha(REPO / "runtime/include/d2r/tbl.h"),
            "tools/mpq.py": _sha(REPO / "tools/mpq.py"),
            "tests/glm_wave45/tbl_real_test.py": _sha(Path(__file__)),
        }
        for b in sorted(RUN.glob("harness_*")):
            if b.is_file():
                ARTIFACTS.setdefault("binaries", {})[b.name] = _sha(b)
        RUN.mkdir(parents=True, exist_ok=True)
        (RUN / "manifest.json").write_text(
            json.dumps(ARTIFACTS, indent=2, sort_keys=True) + "\n")
        sys.stderr.write("\nw48-tbl-lookup artifacts: %s\n" % RUN)
        sys.stderr.write("input hashes: %s\n" %
                         json.dumps(ARTIFACTS.get("inputs", {}), indent=2))
    except Exception as exc:  # never mask test results with manifest errors
        sys.stderr.write("manifest write failed: %r\n" % exc)


if __name__ == "__main__":
    unittest.main(verbosity=2)
