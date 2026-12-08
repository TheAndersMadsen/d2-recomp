#!/usr/bin/env python3
"""cof_anim_timeline_test.py — real-COF animation timelines with an
independent C-vs-Python cross-check (wave 44 glm2-cof-anim-timeline).

Prior art: runtime/src/cof.c + cof_test.c (COF parser),
runtime/src/animdata.c + animdata_test.c (ANIMDATA.D2 parser),
docs/reversing/UNIT_ASSETS.md (format + w13 real-data smoke).

Layers, all stdlib-only and deterministic:

  1. Truth tier (never skips): a synthetic COF + ANIMDATA.D2 built in
     Python is parsed by the SHIPPED C parsers (embedded harness compiled
     gcc AND clang, -std=c11 -O2 -Wall -Wextra -Werror) and by an
     independent Python reader written from the format doc. Deep field
     agreement, plus truncate-at-every-byte and garble-every-byte verdict
     sweeps (both sides must accept/reject identically).
  2. Real tier (SKIP with message when the sources are absent): the full
     character-COF corpus staged from priv/game/1.14d/d2char.mpq via
     tools/mpq.py (524 COFs, 5 classes, sandbox under
     build/glm2-cof-anim-timeline/, extracted fresh per run) plus the
     w13-tree copies (build/assets, reflink-copied) as a second
     provenance. For EVERY real file the C facts and the independent
     Python parse must agree on every field before anything is claimed;
     timelines (per token+mode+wclass: layers, per-direction draw-order
     combos, frame durations/rate, events) are built from the Python side
     and checked structurally against the real bytes:
       - every (direction, frame) priority row is a permutation of the
         COF's layer components (the classic D2 draw-order rule),
       - COF anim_rate == AnimData speed, COF frames == AnimData
         frames_per_dir, COF keyframes == AnimData event row,
       - AnimData events beyond frames_per_dir are all zero.
  3. Stability: fresh second run (fresh extraction) + the other compiler
     produce byte-identical C facts and timeline JSON (sha256).

Evidence lands in build/glm2-cof-anim-timeline/run-*/  (agreement.json,
timeline.json, summary.json, extract.log). Docs quote counts, rates and
component orders only — never game bytes (fleet rule 3).

Run:  python3 tests/glm_wave2/cof_anim_timeline_test.py [-v]
"""
import datetime
import hashlib
import json
import shutil
import struct
import subprocess
import unittest
import uuid
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT_BASE = REPO / "build" / "glm2-cof-anim-timeline"
MPQ_TOOL = REPO / "tools" / "mpq.py"
D2CHAR_MPQ = REPO / "priv" / "game" / "1.14d" / "d2char.mpq"
D2DATA_MPQ = REPO / "priv" / "game" / "1.14d" / "d2data.mpq"
W13_TREE = REPO / "build" / "assets"  # w13-unit-assets staging (read-only)

# The staged corpus is pinned by the archive: every character COF in
# d2char.mpq (data\global\CHARS\<tok>\COF\, five classes).
EXPECTED_CORPUS_FILES = 524
CORPUS_MATCH = r"data\\global\\CHARS\\(AM|BA|NE|PA|SO)\\COF\\"
EXTRACT_BUDGET_BYTES = 8_000_000  # actual corpus is ~0.9 MB unpacked

COMPONENT_NAMES = ["HD", "TR", "LG", "RA", "LA", "RH", "LH", "SH",
                   "S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8"]


# ------------------------------------------------------------------ #
# Independent Python readers (written from docs/reversing/            #
# UNIT_ASSETS.md; no code shared with the C parsers).                 #
# ------------------------------------------------------------------ #

class CofError(ValueError):
    """Raised when the independent reader rejects a COF image."""


def parse_cof(buf):
    """Independent COF parse. Returns a dict or raises CofError.

    Accept/reject rules mirror the documented layout: counts must be in
    range (1..16 layers, 1..64 dirs, 1..256 frames), the image must hold
    header + layers + keyframes + the full priority table, and every
    priority byte must be a component id (<= 15)."""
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
    (anim_rate,) = struct.unpack_from("<H", buf, 24)
    (pad,) = struct.unpack_from("<H", buf, 26)
    need = 28 + 9 * layers + frames + dirs * frames * layers
    if len(buf) < need:
        raise CofError("truncated body")
    lay_off = 28
    layers_out = []
    for i in range(layers):
        rec = buf[lay_off + 9 * i: lay_off + 9 * i + 9]
        wc = rec[5:9].split(b"\x00")[0].decode("latin-1")
        layers_out.append({"component": rec[0], "shadow": rec[1],
                           "selectable": rec[2], "override": rec[3],
                           "effect": rec[4], "weapon_class": wc})
    off = lay_off + 9 * layers
    keyframes = list(buf[off:off + frames])
    off += frames
    prio_len = dirs * frames * layers
    priority = list(buf[off:off + prio_len])
    if priority and max(priority) > 15:
        raise CofError("priority byte is not a component id")
    return {"layers": layers, "frames": frames, "dirs": dirs,
            "version": version, "unknown1": unknown1,
            "x_min": x_min, "x_max": x_max, "y_min": y_min, "y_max": y_max,
            "anim_rate": anim_rate, "pad": pad, "layer_records": layers_out,
            "keyframes": keyframes, "priority": priority,
            "prio_len": prio_len}


