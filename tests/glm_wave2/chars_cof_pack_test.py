#!/usr/bin/env python3
"""chars_cof_pack_test.py — characterize data\\global\\chars_cof.d2
(d2exp.mpq, 1,278,822 B) with an independent C-vs-Python cross-check
(wave 44 glm2-chars-cof-pack).

Prior art: tests/glm_wave2/cof_anim_timeline_test.py (COF corpus lane),
runtime/src/cof.c (SHIPPED COF parser, read-only), tools/mpq.py
(extraction). The pack format itself has no shipped parser; both sides
of the cross-check implement the same documented-by-discovery container
layout independently (C harness authored for this test, Python walker
below), and the COF bodies are additionally parsed by the SHIPPED
d2r_cof_parse on the C side.

Discovered container layout (empirical, all 754 records + exact EOF
close; see docs/fleet/CHARS_COF_PACK.md):

    file = record*                      (no separate file header)
    record = u32 0xFFFFFFFF             record magic
             u32 0                      (zero in every record)
             u32 size                   COF body length in bytes
             char[8] name               7 chars [a-z0-9] + NUL
             u32 0xFFFFFFFF             body magic
             uint8[size] cof            a complete .cof image
                                        (28-byte header + 9*L layer
                                        records + F keyframes + the
                                        D*F*L priority table)

Layers, all stdlib-only and deterministic:

  1. Truth tier (never skips): authored synthetic packs are walked by
     an independent Python walker and by the C harness (gcc AND clang,
     -std=c11 -O2 -Wall -Wextra -Werror; COF bodies via the SHIPPED
     d2r_cof_parse). Full per-record fact agreement, plus
     truncate-at-every-byte and garble-every-byte sweeps whose
     accept/reject verdicts and surviving facts must be identical on
     both sides.
  2. Real tier (SKIP with message when the sources are absent): the
     real pack staged fresh from priv/game/1.14d/d2exp.mpq via
     tools/mpq.py into build/glm2-chars-cof-pack/run-*/. Checks:
       - container walks 754 records and closes exactly at EOF,
       - every COF body parses (C: shipped parser, Python: independent
         reader) with identical facts on every field,
       - the 524 d2char.mpq character COFs are byte-identical to the
         pack records of the same names (sha256 per file),
       - the 230 pack-only records are exactly the ai/dz tokens,
       - AnimData.d2 join: the 524 class records match their AnimData
         rows (speed/frames/events); ai/dz have no AnimData keys,
       - >= 8 named sample records decoded with pinned facts.
  3. Stability: a second fresh run (fresh extraction) and the other
     compiler produce byte-identical facts files (sha256).

Evidence lands in build/glm2-chars-cof-pack/run-*/  (facts, verdicts,
summary.json, manifest.json, extract logs). Docs quote counts, hashes
and field values only — never game bytes (fleet rule 3).

Run:  python3 tests/glm_wave2/chars_cof_pack_test.py [-v]
"""
import datetime
import hashlib
import json
import re
import struct
import subprocess
import unittest
import uuid
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT_BASE = REPO / "build" / "glm2-chars-cof-pack"
MPQ_TOOL = REPO / "tools" / "mpq.py"
D2EXP_MPQ = REPO / "priv" / "game" / "1.14d" / "d2exp.mpq"
D2CHAR_MPQ = REPO / "priv" / "game" / "1.14d" / "d2char.mpq"
D2DATA_MPQ = REPO / "priv" / "game" / "1.14d" / "d2data.mpq"

PACK_MEMBER = r"data\global\chars_cof.d2"
CORPUS_MATCH = r"data\\global\\CHARS\\(AM|BA|NE|PA|SO)\\COF\\"

# Pins discovered by the run that landed this test (1.14d sources).
PACK_SIZE = 1_278_822
PACK_SHA256 = "6c1aa967702b44ef2ea9b63567d45242b9f7805b8567f0003122d0a84dc986cf"
PACK_FNV1A32 = 0xCF0D09CD
PACK_RECORDS = 754
PACK_BLOCK_OFFSET = 0x09F8ACBE
PACK_CSIZE = 145_482
D2CHAR_FILES = 524
SHARED_NAMES = 524
AI_RECORDS = 138
DZ_RECORDS = 92
ANIMDATA_JOIN_OK = 524
ANIMDATA_JOIN_MISS = 230

SAMPLES = ["soscbow", "bawl1js", "bawlhth", "sos12ht", "airn2ht",
           "aia1bow", "dzkkbow", "amwk1hs", "pakk1hs", "negh2hs"]


# ------------------------------------------------------------------ #
# Independent Python container walker + COF reader (no code shared    #
# with the C side).                                                   #
# ------------------------------------------------------------------ #

class PackError(ValueError):
    """Walk-stage rejection (container structure)."""


class CofError(ValueError):
    """COF-stage rejection (mirrors d2r_cof_parse's checks)."""


