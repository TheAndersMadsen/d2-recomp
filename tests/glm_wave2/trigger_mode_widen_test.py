#!/usr/bin/env python3
"""trigger_mode_widen_test.py — complete the monster trigger map: the
S1-S4 (and A3-A5, proven absent) modes of d2data.mpq (wave 44
glm2-trigger-mode-widen, bench #27).

Same harness pattern the trigger-corpus-sweep lane proved on A1/A2
(133 entries -> 132 files, 123 (token,mode) pairs), widened by the mode
filter only — zero parser change:

  - SHIPPED parsers (READ-ONLY): runtime/src/animdata.c + cof.c via an
    embedded C harness (gcc AND clang, -std=c11 -O2 -Wall -Wextra
    -Werror). Structs zero-initialized at every call site (cof.c's
    validity tag makes that belt-and-braces).
  - INDEPENDENT Python readers written from the d2r/animdata.h and
    d2r/cof.h header docs (no code shared with the C parsers).
  - C == Python on EVERY field (header, layers, keyframes, AnimData
    join incl. all 144 event bytes, corpus-wide bucket audit) before
    anything is claimed; the trigger table is built from BOTH sides and
    must be JSON-identical.

Corpus (real bytes, staged fresh per run from
priv/game/1.14d/d2data.mpq via tools/mpq.py into a sandbox under
build/glm2-trigger-mode-widen/): every monster COF whose name is
token(2)+mode(S1|S2|S3|S4)+wclass(3), all weapon classes — 95 archive
entries -> 94 unique files (VMS1HTH.COF is listed twice; the nested
vm\\cof\\vm\\ copy is the analogue of A1's VMA1HTH.COF duplicate), 88
(token,mode) pairs, 70 tokens (S1 67 / S2 16 / S3 8 / S4 3). Monster
A3/A4/A5 (and SQ) COFs: ZERO exist in the archive — documented
negative over all 911 monster COF entries. Together with the sweep
lane's A1/A2 map: 226 unique files, 211 (token,mode) pairs, 120
tokens, zero name overlap between the two corpora.

Layers, all stdlib-only and deterministic:

  1. Truth tier (never skips): authored ANIMDATA.D2 + COF fixtures
     under S-mode names, one clean record, one with a nonzero event
     tail, one with mismatched keyframes AND a wrong bucket — the
     violation classifiers are proven to fire in both directions;
     C/Py field agreement on every fixture.
  2. Real tier (SKIP with message when the archive is absent): full
     new-mode corpus through both parsers; independent cross-check;
     trigger table; convention audit (events[144] tail zero, COF
     keyframes == AnimData events, COF frames == record frames, COF
     anim_rate == record speed, AnimData bucket == name hash over ALL
     2,563 records both sides, all pads zero); both VMS1HTH archive
     copies C-parsed and paired; the 18 triggered rows pinned; rerun
     x2 (fresh extraction, fresh sandbox) with byte-identical
     facts/tables.

Evidence lands in build/glm2-trigger-mode-widen/run-*/ (c_facts_*.json,
agreement_*.json, trigger_table_*.json, summary_*.json, extract logs).
Docs quote counts, codes and hashes only — never game bytes (fleet
rule 3).

Run:  python3 tests/glm_wave2/trigger_mode_widen_test.py [-v]
"""
import collections
import datetime
import hashlib
import json
import re
import shutil
import struct
import subprocess
import unittest
import uuid
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT_BASE = REPO / "build" / "glm2-trigger-mode-widen"
MPQ_TOOL = REPO / "tools" / "mpq.py"
D2DATA_MPQ = REPO / "priv" / "game" / "1.14d" / "d2data.mpq"
# Sweep lane's staged AnimData.d2 (second provenance, READ-ONLY;
# newest run dir wins — the bytes are pinned, so any of them is fine).
def _sweep_lane_ad():
    base = REPO / "build" / "glm2-trigger-corpus-sweep"
    if not base.is_dir():
        return None
    hits = sorted(base.glob("run-*/sandbox/mpq-extra/data/global/*.d2"))
    hits += sorted(base.glob("run-*/sandbox/mpq-extra/data/global/*.D2"))
    return hits[-1] if hits else None

# Pinned corpus facts of the 1.14d d2data.mpq archive (deterministic;
# AnimData identical to the sweep lane's pin).
ANIMDATA_SHA256 = ("61aa9cd015e470b83ec00aecb4cb5ba8e4c771246cf36d96980"
                   "edb672d30d658")
ANIMDATA_RECORDS = 2563
CORPUS_ENTRIES = 95           # archive entries (VMS1HTH.COF listed twice)
CORPUS_UNIQUE = 94            # unique (token, mode, wclass) COF names
CORPUS_DUP_NAMES = ["VMS1HTH.COF"]
CORPUS_PAIRS = 88             # distinct (token, mode) rows
CORPUS_TOKENS = 70
MODE_ROWS = {"S1": 67, "S2": 16, "S3": 8, "S4": 3}   # unique files/mode
NEGATIVE_MODES = ("A3", "A4", "A5", "SQ")            # zero monster COFs
CODE_HISTOGRAM = {0x01: 3, 0x02: 14, 0x03: 1}        # over nth0 triggers
ZERO_TRIGGER_ROWS = 76
MAX_TRIG_PER_ROW = 1
CODE3_ROWS = ["TES1HTH"]
FRAMES_RANGE = (1, 130)       # BSS1HTH/BTS4HTH = 1; JAS2HTH = 130
SPEED_RANGE = (40, 256)
# The 18 triggered rows (nth0), exact — the whole new-mode trigger map.
TRIGGERED_ROWS = {
    "9AS1HTH": [(0, 0x02)], "9AS2HTH": [(0, 0x02)],
    "CSS1HTH": [(6, 0x01)], "DIS1HTH": [(8, 0x02)],
    "DIS2HTH": [(6, 0x01)], "DIS3HTH": [(9, 0x02)],
    "DMS1HTH": [(8, 0x02)], "FRS1HTH": [(8, 0x02)],
    "HPS1HTH": [(3, 0x02)], "K9S1HTH": [(1, 0x02)],
    "SRS1HTH": [(5, 0x01)], "TES1HTH": [(3, 0x03)],
    "UMS1HTH": [(11, 0x02)], "UMS1MGK": [(11, 0x02)],
    "UMS2HTH": [(11, 0x02)], "UMS2MGK": [(11, 0x02)],
    "VMS1HTH": [(10, 0x02)], "ZPS1HTH": [(7, 0x02)],
}
PER_MODE_CODE_HIST = {("S1", 0x01): 2, ("S1", 0x02): 10, ("S1", 0x03): 1,
                      ("S2", 0x01): 1, ("S2", 0x02): 3, ("S3", 0x02): 1}