def parse_animdata(buf):
    """Independent ANIMDATA.D2 walk: 256 buckets, records of
    8B name + u32 frames + u16 speed + u16 pad + 144B events."""
    recs = []
    off = 0
    if len(buf) < 4 * 256:
        raise CofError("animdata truncated")
    for block in range(256):
        (cnt,) = struct.unpack_from("<I", buf, off)
        off += 4
        if cnt > 67:
            raise CofError("bucket record count out of range")
        for idx in range(cnt):
            raw = buf[off:off + 8]
            if len(raw) < 8 or raw[7] != 0:
                raise CofError("animdata name not NUL-terminated")
            name = raw.rstrip(b"\x00").decode("latin-1")
            frames, speed, pad = struct.unpack_from("<IHH", buf, off + 8)
            events = list(buf[off + 16: off + 160])
            off += 160
            recs.append({"name": name, "frames": frames, "speed": speed,
                         "pad": pad, "events": events, "block": block,
                         "index": idx})
    if off != len(buf):
        raise CofError("animdata trailing bytes")
    return recs


# ------------------------------------------------------------------ #
# Timeline builder (runs on the INDEPENDENT Python parse).            #
# ------------------------------------------------------------------ #

def build_timeline(stem, py, ad_recs, provenance, sha256, size):
    """Per token+mode+wclass timeline: layer list, per-direction
    draw-order combo transitions, frame duration model, event frames."""
    name = stem.upper()
    token = name[0:2]
    mode = name[2:4]
    wclass = name[4:7]
    frames, dirs = py["frames"], py["dirs"]
    comps = [COMPONENT_NAMES[l["component"]] for l in py["layer_records"]]

    ad0 = ad_recs[0] if ad_recs else None
    speed = ad0["speed"] if ad0 else py["anim_rate"]
    rate_source = "animdata" if ad0 else "cof_anim_rate"
    fps_whole = speed * 25 // 256          # the game's truncation
    frame_ms = 256000.0 / speed            # exact rational 256000/speed
    cycle_ms = frame_ms * frames

    comp_set = sorted(l["component"] for l in py["layer_records"])
    per_dir = []
    perm_ok = True
    for d in range(dirs):
        transitions = []
        prev = None
        start = 0
        rh_after_tr = None
        for f in range(frames):
            row = py["priority"][d * frames * len(comps) + f * len(comps):
                                 d * frames * len(comps) + (f + 1) * len(comps)]
            if sorted(row) != comp_set:
                perm_ok = False
            order = [COMPONENT_NAMES[c] for c in row]
            if "TR" in order and "RH" in order:
                rh_after_tr = order.index("RH") > order.index("TR")
            if prev is None:
                prev, start = order, f
            elif order != prev:
                transitions.append({"f0": start, "f1": f - 1, "order": prev})
                prev, start = order, f
        if prev is not None:
            transitions.append({"f0": start, "f1": frames - 1, "order": prev})
        per_dir.append({"dir": d, "transitions": transitions,
                        "runs": len(transitions),
                        "rh_after_tr": rh_after_tr})

    kf_nonzero = [f for f, v in enumerate(py["keyframes"]) if v]
    if ad0 is not None:
        ad_nonzero = [f for f, v in enumerate(ad0["events"][:frames]) if v]
        tail_nonzero = any(ad0["events"][frames:])
        events_eq = list(py["keyframes"]) == list(ad0["events"][:frames])
        rate_eq = py["anim_rate"] == ad0["speed"]
        frames_eq = frames == ad0["frames"]
    else:
        ad_nonzero, tail_nonzero = [], False
        events_eq = rate_eq = frames_eq = None

    return {"name": name, "token": token, "mode": mode, "wclass": wclass,
            "provenance": provenance, "sha256": sha256, "size": size,
            "version": py["version"], "unknown1": py["unknown1"],
            "box": [py["x_min"], py["x_max"], py["y_min"], py["y_max"]],
            "frames": frames, "dirs": dirs, "layer_count": len(comps),
            "anim_rate": py["anim_rate"], "pad_zero": py["pad"] == 0,
            "rate_source": rate_source, "speed": speed,
            "fps_whole": fps_whole, "frame_ms": round(frame_ms, 6),
            "cycle_ms": round(cycle_ms, 6),
            "frame_ms_exact": "256000/%u ms" % speed,
            "layers": py["layer_records"],
            "components_cof_order": comps,
            "per_direction": per_dir,
            "events": {"cof_nonzero_frames": kf_nonzero,
                       "animdata_nonzero_frames": ad_nonzero,
                       "cof_eq_animdata": events_eq,
                       "animdata_tail_beyond_frames_nonzero": tail_nonzero,
                       "animdata_records_for_name": len(ad_recs)},
            "checks": {"order_is_permutation": perm_ok,
                       "rate_eq_speed": rate_eq,
                       "frames_eq_animdata": frames_eq,
                       "joined": ad0 is not None}}