def fnv1a32(data):
    h = 2166136261
    for b in data:
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def parse_cof(buf):
    """Independent COF parse; accept/reject mirrors d2r_cof_parse."""
    if len(buf) < 28:
        raise CofError("truncated header")
    layers, frames, dirs, version = buf[0], buf[1], buf[2], buf[3]
    if layers == 0 or layers > 16:
        raise CofError("layer count out of range")
    if dirs == 0 or dirs > 64:
        raise CofError("direction count out of range")
    if frames == 0 or frames > 256:
        raise CofError("frame count out of range")
    (unknown1,) = struct.unpack_from("<I", buf, 4)
    x_min, x_max, y_min, y_max = (struct.unpack_from("<i", buf, o)[0]
                                  for o in (8, 12, 16, 20))
    (anim_rate,) = struct.unpack_from("<H", buf, 24)
    (pad,) = struct.unpack_from("<H", buf, 26)
    if len(buf) < 28 + 9 * layers:
        raise CofError("truncated layers")
    layer_records = []
    for i in range(layers):
        rec = buf[28 + 9 * i: 28 + 9 * i + 9]
        layer_records.append({
            "component": rec[0], "shadow": rec[1], "selectable": rec[2],
            "override": rec[3], "effect": rec[4],
            "weapon_class": rec[5:9].split(b"\x00")[0].decode("latin-1")})
    off = 28 + 9 * layers
    if len(buf) < off + frames:
        raise CofError("truncated keyframes")
    keyframes = list(buf[off:off + frames])
    off += frames
    prio_len = dirs * frames * layers
    if len(buf) < off + prio_len:
        raise CofError("truncated priority")
    priority = list(buf[off:off + prio_len])
    if priority and max(priority) > 15:
        raise CofError("priority byte is not a component id")
    return {"layers": layers, "frames": frames, "dirs": dirs,
            "version": version, "unknown1": unknown1,
            "x_min": x_min, "x_max": x_max, "y_min": y_min,
            "y_max": y_max, "anim_rate": anim_rate, "pad": pad,
            "layer_records": layer_records, "keyframes": keyframes,
            "priority": priority, "prio_len": prio_len}


def fact_line(name, p, cof):
    """Canonical per-record fact line (must match the C byte-for-byte).

    Built as raw latin-1 bytes: a garbled weapon_class carries high
    bytes that the C harness prints verbatim; UTF-8-encoding the line
    as text would diverge."""
    head = ("R|%s|%u|%u|%u|%u|%u|%d|%d|%d|%d|%u|%u|"
            % (name, p["layers"], p["frames"], p["dirs"], p["version"],
               p["unknown1"], p["x_min"], p["x_max"], p["y_min"],
               p["y_max"], p["anim_rate"], p["pad"])).encode("latin-1")
    lays = b";".join(
        ("%u.%u.%u.%u.%u." % (l["component"], l["shadow"],
                              l["selectable"], l["override"],
                              l["effect"])).encode("latin-1")
        + l["weapon_class"].encode("latin-1")
        for l in p["layer_records"])
    kf = fnv1a32(bytes(p["keyframes"]))
    prio = fnv1a32(bytes(p["priority"])) if p["priority"] else 2166136261
    tail = ("|kf=%08x|prio=%u,%08x" % (kf, p["prio_len"], prio)) \
        .encode("latin-1")
    return head + lays + tail


def walk_pack(buf):
    """Independent container walk.

    Returns (stage, lines): stage is "ok" (lines = R* + S), "walk"
    (container structure rejected) or "cof" (a COF body rejected).
    Lines holds the R lines emitted before the failure plus a trailing
    "E|<stage>" line on failure — the C harness does the same, so the
    joined bytes are comparable at every sweep offset. Accept/reject
    semantics mirror the C harness exactly."""
    lines = []
    pos = 0
    while pos < len(buf):
        if len(buf) - pos < 24:
            return _walk_fail("walk", lines)
        magic, zero, size = struct.unpack_from("<III", buf, pos)
        if magic != 0xFFFFFFFF or zero != 0:
            return _walk_fail("walk", lines)
        nm = buf[pos + 12: pos + 19]
        if not all(48 <= c <= 57 or 97 <= c <= 122 for c in nm):
            return _walk_fail("walk", lines)
        if buf[pos + 19] != 0:
            return _walk_fail("walk", lines)
        if struct.unpack_from("<I", buf, pos + 20)[0] != 0xFFFFFFFF:
            return _walk_fail("walk", lines)
        if size > len(buf) - pos - 24:
            return _walk_fail("walk", lines)
        try:
            p = parse_cof(buf[pos + 24: pos + 24 + size])
        except CofError:
            return _walk_fail("cof", lines)
        name = buf[pos + 12: pos + 19].decode("latin-1")
        lines.append(fact_line(name, p, buf[pos + 24: pos + 24 + size]))
        pos += 24 + size
    lines.append(b"S|count=%u|eof=1" % len(lines))
    return "ok", lines


def _walk_fail(stage, lines):
    return stage, lines + [b"E|%s" % stage.encode("ascii")]


def walk_records(buf):
    """Walk returning full parsed records (Python side, real tier)."""
    stage, _ = walk_pack(buf)
    if stage != "ok":
        raise PackError("container walk failed at stage %r" % stage)
    recs = []
    pos = 0
    while pos < len(buf):
        magic, zero, size = struct.unpack_from("<III", buf, pos)
        name = buf[pos + 12: pos + 19].decode("latin-1")
        body = buf[pos + 24: pos + 24 + size]
        p = parse_cof(body)
        p["name"] = name
        p["size"] = size
        p["cof"] = body
        p["record_offset"] = pos
        recs.append(p)
        pos += 24 + size
    return recs


# ------------------------------------------------------------------ #
# Authored fixtures (truth tier; no game bytes).                      #
# ------------------------------------------------------------------ #