# The VMS1HTH duplicate pair (mirror of the sweep lane's VMA1HTH case).
VM_PIN = {
    "records": 2, "ad_speeds": [200, 160], "ad_frames": [17, 17],
    "frames": 17, "triggers": [(10, 0x02)],
    "standard_sha256": "1cbbb57dc2cd6c558134cdd9d95621498d945f852a2685"
                       "6ad6c493574c1d8097",   # rate 160 -> pairs nth1
    "nested_sha256": "9c2778e2a582034d4ec54319ae69c7d8a796f1ba77eafdac2"
                     "47c273fdf23d36c",        # rate 200 -> pairs nth0
}
# Sweep-lane A1/A2 pins re-asserted from the CURRENT archive listing
# (names only — no bytes re-parsed): their corpus is still derivable.
SWEEP_A12_UNIQUE = 132
SWEEP_A12_PAIRS = 123
SWEEP_A12_TOKENS = 90
MERGED_UNIQUE = 226
MERGED_PAIRS = 211
MERGED_TOKENS = 120
EXTRACT_BUDGET_BYTES = 8_000_000   # corpus is ~32 KB unpacked
MODES = ("S1", "S2", "S3", "S4")   # A3/A4/A5 asserted absent corpus-wide

CORPUS_PATH_RX = re.compile(
    r"monsters\\[^\\]+\\COF\\(?:[^\\]+\\)?(.{2})(.{2})(.{3})\.COF$",
    re.IGNORECASE)


def corpus_mode(path):
    m = CORPUS_PATH_RX.search(path)
    return m.group(2).upper() if m else None


# ------------------------------------------------------------------ #
# Independent Python readers (written from runtime/include/d2r/*.h     #
# doc comments; no code shared with the C parsers).                    #
# ------------------------------------------------------------------ #

def ad_hash(name):
    """AnimData bucket hash: sum of uppercased name bytes mod 256."""
    return sum(name.upper().encode("latin-1")) % 256


def parse_animdata(buf):
    """256 buckets; per record 8B name + u32 frames + u16 speed +
    u16 pad + 144B events. Returns the record list in file order."""
    recs = []
    off = 0
    if len(buf) < 4 * 256:
        raise ValueError("animdata truncated")
    for block in range(256):
        (cnt,) = struct.unpack_from("<I", buf, off)
        off += 4
        if cnt > 67:
            raise ValueError("bucket record count out of range")
        for idx in range(cnt):
            raw = buf[off:off + 8]
            if raw[7] != 0:
                raise ValueError("name not NUL-terminated")
            frames, speed, pad = struct.unpack_from("<IHH", buf, off + 8)
            events = list(buf[off + 16:off + 160])
            off += 160
            recs.append({"name": raw.rstrip(b"\x00").decode("latin-1"),
                         "frames": frames, "speed": speed, "pad": pad,
                         "events": events, "block": block, "index": idx})
    if off != len(buf):
        raise ValueError("animdata trailing bytes")
    return recs


class CofError(ValueError):
    pass


def parse_cof(buf):
    """Independent COF parse (d2r/cof.h layout); raises CofError on
    out-of-range counts, truncation or a non-component priority byte."""
    if len(buf) < 28:
        raise CofError("truncated header")
    layers, frames, dirs, version = buf[0], buf[1], buf[2], buf[3]
    if not 1 <= layers <= 16:
        raise CofError("layer count out of range")
    if not 1 <= dirs <= 64:
        raise CofError("direction count out of range")
    if not 1 <= frames <= 256:
        raise CofError("frame count out of range")
    (unknown1,) = struct.unpack_from("<I", buf, 4)
    x_min, x_max, y_min, y_max = (struct.unpack_from("<i", buf, o)[0]
                                  for o in (8, 12, 16, 20))
    (rate,) = struct.unpack_from("<H", buf, 24)
    (pad,) = struct.unpack_from("<H", buf, 26)
    need = 28 + 9 * layers + frames + dirs * frames * layers
    if len(buf) < need:
        raise CofError("truncated body")
    lays = []
    for i in range(layers):
        rec = buf[28 + 9 * i: 28 + 9 * i + 9]
        wc = rec[5:9].split(b"\x00")[0].decode("latin-1")
        lays.append({"component": rec[0], "shadow": rec[1],
                     "selectable": rec[2], "override": rec[3],
                     "effect": rec[4], "weapon_class": wc})
    off = 28 + 9 * layers
    keyframes = list(buf[off:off + frames])
    prio = list(buf[off + frames: need])
    if prio and max(prio) > 15:
        raise CofError("priority byte is not a component id")
    return {"layers": layers, "frames": frames, "dirs": dirs,
            "version": version, "unknown1": unknown1,
            "box": [x_min, x_max, y_min, y_max], "rate": rate,
            "pad": pad, "layer_records": lays, "keyframes": keyframes}


# ------------------------------------------------------------------ #
# Normalization + trigger-table builder (works on BOTH the C facts and #
# the independent Python parse; the two results must be identical).    #
# ------------------------------------------------------------------ #

def norm_c_entry(e):
    """Normalized shape from a C-harness facts entry."""
    if e["error"] is not None:
        return None
    h = e["header"]
    return {"name": e["name"], "frames": h["frames"], "dirs": h["dirs"],
            "version": h["version"], "unknown1": h["unknown1"],
            "box": [h["x_min"], h["x_max"], h["y_min"], h["y_max"]],
            "rate": h["anim_rate"],
            "layer_records": [{"component": l["component"],
                               "shadow": l["shadow"],
                               "selectable": l["selectable"],
                               "override": l["override"],
                               "effect": l["effect"],
                               "weapon_class": l["weapon_class"]}
                              for l in e["layers"]],
            "keyframes": e["keyframes"],
            "join": {"count": e["animdata"]["count"],
                     "hash": e["animdata"]["hash"],
                     "records": e["animdata"]["records"]}}


def norm_py_entry(path, cof, ad_by_name):
    """Normalized shape from the independent Python parse."""
    name = Path(path).stem.upper()
    key = name[:7]
    recs = ad_by_name.get(key, [])
    return {"name": name, "frames": cof["frames"], "dirs": cof["dirs"],
            "version": cof["version"], "unknown1": cof["unknown1"],
            "box": cof["box"], "rate": cof["rate"],
            "layer_records": cof["layer_records"],
            "keyframes": cof["keyframes"],
            "join": {"count": len(recs), "hash": ad_hash(key),
                     "records": [{"name": r["name"], "frames": r["frames"],
                                  "speed": r["speed"], "block": r["block"],
                                  "index": r["index"],
                                  "events": list(r["events"])}
                                 for r in recs]}}