# ------------------------------------------------------------------ #
# C harness: parsed facts from the SHIPPED runtime parsers.           #
# ------------------------------------------------------------------ #

HARNESS_C = r"""/* Generated by tests/glm_wave2/cof_anim_timeline_test.py — do not edit.
 * cof_timeline — parse ANIMDATA.D2 + real COF files with the SHIPPED
 * runtime parsers (runtime/src/cof.c, runtime/src/animdata.c) and emit
 * one JSON document of parsed facts for the independent Python
 * cross-check. Paths are emitted as given: pass repo-relative paths so
 * reruns hash identically.
 *
 * Usage: cof_timeline ANIMDATA_D2 OUT_JSON COF [COF...]
 * Exit 0 when the document was written (per-file parse errors are
 * recorded inside it), 2 on usage/IO failure.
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
        fprintf(stderr, "usage: cof_timeline ANIMDATA_D2 OUT_JSON COF [COF...]\n");
        return 2;
    }
    memset(&ad, 0, sizeof ad);
    ad_rc = d2r_animdata_from_file(&ad, argv[1]);
    out = fopen(argv[2], "wb");
    if (out == NULL) { perror(argv[2]); d2r_animdata_free(&ad); return 2; }
    fprintf(out, "{\"tool\":\"cof_timeline\",\"animdata\":{\"rc\":%d,"
                 "\"records\":%u},\"cofs\":[", ad_rc,
            ad_rc == D2R_ANIMDATA_OK ? ad.record_count : 0u);
    for (i = 3; i < argc; i++) {
        const char *path = argv[i];
        d2r_cof cof;
        uint8_t *bytes = NULL;
        size_t blen = 0;
        int rc;
        if (i > 3) fputc(',', out);
        fprintf(out, "{\"path\":");
        jstr(out, path);
        memset(&cof, 0, sizeof cof); /* parse frees the prior state */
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
        fprintf(out, "],\"priority_flat\":[");
        {
            uint32_t k;
            for (k = 0; k < cof.priority_len; k++)
                fprintf(out, "%s%u", k ? "," : "", (unsigned)cof.priority[k]);
        }
        fprintf(out, "]");
        {
            char name[8];
            uint32_t cnt;
            stem_name(path, name);
            cnt = d2r_animdata_count(&ad, name);
            fprintf(out, ",\"animdata\":{\"key\":");
            jstr(out, name);
            fprintf(out, ",\"count\":%u", cnt);
            if (cnt > 0) {
                long idx = d2r_animdata_find(&ad, name, 0);
                fprintf(out, ",\"nth0\":");
                if (idx < 0) fprintf(out, "null");
                else emit_ad_record(out, &ad.records[idx]);
            }
            fprintf(out, "}");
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
    exe = run_dir / ("cof_timeline_" + cc)
    src = run_dir / "cof_timeline.c"
    src.write_text(HARNESS_C)
    cmd = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
           "-I", str(REPO / "runtime/include"),
           "-o", str(exe), str(run_dir / "cof_timeline.c")]
    cmd += [str(REPO / "runtime/src" / (m + ".c")) for m in HARNESS_MODULES]
    proc = _run(cmd)
    if proc.returncode != 0:
        raise AssertionError("%s harness build failed:\n%s%s"
                             % (cc, proc.stdout, proc.stderr))
    return exe


def run_harness(exe, run_dir, ad_rel, out_rel, cof_rels):
    """Run the harness with cwd=run_dir so every path it emits is
    run-dir-relative — the emitted facts JSON is then byte-identical
    across runs (rerun-stability evidence)."""
    proc = subprocess.run([str(exe), str(ad_rel), str(out_rel)]
                          + [str(p) for p in cof_rels],
                          capture_output=True, text=True, timeout=900,
                          cwd=str(run_dir))
    if proc.returncode != 0:
        raise AssertionError("harness failed (%d): %s"
                             % (proc.returncode, proc.stderr[-500:]))
    return json.loads((run_dir / out_rel).read_text())


# ------------------------------------------------------------------ #
# Staging: sandbox under build/glm2-cof-anim-timeline/run-*/sandbox.  #
# ------------------------------------------------------------------ #

def reflink(src, dst):
    """cp --reflink=always (fleet storage rule); plain copy fallback."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    proc = _run(["cp", "--reflink=always", str(src), str(dst)])
    if proc.returncode != 0:
        shutil.copyfile(str(src), str(dst))