def build_cof(layers, frames, dirs, version, unk1, box, rate, keyframes,
              priority):
    """layers: [(comp, shadow, selectable, override, effect, wc4bytes)]."""
    b = bytearray()
    b += bytes([len(layers), frames, dirs, version])
    b += struct.pack("<I", unk1)
    b += struct.pack("<iiii", *box)
    b += struct.pack("<HH", rate, 0)
    for lay in layers:
        b += bytes(lay[:5]) + lay[5]
    b += bytes(keyframes)
    b += bytes(priority)
    return bytes(b)


def rot_priority(comps, frames, dirs):
    """Per-(dir,frame) draw-order rows that rotate through `comps`."""
    out = bytearray()
    n = len(comps)
    for d in range(dirs):
        for f in range(frames):
            r = (d + f) % n
            out += bytes(comps[(r + i) % n] for i in range(n))
    return bytes(out)


def build_pack(records):
    """records: [(name7, cof_bytes)] -> container image."""
    out = bytearray()
    for name, cof in records:
        assert len(name) == 7 and all(c.islower() or c.isdigit()
                                      for c in name)
        out += struct.pack("<III", 0xFFFFFFFF, 0, len(cof))
        out += name.encode("ascii").ljust(8, b"\x00")
        out += struct.pack("<I", 0xFFFFFFFF)
        out += cof
    return bytes(out)


def fixture_pack_deep():
    """Three records incl. max-ish layer/frame/direction shapes."""
    recs = []
    wc = lambda s: s.encode().ljust(4, b"\x00")
    layers4 = [(c, 1, 1, 0, 0, wc("1hs")) for c in (0, 1, 2, 3)]
    recs.append(("aaba1hs", build_cof(layers4, 8, 8, 20, 0x7FFDF000,
                                      (-80, 60, -90, 10), 256,
                                      [0, 5, 0, 0, 7, 0, 0, 0],
                                      rot_priority([0, 1, 2, 3], 8, 8))))
    layers16 = [(c, 0, 1, 0, 0, wc("hth")) for c in range(16)]
    recs.append(("aaba2ht", build_cof(layers16, 28, 16, 20, 0,
                                      (-120, 120, -140, 20), 128,
                                      list(range(28)),
                                      rot_priority(list(range(16)), 28, 16))))
    recs.append(("ccnustf", build_cof([(7, 1, 0, 0, 0, wc("stf"))], 1, 1,
                                      20, 0x123456, (0, 1, -1, 0), 64,
                                      [9], bytes([7]))))
    return build_pack(recs)


def fixture_pack_small():
    """Two small records for the full truncation/garble sweeps."""
    wc = lambda s: s.encode().ljust(4, b"\x00")
    r1 = build_cof([(0, 1, 1, 0, 0, wc("hth")), (1, 1, 1, 0, 0, wc("hth"))],
                   3, 4, 20, 42, (-10, 10, -20, 5), 100,
                   [0, 4, 0], rot_priority([0, 1], 3, 4))
    r2 = build_cof([(4, 0, 1, 0, 0, wc("bow")), (5, 0, 1, 0, 0, wc("bow")),
                    (6, 0, 1, 0, 0, wc("bow"))],
                   2, 2, 20, 1 << 20, (-30, 30, -40, 8), 80,
                   [0, 2], rot_priority([4, 5, 6], 2, 2))
    return build_pack([("xxwlhth", r1), ("yya1bow", r2)])


# ------------------------------------------------------------------ #
# C harness: independent container walker + SHIPPED d2r_cof_parse.    #
# ------------------------------------------------------------------ #

