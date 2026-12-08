#!/usr/bin/env python3
"""animdata_consumer_difftest_test.py — the AnimData consumer chain in the
1.14d Game.exe differential corpus (wave 44 glm2-animdata-consumer-difftest,
bench #37).

Takes the NTH_SEMANTICS_RE lane's PROPOSAL 3: the pinned consumer chain —
lookup 0x66a8f0, duration gate 0x62a710, wrapper 0x66a9b0, query 0x66aa80,
plus the rest of the closed chain (loader 0x66a770, getter 0x611d20,
speed writer 0x66aa20, unit cache 0x620f00, monstats precompute 0x650f00,
Units.cpp apply 0x623f50) — into the module-agnostic differential harness
(docs/reversing/DIFFTEST.md recipe; STORM_MODULE_DIFFTEST.md /
D2GAME_MODULE_DIFFTEST.md pattern). 22 new Game.exe rows (`animdata-w1`),
disjoint from every landed corpus entry; 4 seeds each, seeds 0-3,
--prefix 20001, no cache, jobs 3.

Data-driven tier: the harness's `--cases` mem overlays + `--stub` pins put
a REAL AnimData table image — built with the landed parser conventions
(runtime/src/animdata.c layout, game-loader table shape from
NTH_SEMANTICS_RE.md: 4-byte header, 256 bucket pointers, 160-byte records
verbatim from data\\global\\AnimData.d2, default record at table+0x404) —
into lazily mapped pages so the oracle consumes real table bytes.

Layers, all stdlib-only and deterministic:
  1. Selection + semantics tier (never skips): the selection recipe
     re-derived on synthetic census data; the duration-gate and
     first-trigger mirrors; the table-image builder on an authored
     fixture; doc pins.
  2. Lane artifacts (SKIP when build/glm2-animdata-consumer-difftest/ is
     absent): sandbox identity, selection == recipe on the REAL census,
     disjointness from all landed Game.exe corpora, prepared jsonl,
     corpus verdicts (22/22 x3 reruns), op-type coverage, the 784->806
     combined delta, data-driven run reports (stub pins, cases hashes,
     all-pass), fixtures == re-emitted bytes.
  3. Real tier (SKIP when AnimData.d2 is absent): the builder's table
     image over the real 411,104-byte file vs the SHIPPED parser
     (runtime/src/animdata.c, gcc AND clang): record identity, first-match
     picks, default record, trigger scan.

Emit mode (regenerates the data-driven fixtures; used at authoring time,
re-checked by the tests):  python3 tests/glm_wave2/
animdata_consumer_difftest_test.py --emit-fixtures <dir>
"""
from __future__ import annotations

import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "tools", "recomp", "difftest"))
import state as difftest_state  # STACK_TOP pin  # noqa: E402

BUILD = os.path.join(REPO, "build", "glm2-animdata-consumer-difftest")
PRIV_GAME = os.path.join(REPO, "priv", "game", "1.14d", "Game.exe")
ANIMDATA_D2 = os.path.join(BUILD, "AnimData.D2")
ANIMDATA_SHA = "61aa9cd015e470b83ec00aecb4cb5ba8e4c771246cf36d96980edb672d30d658"
GAME_SHA = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
DOC = os.path.join(REPO, "docs", "fleet", "ANIMDATA_CONSUMER_DIFFTEST.md")
COMBINED_BEFORE = 784          # d2game-widen2 roll-up (D2GAME_MODULE_DIFFTEST.md)

# Pinned 1.14d Game.exe facts (NTH_SEMANTICS_RE.md + this lane's ABI read).
LOOKUP = 0x66A8F0              # name in EBX (uppercased in place), record ptr out
GATE = 0x62A710                # (unit, type) stack args; type must be 4
WRAPPER = 0x66A9B0             # compose + find; default record on miss
QUERY = 0x66AA80               # (name, frames*, speed*, trig*); 1 hit / 0 miss
GETTER = 0x611D20              # returns the table global
STRLEN = 0x6C9A38              # CRT strlen (fatal gate: > 8 -> AnimTbls 217/218)
SPEED_WRITER = 0x66AA20
LOADER = 0x66A770
UNIT_CACHE = 0x620F00
MONSTATS_PRE = 0x650F00
UNITS_APPLY = 0x623F50
TABLE_SIZE = 0x4A4             # 4 + 256*4 + 160
DEFAULT_OFF = 0x404
DEFAULT_FRAMES = 0x800
DEFAULT_SPEED = 0x100
RECORD_STRIDE = 160
EVENT_COUNT = 144              # trigger scan cap (0x90)
STAT_SPEED = 0x5D              # stat 93 via 0x625500
STAT_CLASS = 0x44              # stat 68 via 0x625480
GATE_MISS = 45                 # 0x2d on query miss
GATE_STAT_BONUS = 100          # + 0x64

# ---- data-driven layout (lazily mapped pages, outside the PE image) -------
TABLE_VA = 0x0C000000          # header page: table + default record
BUCK_VA = 0x0C001000           # bucket areas, 16-byte aligned, bucket order
NAME_VA = 0x0C100000
OUT_VA = 0x0C200000
UNIT_VA = 0x0C300000
TYPE_VA = 0x0C300800
STACK_NAME_VA = 0x0FFEFFF0     # 0x66a9b0's composed-name buffer [ebp-0xc]
STUB_STRLEN = 8                # passes both `cmp eax,8 / ja` fatal gates