def cross_check_fields(c_norm, p_norm):
    """Field-by-field agreement of two normalized entries. Returns
    (fields_compared, mismatches)."""
    bad = []
    n = 0

    def eq(path, a, b):
        nonlocal n
        n += 1
        if a != b:
            bad.append("%s: C=%r py=%r" % (path, a, b))

    for k in ("name", "frames", "dirs", "version", "unknown1", "box",
              "rate"):
        eq(k, c_norm[k], p_norm[k])
    eq("layer_count", len(c_norm["layer_records"]),
       len(p_norm["layer_records"]))
    for i, (cl, pl) in enumerate(zip(c_norm["layer_records"],
                                     p_norm["layer_records"])):
        for k in ("component", "shadow", "selectable", "override",
                  "effect", "weapon_class"):
            eq("layer[%d].%s" % (i, k), cl[k], pl[k])
    eq("keyframes.len", len(c_norm["keyframes"]),
       len(p_norm["keyframes"]))
    for f, (cv, pv) in enumerate(zip(c_norm["keyframes"],
                                     p_norm["keyframes"])):
        eq("keyframes[%d]" % f, cv, pv)
    eq("join.count", c_norm["join"]["count"], p_norm["join"]["count"])
    eq("join.hash", c_norm["join"]["hash"], p_norm["join"]["hash"])
    eq("join.records.len", len(c_norm["join"]["records"]),
       len(p_norm["join"]["records"]))
    for r, (cr, pr) in enumerate(zip(c_norm["join"]["records"],
                                     p_norm["join"]["records"])):
        for k in ("name", "frames", "speed", "block", "index"):
            eq("join.records[%d].%s" % (r, k), cr[k], pr[k])
        eq("join.records[%d].events.len" % r, len(cr["events"]),
           len(pr["events"]))
        for i, (cv, pv) in enumerate(zip(cr["events"], pr["events"])):
            eq("join.records[%d].events[%d]" % (r, i), cv, pv)
    return n, bad


def classify_row(entry):
    """Convention checks for one normalized row, keyed by name. The
    headline checks use the nth0 AnimData record (cof-anim convention);
    duplicate-record divergence is reported per kind so it can be
    classified instead of silently passing."""
    kinds = []
    j = entry["join"]
    frames = entry["frames"]
    if j["count"] == 0:
        return ["unjoined"]
    r0 = j["records"][0]
    if any(r0["events"][frames:]):
        kinds.append("tail_nonzero_nth0")
    if list(entry["keyframes"]) != list(r0["events"][:frames]):
        kinds.append("kf_ne_events_nth0")
    if frames != r0["frames"]:
        kinds.append("frames_ne_nth0")
    if entry["rate"] != r0["speed"]:
        kinds.append("rate_ne_speed_nth0")
    if j["hash"] != ad_hash(entry["name"]):
        kinds.append("bucket_ne_hash_key")
    if r0["block"] != ad_hash(entry["name"]):
        kinds.append("bucket_ne_hash")
    return kinds


def build_table_row(entry, sha256, size, path):
    """One trigger-table row (facts only, no game bytes)."""
    r0 = entry["join"]["records"][0]
    frames, speed = entry["frames"], r0["speed"]
    fps = speed * 25 // 256
    frame_ms = 256000.0 / speed
    cycle_ms = frame_ms * frames
    return {"name": entry["name"], "path": path,
            "token": entry["name"][0:2], "mode": entry["name"][2:4],
            "wclass": entry["name"][4:7],
            "cof_frames": frames, "cof_rate": entry["rate"],
            "ad_frames": r0["frames"], "ad_speed": speed,
            "ad_speeds": [r["speed"] for r in entry["join"]["records"]],
            "records_for_name": entry["join"]["count"],
            "fps": fps, "frame_ms": round(frame_ms, 6),
            "cycle_ms": round(cycle_ms, 6),
            "triggers": [{"frame": f, "code": c}
                         for f, c in enumerate(r0["events"][:frames])
                         if c],
            "sha256": sha256, "size": size}


def table_from_entries(entries, meta):
    """(rows, audit) — audit = [(block, hash)] for every AnimData
    record, used for the corpus-wide bucket == hash check."""
    rows = [build_table_row(e, meta[e["name"]]["sha256"],
                            meta[e["name"]]["size"],
                            meta[e["name"]]["path"])
            for e in entries]
    rows.sort(key=lambda r: r["name"])
    audit = [[r["block"], ad_hash(r["name"])]
             for r in meta["_ad_records"]]
    return rows, audit


# ------------------------------------------------------------------ #
# C harness: parsed facts from the SHIPPED runtime parsers.            #
# ------------------------------------------------------------------ #