HARNESS_C = r"""/* Generated by tests/glm_wave2/chars_cof_pack_test.py — do not edit.
 * cof_pack_parse — walk the chars_cof.d2 container (record magic,
 * zero u32, size, 7+1 name, body magic, COF body) and parse every COF
 * body with the SHIPPED runtime parser (runtime/src/cof.c). Emits one
 * canonical fact line per record; the Python walker in the test
 * produces byte-identical lines for the independent cross-check.
 *
 * Usage:
 *   cof_pack_parse pack  PACK OUT_FACTS
 *   cof_pack_parse sweep OUT_DIR FILE [FILE...]
 * Exit: 0 on success (per-file parse failures recorded in the output
 * for sweep mode), 3 walk-stage failure (pack mode), 4 cof-stage
 * failure (pack mode), 2 on usage/IO error.
 */
#include "d2r/cof.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static unsigned fnv1a(const uint8_t *p, size_t n) {
    unsigned h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* Walk one container image. Returns 0 ok, 1 walk-stage, 2 cof-stage.
 * Facts lines go to `out`. Mirrors the Python walker exactly. */
static int walk_pack(const uint8_t *data, size_t len, FILE *out,
                     uint32_t *count_out) {
    size_t pos = 0;
    uint32_t count = 0;
    while (pos < len) {
        char name[8];
        uint32_t magic, zero, size, inner;
        const uint8_t *cof;
        d2r_cof cofp;
        int rc, k;
        unsigned i, pad;
        uint32_t layers, frames, dirs;
        if (len - pos < 24) return 1;
        magic = rd_u32(data + pos);
        zero = rd_u32(data + pos + 4);
        size = rd_u32(data + pos + 8);
        if (magic != 0xFFFFFFFFu || zero != 0) return 1;
        for (k = 0; k < 7; k++) {
            uint8_t c = data[pos + 12 + (size_t)k];
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')))
                return 1;
            name[k] = (char)c;
        }
        name[7] = '\0';
        if (data[pos + 19] != 0) return 1;
        inner = rd_u32(data + pos + 20);
        if (inner != 0xFFFFFFFFu) return 1;
        if (size > len - pos - 24) return 1;
        cof = data + pos + 24;
        memset(&cofp, 0, sizeof cofp);
        rc = d2r_cof_parse(&cofp, cof, size);
        if (rc != D2R_COF_OK) return 2;
        layers = cofp.layer_count;
        frames = cofp.frames_per_dir;
        dirs = cofp.direction_count;
        pad = (unsigned)cof[26] | ((unsigned)cof[27] << 8);
        fprintf(out, "R|%s|%u|%u|%u|%u|%u|%d|%d|%d|%d|%u|%u|",
                name, layers, frames, dirs, cofp.version, cofp.unknown1,
                cofp.x_min, cofp.x_max, cofp.y_min, cofp.y_max,
                cofp.anim_rate, pad);
        for (i = 0; i < layers; i++) {
            const d2r_cof_layer *lay = &cofp.layer[i];
            fprintf(out, "%s%u.%u.%u.%u.%u.%s", i ? ";" : "",
                    lay->component, lay->shadow, lay->selectable,
                    lay->override_trans_lvl, lay->draw_effect,
                    lay->weapon_class);
        }
        fprintf(out, "|kf=%08x|prio=%u,%08x\n",
                fnv1a(cof + 28 + (size_t)layers * 9, frames),
                dirs * frames * layers,
                fnv1a(cof + 28 + (size_t)layers * 9 + frames,
                      (size_t)dirs * frames * layers));
        count++;
        pos += 24 + (size_t)size;
        d2r_cof_free(&cofp);
    }
    fprintf(out, "S|count=%u|eof=1\n", count);
    if (count_out) *count_out = count;
    return 0;
}

static uint8_t *read_file(const char *path, size_t *len_out) {
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long sz;
    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    buf = (uint8_t *)malloc(sz > 0 ? (size_t)sz : 1u);
    if (buf == NULL) { fclose(f); return NULL; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    *len_out = (size_t)sz;
    return buf;
}

/* '/' and '\\' in a variant name become '_' (facts filename). */
static void flatten(const char *name, char *out, size_t cap) {
    size_t i;
    for (i = 0; name[i] && i + 1 < cap; i++)
        out[i] = (name[i] == '/' || name[i] == '\\') ? '_' : name[i];
    out[i] = '\0';
}

int main(int argc, char **argv) {
    if (argc >= 4 && strcmp(argv[1], "pack") == 0) {
        size_t len = 0;
        uint8_t *data = read_file(argv[2], &len);
        FILE *out;
        int rc;
        if (data == NULL) { perror(argv[2]); return 2; }
        out = fopen(argv[3], "wb");
        if (out == NULL) { perror(argv[3]); free(data); return 2; }
        rc = walk_pack(data, len, out, NULL);
        if (rc != 0) fprintf(out, "E|%s\n", rc == 1 ? "walk" : "cof");
        if (fclose(out) != 0) { free(data); return 2; }
        free(data);
        return rc == 0 ? 0 : (rc == 1 ? 3 : 4);
    }
    if (argc >= 4 && strcmp(argv[1], "sweep") == 0) {
        const char *outdir = argv[2];
        char vpath[4096];
        FILE *verdicts;
        int a;
        snprintf(vpath, sizeof vpath, "%s/verdicts.txt", outdir);
        verdicts = fopen(vpath, "wb");
        if (verdicts == NULL) { perror(vpath); return 2; }
        for (a = 3; a < argc; a++) {
            size_t len = 0;
            uint8_t *data = read_file(argv[a], &len);
            char flat[512], fpath[4096 + 600];
            FILE *facts;
            int rc;
            if (data == NULL) {
                fprintf(verdicts, "V|%s|io\n", argv[a]);
                continue;
            }
            flatten(argv[a], flat, sizeof flat);
            snprintf(fpath, sizeof fpath, "%s/%s.facts", outdir, flat);
            facts = fopen(fpath, "wb");
            if (facts == NULL) { perror(fpath); free(data); return 2; }
            rc = walk_pack(data, len, facts, NULL);
            if (rc != 0)
                fprintf(facts, "E|%s\n", rc == 1 ? "walk" : "cof");
            if (fclose(facts) != 0) { free(data); return 2; }
            fprintf(verdicts, "V|%s|%s\n", argv[a],
                    rc == 0 ? "ok" : (rc == 1 ? "walk" : "cof"));
            free(data);
        }
        if (fclose(verdicts) != 0) return 2;
        return 0;
    }
    fprintf(stderr,
            "usage: cof_pack_parse pack PACK OUT_FACTS\n"
            "       cof_pack_parse sweep OUT_DIR FILE [FILE...]\n");
    return 2;
}
"""


HARNESS_MODULES = ["cof"]


def _run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True,
                          cwd=str(REPO), timeout=1800, **kw)