def make_run_dir():
    OUT_BASE.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    d = OUT_BASE / ("run-%s-%s" % (stamp, uuid.uuid4().hex[:6]))
    d.mkdir(parents=True, exist_ok=False)
    return d


def stage_animdata(run_dir):
    """AnimData.d2 into the sandbox: reflink from the w13 tree, else
    budget-capped extraction from d2data.mpq. Returns (path, prov)."""
    dst = run_dir / "sandbox" / "animdata.d2"
    w13 = W13_TREE / "data/global/animdata.d2"
    if w13.exists():
        reflink(w13, dst)
        return dst, "w13-tree"
    if D2DATA_MPQ.exists():
        proc = _run(["python3", str(MPQ_TOOL), "extract-subset",
                     str(D2DATA_MPQ), "--match", r"global\\animdata\.d2",
                     "--out", str(run_dir / "sandbox" / "mpq-extra")])
        if proc.returncode != 0:
            raise AssertionError("animdata extraction failed: %s" % proc.stderr)
        (run_dir / "extract_animdata.log").write_text(proc.stdout)
        hits = list((run_dir / "sandbox" / "mpq-extra").rglob("*.d2"))
        if not hits:
            raise AssertionError("animdata.d2 not found in d2data.mpq")
        return hits[0], "d2data.mpq"
    return None, None


def stage_cofs(run_dir):
    """Character COFs into sandbox/mpq via tools/mpq.py (fresh extraction
    per run — the determinism evidence covers extraction too), plus the
    w13-tree copies as a second provenance. Returns [(path, prov)]."""
    out = []
    if D2CHAR_MPQ.exists():
        proc = _run(["python3", str(MPQ_TOOL), "extract-subset",
                     str(D2CHAR_MPQ), "--match", CORPUS_MATCH,
                     "--out", str(run_dir / "sandbox" / "mpq"),
                     "--total-bytes", str(EXTRACT_BUDGET_BYTES),
                     "--max-bytes", "65536"])
        if proc.returncode != 0:
            raise AssertionError("COF extraction failed: %s" % proc.stderr)
        (run_dir / "extract.log").write_text(proc.stdout)
        files = sorted((p for p in (run_dir / "sandbox" / "mpq").rglob("*")
                        if p.suffix.lower() == ".cof"),
                       key=lambda p: p.as_posix().lower())
        n = len(files)
        if n != EXPECTED_CORPUS_FILES:
            raise AssertionError("corpus size %d != pinned %d"
                                 % (n, EXPECTED_CORPUS_FILES))
        out += [(p, "d2char.mpq") for p in files]
    for rel, prov in [("data/global/chars/BA/batnhth.cof", "w13-tree-chars"),
                      ("data/global/chars/BA/bawlhth.cof", "w13-tree-chars"),
                      ("data/global/monsters/FA/fanuhth.cof", "w13-tree-monsters"),
                      ("data/global/monsters/FA/fawlhth.cof", "w13-tree-monsters")]:
        src = W13_TREE / rel
        if src.exists():
            dst = run_dir / "sandbox" / "w13" / Path(rel).name
            reflink(src, dst)
            out.append((dst, prov))
    return out


# ------------------------------------------------------------------ #
# C-vs-Python cross-check                                             #
# ------------------------------------------------------------------ #

def cross_check(c_entry, py):
    """Field-by-field agreement of one COF between the C parse and the
    independent Python parse. Returns (fields_compared, mismatches)."""
    bad = []
    n = 0

    def eq(path, a, b):
        nonlocal n
        n += 1
        if a != b:
            bad.append("%s: C=%r py=%r" % (path, a, b))

    eq("error", c_entry.get("error"), None)
    if c_entry.get("error") is not None:
        return n, bad
    h = c_entry["header"]
    for k in ("layers", "frames", "dirs", "version", "unknown1",
              "x_min", "x_max", "y_min", "y_max", "anim_rate"):
        eq("header." + k, h[k], py[k])
    eq("layer_count", len(c_entry["layers"]), len(py["layer_records"]))
    for i, (cl, pl) in enumerate(zip(c_entry["layers"], py["layer_records"])):
        for k in ("component", "shadow", "selectable", "override",
                  "effect", "weapon_class"):
            eq("layer[%d].%s" % (i, k), cl[k], pl[k])
    kf = c_entry["keyframes"]
    eq("keyframes.len", len(kf), len(py["keyframes"]))
    for f, (cv, pv) in enumerate(zip(kf, py["keyframes"])):
        eq("keyframes[%d]" % f, cv, pv)
    pf = c_entry["priority_flat"]
    eq("priority.len", len(pf), py["prio_len"])
    for i, (cv, pv) in enumerate(zip(pf, py["priority"])):
        eq("priority[%d]" % i, cv, pv)
    return n, bad