# ---- selection recipe (frozen pre-run; mirrors selection.json) ------------
PINNED_CHAIN = [LOOKUP, GATE, WRAPPER, QUERY, SPEED_WRITER, GETTER,
                LOADER, UNIT_CACHE, MONSTATS_PRE, UNITS_APPLY]
WINDOWS = [(0x66A600, 0x66B000), (0x62A400, 0x62B000),
           (0x611C00, 0x611E00)]
ADJACENT_COUNT = 12
MAX_INSNS = 400
PRIOR_SETS = [  # every landed Game.exe corpus selection (read-only)
    ("glm2-gameexe-corpus", "gameexe_entries.txt"),
    ("glm2-gameexe-widen", "all_entries.txt"),
    ("glm2-gameexe-widen2", "all_entries.txt"),
    ("glm2-gameexe-widen3", "all_entries.txt"),
    ("glm2-gameexe-widen4", "all_entries.txt"),
    ("glm2-gameexe-float", "float_entries.txt"),
    ("glm2-difftest-round5", "all_entries.txt"),
    ("glm2-difftest-round6", "all_entries.txt"),
]


# ---------------------------------------------------------------- readers --

def animdata_hash(name: str) -> int:
    return sum(name.upper().encode("ascii")) & 0xFF


def parse_animdata(data: bytes):
    """Independent reader (from the d2r/animdata.h doc, no shared code)."""
    off, records = 0, []
    for block in range(256):
        (n,) = struct.unpack_from("<I", data, off)
        off += 4
        for _ in range(n):
            raw = data[off:off + RECORD_STRIDE]
            name = raw[:8].split(b"\0")[0].decode("ascii")
            frames, speed, pad = struct.unpack_from("<IHH", raw, 8)
            records.append(dict(name=name, block=block, frames=frames,
                                speed=speed, pad=pad,
                                events=raw[16:], raw=raw))
            off += RECORD_STRIDE
    assert off == len(data)
    return records


def game_rule_find(records, name: str):
    """0x66a8f0's rule: hash the uppercased name, walk the bucket in file
    order, FIRST record whose first 8 bytes equal the query's 8-byte key."""
    key = name.upper().encode("ascii")[:8].ljust(8, b"\0")
    for rec in records:
        if rec["block"] != animdata_hash(name):
            continue
        if rec["raw"][:8] == key:
            return rec
    return None


def query_trigger(frames: int, events: bytes) -> int:
    """0x66aa80's first-trigger scan: first nonzero events byte below
    min(frames, 0x90); the cap itself when the prefix is all zero."""
    cap = min(frames, EVENT_COUNT)
    for i in range(cap):
        if events[i]:
            return i
    return cap


def duration_gate(frames: int, speed: int, stat93: int, stat68: int) -> int:
    """0x62a710's tail: (256*frames) / (((stat93+100+stat68)*speed)/100),
    both divisions truncating (positive domain asserted)."""
    assert min(frames, speed, stat93, stat68) >= 0
    divisor = ((stat93 + GATE_STAT_BONUS + stat68) * speed) // 100
    assert divisor > 0
    return (256 * frames) // divisor


# ----------------------------------------------------------- table builder --

def build_table_image(records):
    """The game-loader table shape (NTH_SEMANTICS_RE.md): 4-byte raw ptr,
    256 bucket pointers, default record at +0x404; bucket areas hold the
    REAL on-disk 160-byte records verbatim, in file order per bucket."""
    header = bytearray(TABLE_SIZE)
    struct.pack_into("<II", header, DEFAULT_OFF + 8,
                     DEFAULT_FRAMES, DEFAULT_SPEED)
    blobs, off = [], 0
    for b in range(256):
        recs = [r for r in records if r["block"] == b]
        blob = struct.pack("<I", len(recs)) + b"".join(r["raw"] for r in recs)
        va = BUCK_VA + off
        blobs.append((va, blob))
        struct.pack_into("<I", header, 4 + 4 * b, va)
        off += (len(blob) + 15) & ~15
    return [(TABLE_VA, bytes(header))] + blobs


def page_overlays(image):
    """Split the image into per-page mem overlays (an override never
    crosses a 0x1000 boundary — state.SeedState.page drops the tail)."""
    mem = {}
    for va, blob in image:
        while blob:
            page_end = (va & ~0xFFF) + 0x1000
            n = min(len(blob), page_end - va)
            mem[va] = blob[:n].hex()
            va += n
            blob = blob[n:]
    return mem


def record_va(records, want):
    """The VA a record occupies in the built image (its bucket-area slot)."""
    global RECORD_VA_CACHE
    key = id(records), want["raw"][:8], want["raw"][:16]
    if key in RECORD_VA_CACHE:
        return RECORD_VA_CACHE[key]
    for va, blob in build_table_image(records):
        if va == TABLE_VA:
            continue                      # header page: no records
        n, = struct.unpack_from("<I", blob, 0)
        for i in range(n):
            off = 4 + i * RECORD_STRIDE
            if blob[off:off + RECORD_STRIDE] == want["raw"]:
                RECORD_VA_CACHE[key] = va + off
                return va + off
    raise AssertionError("record not in image")


RECORD_VA_CACHE = {}


# ------------------------------------------------------------ case design --

def pick_unique_record(records):
    """Deterministic probe: first globally-unique name in file order."""
    for rec in records:
        if sum(1 for r in records if r["name"] == rec["name"]) == 1:
            return rec
    raise AssertionError("no unique name")


MISS_NAME = "ZZZZZZZ"