HARNESS_C = r"""/* Generated by tests/glm_wave2/trigger_mode_widen_test.py.
 * trigger_widen — parse ANIMDATA.D2 + real COF files with the SHIPPED
 * runtime parsers (runtime/src/animdata.c + cof.c) and emit one JSON
 * document of parsed facts for the independent Python cross-check.
 * Paths are emitted as given: pass run-dir-relative paths so reruns
 * hash identically.
 *
 * Usage: trigger_widen ANIMDATA_D2 OUT_JSON COF [COF...]
 */
#include "d2r/cof.h"
#include "d2r/animdata.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void jstr(FILE *out, const char *s) {
    const unsigned char *p;
    fputc('"', out);
    for (p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', out); fputc(*p, out); }
        else if (*p < 0x20 || *p >= 0x7f) fprintf(out, "\\u%04x", *p);
        else fputc(*p, out);
    }
    fputc('"', out);
}

/* Uppercased basename without extension, max 7 chars (AnimData key). */
static void stem_name(const char *path, char *out /* [8] */) {
    const char *base = path, *p;
    size_t n, end;
    for (p = path; *p; p++)
        if (*p == '/' || *p == '\\') base = p + 1;
    n = strlen(base);
    end = n;
    while (end > 0 && base[end - 1] != '.') end--;
    if (end == 0 || end == n) end = n; else end = end - 1;
    if (end > 7) end = 7;
    for (n = 0; n < end; n++)
        out[n] = (char)toupper((unsigned char)base[n]);
    out[n] = '\0';
}

static void emit_ad_record(FILE *out, const d2r_animdata_record *r) {
    unsigned i;
    fprintf(out, "{\"name\":");
    jstr(out, r->name);
    fprintf(out, ",\"frames\":%u,\"speed\":%u,\"block\":%u,\"index\":%u,"
                 "\"events\":[", r->frames_per_dir, r->speed, r->block,
            r->index_in_block);
    for (i = 0; i < D2R_ANIMDATA_EVENT_COUNT; i++)
        fprintf(out, "%s%u", i ? "," : "", (unsigned)r->events[i]);
    fprintf(out, "]}");
}

int main(int argc, char **argv) {
    d2r_animdata ad;
    int ad_rc, i;
    FILE *out;
    if (argc < 4) {
        fprintf(stderr, "usage: trigger_widen ANIMDATA_D2 OUT_JSON COF [COF...]\n");
        return 2;
    }
    memset(&ad, 0, sizeof ad); /* zero-init at every call site (lane note) */
    ad_rc = d2r_animdata_from_file(&ad, argv[1]);
    out = fopen(argv[2], "wb");
    if (out == NULL) { perror(argv[2]); d2r_animdata_free(&ad); return 2; }
    fprintf(out, "{\"tool\":\"trigger_widen\",\"animdata\":{\"rc\":%d,"
                 "\"records\":%u},\"bucket_audit\":[", ad_rc,
            ad_rc == D2R_ANIMDATA_OK ? ad.record_count : 0u);
    if (ad_rc == D2R_ANIMDATA_OK) {
        for (i = 0; i < (int)ad.record_count; i++) {
            const d2r_animdata_record *r = &ad.records[i];
            fprintf(out, "%s[%u,%u]", i ? "," : "", r->block,
                    (unsigned)d2r_animdata_hash(r->name));
        }
    }
    fprintf(out, "],\"cofs\":[");
    for (i = 3; i < argc; i++) {
        const char *path = argv[i];
        d2r_cof cof;
        uint8_t *bytes = NULL;
        size_t blen = 0;
        int rc;
        char key[8];
        if (i > 3) fputc(',', out);
        stem_name(path, key);
        fprintf(out, "{\"path\":");
        jstr(out, path);
        fprintf(out, ",\"name\":");
        jstr(out, key);
        memset(&cof, 0, sizeof cof); /* validity tag makes this belt-and-braces */
        rc = d2r_cof_from_file(&cof, path, &bytes, &blen);
        if (rc != D2R_COF_OK) {
            fprintf(out, ",\"error\":\"%s\",\"blen\":%zu}",
                    d2r_cof_errstr(rc), blen);
            continue;
        }
        fprintf(out, ",\"error\":null,\"blen\":%zu,\"header\":{\"layers\":%u,"
                     "\"frames\":%u,\"dirs\":%u,\"version\":%u,"
                     "\"unknown1\":%u,\"x_min\":%d,\"x_max\":%d,"
                     "\"y_min\":%d,\"y_max\":%d,\"anim_rate\":%u}",
                blen, cof.layer_count, cof.frames_per_dir,
                cof.direction_count, cof.version, cof.unknown1,
                cof.x_min, cof.x_max, cof.y_min, cof.y_max, cof.anim_rate);
        fprintf(out, ",\"layers\":[");
        {
            unsigned l;
            for (l = 0; l < cof.layer_count; l++) {
                const d2r_cof_layer *lay = &cof.layer[l];
                fprintf(out, "%s{\"component\":%u,\"shadow\":%u,"
                             "\"selectable\":%u,\"override\":%u,"
                             "\"effect\":%u,\"weapon_class\":",
                        l ? "," : "", lay->component, lay->shadow,
                        lay->selectable, lay->override_trans_lvl,
                        lay->draw_effect);
                jstr(out, lay->weapon_class);
                fputc('}', out);
            }
        }
        fprintf(out, "],\"keyframes\":[");
        {
            unsigned f;
            for (f = 0; f < cof.frames_per_dir; f++)
                fprintf(out, "%s%u", f ? "," : "", (unsigned)cof.keyframes[f]);
        }
        fprintf(out, "],\"animdata\":{\"key\":");
        jstr(out, key);
        {
            uint32_t cnt = d2r_animdata_count(&ad, key);
            uint32_t nth;
            fprintf(out, ",\"count\":%u,\"hash\":%u,\"records\":[", cnt,
                    (unsigned)d2r_animdata_hash(key));
            for (nth = 0; nth < cnt; nth++) {
                long idx = d2r_animdata_find(&ad, key, nth);
                fprintf(out, "%s", nth ? "," : "");
                if (idx < 0) fprintf(out, "null");
                else emit_ad_record(out, &ad.records[idx]);
            }
            fprintf(out, "]}");
        }
        fputc('}', out);
        free(bytes);
        d2r_cof_free(&cof);
    }
    fprintf(out, "]}\n");
    if (fclose(out) != 0) { perror("fclose"); d2r_animdata_free(&ad); return 2; }
    d2r_animdata_free(&ad);
    return 0;
}
"""

HARNESS_MODULES = ["cof", "animdata", "address_space"]


def _run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True,
                          cwd=str(REPO), timeout=900, **kw)


def compile_harness(run_dir, cc):
    exe = run_dir / ("trigger_widen_" + cc)
    src = run_dir / "trigger_widen.c"
    src.write_text(HARNESS_C)
    cmd = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
           "-I", str(REPO / "runtime/include"),
           "-o", str(exe), str(src)]
    cmd += [str(REPO / "runtime/src" / (m + ".c"))
            for m in HARNESS_MODULES]
    proc = _run(cmd)
    if proc.returncode != 0:
        raise AssertionError("%s harness build failed:\n%s%s"
                             % (cc, proc.stdout, proc.stderr))
    return exe


def run_harness(exe, run_dir, ad_rel, out_rel, cof_rels):
    """cwd=run_dir so every emitted path is run-dir-relative — the facts
    JSON is byte-identical across runs (rerun-stability evidence)."""
    proc = subprocess.run([str(exe), str(ad_rel), str(out_rel)]
                          + [str(p) for p in cof_rels],
                          capture_output=True, text=True, timeout=900,
                          cwd=str(run_dir))
    if proc.returncode != 0:
        raise AssertionError("harness failed (%d): %s"
                             % (proc.returncode, proc.stderr[-500:]))
    return json.loads((run_dir / out_rel).read_text())


# ------------------------------------------------------------------ #
# Staging (fresh extraction per run; reflink for the second AnimData   #
# provenance per the fleet storage rule).                              #
# ------------------------------------------------------------------ #

def make_run_dir(tag):
    OUT_BASE.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    d = OUT_BASE / ("%s-%s-%s" % (tag, stamp, uuid.uuid4().hex[:6]))
    d.mkdir(parents=True, exist_ok=False)
    return d


def mpq_list(archive):
    proc = _run(["python3", str(MPQ_TOOL), "list", str(archive)])
    if proc.returncode != 0:
        raise AssertionError("mpq list failed: %s" % proc.stderr[-300:])
    paths = []
    for ln in proc.stdout.splitlines():
        path = ln.split("\t")[-1] if "\t" in ln else ln.split()[-1]
        if path.lower().endswith(".cof"):
            paths.append(path)
    return paths


def stage_corpus(run_dir):
    """Derive the S1-S4 monster corpus from the archive listing and
    extract every entry (exact-name alternation, so oddball nested
    paths are included). Returns (entry_paths, dup_map)."""
    entries = []
    for path in mpq_list(D2DATA_MPQ):
        if corpus_mode(path) in MODES:
            entries.append(path)
    entries.sort(key=str.lower)
    if not entries:
        raise AssertionError("no monster S1-S4 COFs in the archive listing")
    rx = "|".join(re.escape(p) for p in entries)
    proc = _run(["python3", str(MPQ_TOOL), "extract-subset",
                 str(D2DATA_MPQ), "--match", rx,
                 "--out", str(run_dir / "sandbox" / "mpq"),
                 "--max-bytes", "262144",
                 "--total-bytes", str(EXTRACT_BUDGET_BYTES)])
    (run_dir / "extract.log").write_text(proc.stdout)
    if proc.returncode != 0:
        raise AssertionError("corpus extraction failed: %s" % proc.stderr)
    got = {}
    for p in (run_dir / "sandbox" / "mpq").rglob("*"):
        if p.is_file() and p.suffix.lower() == ".cof":
            got[p.name.upper()] = got.get(p.name.upper(), 0) + 1
    if len(got) != CORPUS_UNIQUE or sum(got.values()) != CORPUS_ENTRIES:
        raise AssertionError("extracted %d entries / %d unique, pinned %d/%d"
                             % (sum(got.values()), len(got),
                                CORPUS_ENTRIES, CORPUS_UNIQUE))
    # Primary = shortest archive path per unique name (deterministic;
    # the standard layout beats the nested duplicate).
    by_name = collections.defaultdict(list)
    for p in entries:
        by_name[p.split("\\")[-1].upper()].append(p)
    primary = {n: min(ps, key=len) for n, ps in by_name.items()}
    staged = {}
    for name, arch_path in primary.items():
        rel = arch_path.replace("\\", "/")
        hits = list((run_dir / "sandbox" / "mpq").rglob(
            Path(rel).name))
        hits = [h for h in hits
                if h.as_posix().lower().endswith("/" + rel.lower())]
        if not hits:
            raise AssertionError("primary entry missing on disk: %s"
                                 % arch_path)
        staged[name] = hits[0]
    return staged, by_name