def cross_check_animdata(c_entry, ad_recs):
    """AnimData join agreement for one COF (C nth0 vs Python records)."""
    bad = []
    n = 0
    name = c_entry["animdata"]["key"]
    py_recs = [r for r in ad_recs if r["name"] == name]

    def eq(path, a, b):
        nonlocal n
        n += 1
        if a != b:
            bad.append("%s: C=%r py=%r" % (path, a, b))

    eq("animdata.count", c_entry["animdata"]["count"], len(py_recs))
    if c_entry["animdata"].get("nth0") and py_recs:
        c0, p0 = c_entry["animdata"]["nth0"], py_recs[0]
        for k in ("name", "frames", "speed", "block", "index"):
            eq("animdata.nth0." + k, c0[k], p0[k])
        eq("animdata.nth0.events.len", len(c0["events"]), len(p0["events"]))
        for i, (cv, pv) in enumerate(zip(c0["events"], p0["events"])):
            eq("animdata.nth0.events[%d]" % i, cv, pv)
    return n, bad


# ------------------------------------------------------------------ #
# Synthetic truth fixtures (authored bytes only)                      #
# ------------------------------------------------------------------ #

def synth_cof():
    """3 layers (HD TR RH), 5 frames, 4 dirs; priority rows rotate the
    three components so every (dir, frame) row stays a permutation."""
    layers = [
        (0, "HD", 0, 0, 0, 0, b"HTH\x00"),
        (1, "TR", 0, 1, 0, 0, b"\x00\x00\x00\x00"),
        (5, "RH", 1, 0, 0, 0, b"BOW\x00"),
    ]
    frames, dirs = 5, 4
    buf = bytearray(28)
    buf[0], buf[1], buf[2], buf[3] = len(layers), frames, dirs, 20
    struct.pack_into("<I", buf, 4, 0xDEADBEEF)
    struct.pack_into("<iiii", buf, 8, -10, 30, -20, 40)
    struct.pack_into("<H", buf, 24, 200)
    for comp, _nm, sh, sel, ovr, eff, wc in layers:
        rec = bytearray(9)
        rec[0], rec[1], rec[2], rec[3], rec[4] = comp, sh, sel, ovr, eff
        rec[5:9] = wc
        buf += rec
    buf += bytes([0, 0, 7, 0, 9])            # keyframes: triggers on 2, 4
    for d in range(dirs):
        for f in range(frames):
            order = [(0, 1, 5), (1, 5, 0), (5, 0, 1)][(d + f) % 3]
            buf += bytes(order)
    return bytes(buf)


def synth_animdata(names_frames_speed_events):
    """256 buckets; one record per (name, frames, speed, events)."""
    buf = bytearray()
    per_bucket = {}
    for name, fr, sp, ev in names_frames_speed_events:
        per_bucket.setdefault(sum(name.encode()) % 256, []).append(
            (name, fr, sp, ev))
    for b in range(256):
        recs = per_bucket.get(b, [])
        buf += struct.pack("<I", len(recs))
        for name, fr, sp, ev in recs:
            buf += name.encode().ljust(8, b"\x00")
            buf += struct.pack("<IHH", fr, sp, 0)
            e = list(ev) + [0] * (144 - len(ev))
            buf += bytes(e)
    return bytes(buf)


# ------------------------------------------------------------------ #
# Test classes                                                        #
# ------------------------------------------------------------------ #