def table_mem():
    # string keys everywhere (cases json sorts keys)
    return {hex(va): hx for va, hx in page_overlays(
        build_table_image(REAL_RECORDS)).items()}


def lookup_cases():
    mem = table_mem()
    uniq = pick_unique_record(REAL_RECORDS)
    cases, preds = [], []
    for tag, name in (("dup-first-match", "VMA1HTH"),
                      ("unique-hit", uniq["name"]),
                      ("lowercase-uppercased-in-place", uniq["name"].lower())):
        cases.append({"regs": {"EBX": hex(NAME_VA)},
                      "mem": dict(mem, **{hex(NAME_VA): name.encode().hex()})})
        hit = game_rule_find(REAL_RECORDS, name)
        preds.append(dict(case=tag, name=name, hit=hit is not None,
                          record_gi=REAL_RECORDS.index(hit) if hit else None,
                          record_va=record_va(REAL_RECORDS, hit)
                          if hit else None,
                          frames=hit["frames"] if hit else None,
                          speed=hit["speed"] if hit else None))
    assert game_rule_find(REAL_RECORDS, MISS_NAME) is None
    cases.append({"regs": {"EBX": hex(NAME_VA)},
                  "mem": dict(mem, **{hex(NAME_VA): MISS_NAME.encode().hex()})})
    preds.append(dict(case="miss", name=MISS_NAME, hit=False, record_gi=None,
                      record_va=None, frames=None, speed=None))
    return cases, preds


def query_cases():
    """One case per run (the lookup stub pin picks hit vs miss)."""
    mem = table_mem()
    base = {"args": [hex(NAME_VA), hex(OUT_VA), hex(OUT_VA + 4),
                     hex(OUT_VA + 8)]}
    uniq = pick_unique_record(REAL_RECORDS)
    hit = {"name": "VMA1HTH", "regs": {}, "args": base["args"],
           "mem": dict(mem, **{hex(NAME_VA): b"VMA1HTH".hex()})}
    rec = game_rule_find(REAL_RECORDS, "VMA1HTH")
    hit_pred = dict(case="hit-first-match", name="VMA1HTH", hit=True,
                    frames=rec["frames"], speed=rec["speed"],
                    trigger=query_trigger(rec["frames"], rec["events"]),
                    record_va=record_va(REAL_RECORDS, rec))
    miss = dict(hit, case="miss-defaults", name=MISS_NAME,
                mem=dict(mem, **{hex(NAME_VA): MISS_NAME.encode().hex()}))
    miss_pred = dict(case="miss-defaults", name=MISS_NAME, hit=False,
                     frames=DEFAULT_FRAMES, speed=DEFAULT_SPEED,
                     trigger=DEFAULT_FRAMES, record_va=None)
    return ([dict(hit)], [hit_pred]), ([dict(miss)], [miss_pred]), \
        dict(unique_name=uniq["name"])


def gate_cases():
    mem = table_mem()
    unit = dict(mem, **{hex(UNIT_VA): bytes(0x80).hex()})
    ok = {"args": [hex(UNIT_VA), hex(TYPE_VA)],
          "mem": dict(unit, **{hex(TYPE_VA): struct.pack("<I", 4).hex()})}
    badtype = {"args": [hex(UNIT_VA), hex(TYPE_VA)],
               "mem": dict(unit, **{hex(TYPE_VA): struct.pack("<I", 5).hex()})}
    other = {"args": [hex(UNIT_VA), hex(TYPE_VA)],
             "mem": dict(mem, **{
                 hex(UNIT_VA): bytes(range(0x80)).hex(),
                 hex(TYPE_VA): struct.pack("<I", 4).hex()})}
    # NOTE: a null-unit case would loop forever here — the stubbed fatal
    # helper returns, so the 0x151f assert re-fires on the fall-through
    # (10003 pinned-callee calls, budget cut). Under the isolated-body
    # policy only the type assert terminates; both remaining paths return
    # the miss constant into the caller.
    preds = [dict(case="query-miss-returns-45", expect="ret", eax=GATE_MISS),
             dict(case="type-not-4-fatal-falls-through",
                  expect="ret", eax=GATE_MISS,
                  note="the stubbed fatal helper returns; the body proceeds "
                       "to the same miss return (call log differs)")]
    return [ok, badtype, other], preds


def wrapper_cases():
    mem = table_mem()
    name_mem = dict(mem, **{hex(STACK_NAME_VA): b"VMA1HTH".hex()})
    case = {"args": [hex(NAME_VA), hex(NAME_VA + 0x10), hex(NAME_VA + 0x20)],
            "mem": dict(name_mem,
                        **{hex(NAME_VA): b"VAL\0\0".hex(),
                           hex(NAME_VA + 0x10): b"A1\0\0".hex(),
                           hex(NAME_VA + 0x20): b"HTH\0\0".hex()})}
    preds = dict(name_buffer_va=hex(STACK_NAME_VA),
                 frame_assert="[ebp-0xc] == STACK_TOP-0x10",
                 lookup_stub="out-of-body: pinned to its documented miss "
                             "(0) or nth0 record VA per run")
    return [case], preds


# --------------------------------------------------------------- emit mode --