def stage_animdata(run_dir):
    """AnimData.d2: fresh extraction from d2data.mpq (primary), plus a
    reflinked copy of the sweep lane's staging as a second provenance
    when present (byte-identity asserted by the caller via sha)."""
    proc = _run(["python3", str(MPQ_TOOL), "extract-subset",
                 str(D2DATA_MPQ), "--match", r"global\\animdata\.d2$",
                 "--out", str(run_dir / "sandbox" / "mpq-extra")])
    (run_dir / "extract_animdata.log").write_text(proc.stdout)
    if proc.returncode != 0:
        raise AssertionError("animdata extraction failed: %s" % proc.stderr)
    hits = list((run_dir / "sandbox" / "mpq-extra").rglob("*.d2")) + \
        list((run_dir / "sandbox" / "mpq-extra").rglob("*.D2"))
    if not hits:
        raise AssertionError("animdata.d2 not found in d2data.mpq")
    lane_ad = _sweep_lane_ad()
    if lane_ad is not None:
        dst = run_dir / "sandbox" / "animdata_sweeplane.d2"
        dst.parent.mkdir(parents=True, exist_ok=True)
        r = _run(["cp", "--reflink=always", str(lane_ad), str(dst)])
        if r.returncode != 0:
            shutil.copyfile(str(lane_ad), str(dst))
    return hits[0]