def compile_harness(run_dir, cc):
    exe = run_dir / ("cof_pack_parse_" + cc)
    src = run_dir / "cof_pack_parse.c"
    src.write_text(HARNESS_C)
    cmd = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
           "-I", str(REPO / "runtime" / "include"),
           "-o", str(exe), str(src)]
    cmd += [str(REPO / "runtime" / "src" / (m + ".c"))
            for m in HARNESS_MODULES]
    proc = _run(cmd)
    if proc.returncode != 0:
        raise AssertionError("%s harness build failed:\n%s%s"
                             % (cc, proc.stdout, proc.stderr))
    return exe


def run_pack_mode(exe, run_dir, pack_rel, out_rel):
    proc = subprocess.run([str(exe), "pack", str(pack_rel), str(out_rel)],
                          capture_output=True, text=True, timeout=1800,
                          cwd=str(run_dir))
    if proc.returncode not in (0, 3, 4):
        raise AssertionError("harness pack mode failed (%d): %s"
                             % (proc.returncode, proc.stderr[-400:]))
    facts = (run_dir / out_rel).read_bytes()
    stage = {0: "ok", 3: "walk", 4: "cof"}[proc.returncode]
    return stage, facts


def run_sweep_mode(exe, run_dir, out_rel, file_rels):
    proc = subprocess.run([str(exe), "sweep", str(out_rel)]
                          + [str(p) for p in file_rels],
                          capture_output=True, text=True, timeout=1800,
                          cwd=str(run_dir))
    if proc.returncode != 0:
        raise AssertionError("harness sweep mode failed (%d): %s"
                             % (proc.returncode, proc.stderr[-400:]))
    out = run_dir / out_rel
    verdicts = {}
    for line in (out / "verdicts.txt").read_text().splitlines():
        _, name, stage = line.split("|")
        verdicts[name] = stage
    facts = {}
    for f in sorted(out.glob("*.facts")):
        facts[f.name[:-len(".facts")]] = f.read_bytes()
    return verdicts, facts


# ------------------------------------------------------------------ #
# Staging (sandbox under build/glm2-chars-cof-pack/run-*/).           #
# ------------------------------------------------------------------ #

def make_run_dir():
    OUT_BASE.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    d = OUT_BASE / ("run-%s-%s" % (stamp, uuid.uuid4().hex[:6]))
    d.mkdir(parents=True, exist_ok=False)
    return d


def mpq_extract(mpq, member, out_path, log_name, run_dir):
    proc = _run(["python3", str(MPQ_TOOL), "extract", str(mpq),
                 member, str(out_path)])
    (run_dir / log_name).write_text(proc.stdout + proc.stderr)
    if proc.returncode != 0:
        raise AssertionError("extract %s failed: %s" % (member, proc.stderr))


def mpq_extract_subset(mpq, match, out_dir, log_name, run_dir, budget,
                       max_bytes=65536):
    proc = _run(["python3", str(MPQ_TOOL), "extract-subset", str(mpq),
                 "--match", match, "--out", str(out_dir),
                 "--total-bytes", str(budget),
                 "--max-bytes", str(max_bytes)])
    (run_dir / log_name).write_text(proc.stdout + proc.stderr)
    if proc.returncode != 0:
        raise AssertionError("extract-subset failed: %s" % proc.stderr)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


# ------------------------------------------------------------------ #
# Truth tier (never skips).                                           #
# ------------------------------------------------------------------ #

class TruthPackTest(unittest.TestCase):
    """Authored packs: C harness (shipped COF parser) vs independent
    Python walker — full agreement + truncation/garble verdict sweeps."""

    @classmethod
    def setUpClass(cls):
        cls.rundir = make_run_dir()
        cls.gcc = compile_harness(cls.rundir, "gcc")
        cls.clang = compile_harness(cls.rundir, "clang")

    def _python_verdict(self, buf):
        stage, lines = walk_pack(buf)
        return stage, b"\n".join(lines) + b"\n"

    def test_10_deep_field_agreement(self):
        pack = fixture_pack_deep()
        f = self.rundir / "fixture_deep.pack"
        f.write_bytes(pack)
        py_stage, py_facts = self._python_verdict(pack)
        self.assertEqual(py_stage, "ok")
        for cc, exe in (("gcc", self.gcc), ("clang", self.clang)):
            stage, facts = run_pack_mode(exe, self.rundir,
                                         "fixture_deep.pack",
                                         "fixture_deep.%s.facts" % cc)
            self.assertEqual(stage, "ok")
            self.assertEqual(facts, py_facts,
                             "%s facts differ from Python" % cc)

    def _sweep_variants(self, tag):
        pack = fixture_pack_small()
        vdir = self.rundir / ("sweep_" + tag)
        vdir.mkdir(parents=True, exist_ok=True)
        variants = []
        if tag == "trunc":
            for n in range(len(pack)):
                variants.append(("sweep_trunc/trunc-%06d.pack" % n,
                                 pack[:n]))
        else:
            for off in range(len(pack)):
                g = bytearray(pack)
                g[off] ^= 0xFF
                variants.append(("sweep_garble/garble-%03d.pack" % off,
                                 bytes(g)))
        names = []
        for rel, data in variants:
            p = self.rundir / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)
            names.append(rel)
        return names

    def test_20_truncation_sweep_verdicts_match(self):
        names = self._sweep_variants("trunc")
        verdicts, facts = run_sweep_mode(self.gcc, self.rundir,
                                         "sweep_trunc", names)
        for rel in names:
            buf = (self.rundir / rel).read_bytes()
            py_stage, py_facts = self._python_verdict(buf)
            flat = rel.replace("/", "_")
            self.assertEqual(verdicts[rel], py_stage,
                             "verdict mismatch at %s" % rel)
            self.assertEqual(facts[flat], py_facts,
                             "facts mismatch at %s" % rel)
        self.assertGreater(len(names), 150)

    def test_30_garble_sweep_verdicts_match(self):
        names = self._sweep_variants("garble")
        verdicts, facts = run_sweep_mode(self.gcc, self.rundir,
                                         "sweep_garble", names)
        stages = {}
        for rel in names:
            buf = (self.rundir / rel).read_bytes()
            py_stage, py_facts = self._python_verdict(buf)
            flat = rel.replace("/", "_")
            self.assertEqual(verdicts[rel], py_stage,
                             "verdict mismatch at %s" % rel)
            self.assertEqual(facts[flat], py_facts,
                             "facts mismatch at %s" % rel)
            stages[py_stage] = stages.get(py_stage, 0) + 1
        # the sweep must actually exercise both accept and reject paths
        self.assertGreater(stages.get("ok", 0), 0)
        self.assertGreater(sum(v for k, v in stages.items() if k != "ok"),
                           0)

    def test_40_fixture_facts_shape(self):
        """The deep fixture's canonical facts have the expected fields."""
        pack = fixture_pack_deep()
        stage, lines = walk_pack(pack)
        self.assertEqual(stage, "ok")
        self.assertEqual(len(lines), 4)  # 3 records + summary
        self.assertTrue(lines[0].startswith(
            b"R|aaba1hs|4|8|8|20|2147348480|-80|60|-90|10|256|0|"))
        self.assertEqual(lines[3], b"S|count=3|eof=1")