def emit_fixtures(out_dir: str) -> None:
    """Write the data-driven fixtures (cases jsons, predictions, manifest).
    Deterministic; the artifacts tests re-emit and compare bytes."""
    os.makedirs(out_dir, exist_ok=True)
    manifest = {"table_image": {}, "runs": {}}
    image = build_table_image(REAL_RECORDS)
    table_bin = b"".join(blob for _va, blob in image)
    manifest["table_image"] = {
        "sha256": hashlib.sha256(table_bin).hexdigest(),
        "bytes": len(table_bin), "table_va": hex(TABLE_VA),
        "bucket_va": hex(BUCK_VA), "records": len(REAL_RECORDS)}
    with open(os.path.join(out_dir, "table_image.bin"), "wb") as fh:
        fh.write(table_bin)

    lookup_cases_v, lookup_preds = lookup_cases()
    (hit_cases, hit_pred), (miss_cases, miss_pred), choices = query_cases()
    gate_cases_v, gate_preds = gate_cases()
    wrapper_cases_v, wrapper_preds = wrapper_cases()
    rec = game_rule_find(REAL_RECORDS, "VMA1HTH")
    vma_va = record_va(REAL_RECORDS, rec)

    runs = {
        "dd-66a8f0": dict(
            funcs=[hex(LOOKUP)], seeds=4, cases=lookup_cases_v,
            stubs=[hex(GETTER) + "=" + hex(TABLE_VA),
                   hex(STRLEN) + "=" + str(STUB_STRLEN)],
            predictions={"kind": "lookup", "rows": lookup_preds}),
        "dd-66aa80-hit": dict(
            funcs=[hex(QUERY)], seeds=4, cases=hit_cases,
            stubs=[hex(LOOKUP) + "=" + hex(vma_va),
                   hex(GETTER) + "=" + hex(TABLE_VA)],
            predictions={"kind": "query", "rows": hit_pred}),
        "dd-66aa80-miss": dict(
            funcs=[hex(QUERY)], seeds=4, cases=miss_cases,
            stubs=[hex(LOOKUP) + "=0", hex(GETTER) + "=" + hex(TABLE_VA)],
            predictions={"kind": "query", "rows": miss_pred}),
        "dd-62a710": dict(
            funcs=[hex(GATE)], seeds=4, cases=gate_cases_v,
            stubs=[hex(QUERY) + "=0", "0x629bb0=1",
                   hex(0x625500) + "=10", hex(0x625480) + "=20"],
            predictions={"kind": "gate", "rows": gate_preds}),
        "dd-66a9b0-miss": dict(
            funcs=[hex(WRAPPER)], seeds=2, cases=wrapper_cases_v,
            stubs=[hex(LOOKUP) + "=0", hex(GETTER) + "=" + hex(TABLE_VA),
                   hex(STRLEN) + "=" + str(STUB_STRLEN),
                   "0x64f5b0=1", "0x681a48=0"],
            predictions={"kind": "wrapper", "rows": wrapper_preds}),
    }
    for run, spec in runs.items():
        cases = spec.pop("cases")
        preds = spec.pop("predictions")
        path = os.path.join(out_dir, run + "_cases.json")
        doc = json.dumps({"cases": cases}, indent=1, sort_keys=True)
        with open(path, "w") as fh:
            fh.write(doc)
        spec["cases_sha256"] = hashlib.sha256(doc.encode()).hexdigest()
        spec["n_cases"] = len(cases)
        manifest["runs"][run] = dict(spec, predictions=preds)
    with open(os.path.join(out_dir, "manifest.json"), "w") as fh:
        json.dump(manifest, fh, indent=1, sort_keys=True)
    print("emitted %d runs -> %s" % (len(runs), out_dir))


# ----------------------------------------------------------- selection ------