class TruthModelTest(unittest.TestCase):
    """Authored-fixture tier: the comparison machinery itself, never
    skips, no game content."""

    @classmethod
    def setUpClass(cls):
        cls.rundir = make_run_dir()
        cls.cof = cls.rundir / "XXA1HTH.cof"
        cls.cof.write_bytes(synth_cof())
        cls.ad = cls.rundir / "animdata.d2"
        cls.ad.write_bytes(synth_animdata([
            ("XXA1HTH", 5, 200, [0, 0, 7, 0, 9])]))
        cls.gcc = compile_harness(cls.rundir, "gcc")
        cls.clang = compile_harness(cls.rundir, "clang")

    def check_one(self, exe, extra_cofs=()):
        doc = run_harness(exe, self.rundir, "animdata.d2", "facts.json",
                          ["XXA1HTH.cof", *extra_cofs])
        self.assertEqual(doc["animdata"]["rc"], 0)
        self.assertEqual(doc["animdata"]["records"], 1)
        py = parse_cof(self.cof.read_bytes())
        ad_recs = parse_animdata(self.ad.read_bytes())
        c0 = doc["cofs"][0]
        n, bad = cross_check(c0, py)
        n2, bad2 = cross_check_animdata(c0, ad_recs)
        self.assertEqual(bad + bad2, [], "C-vs-Python field mismatches")
        self.assertGreater(n + n2, 200)
        return doc

    def test_10_harness_both_compilers_agree_with_python(self):
        for cc, exe in (("gcc", self.gcc), ("clang", self.clang)):
            with self.subTest(cc=cc):
                self.check_one(exe)

    def test_20_truncation_sweep_verdicts_match(self):
        raw = self.cof.read_bytes()
        py_need = 28 + 9 * 3 + 5 + 4 * 5 * 3
        for k in range(len(raw)):
            (self.rundir / ("trunc_%03d.cof" % k)).write_bytes(raw[:k])
        doc = run_harness(self.gcc, self.rundir, "animdata.d2", "trunc.json",
                          ["trunc_%03d.cof" % k for k in range(len(raw))])
        self.assertEqual(len(doc["cofs"]), len(raw))
        for k, entry in enumerate(doc["cofs"]):
            rejected = entry["error"] is not None
            with self.subTest(k=k):
                self.assertEqual(rejected, k < py_need,
                                 "trunc %d: C verdict %r" % (k, entry["error"]))
                if not rejected:
                    py = parse_cof(raw[:k])
                    _n, bad = cross_check(entry, py)
                    self.assertEqual(bad, [])

    def test_30_garble_sweep_verdicts_match(self):
        raw = self.cof.read_bytes()
        for k in range(len(raw)):
            g = bytearray(raw)
            g[k] ^= 0xFF
            (self.rundir / ("garble_%03d.cof" % k)).write_bytes(bytes(g))
        doc = run_harness(self.gcc, self.rundir, "animdata.d2", "garble.json",
                          ["garble_%03d.cof" % k for k in range(len(raw))])
        for k, entry in enumerate(doc["cofs"]):
            with self.subTest(k=k):
                g = bytearray(raw)
                g[k] ^= 0xFF
                if entry["error"] is not None:
                    with self.assertRaises(CofError):
                        parse_cof(bytes(g))
                else:
                    py = parse_cof(bytes(g))
                    _n, bad = cross_check(entry, py)
                    self.assertEqual(bad, [])

    def test_40_timeline_shape_on_fixture(self):
        py = parse_cof(synth_cof())
        ad_recs = parse_animdata(self.ad.read_bytes())
        recs = [r for r in ad_recs if r["name"] == "XXA1HTH"]
        tl = build_timeline("XXA1HTH", py, recs, "synthetic", "0" * 64,
                            len(synth_cof()))
        self.assertTrue(tl["checks"]["order_is_permutation"])
        self.assertTrue(tl["checks"]["rate_eq_speed"])
        self.assertTrue(tl["checks"]["frames_eq_animdata"])
        self.assertTrue(tl["checks"]["joined"])
        self.assertEqual(tl["fps_whole"], 200 * 25 // 256)
        self.assertEqual(tl["events"]["cof_nonzero_frames"], [2, 4])
        self.assertEqual(tl["events"]["animdata_nonzero_frames"], [2, 4])
        self.assertEqual(len(tl["per_direction"]), 4)
        # Rotation fixture: orders cycle per frame -> one run per frame.
        for row in tl["per_direction"]:
            self.assertEqual(row["runs"], 5)


def _sha256_file(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def sources_ready():
    if not MPQ_TOOL.exists():
        return False, "tools/mpq.py absent"
    if not D2CHAR_MPQ.exists():
        return False, "priv/game/1.14d/d2char.mpq absent on this checkout"
    ok_ad, _ = stage_probe_animdata()
    if not ok_ad:
        return False, "no AnimData.d2 source (w13 tree nor d2data.mpq)"
    return True, ""


def stage_probe_animdata():
    """Dry check for an AnimData source without staging anything."""
    if (W13_TREE / "data/global/animdata.d2").exists():
        return True, None
    if D2DATA_MPQ.exists():
        return True, None
    return False, None


@unittest.skipUnless(sources_ready()[0],
                     "real sources absent: " + sources_ready()[1])
class RealCofTimelineTest(unittest.TestCase):
    """Real-asset tier: full character corpus through both parsers."""

    @classmethod
    def setUpClass(cls):
        cls.run1 = make_run_dir()
        cls.ad1, _ = stage_animdata(cls.run1)
        cls.cofs1 = stage_cofs(cls.run1)
        cls.gcc1_exe = compile_harness(cls.run1, "gcc")
        cls.clang1_exe = compile_harness(cls.run1, "clang")
        cls.gcc1 = cls._pipeline(cls.run1, cls.gcc1_exe, cls.ad1,
                                 cls.cofs1, "gcc")
        cls.clang1 = cls._pipeline(cls.run1, cls.clang1_exe, cls.ad1,
                                   cls.cofs1, "clang")
        # Fresh second run: fresh extraction, fresh sandbox.
        cls.run2 = make_run_dir()
        cls.ad2, _ = stage_animdata(cls.run2)
        cls.cofs2 = stage_cofs(cls.run2)
        cls.gcc2_exe = compile_harness(cls.run2, "gcc")
        cls.gcc2 = cls._pipeline(cls.run2, cls.gcc2_exe, cls.ad2,
                                 cls.cofs2, "gcc-run2")

    @classmethod
    def _pipeline(cls, run_dir, exe, ad_path, staged, tag):
        """Run the harness over the whole corpus, cross-check against the
        independent Python parse, build timelines, write evidence. All
        harness paths are run-dir-relative so the emitted facts JSON is
        byte-identical across runs."""
        rel = [(p.relative_to(run_dir).as_posix(), prov)
               for p, prov in staged]
        facts = run_harness(exe, run_dir, "sandbox/animdata.d2",
                            "c_facts_%s.json" % tag,
                            [p for p, _ in rel])
        (run_dir / ("c_facts_%s.json" % tag)).write_text(
            json.dumps(facts, sort_keys=True))
        ad_bytes = Path(ad_path).read_bytes()
        ad_recs = parse_animdata(ad_bytes)
        rows = []
        timelines = []
        total_fields = 0
        mismatched = []
        for entry, (relpath, prov) in zip(facts["cofs"], rel):
            stem = Path(relpath).stem.upper()
            fpath = run_dir / relpath
            digest = _sha256_file(fpath)
            try:
                py = parse_cof(fpath.read_bytes())
            except CofError as exc:
                mismatched.append("%s: python rejected (%s), C=%s"
                                  % (relpath, exc, entry["error"]))
                continue
            if entry["error"] is not None:
                mismatched.append("%s: C rejected (%s), python accepted"
                                  % (relpath, entry["error"]))
                continue
            n1, bad1 = cross_check(entry, py)
            n2, bad2 = cross_check_animdata(entry, ad_recs)
            total_fields += n1 + n2
            if bad1 + bad2:
                mismatched.append("%s: %s" % (relpath, bad1 + bad2[:5]))
            name = stem
            ad_for = [r for r in ad_recs if r["name"] == name[:7]]
            timelines.append(build_timeline(name, py, ad_for, prov, digest,
                                            fpath.stat().st_size))
            rows.append({"path": str(relpath), "provenance": prov,
                         "sha256": digest, "fields": n1 + n2,
                         "agree": not (bad1 + bad2)})
        agreement = {"tag": tag, "files": len(rows),
                     "fields_compared": total_fields,
                     "mismatched_files": mismatched,
                     "rows": rows}
        (run_dir / ("agreement_%s.json" % tag)).write_text(
            json.dumps(agreement, sort_keys=True, indent=1))
        timeline = {"animdata": {"records": len(ad_recs),
                                 "sha256": hashlib.sha256(ad_bytes).hexdigest()},
                    "cofs": sorted(
                        timelines,
                        key=lambda t: (t["provenance"], t["name"],
                                       t["sha256"]))}
        tp = run_dir / ("timeline_%s.json" % tag)
        tp.write_text(json.dumps(timeline, sort_keys=True, indent=1))
        summary = {"tag": tag,
                   "facts_sha256": _sha256_file(
                       run_dir / ("c_facts_%s.json" % tag)),
                   "timeline_sha256": _sha256_file(tp),
                   "files": len(rows), "fields": total_fields,
                   "mismatched": len(mismatched)}
        (run_dir / ("summary_%s.json" % tag)).write_text(
            json.dumps(summary, sort_keys=True, indent=1))
        return {"agreement": agreement, "timeline": timeline,
                "summary": summary, "run_dir": run_dir, "tag": tag}

    # -- gates -------------------------------------------------------

    def test_05_corpus_bars(self):
        tl = self.gcc1["timeline"]["cofs"]
        chars = {t["token"] for t in tl if t["provenance"] == "d2char.mpq"}
        self.assertGreaterEqual(len(tl), 8, "need >= 8 real COFs")
        self.assertGreaterEqual(len(chars), 2, "need >= 2 characters")
        self.assertEqual(sorted(chars), ["AM", "BA", "NE", "PA", "SO"])
        for tok in sorted(chars):
            modes = {t["mode"] for t in tl
                     if t["provenance"] == "d2char.mpq" and t["token"] == tok}
            self.assertGreaterEqual(len(modes), 2,
                                    "%s has < 2 modes" % tok)
        provs = {t["provenance"] for t in tl}
        self.assertIn("d2char.mpq", provs)
        self.assertIn("w13-tree-chars", provs)
        self.assertIn("w13-tree-monsters", provs)

    def test_10_full_field_agreement(self):
        ag = self.gcc1["agreement"]
        self.assertEqual(ag["mismatched_files"], [],
                         "C-vs-Python mismatches")
        self.assertEqual(ag["files"], 528)
        self.assertEqual(len(ag["rows"]), ag["files"])
        self.assertTrue(all(r["agree"] for r in ag["rows"]))
        self.assertGreater(ag["fields_compared"], 500_000)

    def test_20_structural_invariants(self):
        for t in self.gcc1["timeline"]["cofs"]:
            with self.subTest(name=t["name"], prov=t["provenance"]):
                self.assertTrue(t["checks"]["order_is_permutation"],
                                "%s: priority row not a layer permutation"
                                % t["name"])
                self.assertGreaterEqual(len(t["per_direction"]), 4,
                                        "need >= 4 direction rows")
                self.assertEqual(len(t["per_direction"]), t["dirs"])
                self.assertTrue(t["pad_zero"], "header pad u16 not zero")
                self.assertEqual(t["version"], 20)

    def test_30_animdata_join(self):
        tl = self.gcc1["timeline"]["cofs"]
        self.assertTrue(all(t["checks"]["joined"] for t in tl),
                        "every real COF joins an AnimData record")
        self.assertTrue(all(t["checks"]["rate_eq_speed"] for t in tl),
                        "COF anim_rate == AnimData speed must hold corpus-wide")
        self.assertTrue(all(t["checks"]["frames_eq_animdata"] for t in tl))
        self.assertTrue(all(not t["events"]["animdata_tail_beyond_frames_nonzero"]
                            for t in tl),
                        "AnimData events beyond frames_per_dir must be zero")
        eq = sum(1 for t in tl if t["events"]["cof_eq_animdata"])
        self.assertEqual(eq, len(tl),
                         "COF keyframes == AnimData event row corpus-wide")

    def test_40_direction_combo_semantics(self):
        """The classic rule: at least one direction draws RH over TR and
        at least one draws it under, on weapon-class COFs that carry both
        components (the front/back layering flip)."""
        flip = noflip = n_a = 0
        for t in self.gcc1["timeline"]["cofs"]:
            if t["provenance"] != "d2char.mpq":
                continue
            vals = {row["rh_after_tr"] for row in t["per_direction"]
                    if row["rh_after_tr"] is not None}
            if not vals:
                n_a += 1
            elif len(vals) > 1:
                flip += 1
            else:
                noflip += 1
        self.assertGreater(flip, 0, "no COF shows the RH/TR draw-order flip")
        self.assertGreater(n_a + flip + noflip, 0)

    def test_50_compiler_and_rerun_stability(self):
        s1g, s1c, s2g = self.gcc1["summary"], self.clang1["summary"], \
            self.gcc2["summary"]
        self.assertEqual(s1g["facts_sha256"], s1c["facts_sha256"],
                         "gcc vs clang C facts differ")
        self.assertEqual(s1g["facts_sha256"], s2g["facts_sha256"],
                         "fresh-run C facts differ (unstable extraction?)")
        self.assertEqual(s1g["timeline_sha256"], s1c["timeline_sha256"])
        self.assertEqual(s1g["timeline_sha256"], s2g["timeline_sha256"],
                         "timeline JSON not rerun-stable")

    def test_60_provenance_duplicates_identical(self):
        """The w13-tree copies must be byte-identical to their d2char.mpq
        twins (same 1.14d data, two extraction paths)."""
        tl = self.gcc1["timeline"]["cofs"]
        by_name = {}
        for t in tl:
            by_name.setdefault(t["name"], []).append(t)
        dups = {k: v for k, v in by_name.items() if len(v) > 1}
        self.assertTrue(dups, "expected the w13 duplicates in the corpus")
        for name, group in dups.items():
            with self.subTest(name=name):
                self.assertEqual(len({g["sha256"] for g in group}), 1,
                                 "%s: provenance copies differ" % name)

    def test_70_directions_distribution_and_timeline_rows(self):
        """Timeline rows for >= 4 directions, corpus-wide facts for the
        doc: direction counts, mode count, frame-count spread."""
        tl = [t for t in self.gcc1["timeline"]["cofs"]
              if t["provenance"] == "d2char.mpq"]
        dirs = sorted({t["dirs"] for t in tl})
        modes = {(t["token"], t["mode"]) for t in tl}
        self.assertEqual(dirs, [16])
        self.assertGreaterEqual(len(modes), 40)
        for t in tl[:8]:
            with self.subTest(name=t["name"]):
                self.assertGreaterEqual(len(t["per_direction"]), 4)


if __name__ == "__main__":
    unittest.main(verbosity=2)