# ------------------------------------------------------------------ #
# Real tier (SKIP when the 1.14d sources are absent).                 #
# ------------------------------------------------------------------ #

def build_summary(run_dir, recs, facts_sha):
    """Aggregate stats from the Python parse (counts/hashes only)."""
    by_token = {}
    by_layers = {}
    by_dirs = {}
    rates = []
    unk = {}
    pairs = set()
    for r in recs:
        tok = r["name"][:2]
        by_token[tok] = by_token.get(tok, 0) + 1
        by_layers[r["layers"]] = by_layers.get(r["layers"], 0) + 1
        by_dirs[r["dirs"]] = by_dirs.get(r["dirs"], 0) + 1
        rates.append(r["anim_rate"])
        unk["0x%x" % r["unknown1"]] = unk.get("0x%x" % r["unknown1"], 0) + 1
        pairs.add((tok, r["name"][2:4]))
    samples = []
    for r in recs:
        if r["name"] in SAMPLES:
            samples.append({
                "name": r["name"], "size": r["size"],
                "sha256_16": sha256(r["cof"])[:16],
                "layers": r["layers"], "frames": r["frames"],
                "dirs": r["dirs"], "version": r["version"],
                "unknown1": "0x%x" % r["unknown1"],
                "box": [r["x_min"], r["x_max"], r["y_min"], r["y_max"]],
                "anim_rate": r["anim_rate"], "pad": r["pad"],
                "layer_records": r["layer_records"],
                "keyframes": r["keyframes"]})
    return {
        "pack": {"size": len(_pack_bytes(run_dir)),
                 "sha256": sha256(_pack_bytes(run_dir)),
                 "fnv1a32": "0x%08x" % fnv1a32(_pack_bytes(run_dir))},
        "records": len(recs),
        "facts_sha256": facts_sha,
        "by_token": dict(sorted(by_token.items())),
        "by_layers": {str(k): v for k, v in sorted(by_layers.items())},
        "by_dirs": {str(k): v for k, v in sorted(by_dirs.items())},
        "rate_min": min(rates), "rate_max": max(rates),
        "unk1_distinct": len(unk), "unk1_top": sorted(unk.items(),
                                                      key=lambda kv: -kv[1])[:6],
        "token_mode_pairs": len(pairs),
        "samples": samples,
    }


_PACK_CACHE = {}


def _pack_bytes(run_dir):
    key = str(run_dir)
    if key not in _PACK_CACHE:
        _PACK_CACHE[key] = (run_dir / "sandbox" / "chars_cof.d2").read_bytes()
    return _PACK_CACHE[key]