def cfn(entry, insns, leaf=True, thunk=False, float_insn=0,
        computed_jump=False):
    return {"name": "FUN_%08x" % entry, "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": computed_jump, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def pick_adjacent(census, priors):
    """The recipe's adjacent stratum: the ADJACENT_COUNT smallest census
    functions by (insns, entry) inside the chain windows, minus the pinned
    chain and all landed priors, under the census gates."""
    pool = [(f["insns"], f["entry"]) for f in census
            if any(lo <= f["entry"] < hi for lo, hi in WINDOWS)
            and f["entry"] not in PINNED_CHAIN and f["entry"] not in priors
            and not f["thunk"] and not f["computed_jump"]
            and f["insns"] <= MAX_INSNS and not f["float_insn"]]
    return [e for _insns, e in sorted(pool)[:ADJACENT_COUNT]]


def hexset(path):
    with open(path) as fh:
        return {int(x, 16) for x in fh.read().split()}


def load_census():
    with open(os.path.join(REPO, "build", "glm2-gameexe-corpus",
                           "gameexe_census.json")) as fh:
        return json.load(fh)["functions"]


def load_report(name):
    path = os.path.join(BUILD, name, "report.json")
    if not os.path.exists(path):
        return None
    with open(path) as fh:
        return json.load(fh)


def seed_snapshot(doc):
    return {f["entry"]: (f["verdict"],
                         tuple(sorted((k, v["outcome"])
                                      for k, v in f["seeds"].items())))
            for f in doc["functions"]}


# ------------------------------------------------------------ C harness ----

HARNESS_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "d2r/animdata.h"

/* Reads the real AnimData.d2 plus a name list; prints the SHIPPED parser's
 * view: hash, global nth0 index, frames/speed and the first-trigger scan
 * (0x66aa80 semantics) for each name, plus the default record. */
static unsigned trig(const d2r_animdata *ad, long i) {
    uint32_t frames = ad->records[i].frames_per_dir;
    for (uint32_t k = 0; k < frames && k < 144u; k++)
        if (ad->records[i].events[k]) return k;
    return frames < 144u ? frames : 144u;
}

int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: %s animdata names\n", argv[0]); return 2; }
    d2r_animdata ad;
    int rc = d2r_animdata_from_file(&ad, argv[1]);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "parse failed: %s\n", d2r_animdata_errstr(rc));
        return 1;
    }
    FILE *f = fopen(argv[2], "r");
    if (!f) { fprintf(stderr, "names file\n"); return 1; }
    char line[64];
    printf("[");
    int first = 1;
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if (!n) continue;
        long i0 = d2r_animdata_find(&ad, line, 0);
        unsigned h = 0, s = 0, t = 0;
        if (i0 >= 0) {
            h = ad.records[i0].frames_per_dir;
            s = ad.records[i0].speed;
            t = trig(&ad, i0);
        }
        printf("%s{\"name\":\"%s\",\"hash\":%u,\"find0\":%ld,"
               "\"frames0\":%u,\"speed0\":%u,\"trigger0\":%u}",
               first ? "" : ",", line, (unsigned)d2r_animdata_hash(line),
               i0, h, s, t);
        first = 0;
    }
    printf("]\n");
    d2r_animdata_free(&ad);
    return 0;
}
"""


def run_c_harness(run_dir, ad_path, names_path, cc):
    src = os.path.join(run_dir, "animdata_consumer_harness.c")
    exe = os.path.join(run_dir, "harness_" + cc)
    with open(src, "w") as fh:
        fh.write(HARNESS_C)
    subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I" + os.path.join(REPO, "runtime", "include"),
                    "-o", exe, src,
                    os.path.join(REPO, "runtime", "src", "animdata.c")],
                   check=True, capture_output=True)
    out = subprocess.run([exe, ad_path, names_path], check=True,
                         capture_output=True)
    return json.loads(out.stdout.decode())


# ------------------------------------------------------------ fixtures -----

REAL_RECORDS = []
if os.path.exists(ANIMDATA_D2):
    with open(ANIMDATA_D2, "rb") as _fh:
        REAL_BLOB = _fh.read()
    if len(REAL_BLOB) == 411104:
        REAL_RECORDS = parse_animdata(REAL_BLOB)
STACK_TOP = difftest_state.STACK_TOP
assert STACK_NAME_VA == STACK_TOP - 0x10


# ---------------------------------------------------------------- tests ----

class SelectionRecipe(unittest.TestCase):
    """The frozen recipe, re-derived on synthetic census data (never skips)."""

    @staticmethod
    def _world():
        fns = []
        for i in range(40):                    # in-window bodies
            fns.append(cfn(0x66A700 + 0x30 * i, 3 + 4 * i,
                           leaf=i % 3 == 0))
        for i in range(20):                    # gate window
            fns.append(cfn(0x62A500 + 0x30 * i, 5 + 3 * i))
        fns.append(cfn(0x66A8F0, 70))          # the pinned chain itself
        fns.append(cfn(0x62A710, 108, leaf=False))
        for i in range(30):                    # outside every window
            fns.append(cfn(0x500000 + 0x40 * i, 10 + 5 * i))
        fns.append(cfn(0x66A720, 50, thunk=True))
        fns.append(cfn(0x66A750, 50, computed_jump=True))
        fns.append(cfn(0x66A780, 50, float_insn=2))
        fns.append(cfn(0x66A7B0, MAX_INSNS + 10))
        return {f["entry"]: f for f in fns}

    def test_10_pinned_chain_always_taken(self):
        cen = self._world()
        adj = pick_adjacent(list(cen.values()), priors=set())
        self.assertNotIn(LOOKUP, adj)
        self.assertNotIn(GATE, adj)
        self.assertEqual(len(adj), ADJACENT_COUNT)
        for e in adj:                          # gates hold
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["computed_jump"])
            self.assertFalse(f["float_insn"])
            self.assertLessEqual(f["insns"], MAX_INSNS)
            self.assertTrue(any(lo <= e < hi for lo, hi in WINDOWS))

    def test_20_priors_never_return_and_deterministic(self):
        cen = self._world()
        priors = {0x66A700 + 0x30 * i for i in range(0, 10, 2)}
        a = pick_adjacent(list(cen.values()), priors)
        self.assertFalse(set(a) & priors)
        self.assertEqual(a, pick_adjacent(list(cen.values()), priors))

    def test_30_smallest_first_by_insns_then_entry(self):
        cen = self._world()
        adj = pick_adjacent(list(cen.values()), priors=set())
        sized = sorted((cen[e]["insns"], e) for e in adj)
        pool = sorted((f["insns"], f["entry"]) for f in cen.values()
                      if any(lo <= f["entry"] < hi for lo, hi in WINDOWS)
                      and f["entry"] not in PINNED_CHAIN
                      and not f["thunk"] and not f["computed_jump"]
                      and not f["float_insn"]
                      and f["insns"] <= MAX_INSNS)
        self.assertEqual(sized, pool[:ADJACENT_COUNT])


class SemanticsMirrors(unittest.TestCase):
    """Formula + rule + builder mirrors (never skips)."""

    def test_10_duration_gate_formula(self):
        # the NTH_SEMANTICS_RE pinned shape: divisor = ((93+100+68)*speed)/100
        self.assertEqual(duration_gate(17, 256, 10, 20),
                         (256 * 17) // (((10 + 100 + 20) * 256) // 100))
        # the default record on a default-stat unit: 256*2048/((0+100+0)*256/100)
        self.assertEqual(duration_gate(DEFAULT_FRAMES, DEFAULT_SPEED, 0, 0),
                         (256 * DEFAULT_FRAMES) // 256)
        # trailer dropped (integer division), miss constant is 45
        self.assertEqual(duration_gate(7, 100, 0, 0), 256 * 7 // 100)
        self.assertEqual(GATE_MISS, 45)
        self.assertEqual(STAT_SPEED, 93)
        self.assertEqual(STAT_CLASS, 68)

    def test_20_trigger_scan_cap(self):
        ev = bytearray(EVENT_COUNT)
        self.assertEqual(query_trigger(0x800, bytes(ev)), EVENT_COUNT)
        self.assertEqual(query_trigger(10, bytes(ev)), 10)     # cap = frames
        self.assertEqual(query_trigger(0, bytes(ev)), 0)
        ev[143] = 7
        self.assertEqual(query_trigger(0x800, bytes(ev)), 143)
        ev2 = bytearray(EVENT_COUNT)
        ev2[3] = 9
        self.assertEqual(query_trigger(0x800, bytes(ev2)), 3)

    def test_30_table_builder_layout(self):
        def rec(name, block, frames, speed):
            raw = (name.encode().ljust(8, b"\0") +
                   struct.pack("<IHH", frames, speed, 0) + bytes(EVENT_COUNT))
            return dict(name=name, block=block, frames=frames, speed=speed,
                        pad=0, events=raw[16:], raw=raw)
        recs = [rec("AAA\0\0", 0x41, 4, 200), rec("AAB\0\0", 0x41, 6, 100)]
        image = build_table_image(recs)
        header = dict(image)[TABLE_VA]
        self.assertEqual(len(header), TABLE_SIZE)
        b0, b1 = struct.unpack_from("<II", header, 4 + 4 * 0x41)
        # areas are 16-byte aligned, so area stride rounds 4+2*160 up
        self.assertEqual(b1 - b0, (4 + 2 * RECORD_STRIDE + 15) & ~15)
        n, = struct.unpack_from("<I", dict(image)[b0], 0)
        self.assertEqual(n, 2)
        self.assertEqual(dict(image)[b0][4:4 + 8], b"AAA" + bytes(5))
        # default record at +0x404: zero name, frames 0x800, speed 0x100
        self.assertEqual(header[DEFAULT_OFF:DEFAULT_OFF + 8], bytes(8))
        self.assertEqual(struct.unpack_from("<II", header, DEFAULT_OFF + 8),
                         (DEFAULT_FRAMES, DEFAULT_SPEED))
        self.assertEqual(header[DEFAULT_OFF + 16:], bytes(144))
        # bucket pointers are the ONLY thing at 4+4b for untouched buckets
        for b in (0, 0x0FE):
            va, = struct.unpack_from("<I", header, 4 + 4 * b)
            self.assertEqual(struct.unpack_from("<I", dict(image)[va], 0)[0], 0)

    def test_40_page_overlays_never_cross_pages(self):
        image = [(0x0C001FF0, bytes(0x20))]    # would cross without splitting
        mem = page_overlays(image)
        self.assertEqual(sorted(mem), [0x0C001FF0, 0x0C002000])
        self.assertEqual(len(mem[0x0C001FF0]) // 2, 0x1000 - 0xFF0)

    def test_50_stack_pin_sits_at_the_wrapper_name_buffer(self):
        # 0x66a9b0: push ebp; mov ebp,esp; sub esp,0x10 -> [ebp-0xc] = TOP-0x10
        self.assertEqual(STACK_NAME_VA, STACK_TOP - 0x10)


class DocPins(unittest.TestCase):
    """Doc-drift guard: every chain address exactly once in the lane doc."""

    def test_10_addresses_exactly_once_and_short(self):
        with open(DOC) as fh:
            text = fh.read()
        for addr in (LOOKUP, GATE, WRAPPER, QUERY, SPEED_WRITER, GETTER,
                     LOADER, UNIT_CACHE, MONSTATS_PRE, UNITS_APPLY):
            hexs = "0x%06x" % addr
            self.assertEqual(text.count(hexs), 1,
                             "%s not exactly once in %s" % (hexs, DOC))
        self.assertLessEqual(len(text.splitlines()), 70)


@unittest.skipUnless(os.path.isdir(BUILD), "lane build tree absent")
class LaneArtifacts(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when the run is absent."""

    @classmethod
    def setUpClass(cls):
        cls.sel = None
        p = os.path.join(BUILD, "selection.json")
        if os.path.exists(p):
            with open(p) as fh:
                cls.sel = json.load(fh)
        cls.reports = {w: load_report("ad-run%d" % w) for w in (1, 2, 3)}

    def test_10_sandbox_identity(self):
        sandbox = os.path.join(BUILD, "sandbox", "Game.exe")
        for path in (sandbox, PRIV_GAME):
            with open(path, "rb") as fh:
                self.assertEqual(hashlib.sha256(fh.read()).hexdigest(),
                                 GAME_SHA, path)

    def test_20_selection_matches_recipe_on_real_census(self):
        census = load_census()
        by = {f["entry"]: f for f in census}
        priors = set()
        for d, f in PRIOR_SETS:
            priors |= hexset(os.path.join(REPO, "build", d, f))
        with open(os.path.join(BUILD, "all_entries.txt")) as fh:
            sel = [int(x, 16) for x in fh.read().split()]
        pinned = [e for e in sel if e in PINNED_CHAIN]
        adjacent = [e for e in sel if e not in PINNED_CHAIN]
        self.assertEqual(sorted(pinned), sorted(PINNED_CHAIN))
        # the file is address-sorted; the recipe defines the SET (insns,
        # entry)-ordered
        self.assertEqual(sorted(adjacent),
                         sorted(pick_adjacent(census, priors)))
        self.assertEqual(len(sel), 22)
        self.assertFalse(set(sel) & priors, "overlaps a landed corpus entry")
        for e in sel:                          # census gates on the real data
            f = by[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["computed_jump"])
            self.assertFalse(f["float_insn"])
            self.assertLessEqual(f["insns"], MAX_INSNS)

    def test_30_prepared_jsonl_matches_selection(self):
        j = os.path.join(BUILD, "animdata", "animdata_pcode.jsonl")
        if not os.path.exists(j):
            self.skipTest("no prepared jsonl (run not done)")
        with open(os.path.join(BUILD, "all_entries.txt")) as fh:
            sel = {int(x, 16) for x in fh.read().split()}
        fns = [json.loads(l) for l in open(j) if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_40_corpus_verdict_table(self):
        r = self.reports[1]
        if r is None:
            self.skipTest("no ad-run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 22)
        self.assertEqual(r["meta"]["seeds"], 4)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["cache"]["dir"], "")
        from collections import Counter
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c, Counter({"pass": 22}))
        cov = [f["coverage"] for f in r["functions"]]
        self.assertGreaterEqual(sum(cov) / len(cov), 0.70)

    def test_41_op_type_coverage_over_verified_rows(self):
        r = self.reports[1]
        j = os.path.join(BUILD, "animdata", "animdata_pcode.jsonl")
        if r is None or not os.path.exists(j):
            self.skipTest("no run artifacts (run not done)")
        ops = {}
        for l in open(j):
            fn = json.loads(l)
            for o in fn["ops"]:
                ops.setdefault(o["op"], set()).add(fn["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        self.assertEqual([op for op, es in sorted(ops.items())
                          if not (es & verified)], [])

    def test_50_rerun_stable_x2(self):
        if any(self.reports[w] is None for w in (1, 2, 3)):
            self.skipTest("rerun reports missing (run not done)")
        s1 = seed_snapshot(self.reports[1])
        self.assertEqual(s1, seed_snapshot(self.reports[2]))
        self.assertEqual(s1, seed_snapshot(self.reports[3]))

    def test_60_combined_corpus_delta(self):
        # 784 landed rows (D2GAME_MODULE_DIFFTEST.md roll-up) + 22 here
        if self.reports[1] is None:
            self.skipTest("no ad-run1 report (run not done)")
        self.assertEqual(COMBINED_BEFORE + len(self.reports[1]["functions"]),
                         COMBINED_BEFORE + 22)
        self.assertEqual(COMBINED_BEFORE + 22, 806)