def sha256_file(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


# ------------------------------------------------------------------ #
# Authored truth fixtures (never any game content).                    #
# ------------------------------------------------------------------ #

def synth_cof(keyframes, rate):
    """2 layers (TR, RH), F frames, 2 dirs; priority rows permute the
    layer set."""
    frames = len(keyframes)
    layers, dirs = 2, 2
    buf = bytearray(28)
    buf[0], buf[1], buf[2], buf[3] = layers, frames, dirs, 20
    struct.pack_into("<I", buf, 4, 0)
    struct.pack_into("<iiii", buf, 8, -10, 30, -20, 40)
    struct.pack_into("<H", buf, 24, rate)
    for comp, wc in ((1, b"HTH\x00"), (5, b"\x00\x00\x00\x00")):
        rec = bytearray(9)
        rec[0] = comp
        rec[5:9] = wc
        buf += rec
    buf += bytes(keyframes)
    for d in range(dirs):
        for f in range(frames):
            buf += bytes((1, 5) if (d + f) % 2 == 0 else (5, 1))
    return bytes(buf)


def synth_animdata(records, bucket_of):
    """256 buckets; records = [(name, frames, speed, events)]; the
    bucket placement is forced via bucket_of (which may disagree with
    the name hash — that is the bucket_ne_hash detector fixture)."""
    per = collections.defaultdict(list)
    for name, fr, sp, ev in records:
        per[bucket_of[name]].append((name, fr, sp, ev))
    buf = bytearray()
    for b in range(256):
        recs = per.get(b, [])
        buf += struct.pack("<I", len(recs))
        for name, fr, sp, ev in recs:
            buf += name.encode().ljust(8, b"\x00")
            buf += struct.pack("<IHH", fr, sp, 0)
            buf += bytes(list(ev) + [0] * (144 - len(ev)))
    return bytes(buf)


# ------------------------------------------------------------------ #
# Test classes.                                                        #
# ------------------------------------------------------------------ #

class TruthModelTest(unittest.TestCase):
    """Authored-fixture tier: the comparison machinery itself. Never
    skips, no game content; S-mode names prove the widened filter."""

    @classmethod
    def setUpClass(cls):
        cls.rundir = make_run_dir("truth")
        # XVS1HTH clean; YVS2BOW nonzero tail beyond frames_per_dir;
        # ZVS3HTH keyframes != events AND placed in the wrong bucket.
        cls.records = [
            ("XVS1HTH", 5, 200, [0, 0, 7, 0, 9]),
            ("YVS2BOW", 3, 96, [0, 0, 2, 0, 5, 0]),
            ("ZVS3HTH", 4, 160, [1, 0, 2, 0]),
        ]
        cls.bucket_of = {"XVS1HTH": ad_hash("XVS1HTH"),
                         "YVS2BOW": ad_hash("YVS2BOW"),
                         "ZVS3HTH": (ad_hash("ZVS3HTH") + 1) % 256}
        cls.ad = cls.rundir / "animdata.d2"
        cls.ad.write_bytes(synth_animdata(cls.records, cls.bucket_of))
        cls.kf = {"XVS1HTH": [0, 0, 7, 0, 9],     # == events
                  "YVS2BOW": [0, 0, 2],           # == events[:3]
                  "ZVS3HTH": [1, 0, 0, 0]}        # != events
        cls.rate = {"XVS1HTH": 200, "YVS2BOW": 96, "ZVS3HTH": 160}
        cls.paths = {}
        for name, kf in cls.kf.items():
            p = cls.rundir / (name + ".cof")
            p.write_bytes(synth_cof(kf, cls.rate[name]))
            cls.paths[name] = p
        cls.gcc = compile_harness(cls.rundir, "gcc")
        cls.clang = compile_harness(cls.rundir, "clang")

    def facts(self, exe):
        return run_harness(exe, self.rundir, "animdata.d2", "facts.json",
                           [p.name for p in self.paths.values()])

    def py_entries(self):
        ad_recs = parse_animdata(self.ad.read_bytes())
        by_name = collections.defaultdict(list)
        for r in ad_recs:
            by_name[r["name"]].append(r)
        out = {}
        for name, p in self.paths.items():
            out[name] = norm_py_entry(p.name, parse_cof(p.read_bytes()),
                                      by_name)
        return out, ad_recs

    def check_pipeline(self, exe):
        doc = self.facts(exe)
        self.assertEqual(doc["animdata"]["rc"], 0)
        self.assertEqual(doc["animdata"]["records"], 3)
        c_entries = {e["name"]: norm_c_entry(e) for e in doc["cofs"]}
        p_entries, ad_recs = self.py_entries()
        fields = 0
        for name in self.kf:
            n, bad = cross_check_fields(c_entries[name], p_entries[name])
            fields += n
            self.assertEqual(bad, [], "%s: C-vs-Python mismatch" % name)
        # Corpus-wide bucket audit: C-side hash (shipped fn) vs Python.
        py_audit = [[r["block"], ad_hash(r["name"])] for r in ad_recs]
        self.assertEqual(doc["bucket_audit"], py_audit)
        return c_entries, fields, len(ad_recs)

    def test_10_truth_c_vs_python_both_compilers(self):
        for cc, exe in (("gcc", self.gcc), ("clang", self.clang)):
            with self.subTest(cc=cc):
                _c, fields, nrecs = self.check_pipeline(exe)
                self.assertGreater(fields, 300)
                self.assertEqual(nrecs, 3)

    def test_20_classifiers_fire_both_directions(self):
        c_entries, _f, _n = self.check_pipeline(self.gcc)
        self.assertEqual(classify_row(c_entries["XVS1HTH"]), [],
                         "clean fixture must classify clean")
        self.assertEqual(classify_row(c_entries["YVS2BOW"]),
                         ["tail_nonzero_nth0"])
        self.assertEqual(classify_row(c_entries["ZVS3HTH"]),
                         ["kf_ne_events_nth0", "bucket_ne_hash"])

    def test_30_table_equal_from_both_sides(self):
        c_entries, _f, _n = self.check_pipeline(self.gcc)
        p_entries, ad_recs = self.py_entries()
        meta = {"_ad_records": ad_recs}
        for name, p in self.paths.items():
            meta[name] = {"sha256": sha256_file(p),
                          "size": p.stat().st_size,
                          "path": p.name}
        c_rows, c_audit = table_from_entries(
            [c_entries[n] for n in sorted(c_entries)], meta)
        p_rows, p_audit = table_from_entries(
            [p_entries[n] for n in sorted(p_entries)], meta)
        self.assertEqual(c_rows, p_rows)
        self.assertEqual(c_audit, p_audit)
        xv = next(r for r in c_rows if r["name"] == "XVS1HTH")
        self.assertEqual(xv["triggers"],
                         [{"frame": 2, "code": 7}, {"frame": 4, "code": 9}])
        self.assertEqual(xv["fps"], 200 * 25 // 256)
        self.assertEqual(xv["frame_ms"], round(256000 / 200, 6))
        # Mode fields derived from S-mode names must slice correctly.
        self.assertEqual((xv["token"], xv["mode"], xv["wclass"]),
                         ("XV", "S1", "HTH"))


def _sha256_file(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def sources_ready():
    if not MPQ_TOOL.exists():
        return False, "tools/mpq.py absent"
    if not D2DATA_MPQ.exists():
        return False, "priv/game/1.14d/d2data.mpq absent on this checkout"
    return True, ""


@unittest.skipUnless(sources_ready()[0],
                     "real sources absent: " + sources_ready()[1])
class RealModeWidenTest(unittest.TestCase):
    """Real-asset tier: the full monster S1-S4 corpus of d2data.mpq
    through the shipped parsers + the independent Python readers
    (A3-A5 proven absent; the archive's only new-mode duplicate,
    VMS1HTH, parsed and paired from BOTH sides)."""

    @classmethod
    def setUpClass(cls):
        cls.run1 = make_run_dir("run")
        cls.ad1 = stage_animdata(cls.run1)
        cls.staged1, cls.dup_map = stage_corpus(cls.run1)
        cls.gcc1_exe = compile_harness(cls.run1, "gcc")
        cls.clang1_exe = compile_harness(cls.run1, "clang")
        cls.gcc1 = cls._pipeline(cls.run1, cls.gcc1_exe, cls.ad1,
                                 cls.staged1, "gcc-run1")
        cls.clang1 = cls._pipeline(cls.run1, cls.clang1_exe, cls.ad1,
                                   cls.staged1, "clang-run1")
        # The nested duplicate copy through the C harness too (its own
        # facts document; the primary table stays 94 primary rows).
        nested = sorted((cls.run1 / "sandbox" / "mpq").rglob("VMS1HTH.COF"),
                        key=lambda p: len(p.as_posix()))[-1]
        cls.nested_rel = nested.relative_to(cls.run1).as_posix()
        cls.variant_facts = run_harness(
            cls.gcc1_exe, cls.run1,
            Path(cls.ad1).relative_to(cls.run1).as_posix(),
            "c_facts_variant.json", [cls.nested_rel])
        # Fresh second run: fresh extraction, fresh sandbox.
        cls.run2 = make_run_dir("run")
        cls.ad2 = stage_animdata(cls.run2)
        cls.staged2, _ = stage_corpus(cls.run2)
        cls.gcc2_exe = compile_harness(cls.run2, "gcc")
        cls.gcc2 = cls._pipeline(cls.run2, cls.gcc2_exe, cls.ad2,
                                 cls.staged2, "gcc-run2")

    @classmethod
    def _pipeline(cls, run_dir, exe, ad_path, staged, tag):
        rel_cofs = [staged[n].relative_to(run_dir).as_posix()
                    for n in sorted(staged)]
        facts = run_harness(exe, run_dir,
                            ad_path.relative_to(run_dir).as_posix(),
                            "c_facts_%s.json" % tag, rel_cofs)
        fp = run_dir / ("c_facts_%s.json" % tag)
        fp.write_text(json.dumps(facts, sort_keys=True))
        ad_bytes = Path(ad_path).read_bytes()
        ad_recs = parse_animdata(ad_bytes)
        by_name = collections.defaultdict(list)
        for r in ad_recs:
            by_name[r["name"]].append(r)

        c_entries, p_entries, meta = {}, {}, {"_ad_records": ad_recs}
        total_fields, mismatched, rows = 0, [], []
        for e in facts["cofs"]:
            name = e["name"]
            fpath = run_dir / e["path"]
            meta[name] = {"sha256": _sha256_file(fpath),
                          "size": fpath.stat().st_size,
                          "path": e["path"]}
            cn = norm_c_entry(e)
            pn = norm_py_entry(e["path"], parse_cof(fpath.read_bytes()),
                               by_name)
            c_entries[name], p_entries[name] = cn, pn
            n, bad = cross_check_fields(cn, pn)
            total_fields += n
            if bad:
                mismatched.append("%s: %s" % (name, bad[:5]))
            rows.append({"name": name, "fields": n, "agree": not bad})
        agreement = {"tag": tag, "files": len(rows),
                     "fields_compared": total_fields,
                     "mismatched": mismatched, "rows": rows}
        (run_dir / ("agreement_%s.json" % tag)).write_text(
            json.dumps(agreement, sort_keys=True, indent=1))
        c_rows, c_audit = table_from_entries(
            [c_entries[n] for n in sorted(c_entries)], meta)
        p_rows, p_audit = table_from_entries(
            [p_entries[n] for n in sorted(p_entries)], meta)
        tables_equal = c_rows == p_rows and c_audit == p_audit
        classification = {n: classify_row(c_entries[n])
                          for n in sorted(c_entries)}
        table = {"animdata": {"records": len(ad_recs),
                              "sha256": hashlib.sha256(ad_bytes)
                              .hexdigest()},
                 "rows": c_rows, "audit_disagree": sum(
                     1 for b, h in c_audit if b != h),
                 "c_equals_python": tables_equal,
                 "classification": classification}
        tp = run_dir / ("trigger_table_%s.json" % tag)
        tp.write_text(json.dumps(table, sort_keys=True, indent=1))
        summary = {"tag": tag, "files": len(rows),
                   "fields": total_fields,
                   "mismatched": len(mismatched),
                   "tables_equal": tables_equal,
                   "facts_sha256": _sha256_file(fp),
                   "table_sha256": _sha256_file(tp),
                   "animdata_sha256": table["animdata"]["sha256"],
                   "animdata_records": len(ad_recs)}
        (run_dir / ("summary_%s.json" % tag)).write_text(
            json.dumps(summary, sort_keys=True, indent=1))
        return {"agreement": agreement, "table": table,
                "summary": summary, "entries": c_entries}

    # -- corpus shape -------------------------------------------------

    def test_05_corpus_shape_pins(self):
        self.assertEqual(len(self.dup_map), CORPUS_UNIQUE)
        self.assertEqual(sum(len(v) for v in self.dup_map.values()),
                         CORPUS_ENTRIES)
        self.assertEqual(sorted(k for k, v in self.dup_map.items()
                                if len(v) > 1), CORPUS_DUP_NAMES)
        rows = self.gcc1["table"]["rows"]
        self.assertEqual(len(rows), CORPUS_UNIQUE)
        pairs = {(r["token"], r["mode"]) for r in rows}
        tokens = {r["token"] for r in rows}
        self.assertEqual(len(pairs), CORPUS_PAIRS)
        self.assertEqual(len(tokens), CORPUS_TOKENS)
        # Evidence bar: full coverage of what exists — denominators
        # pinned. 94 rows >= 88 pairs across 4 new mode classes.
        self.assertGreaterEqual(len(rows), 88,
                                "evidence bar: full-corpus denominators")
        self.assertEqual(collections.Counter(
            r["mode"] for r in rows), MODE_ROWS)
        self.assertEqual(sorted({m for _, m in pairs}),
                         sorted(MODES), "mode classes")
        listing = mpq_list(D2DATA_MPQ)
        # Documented negatives: no A3/A4/A5/SQ monster COF exists.
        neg = [p for p in listing if corpus_mode(p) in NEGATIVE_MODES]
        self.assertEqual(neg, [],
                         "A3/A4/A5/SQ-mode monster entries appeared")
        # Sweep-lane A1/A2 pins re-asserted from the current listing.
        a12 = {p.split("\\")[-1].upper() for p in listing
               if corpus_mode(p) in ("A1", "A2")}
        a12_pairs = {(n[:2], n[2:4]) for n in a12}
        self.assertEqual(len(a12), SWEEP_A12_UNIQUE)
        self.assertEqual(len(a12_pairs), SWEEP_A12_PAIRS)
        self.assertEqual(len({n[:2] for n in a12}), SWEEP_A12_TOKENS)
        # Disjoint corpora; merged monster trigger-map census.
        self.assertEqual(a12 & set(self.dup_map), set(),
                         "A1/A2 and S1-S4 name sets overlap")
        merged = a12 | set(self.dup_map)
        self.assertEqual(len(merged), MERGED_UNIQUE)
        self.assertEqual(len({(n[:2], n[2:4]) for n in merged}),
                         MERGED_PAIRS)
        self.assertEqual(len({n[:2] for n in merged}), MERGED_TOKENS)
        # Second provenance: the sweep lane's staged AnimData copy must
        # be byte-identical to the fresh extraction (when present).
        lane_copy = self.run1 / "sandbox" / "animdata_sweeplane.d2"
        if lane_copy.exists():
            self.assertEqual(_sha256_file(lane_copy),
                             _sha256_file(self.ad1),
                             "sweep-lane AnimData provenance differs")

    # -- C-vs-Python agreement ----------------------------------------

    def test_10_full_field_agreement(self):
        ag = self.gcc1["agreement"]
        self.assertEqual(ag["mismatched"], [], "C-vs-Python mismatches")
        self.assertEqual(ag["files"], CORPUS_UNIQUE)
        self.assertTrue(all(r["agree"] for r in ag["rows"]))
        self.assertGreater(ag["fields_compared"], 15_000)
        # Corpus-wide bucket audit: C-side (shipped d2r_animdata_hash)
        # vs Python — zero disagreements over ALL records.
        t = self.gcc1["table"]
        self.assertEqual(t["animdata"]["records"], ANIMDATA_RECORDS)
        self.assertEqual(t["animdata"]["sha256"], ANIMDATA_SHA256)
        self.assertEqual(t["audit_disagree"], 0,
                         "bucket != hash somewhere in AnimData")

    def test_15_compiler_agreement(self):
        s1g, s1c = self.gcc1["summary"], self.clang1["summary"]
        self.assertEqual(s1g["facts_sha256"], s1c["facts_sha256"],
                         "gcc vs clang C facts differ")
        self.assertEqual(s1g["table_sha256"], s1c["table_sha256"])

    # -- conventions ---------------------------------------------------

    def test_20_conventions_and_classification(self):
        t = self.gcc1["table"]
        self.assertTrue(t["c_equals_python"],
                        "C-side and Python-side trigger tables differ")
        classified = {n: kinds for n, kinds in
                      t["classification"].items() if kinds}
        # Exactly ONE classified row corpus-wide, fully explained: the
        # VMS1HTH archive carries two header-divergent COF copies and
        # AnimData two records (speeds 200/160); the standard-path COF
        # (rate 160) pairs with nth1, the nested copy (rate 200) with
        # nth0; frames + events are identical throughout, so the
        # trigger row is unaffected. (Mirror of the sweep lane's
        # VMA1HTH finding, now on S1.)
        self.assertEqual(classified, {"VMS1HTH": ["rate_ne_speed_nth0"]})
        e = self.gcc1["entries"]["VMS1HTH"]
        r0, r1 = e["join"]["records"]
        self.assertEqual([r0["speed"], r1["speed"]],
                         VM_PIN["ad_speeds"])
        self.assertEqual(e["rate"], VM_PIN["ad_speeds"][1])
        self.assertEqual(r1["speed"], e["rate"],
                         "standard COF must pair with the nth1 record")
        self.assertEqual([r0["frames"], r1["frames"]], VM_PIN["ad_frames"])
        self.assertEqual(r0["events"], r1["events"],
                         "duplicate records disagree beyond speed")
        trig0 = [(f, c) for f, c in
                 enumerate(r0["events"][:e["frames"]]) if c]
        self.assertEqual(trig0, [(f, c) for f, c in VM_PIN["triggers"]],
                         "VMS1HTH trigger row must be record-independent")
        # The zero-violation sets, stated per kind:
        kinds = collections.Counter(
            k for ks in classified.values() for k in ks)
        self.assertEqual(kinds, collections.Counter(
            {"rate_ne_speed_nth0": 1}))
        # Structural pads (Python-side facts; the C struct does not
        # expose them): COF header pad u16 and AnimData record pad u16.
        raw = Path(self.ad1).read_bytes()
        recs = parse_animdata(raw)
        self.assertTrue(all(r["pad"] == 0 for r in recs),
                        "AnimData record pad nonzero somewhere")
        pad_bad = []
        for name, staged in self.staged1.items():
            b = staged.read_bytes()
            if len(b) >= 28 and struct.unpack_from("<H", b, 26)[0]:
                pad_bad.append(name)
        self.assertEqual(pad_bad, [], "COF header pad nonzero somewhere")

    def test_25_vms1hth_duplicate_variants_pair(self):
        """The nested vm\\cof\\vm\\VMS1HTH.COF copy parses through the C
        harness too; its rate (200) matches the nth0 record and its
        keyframes equal the same events — the duplicate pair is fully
        accounted for from both sides."""
        variant = [p for p in (self.run1 / "sandbox" / "mpq")
                   .rglob("VMS1HTH.COF")]
        self.assertEqual(len(variant), 2)
        primary = self.staged1["VMS1HTH.COF"]
        other = [p for p in variant if p != primary][0]
        self.assertEqual(other.relative_to(self.run1).as_posix(),
                         self.nested_rel)
        self.assertNotEqual(other.read_bytes(), primary.read_bytes(),
                            "expected the two archive copies to differ")
        self.assertEqual(_sha256_file(primary), VM_PIN["standard_sha256"])
        self.assertEqual(_sha256_file(other), VM_PIN["nested_sha256"])
        # C == Python on the nested copy (independent cross-check).
        ve = self.variant_facts["cofs"][0]
        self.assertEqual(ve["name"], "VMS1HTH")
        self.assertIsNone(ve["error"])
        ad_by = collections.defaultdict(list)
        for r in parse_animdata(Path(self.ad1).read_bytes()):
            ad_by[r["name"]].append(r)
        vc = norm_c_entry(ve)
        vp = norm_py_entry(self.nested_rel, parse_cof(other.read_bytes()),
                           ad_by)
        n, bad = cross_check_fields(vc, vp)
        self.assertEqual(bad, [], "nested copy: C-vs-Python mismatch")
        self.assertGreater(n, 300)
        # Pairing: nested rate == nth0 speed; standard rate == nth1.
        self.assertEqual(vc["rate"], vc["join"]["records"][0]["speed"])
        self.assertEqual(
            self.gcc1["entries"]["VMS1HTH"]["rate"],
            self.gcc1["entries"]["VMS1HTH"]["join"]["records"][1]["speed"])
        # Keyframes equal the nth0 events under BOTH copies; the events
        # are identical across the two records.
        self.assertEqual(list(vc["keyframes"]),
                         list(vc["join"]["records"][0]["events"]
                              [:vc["frames"]]))
        self.assertEqual(list(vp["keyframes"]),
                         list(vp["join"]["records"][0]["events"]
                              [:vp["frames"]]))

    # -- trigger-table facts -------------------------------------------

    def test_30_trigger_distribution(self):
        rows = self.gcc1["table"]["rows"]
        hist = collections.Counter(
            t["code"] for r in rows for t in r["triggers"])
        self.assertEqual(dict(hist), CODE_HISTOGRAM)
        zero = [r["name"] for r in rows if not r["triggers"]]
        self.assertEqual(len(zero), ZERO_TRIGGER_ROWS)
        self.assertEqual(len(rows), CORPUS_UNIQUE)   # 18 + 76 = 94
        code3 = sorted(r["name"] for r in rows
                       if any(t["code"] == 3 for t in r["triggers"]))
        self.assertEqual(code3, CODE3_ROWS)
        # Every triggered row exact; at most one trigger frame per row
        # (A1/A2 allowed up to two — a new-mode shape fact).
        for r in rows:
            with self.subTest(name=r["name"]):
                want = [{"frame": f, "code": c}
                        for f, c in TRIGGERED_ROWS.get(r["name"], [])]
                self.assertEqual(r["triggers"], want)
                self.assertLessEqual(len(r["triggers"]), MAX_TRIG_PER_ROW)
        pm = collections.Counter(
            (r["mode"], t["code"]) for r in rows for t in r["triggers"])
        self.assertEqual(dict(pm),
                         {k: v for k, v in PER_MODE_CODE_HIST.items()})
        self.assertEqual(sorted({m for m, _c in PER_MODE_CODE_HIST}),
                         ["S1", "S2", "S3"], "S4 carries no triggers")
        self.assertEqual(dict(collections.Counter(
            m for (m, _code), c in PER_MODE_CODE_HIST.items()
            for _ in range(c))),
            {"S1": 13, "S2": 4, "S3": 1}, "trigger frames per mode")
        # fps formula spot checks + exact frame/cycle ms + ranges.
        for r in rows:
            with self.subTest(name=r["name"]):
                self.assertEqual(r["fps"], r["ad_speed"] * 25 // 256)
                self.assertEqual(r["frame_ms"],
                                 round(256000 / r["ad_speed"], 6))
                self.assertEqual(r["cycle_ms"],
                                 round((256000.0 / r["ad_speed"])
                                       * r["cof_frames"], 6))
        self.assertEqual((min(r["cof_frames"] for r in rows),
                          max(r["cof_frames"] for r in rows)),
                         FRAMES_RANGE)
        self.assertEqual((min(r["ad_speed"] for r in rows),
                          max(r["ad_speed"] for r in rows)),
                         SPEED_RANGE)

    def test_40_sweep_lane_mode_map_merged(self):
        """Merged monster trigger map: this lane's 94 rows + the sweep
        lane's 132 A1/A2 rows = 226 unique files / 211 (token,mode)
        pairs / 120 tokens, zero overlap (names from listings; bytes
        verified in each lane's own suite)."""
        rows = self.gcc1["table"]["rows"]
        self.assertEqual(len(rows), CORPUS_UNIQUE)
        self.assertEqual(CORPUS_UNIQUE + SWEEP_A12_UNIQUE, MERGED_UNIQUE)
        self.assertEqual(CORPUS_PAIRS + SWEEP_A12_PAIRS, MERGED_PAIRS)
        # Cross-lane shape contrast (facts): A1/A2 had 14 triggerless of
        # 132 and up to 2 triggers/row; S1-S4 have 76 of 94 and <= 1.
        self.assertEqual(ZERO_TRIGGER_ROWS, 76)
        self.assertLessEqual(MAX_TRIG_PER_ROW, 2)

    # -- rerun stability ------------------------------------------------

    def test_50_rerun_stability(self):
        s1g, s1c, s2g = (self.gcc1["summary"], self.clang1["summary"],
                         self.gcc2["summary"])
        self.assertEqual(s1g["facts_sha256"], s2g["facts_sha256"],
                         "fresh-run C facts differ (unstable extraction?)")
        self.assertEqual(s1g["table_sha256"], s2g["table_sha256"],
                         "trigger table not rerun-stable")
        self.assertEqual(s1g["animdata_sha256"], ANIMDATA_SHA256)
        self.assertEqual(s2g["animdata_sha256"], ANIMDATA_SHA256)
        self.assertTrue(s1g["tables_equal"] and s2g["tables_equal"]
                        and s1c["tables_equal"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