class RealPackTest(unittest.TestCase):
    """The real d2exp.mpq pack: structure, cross-checks, stability."""

    @classmethod
    def setUpClass(cls):
        if not (D2EXP_MPQ.exists() and D2CHAR_MPQ.exists()):
            raise unittest.SkipTest(
                "priv/game/1.14d/{d2exp,d2char}.mpq not present")
        cls.run1 = make_run_dir()
        cls._stage(cls.run1, with_animdata=D2DATA_MPQ.exists())
        cls.gcc1 = compile_harness(cls.run1, "gcc")
        cls.clang1 = compile_harness(cls.run1, "clang")
        cls.stage1, facts1 = run_pack_mode(
            cls.gcc1, cls.run1, "sandbox/chars_cof.d2", "facts.gcc.txt")
        _, facts1c = run_pack_mode(
            cls.clang1, cls.run1, "sandbox/chars_cof.d2",
            "facts.clang.txt")
        cls.facts1 = facts1
        cls.facts1_sha = sha256(facts1)
        if facts1c != facts1:
            raise AssertionError("gcc vs clang facts differ")
        cls.py_lines1 = cls._python_facts(cls.run1)
        cls.recs1 = walk_records(_pack_bytes(cls.run1))

        # second run: fresh extraction, gcc only (rerun stability)
        cls.run2 = make_run_dir()
        cls._stage(cls.run2, with_animdata=False)
        gcc2 = compile_harness(cls.run2, "gcc")
        stage2, facts2 = run_pack_mode(gcc2, cls.run2,
                                       "sandbox/chars_cof.d2",
                                       "facts.gcc.txt")
        cls.stage2 = stage2
        cls.facts2_sha = sha256(facts2)
        (cls.run2 / "manifest.json").write_text(json.dumps(
            {"pack_sha256": sha256(_pack_bytes(cls.run2)),
             "facts_sha256": cls.facts2_sha}, indent=1))

        manifest = {"pack_sha256": sha256(_pack_bytes(cls.run1)),
                    "facts_sha256_run1": cls.facts1_sha,
                    "facts_sha256_run2": cls.facts2_sha,
                    "records": len(cls.recs1)}
        (cls.run1 / "manifest.json").write_text(json.dumps(manifest,
                                                           indent=1))
        summary = build_summary(cls.run1, cls.recs1, cls.facts1_sha)
        (cls.run1 / "summary.json").write_text(json.dumps(summary,
                                                          indent=1))

    # -- staging -------------------------------------------------------

    @classmethod
    def _stage(cls, run_dir, with_animdata):
        sandbox = run_dir / "sandbox"
        sandbox.mkdir(parents=True, exist_ok=True)
        mpq_extract(D2EXP_MPQ, PACK_MEMBER, sandbox / "chars_cof.d2",
                    "extract_pack.log", run_dir)
        mpq_extract_subset(D2CHAR_MPQ, CORPUS_MATCH, sandbox / "d2char",
                           "extract_d2char.log", run_dir, 8_000_000)
        if with_animdata:
            mpq_extract_subset(D2DATA_MPQ, r"animdata\.d2",
                               sandbox / "animdata", "extract_ad.log",
                               run_dir, 2_000_000, max_bytes=1_000_000)

    @classmethod
    def _python_facts(cls, run_dir):
        stage, lines = walk_pack(_pack_bytes(run_dir))
        if stage != "ok":
            raise AssertionError("python walk stage %r" % stage)
        return b"\n".join(lines) + b"\n"

    # -- tests ---------------------------------------------------------

    def test_05_container_structure(self):
        buf = _pack_bytes(self.run1)
        self.assertEqual(len(buf), PACK_SIZE)
        self.assertEqual(sha256(buf), PACK_SHA256)
        self.assertEqual(fnv1a32(buf), PACK_FNV1A32)
        self.assertEqual(self.stage1, "ok")
        self.assertEqual(len(self.recs1), PACK_RECORDS)
        # every size field accounts exactly: walk closed at EOF (stage ok
        # implies pos == len); names unique; counts/ranges sane
        names = [r["name"] for r in self.recs1]
        self.assertEqual(len(set(names)), len(names))
        for r in self.recs1:
            self.assertEqual(r["size"],
                             28 + 9 * r["layers"] + r["frames"]
                             + r["dirs"] * r["frames"] * r["layers"])
            self.assertEqual(r["version"], 20)
            self.assertEqual(r["pad"], 0)

    def test_06_block_row_and_tokens(self):
        """The pack's d2exp.mpq block row matches the pinned provenance."""
        proc = _run(["python3", str(MPQ_TOOL), "list", str(D2EXP_MPQ)])
        if proc.returncode != 0:
            self.fail("mpq list failed")
        row = [l for l in proc.stdout.splitlines()
               if l.lower().endswith(PACK_MEMBER.lower())]
        self.assertEqual(len(row), 1)
        m = re.match(r"\s*(\d+)\s+(0x[0-9A-Fa-f]+)\s+([\d,]+)\s+([\d,]+)\s+"
                     r"(\S+)", row[0])
        self.assertIsNotNone(m, row[0])
        self.assertEqual(int(m.group(2), 16), PACK_BLOCK_OFFSET)
        self.assertEqual(int(m.group(3).replace(",", "")), PACK_CSIZE)
        self.assertEqual(int(m.group(4).replace(",", "")), PACK_SIZE)
        self.assertEqual(m.group(5), "EXISTS|COMPRESS")
        self.assertEqual(row[0].split("\t")[1], PACK_MEMBER)

    def test_10_full_field_agreement(self):
        """C (shipped COF parser) vs Python: byte-identical fact lines."""
        py = self.py_lines1
        self.assertEqual(self.facts1, py)
        sline = py.rstrip(b"\n").rsplit(b"\n", 1)[-1]
        self.assertEqual(sline,
                         b"S|count=%d|eof=1" % PACK_RECORDS)

    def test_20_corpus_distribution(self):
        toks = {}
        pairs = set()
        for r in self.recs1:
            t = r["name"][:2]
            toks[t] = toks.get(t, 0) + 1
            pairs.add((t, r["name"][2:4]))
        self.assertEqual(toks.get("am"), 95)
        self.assertEqual(toks.get("ba"), 150)
        self.assertEqual(toks.get("ne"), 94)
        self.assertEqual(toks.get("pa"), 91)
        self.assertEqual(toks.get("so"), 94)
        self.assertEqual(toks.get("ai"), AI_RECORDS)
        self.assertEqual(toks.get("dz"), DZ_RECORDS)
        self.assertEqual(len(self.recs1), sum(toks.values()))
        self.assertEqual(len(pairs), 112)
        self.assertEqual(len({n[2:4] for n in
                              (r["name"] for r in self.recs1)}), 19)
        self.assertEqual(len({n[4:] for n in
                              (r["name"] for r in self.recs1)}), 14)
        # 5-class (token,mode) pairs = 112 - 18 (ai) - 15 (dz) = 79,
        # matching the cof-anim-timeline lane's corpus pin.
        self.assertEqual(len({p for p in pairs
                              if p[0] in ("am", "ba", "ne", "pa", "so")}),
                         79)

    def test_30_d2char_crosscheck(self):
        """Every d2char COF is byte-identical to the same-named record."""
        d2 = {}
        for p in sorted((self.run1 / "sandbox" / "d2char").rglob("*")):
            if p.suffix.lower() == ".cof":
                d2[p.stem.lower()] = p.read_bytes()
        self.assertEqual(len(d2), D2CHAR_FILES)
        pack = {r["name"]: r["cof"] for r in self.recs1}
        shared = set(pack) & set(d2)
        self.assertEqual(len(shared), SHARED_NAMES)
        self.assertEqual(set(d2) - set(pack), set())
        diff = sorted(n for n in shared if pack[n] != d2[n])
        self.assertEqual(diff, [])
        only = set(pack) - set(d2)
        self.assertEqual(sorted({n[:2] for n in only}), ["ai", "dz"])
        self.assertEqual(len(only), AI_RECORDS + DZ_RECORDS)

    def test_40_priority_rows_are_permutations(self):
        """All 754 records: every (dir, frame) row is a permutation of
        the record's layer components (extends the cof-anim pin to the
        ai/dz rigs)."""
        checked = 0
        for r in self.recs1:
            comps = sorted(l["component"] for l in r["layer_records"])
            L, F, D = r["layers"], r["frames"], r["dirs"]
            prio = r["priority"]
            for d in range(D):
                for f in range(F):
                    row = prio[(d * F + f) * L:(d * F + f + 1) * L]
                    self.assertEqual(sorted(row), comps,
                                     (r["name"], d, f))
                    checked += 1
        self.assertGreater(checked, 100000)

    def test_50_animdata_join(self):
        """Class records join AnimData (speed/frames/events); ai/dz have
        no AnimData keys at all."""
        if not D2DATA_MPQ.exists():
            self.skipTest("priv/game/1.14d/d2data.mpq not present")
        ad_files = [p for p in
                    (self.run1 / "sandbox" / "animdata").rglob("*")
                    if p.is_file()]
        self.assertEqual(len(ad_files), 1)
        buf = ad_files[0].read_bytes()
        ad = {}
        off = 0
        for block in range(256):
            (cnt,) = struct.unpack_from("<I", buf, off)
            off += 4
            for idx in range(cnt):
                raw = buf[off:off + 8]
                name = raw.rstrip(b"\x00").decode("latin-1")
                frames, speed, _pad = struct.unpack_from("<IHH", buf,
                                                         off + 8)
                events = buf[off + 16:off + 160]
                ad.setdefault(name, []).append((frames, speed, events))
                off += 160
        self.assertEqual(off, len(buf))
        ok = miss = mismatch = 0
        for r in self.recs1:
            key = r["name"].upper()
            lst = ad.get(key)
            if not lst:
                miss += 1
                continue
            frames, speed, events = lst[0]
            if (frames == r["frames"] and speed == r["anim_rate"]
                    and list(events[:r["frames"]]) == r["keyframes"]
                    and not any(events[r["frames"]:])):
                ok += 1
            else:
                mismatch += 1
        self.assertEqual(ok, ANIMDATA_JOIN_OK)
        self.assertEqual(miss, ANIMDATA_JOIN_MISS)
        self.assertEqual(mismatch, 0)
        ad_tokens = {k[:2].lower() for k in ad}
        self.assertNotIn("ai", ad_tokens)
        self.assertNotIn("dz", ad_tokens)

    def test_60_sample_decodes(self):
        """>= 8 named records fully decoded with pinned facts."""
        by_name = {r["name"]: r for r in self.recs1}
        for name in SAMPLES:
            self.assertIn(name, by_name)
        r = by_name["soscbow"]  # first record in the container
        self.assertEqual((r["layers"], r["frames"], r["dirs"]), (8, 14, 16))
        self.assertEqual(r["anim_rate"], 256)
        self.assertEqual(r["unknown1"], 0x7FFDF000)
        self.assertEqual((r["x_min"], r["x_max"], r["y_min"], r["y_max"]),
                         (-82, 54, -92, 6))
        r = by_name["bawl1js"]  # matches the COF_ANIM_TIMELINE pin
        self.assertEqual((r["layers"], r["frames"], r["dirs"]), (9, 8, 16))
        self.assertEqual(r["anim_rate"], 168)
        r = by_name["amwk1hs"]  # the one record with garbage bounds
        self.assertEqual((r["x_min"], r["x_max"], r["y_min"], r["y_max"]),
                         (4344688, 1240876, 4207807, 0))

    def test_70_rerun_and_compiler_stability(self):
        self.assertEqual(self.stage2, "ok")
        self.assertEqual(self.facts1_sha, self.facts2_sha,
                         "facts differ between fresh runs")


if __name__ == "__main__":
    unittest.main()