@unittest.skipUnless(os.path.isdir(os.path.join(BUILD, "datadriven")),
                     "data-driven fixtures absent")
class DataDrivenArtifacts(unittest.TestCase):
    """The real-table-bytes tier: fixtures == re-emitted, reports green."""

    @classmethod
    def setUpClass(cls):
        cls.dd = os.path.join(BUILD, "datadriven")
        cls.manifest = None
        p = os.path.join(cls.dd, "manifest.json")
        if os.path.exists(p):
            with open(p) as fh:
                cls.manifest = json.load(fh)
        cls.reports = {}
        for run in ("dd-66a8f0", "dd-66aa80-hit", "dd-66aa80-miss",
                    "dd-62a710", "dd-66a9b0-miss"):
            for w in ("", "-rerun"):
                r = load_report(run + w)
                if r is not None:
                    cls.reports[run + w] = r

    def _tmp_emit(self):
        d = tempfile.mkdtemp(dir=os.path.join(REPO, "build"))
        try:
            emit_fixtures(d)
            with open(os.path.join(d, "manifest.json")) as fh:
                return json.load(fh)
        finally:
            import shutil
            shutil.rmtree(d, ignore_errors=True)

    def test_10_fixtures_match_reemitted_bytes(self):
        if self.manifest is None:
            self.skipTest("no datadriven manifest (emit not done)")
        fresh = self._tmp_emit()
        self.assertEqual(fresh["table_image"], self.manifest["table_image"])
        self.assertEqual(sorted(fresh["runs"]), sorted(self.manifest["runs"]))
        for run, spec in fresh["runs"].items():
            got = self.manifest["runs"][run]
            self.assertEqual(spec["cases_sha256"], got["cases_sha256"], run)
            self.assertEqual(spec["stubs"], got["stubs"], run)
            self.assertEqual(spec["seeds"], got["seeds"], run)
            self.assertEqual(spec["predictions"], got["predictions"], run)

    def test_20_table_image_is_real_record_bytes(self):
        if self.manifest is None or not REAL_RECORDS:
            self.skipTest("no fixtures or no AnimData.d2")
        with open(os.path.join(self.dd, "table_image.bin"), "rb") as fh:
            blob = fh.read()
        self.assertEqual(hashlib.sha256(blob).hexdigest(),
                         self.manifest["table_image"]["sha256"])
        # every real 160-byte record appears verbatim (byte-identical
        # duplicate-name records legitimately repeat: VMDDHTH x2 etc.)
        for rec in REAL_RECORDS:
            want = sum(1 for r in REAL_RECORDS if r["raw"] == rec["raw"])
            self.assertEqual(blob.count(rec["raw"]), want, rec["name"])

    def test_30_runs_green_with_expected_pins(self):
        if not self.reports:
            self.skipTest("no data-driven reports (runs not done)")
        for run, r in sorted(self.reports.items()):
            spec = self.manifest["runs"][run.replace("-rerun", "")]
            self.assertEqual(len(r["functions"]), 1, run)
            f = r["functions"][0]
            self.assertEqual(f["verdict"], "pass", run)
            pins = {int(s.split("=")[0], 0): int(s.split("=")[1], 0)
                    for s in spec["stubs"]}
            got = {int(s["addr"], 16): int(s["ret"], 16)
                   for s in r["meta"]["stubs"]}
            self.assertEqual(got, pins, run)
            self.assertEqual(len(f["seeds"]), spec["seeds"], run)
            # NOTE: run.py folds the cases sha into its cache static_key
            # but does not record it in report meta; the fixture side is
            # pinned by test_10 (manifest == re-emitted) instead.

    def test_40_lookup_stub_hits_name_the_pinned_table(self):
        r = self.reports.get("dd-66a8f0")
        if r is None or self.manifest is None:
            self.skipTest("lookup run absent")
        hits = {f"{int(k, 16):#010x}": v for k, v in
                r["functions"][0].get("stub_hits", {}).items()}
        # every seed calls the pinned getter, and the bucket-walk strlen
        # sites ran 146 times over the real records
        self.assertGreaterEqual(hits.get(f"{GETTER:#010x}", 0), 4)
        self.assertGreaterEqual(hits.get(f"{STRLEN:#010x}", 0), 8)

    def test_50_reruns_stable(self):
        pairs = [(run, run + "-rerun") for run in
                 ("dd-66a8f0", "dd-66aa80-hit", "dd-66aa80-miss",
                  "dd-62a710", "dd-66a9b0-miss")]
        if not any(a in self.reports and b in self.reports
                   for a, b in pairs):
            self.skipTest("no rerun pairs (runs not done)")
        for a, b in pairs:
            if a in self.reports and b in self.reports:
                self.assertEqual(seed_snapshot(self.reports[a]),
                                 seed_snapshot(self.reports[b]), a)


@unittest.skipUnless(REAL_RECORDS, "real AnimData.d2 not staged")
class RealTier(unittest.TestCase):
    """Builder vs the SHIPPED parser (runtime/src/animdata.c), gcc+clang."""

    def test_10_real_file_identity_and_counts(self):
        self.assertEqual(hashlib.sha256(REAL_BLOB).hexdigest(), ANIMDATA_SHA)
        self.assertEqual(len(REAL_RECORDS), 2563)
        counts = {}
        for rec in REAL_RECORDS:
            counts[rec["block"]] = counts.get(rec["block"], 0) + 1
        image = dict(build_table_image(REAL_RECORDS))
        for b, va in enumerate(struct.unpack_from("<256I",
                                                  image[TABLE_VA], 4)):
            area = image[va]
            n, = struct.unpack_from("<I", area, 0)
            self.assertEqual(n, counts.get(b, 0))
            for i in range(n):                 # records verbatim
                off = 4 + i * RECORD_STRIDE
                self.assertEqual(area[off:off + RECORD_STRIDE],
                                 [r for r in REAL_RECORDS
                                  if r["block"] == b][i]["raw"])

    def test_20_shipped_parser_agrees_with_rule_and_builder(self):
        run_dir = tempfile.mkdtemp(dir=BUILD)
        try:
            names = ["VMA1HTH", "VMS1HTH", "VMWLHTH",
                     pick_unique_record(REAL_RECORDS)["name"], MISS_NAME]
            names_path = os.path.join(run_dir, "names.txt")
            with open(names_path, "w") as fh:
                fh.write("\n".join(names) + "\n")
            ad_path = os.path.join(BUILD, "AnimData.D2")
            for cc in ("gcc", "clang"):
                rows = run_c_harness(run_dir, ad_path, names_path, cc)
                by = {r["name"]: r for r in rows}
                for name in names:
                    hit = game_rule_find(REAL_RECORDS, name)
                    row = by[name]
                    self.assertEqual(row["hash"], animdata_hash(name))
                    if hit is None:
                        self.assertEqual(row["find0"], -1, (name, cc))
                        continue
                    gi = REAL_RECORDS.index(hit)
                    self.assertEqual(row["find0"], gi, (name, cc))
                    self.assertEqual(row["frames0"], hit["frames"], (name, cc))
                    self.assertEqual(row["speed0"], hit["speed"], (name, cc))
                    self.assertEqual(row["trigger0"],
                                     query_trigger(hit["frames"],
                                                   hit["events"]),
                                     (name, cc))
                # the duplicate consumes the FIRST record (speed 256, nth0)
                self.assertEqual(by["VMA1HTH"]["speed0"], 256)
                self.assertEqual(by["VMS1HTH"]["speed0"], 200)
        finally:
            import shutil
            shutil.rmtree(run_dir, ignore_errors=True)


if __name__ == "__main__":
    if "--emit-fixtures" in sys.argv:
        out = sys.argv[sys.argv.index("--emit-fixtures") + 1]
        with open(ANIMDATA_D2, "rb") as fh:
            REAL_BLOB = fh.read()
        REAL_RECORDS = parse_animdata(REAL_BLOB)
        emit_fixtures(out)
        sys.exit(0)
    unittest.main(verbosity=2)
