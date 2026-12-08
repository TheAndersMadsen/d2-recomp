#!/usr/bin/env python3
"""animdata_loader_datadriven_test.py — the AnimData table built THROUGH the
real 1.14d Game.exe loader 0x66a770 (wave 44 glm2-animdata-loader-datadriven,
bench #44; successor to glm2-animdata-consumer-difftest).

The predecessor's data-driven tier overlaid a MIRRORED table image (records
re-built into 16-byte-aligned bucket areas). This lane closes the last
mirror-vs-real gap: the table is built by the REAL loader body under the
differential harness, its allocator stubs pinned:

    0x66a770 loader (185 B): table = alloc(0x4a4) [0x40b430 pinned -> VA];
    memset(table, 0, 0x4a4) [0x681ef0 stubbed: no-op, modeled by a zeroed
    case overlay]; sprintf(buf, "%s\\AnimData.d2", "DATA\\GLOBAL") via an
    import sentinel; 0x517079 pinned -> FILEBUF_VA with the REAL
    data\\global\\AnimData.d2 bytes overlaid (the helper loads the file
    verbatim and returns the buffer); the body then walks the buffer
    writing table->raw = buffer and bucket[b] = buffer + file offset of
    block b's count dword (area_{b+1} = area_b + 4 + 160*count_b — PACKED,
    no alignment), then the default record frames 0x800 / speed 0x100.

Layers (stdlib-only, deterministic; the oracle tier re-executes itself on
build/venv/bin/python where the Unicorn engine lives):
  1. Layout + builder mirrors (never skip): the loader's pointer walk on an
     authored fixture; the alignment law (offset == 4b mod 16, so exactly
     64/256 bucket areas are 16-aligned — the mirrored builder aligned all
     256, a REAL layout divergence, named in the lane doc); doc pins.
  2. Lane artifacts (SKIP when the lane build tree is absent): identity
     shas, manifest == re-emitted fixtures, the six run.py runs
     (ld-66a770 x3, ld-66a8f0-built x3) all-pass with exact stub pins and
     stable reruns, stub-hit evidence.
  3. Oracle extraction (SKIP when build/venv lacks Unicorn): re-run the
     oracle loader (seed 0, the EMITTED case bytes) and reconstruct the
     built table from the write log; byte-exact vs the builder, write-set
     exactness, then re-run the oracle lookup 0x66a8f0 against the built
     table and pin EAX per case.
  4. Real tier (SKIP when AnimData.d2 is absent): the SHIPPED parser
     (runtime/src/animdata.c, READ-ONLY, gcc AND clang) vs the Python
     reader vs the builder — counts, block offsets, first-match picks —
     the model the built table is verified against.

Modes:  --emit-fixtures <dir>   regenerate the data-driven fixtures
        --extract <dir>         oracle runs (needs Unicorn; the tests
                                spawn build/venv/bin/python for this)
"""
from __future__ import annotations

import hashlib
import json
import os
import struct
import subprocess
import sys
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "tools", "recomp", "difftest"))

BUILD = os.path.join(REPO, "build", "glm2-animdata-loader-datadriven")
PREP = os.path.join(REPO, "build", "glm2-animdata-consumer-difftest",
                    "animdata")            # predecessor's prepared inputs
PE = os.path.join(BUILD, "sandbox", "Game.exe")
PCODE = os.path.join(PREP, "animdata_pcode.jsonl")
META = os.path.join(PREP, "animdata_meta.json")
VENV_PY = os.path.join(REPO, "build", "venv", "bin", "python")
ANIMDATA_D2 = os.path.join(BUILD, "AnimData.D2")
GAME_SHA = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
ANIMDATA_SHA = ("61aa9cd015e470b83ec00aecb4cb5ba8e4c771246cf36d96"
                "980edb672d30d658")
PCODE_SHA = "0f9a995deb101703bd370de9fd8dd66cebcadc25e948a50c44f1f32992766f88"
DOC = os.path.join(REPO, "docs", "fleet", "ANIMDATA_LOADER_DATADRIVEN.md")

# ---- pinned 1.14d Game.exe facts (this lane's ABI read of the sandbox) ----
LOADER = 0x66A770         # builds the 0x4a4 table + returns it in EAX
ALLOC = 0x40B430          # allocator: fastcall edx=size -> EAX (pinned)
MEMSET = 0x681EF0         # CRT memset(table, 0, 0x4a4) — no-op stub here
SPRINTF_IAT_SENTINEL = 0xFE001110   # import sentinel of [0x6cc468]
LOAD_HELPER = 0x517079    # loads the file verbatim -> EAX (pinned)
SECUCHK = 0x681A48        # /GS security_check_cookie tail call
LOOKUP = 0x66A8F0         # name in EBX (uppercased in place), record ptr out
GETTER = 0x611D20         # returns the table global (pinned to TABLE_VA)
STRLEN = 0x6C9A38         # CRT strlen (fatal gate > 8; pinned to 8)
# ---- data-driven layout (lazily mapped pages, outside the PE image) -------
TABLE_VA = 0x0C000000     # the 0x4a4 table the loader builds
FILEBUF_VA = 0x0C400000   # the real AnimData.d2 bytes the loader indexes
CTX_VA = 0x0C300000       # the loader's unused this-pointer
NAME_VA = 0x0C100000      # lookup query name
TABLE_SIZE = 0x4A4        # 4 + 256*4 + 160
DEFAULT_OFF = 0x404
DEFAULT_FRAMES = 0x800
DEFAULT_SPEED = 0x100
RECORD_STRIDE = 160
BLOCKS = 256
STUB_STRLEN = 8
MISS_NAME = "ZZZZZZZ"
DUP_NAME = "VMA1HTH"      # duplicate name: the walk must pick the FIRST
EXPECTED_CALLS = [ALLOC, MEMSET, SPRINTF_IAT_SENTINEL, LOAD_HELPER, SECUCHK]


# ---------------------------------------------------------------- readers --

def parse_animdata(data: bytes):
    """Independent reader (from the d2r/animdata.h doc, no shared code)."""
    off, records = 0, []
    for block in range(BLOCKS):
        (n,) = struct.unpack_from("<I", data, off)
        off += 4
        for _ in range(n):
            raw = data[off:off + RECORD_STRIDE]
            records.append(dict(
                name=raw[:8].split(b"\0")[0].decode("ascii"), block=block,
                frames=struct.unpack_from("<I", raw, 8)[0],
                speed=struct.unpack_from("<H", raw, 12)[0],
                raw=raw))
            off += RECORD_STRIDE
    assert off == len(data)
    return records


def block_offsets(counts) -> list:
    """The loader's layout law: bucket areas PACKED back to back —
    off_{b+1} = off_b + 4 + 160*count_b (buffer offsets, 257 entries)."""
    offs = [0]
    for b in range(BLOCKS):
        offs.append(offs[b] + 4 + RECORD_STRIDE * counts[b])
    return offs


def animdata_hash(name: str) -> int:
    return sum(name.upper().encode("ascii")) & 0xFF


def first_match(records, name: str):
    """0x66a8f0's rule: hash bucket, file order, FIRST 8-byte-key match."""
    key = name.upper().encode("ascii")[:8].ljust(8, b"\0")
    for rec in records:
        if rec["block"] == animdata_hash(name) and rec["raw"][:8] == key:
            return rec
    return None


def record_file_off(counts, block: int, index: int) -> int:
    return block_offsets(counts)[block] + 4 + RECORD_STRIDE * index


# ---------------------------------------------------------------- builder --

def build_header(counts) -> bytes:
    """The table the real loader writes: raw ptr = FILEBUF_VA, bucket[b] =
    FILEBUF_VA + packed offset of block b, default record 0x800/0x100,
    everything else zero (the modeled memset)."""
    offs = block_offsets(counts)
    hdr = bytearray(TABLE_SIZE)
    struct.pack_into("<I", hdr, 0, FILEBUF_VA)
    for b in range(BLOCKS):
        struct.pack_into("<I", hdr, 4 + 4 * b, FILEBUF_VA + offs[b])
    struct.pack_into("<II", hdr, DEFAULT_OFF + 8, DEFAULT_FRAMES,
                     DEFAULT_SPEED)
    return bytes(hdr)


def loader_write_offsets() -> set:
    """Byte offsets of the 0x4a4 header the loader's own stores cover:
    table->raw (4), all 256 bucket pointers (1024), both default dwords."""
    out = set(range(0, 4)) | set(range(4, 4 + 4 * BLOCKS))
    out |= set(range(DEFAULT_OFF + 8, DEFAULT_OFF + 16))
    return out


def page_overlays(image):
    """Split into per-page mem overlays (an override never crosses a 0x1000
    boundary — state.SeedState.page drops the tail)."""
    mem = {}
    for va, blob in image:
        while blob:
            page_end = (va & ~0xFFF) + 0x1000
            n = min(len(blob), page_end - va)
            mem[va] = blob[:n]
            va += n
            blob = blob[n:]
    return mem


def built_header_from_data(data: bytes):
    """Packed per-block counts read straight from the file (block b's count
    sits at its packed offset), then the built header."""
    offs = [0]
    for _ in range(BLOCKS):
        (n,) = struct.unpack_from("<I", data, offs[-1])
        offs.append(offs[-1] + 4 + RECORD_STRIDE * n)
    counts = [struct.unpack_from("<I", data, offs[b])[0]
              for b in range(BLOCKS)]
    return build_header(counts), counts, offs


# ------------------------------------------------------------ case design --

def pick_unique_record(records):
    """Deterministic probe: first globally-unique name in file order."""
    for rec in records:
        if sum(1 for r in records if r["name"] == rec["name"]) == 1:
            return rec
    raise AssertionError("no unique name")


def loader_case(data: bytes) -> dict:
    """One case for the loader run: the loader's this-ptr in ECX, the
    header page pre-zeroed (models the real memset, which is a no-op stub:
    the stub policy cannot write memory) and the REAL file bytes at
    FILEBUF_VA. The pinned ALLOC/LOAD_HELPER stubs hand the loader the VAs."""
    mem = {hex(va): b.hex() for va, b in
           page_overlays([(TABLE_VA, bytes(TABLE_SIZE)),
                          (FILEBUF_VA, data)]).items()}
    return {"regs": {"ECX": hex(CTX_VA)}, "mem": mem}


def lookup_cases(counts, records):
    """Four authored names for the lookup 0x66a8f0 against the BUILT table:
    duplicate first-match, unique hit, lowercase (uppercased in place), miss.
    Predictions carry the record's VA in the LOADER-BUILT layout."""
    mem = {hex(va): b.hex() for va, b in
           page_overlays([(TABLE_VA, build_header(counts)),
                          (FILEBUF_VA, ANIMDATA_BLOB)]).items()}
    uniq = pick_unique_record(records)
    preds, cases = [], []
    for tag, name in (("dup-first-match", DUP_NAME),
                      ("unique-hit", uniq["name"]),
                      ("lowercase-uppercased-in-place", uniq["name"].lower())):
        # NUL-terminated query: the in-place hash/strlen walk reads until a
        # zero byte — an unterminated overlay would hash seeded page noise
        # past the name and land in the wrong bucket
        cases.append({"regs": {"EBX": hex(NAME_VA)},
                      "mem": dict(mem, **{hex(NAME_VA):
                                          (name.encode() + b"\0").hex()})})
        hit = first_match(records, name)
        if hit is None:
            raise AssertionError(tag)
        idx = _index_in_block(records, hit)
        off = record_file_off(counts, hit["block"], idx)
        preds.append(dict(
            case=tag, name=name, hit=True,
            block=hit["block"], index=idx, file_off=off,
            record_va=FILEBUF_VA + off,
            frames=hit["frames"], speed=hit["speed"]))
    cases.append({"regs": {"EBX": hex(NAME_VA)},
                  "mem": dict(mem,
                              **{hex(NAME_VA):
                                 (MISS_NAME.encode() + b"\0").hex()})})
    assert first_match(records, MISS_NAME) is None
    preds.append(dict(case="miss", name=MISS_NAME, hit=False, block=None,
                      index=None, file_off=None, record_va=None,
                      frames=None, speed=None))
    return cases, preds


def _index_in_block(records, want) -> int:
    seen = 0
    for r in records:
        if r["block"] == want["block"]:
            if r is want:
                return seen
            seen += 1
    raise AssertionError("record not found")


# --------------------------------------------------------------- fixtures --

def emit_fixtures(out_dir: str) -> None:
    """Write the data-driven fixtures (pure stdlib builder; the artifacts
    tests re-emit and compare bytes; the oracle extraction consumes the
    EMITTED case jsons so its state is the runs' state by construction)."""
    data = read_animdata()
    header, counts, _offs = built_header_from_data(data)
    records = parse_animdata(data)
    os.makedirs(out_dir, exist_ok=True)
    docs = {}
    docs["ld_cases.json"] = {"cases": [loader_case(data)]}
    lookup_cases_v, lookup_preds = lookup_cases(counts, records)
    docs["lookup_cases.json"] = {"cases": lookup_cases_v}
    for name, doc in docs.items():
        with open(os.path.join(out_dir, name), "w") as fh:
            fh.write(json.dumps(doc, sort_keys=True))
    with open(os.path.join(out_dir, "built_header.bin"), "wb") as fh:
        fh.write(header)
    offs = block_offsets(counts)
    manifest = {
        "animdata_sha256": ANIMDATA_SHA,
        "game_sha256": GAME_SHA,
        "layout": {"records": len(records),
                   "nonzero_blocks": sum(1 for c in counts if c),
                   "buffer_bytes": offs[BLOCKS],
                   "aligned16_areas": sum(1 for o in offs[:BLOCKS]
                                          if o % 16 == 0),
                   "raw_ptr": hex(FILEBUF_VA)},
        "loader_writes": {"byte_offsets": sorted(loader_write_offsets()),
                          "bytes": len(loader_write_offsets()),
                          "events": 1 + BLOCKS + 2},
        "runs": {
            "ld-66a770": dict(
                funcs=[hex(LOADER)], seeds=4,
                stubs=[hex(ALLOC) + "=" + hex(TABLE_VA),
                       hex(LOAD_HELPER) + "=" + hex(FILEBUF_VA)],
                cases="ld_cases.json",
                cases_sha256=sha_file(os.path.join(out_dir, "ld_cases.json")),
                predictions={"kind": "loader",
                             "eax_is_table_ptr": True,
                             "calls": [hex(a) for a in EXPECTED_CALLS],
                             "header_sha256":
                                 hashlib.sha256(header).hexdigest()}),
            "ld-66a8f0-built": dict(
                funcs=[hex(LOOKUP)], seeds=4,
                stubs=[hex(GETTER) + "=" + hex(TABLE_VA),
                       hex(STRLEN) + "=" + str(STUB_STRLEN)],
                cases="lookup_cases.json",
                cases_sha256=sha_file(os.path.join(
                    out_dir, "lookup_cases.json")),
                predictions={"kind": "lookup", "rows": lookup_preds,
                             "table": "loader-built (ld-66a770 header, "
                                      "byte-exact vs the oracle extraction)"},
            )},
    }
    with open(os.path.join(out_dir, "manifest.json"), "w") as fh:
        json.dump(manifest, fh, indent=1, sort_keys=True)
    print("emitted %d fixtures -> %s" % (len(docs) + 2, out_dir))


def sha_file(path: str) -> str:
    with open(path, "rb") as fh:
        return hashlib.sha256(fh.read()).hexdigest()


def read_animdata() -> bytes:
    with open(ANIMDATA_D2, "rb") as fh:
        data = fh.read()
    if hashlib.sha256(data).hexdigest() != ANIMDATA_SHA:
        raise SystemExit("AnimData.d2 sha mismatch: " + ANIMDATA_D2)
    return data


# ------------------------------------------------- oracle extraction mode --

EXTRACT_NOTE = "run under build/venv/bin/python (Unicorn lives there)"


def run_extract(out_dir: str) -> None:
    """Oracle runs on the EMITTED case bytes: (a) the loader (seed 0) with
    the run's stub pins — reconstruct the built header from the write log;
    (b) the lookup (seed 0) against the built table — EAX per case."""
    import emu                                       # noqa: E402
    import index as fnindex                          # noqa: E402
    from image import Image                          # noqa: E402
    from state import Plausible, SeedState           # noqa: E402

    dd = os.path.join(out_dir, "datadriven")
    with open(os.path.join(dd, "manifest.json")) as fh:
        manifest = json.load(fh)
    with open(os.path.join(dd, "ld_cases.json")) as fh:
        ld_case = json.load(fh)["cases"][0]
    with open(os.path.join(dd, "lookup_cases.json")) as fh:
        lk_cases = json.load(fh)["cases"]
    idx = fnindex.load(PCODE, PE)
    image = Image(PE, json.load(open(META)), idx)
    plaus = Plausible(image.data_lo, image.data_hi)
    os.makedirs(os.path.join(out_dir, "extract"), exist_ok=True)

    def apply_case(st, case):
        for n, v in (case.get("regs") or {}).items():
            st.regs[n] = int(v, 0)
        for va, hx in (case.get("mem") or {}).items():
            va = int(va, 0)
            if image.find(va) or image.find(va + len(hx) // 2 - 1):
                raise SystemExit(f"case mem {va:#x} lies in the PE image")
            st.overrides[va] = bytes.fromhex(hx)

    # (a) the loader, seed 0, trace=True: reconstruct the built header
    rec = dict(idx["functions"][str(LOADER)])
    rec["entry"] = LOADER
    func = fnindex.read_function(idx["jsonl"], rec)
    pins = {int(s.split("=")[0], 0): int(s.split("=")[1], 0)
            for s in manifest["runs"]["ld-66a770"]["stubs"]}
    oracle = emu.Oracle(image, rec, func["ops"], 200_000, stubs=pins)
    st = SeedState(LOADER, 0, plaus)
    apply_case(st, ld_case)
    er = oracle.run(st, trace=True)
    page = bytearray(st.page(TABLE_VA & ~0xFFF))
    n_in, n_out = 0, 0
    for _pc, addr, size, value in er.writes:
        if TABLE_VA <= addr < TABLE_VA + TABLE_SIZE:
            for k in range(size):
                page[addr - TABLE_VA + k] = (value >> (8 * k)) & 0xFF
            n_in += 1
        else:
            n_out += 1
    header = bytes(page[:TABLE_SIZE])
    result = {
        "note": EXTRACT_NOTE,
        "seed": 0,
        "stubs": manifest["runs"]["ld-66a770"]["stubs"],
        "status": er.status,
        "calls": [hex(t) for t, _esp, _ret in er.calls],
        "write_events": {"in_header_page": n_in, "outside": n_out},
        "header_sha256": hashlib.sha256(header).hexdigest(),
        "header_hex": header.hex(),
    }
    with open(os.path.join(out_dir, "extract", "loader.json"), "w") as fh:
        json.dump(result, fh, indent=1, sort_keys=True)

    # (b) the lookup against the built table, seed 0 per case
    rec = dict(idx["functions"][str(LOOKUP)])
    rec["entry"] = LOOKUP
    func = fnindex.read_function(idx["jsonl"], rec)
    pins = {int(s.split("=")[0], 0): int(s.split("=")[1], 0)
            for s in manifest["runs"]["ld-66a8f0-built"]["stubs"]}
    oracle = emu.Oracle(image, rec, func["ops"], 200_000, stubs=pins)
    rows = []
    for case in lk_cases:
        st = SeedState(LOOKUP, 0, plaus)
        apply_case(st, case)
        er = oracle.run(st)
        rows.append({"status": er.status, "eax": er.regs["EAX"],
                     "calls": len(er.calls)})
    with open(os.path.join(out_dir, "extract", "lookup.json"), "w") as fh:
        json.dump({"note": EXTRACT_NOTE, "seed": 0, "rows": rows}, fh,
                  indent=1, sort_keys=True)
    print("extracted ->", os.path.join(out_dir, "extract"))


# ------------------------------------------------------------ run reports --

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


def stub_hits(report, addr: int):
    hits = report["functions"][0].get("stub_hits", {})
    return hits.get(f"{addr:#x}", 0)


# ------------------------------------------------------------ C harness ----

HARNESS_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "d2r/animdata.h"

/* The SHIPPED parser's model of the file: per-block counts, the packed
 * offsets the real loader's layout law predicts, the record total, and the
 * first-match pick (block, index-in-block, frames, speed) per name. */
int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: %s animdata names\n", argv[0]); return 2; }
    d2r_animdata ad;
    int rc = d2r_animdata_from_file(&ad, argv[1]);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "parse failed: %s\n", d2r_animdata_errstr(rc));
        return 1;
    }
    uint32_t counts[256] = {0};
    for (uint32_t i = 0; i < ad.record_count; i++) counts[ad.records[i].block]++;
    uint32_t offs[257]; offs[0] = 0;
    for (int b = 0; b < 256; b++) offs[b + 1] = offs[b] + 4 + 160 * counts[b];
    printf("{\"total\":%u,\"offsets\":[%u", ad.record_count, offs[0]);
    for (int b = 1; b <= 256; b++) printf(",%u", offs[b]);
    printf("],\"counts\":[%u", counts[0]);
    for (int b = 1; b < 256; b++) printf(",%u", counts[b]);
    printf("],\"picks\":{");
    FILE *f = fopen(argv[2], "r");
    if (!f) { fprintf(stderr, "names file\n"); return 1; }
    char line[64];
    int first = 1;
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if (!n) continue;
        long gi = d2r_animdata_find(&ad, line, 0);
        if (gi < 0) { printf("%s\"%s\":null", first ? "" : ",", line); }
        else {
            const d2r_animdata_record *r = &ad.records[gi];
            uint32_t off = offs[r->block] + 4 + 160 * r->index_in_block;
            printf("%s\"%s\":{\"block\":%u,\"index\":%u,\"off\":%u,"
                   "\"frames\":%u,\"speed\":%u}",
                   first ? "" : ",", line, r->block, r->index_in_block,
                   off, r->frames_per_dir, r->speed);
        }
        first = 0;
    }
    printf("}}\n");
    d2r_animdata_free(&ad);
    return 0;
}
"""


def run_c_harness(run_dir, ad_path, names_path, cc):
    src = os.path.join(run_dir, "animdata_loader_harness.c")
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


# ---------------------------------------------------------------- fixtures -

ANIMDATA_BLOB = b""
REAL_RECORDS = []
if os.path.exists(ANIMDATA_D2):
    ANIMDATA_BLOB = read_animdata()
    REAL_RECORDS = parse_animdata(ANIMDATA_BLOB)
    _header, REAL_COUNTS, _offs = built_header_from_data(ANIMDATA_BLOB)
else:
    REAL_COUNTS = []


# ---------------------------------------------------------------- tests ----

class LayoutAndBuilder(unittest.TestCase):
    """The loader's layout law + builder mirrors (never skip)."""

    def test_10_loader_pointer_walk_on_authored_fixture(self):
        # counts for a synthetic 4-block file
        counts = [2, 0, 1, 3]
        offs = [0]
        for n in counts:
            offs.append(offs[-1] + 4 + RECORD_STRIDE * n)
        self.assertEqual(offs, [0, 324, 328, 492, 976])
        # the loader's loop, executed symbolically: area_{b+1} = area_b
        # + 4 + 160*n_b starting at the buffer base
        area, got = 0, []
        for n in counts:
            got.append(area)
            area += 4 + RECORD_STRIDE * n
        self.assertEqual(got, offs[:4])
        self.assertEqual(offs[4], area)

    def test_20_alignment_law_offset_4b_mod16(self):
        # 160 == 16*10, so off_b = 4b + 160*sum(n) == 4b (mod 16): exactly
        # the blocks b == 0 (mod 4) are 16-aligned -> 64/256, independent
        # of the file contents. The mirrored builder 16-aligned ALL areas.
        for counts in ([0] * BLOCKS, [1] * BLOCKS,
                       [(7 * b) % 68 for b in range(BLOCKS)]):
            offs = block_offsets(counts)
            self.assertEqual(sum(1 for o in offs[:BLOCKS] if o % 16 == 0), 64)
            for b in (1, 2, 3, 5, 255):
                self.assertEqual(offs[b] % 16, (4 * b) % 16)
                self.assertNotEqual(offs[b] % 16, 0)

    def test_30_builder_header_shape(self):
        counts = [2, 0, 1] + [0] * 253
        hdr = build_header(counts)
        self.assertEqual(len(hdr), TABLE_SIZE)
        raw, = struct.unpack_from("<I", hdr, 0)
        self.assertEqual(raw, FILEBUF_VA)
        b0, b1, b2, b3 = struct.unpack_from("<IIII", hdr, 4)
        self.assertEqual((b0, b1, b2, b3),
                         (FILEBUF_VA, FILEBUF_VA + 324,
                          FILEBUF_VA + 328, FILEBUF_VA + 492))
        self.assertEqual(struct.unpack_from("<II", hdr, DEFAULT_OFF + 8),
                         (DEFAULT_FRAMES, DEFAULT_SPEED))
        # every byte outside the loader's write set is zero (modeled memset)
        touched = loader_write_offsets()
        for off in range(TABLE_SIZE):
            if off not in touched:
                self.assertEqual(hdr[off], 0, off)
        self.assertEqual(len(touched), 1036)

    def test_40_write_set_matches_the_disassembly(self):
        # 0x66a770 stores: [esi]=raw, 256x bucket dwords, +0x40c/+0x410
        self.assertEqual(len(loader_write_offsets()), 4 + 1024 + 8)
        self.assertNotIn(DEFAULT_OFF, loader_write_offsets())

    def test_50_page_overlays_never_cross_pages(self):
        mem = page_overlays([(0x0C3FFFF0, bytes(0x20))])
        self.assertEqual(sorted(mem), [0x0C3FFFF0, 0x0C400000])
        self.assertEqual(len(mem[0x0C3FFFF0]), 0x1000 - 0xFF0)

    def test_60_doc_pins(self):
        with open(DOC) as fh:
            text = fh.read()
        self.assertLessEqual(len(text.splitlines()), 70)
        for addr in ("0x66a770", "0x66a8f0"):
            self.assertEqual(text.count(addr), 1, addr)
        for pin in (GAME_SHA[:16], ANIMDATA_SHA[:16], "2,563", "64/256",
                    "0x40b430", "0x517079"):
            self.assertIn(pin, text)


class LaneArtifacts(unittest.TestCase):
    """The run artifacts, SKIP-not-fail when the lane build tree is absent."""

    @classmethod
    def setUpClass(cls):
        cls.dd = os.path.join(BUILD, "datadriven")
        cls.manifest = None
        p = os.path.join(cls.dd, "manifest.json")
        if os.path.exists(p):
            with open(p) as fh:
                cls.manifest = json.load(fh)
        cls.reports = {}
        for run in ("ld-66a770", "ld-66a8f0-built"):
            for w in ("", "-rerun1", "-rerun2"):
                r = load_report(run + w)
                if r is not None:
                    cls.reports[run + w] = r

    def test_10_identity_shas(self):
        self.assertEqual(sha_file(PE), GAME_SHA)
        self.assertEqual(sha_file(PCODE), PCODE_SHA)
        self.assertEqual(sha_file(ANIMDATA_D2), ANIMDATA_SHA)

    def test_20_manifest_matches_reemitted_fixtures(self):
        if self.manifest is None:
            self.skipTest("no manifest (emit not done)")
        import tempfile
        import shutil
        d = tempfile.mkdtemp(dir=BUILD)
        try:
            emit_fixtures(d)
            with open(os.path.join(d, "manifest.json")) as fh:
                fresh = json.load(fh)
        finally:
            shutil.rmtree(d, ignore_errors=True)
        self.assertEqual(fresh["layout"], self.manifest["layout"])
        self.assertEqual(fresh["loader_writes"],
                         self.manifest["loader_writes"])
        for run, spec in fresh["runs"].items():
            got = self.manifest["runs"][run]
            self.assertEqual(spec["cases_sha256"], got["cases_sha256"], run)
            self.assertEqual(spec["stubs"], got["stubs"], run)
            self.assertEqual(spec["seeds"], got["seeds"], run)
            self.assertEqual(spec["predictions"], got["predictions"], run)

    def test_30_loader_runs_green_and_stable_x2(self):
        rs = [self.reports.get("ld-66a770" + w) for w in ("", "-rerun1",
                                                          "-rerun2")]
        if any(r is None for r in rs):
            self.skipTest("loader run reports absent (runs not done)")
        for r in rs:
            self.assertEqual(len(r["functions"]), 1)
            f = r["functions"][0]
            self.assertEqual(f["entry"], LOADER)
            self.assertEqual(f["verdict"], "pass")
            self.assertEqual(r["meta"]["seeds"], 4)
            self.assertEqual(r["meta"]["cache"]["dir"], "")
            pins = {ALLOC: TABLE_VA, LOAD_HELPER: FILEBUF_VA}
            got = {int(s["addr"], 16): int(s["ret"], 16)
                   for s in r["meta"]["stubs"]}
            self.assertEqual(got, pins)
        s1 = seed_snapshot(rs[0])
        self.assertEqual(s1, seed_snapshot(rs[1]))
        self.assertEqual(s1, seed_snapshot(rs[2]))
        # every seed made the pinned allocator + load-helper calls
        for r in rs:
            self.assertGreaterEqual(stub_hits(r, ALLOC), 4)
            self.assertGreaterEqual(stub_hits(r, LOAD_HELPER), 4)

    def test_40_lookup_runs_green_and_stable_x2(self):
        rs = [self.reports.get("ld-66a8f0-built" + w)
              for w in ("", "-rerun1", "-rerun2")]
        if any(r is None for r in rs):
            self.skipTest("lookup run reports absent (runs not done)")
        for r in rs:
            self.assertEqual(len(r["functions"]), 1)
            f = r["functions"][0]
            self.assertEqual(f["entry"], LOOKUP)
            self.assertEqual(f["verdict"], "pass")
            self.assertEqual(len(f["seeds"]), 4)
            pins = {GETTER: TABLE_VA, STRLEN: STUB_STRLEN}
            got = {int(s["addr"], 16): int(s["ret"], 16)
                   for s in r["meta"]["stubs"]}
            self.assertEqual(got, pins)
            # bucket-walk strlen sites: >= 2 per walked record + the gate
            self.assertGreaterEqual(stub_hits(r, GETTER), 4)
            self.assertGreaterEqual(stub_hits(r, STRLEN), 8)
        s1 = seed_snapshot(rs[0])
        self.assertEqual(s1, seed_snapshot(rs[1]))
        self.assertEqual(s1, seed_snapshot(rs[2]))

    def test_50_emitted_built_header_shape(self):
        p = os.path.join(self.dd, "built_header.bin")
        if not os.path.exists(p):
            self.skipTest("no built header (emit not done)")
        counts = REAL_COUNTS or [0] * BLOCKS
        with open(p, "rb") as fh:
            self.assertEqual(fh.read(), build_header(counts))


class ExtractionTier(unittest.TestCase):
    """The oracle re-run: the built table's bytes + the lookup EAX values.
    SKIP-not-fail when the extraction is absent or Unicorn is unavailable."""

    @classmethod
    def setUpClass(cls):
        cls.dd = os.path.join(BUILD, "datadriven")
        cls.ext = os.path.join(BUILD, "extract")
        cls.loader = cls.lookup = None
        for name, attr in (("loader.json", "loader"),
                           ("lookup.json", "lookup")):
            p = os.path.join(cls.ext, name)
            if os.path.exists(p):
                with open(p) as fh:
                    setattr(cls, attr, json.load(fh))
        if cls.loader is None and os.path.exists(VENV_PY) \
                and os.path.isdir(cls.dd):
            # regenerate the oracle evidence (deterministic; re-runs the
            # oracle on the EMITTED case bytes)
            subprocess.run([VENV_PY, os.path.abspath(__file__),
                            "--extract", BUILD], capture_output=True,
                           cwd=REPO)
            for name, attr in (("loader.json", "loader"),
                               ("lookup.json", "lookup")):
                p = os.path.join(cls.ext, name)
                if os.path.exists(p):
                    with open(p) as fh:
                        setattr(cls, attr, json.load(fh))

    def test_10_loader_built_header_is_the_builder_header(self):
        p = os.path.join(self.dd, "built_header.bin")
        if self.loader is None or not os.path.exists(p):
            self.skipTest("extraction absent (run --extract under venv)")
        with open(p, "rb") as fh:
            builder = fh.read()
        self.assertEqual(self.loader["status"], "ok")
        self.assertEqual(self.loader["calls"],
                         [hex(a) for a in EXPECTED_CALLS])
        self.assertEqual(self.loader["header_sha256"],
                         hashlib.sha256(builder).hexdigest())
        self.assertEqual(bytes.fromhex(self.loader["header_hex"]), builder)

    def test_20_loader_write_set_exactness(self):
        if self.loader is None:
            self.skipTest("extraction absent")
        # exactly 259 store events hit the header page (1 raw + 256 bucket
        # + 2 default dwords); the builder's byte set covers every one
        self.assertEqual(self.loader["write_events"]["in_header_page"],
                         1 + BLOCKS + 2)
        self.assertEqual(len(self.loader["header_hex"]) // 2, TABLE_SIZE)

    def test_30_lookup_eax_matches_predictions(self):
        if self.lookup is None:
            self.skipTest("extraction absent")
        with open(os.path.join(self.dd, "manifest.json")) as fh:
            rows = json.load(fh)["runs"]["ld-66a8f0-built"][
                "predictions"]["rows"]
        self.assertEqual(len(self.lookup["rows"]), len(rows))
        for got, want in zip(self.lookup["rows"], rows):
            self.assertEqual(got["status"], "ok", want["case"])
            expect = want["record_va"] if want["hit"] else 0
            self.assertEqual(got["eax"], expect,
                             (want["case"], hex(got["eax"]),
                              hex(expect or 0)))

    def test_40_extraction_matches_the_run_case_bytes(self):
        if self.loader is None:
            self.skipTest("extraction absent")
        with open(os.path.join(self.dd, "manifest.json")) as fh:
            m = json.load(fh)
        self.assertEqual(self.loader["stubs"],
                         m["runs"]["ld-66a770"]["stubs"])
        self.assertEqual(self.loader["seed"], 0)


class RealTier(unittest.TestCase):
    """Builder vs the SHIPPED parser (runtime/src/animdata.c), gcc+clang."""

    def test_10_python_model_facts(self):
        self.assertTrue(REAL_RECORDS, "real AnimData.d2 not staged")
        self.assertEqual(len(REAL_RECORDS), 2563)
        offs = block_offsets(REAL_COUNTS)
        self.assertEqual(offs[BLOCKS], len(ANIMDATA_BLOB))
        self.assertEqual(sum(1 for o in offs[:BLOCKS] if o % 16 == 0), 64)
        self.assertEqual(sum(1 for c in REAL_COUNTS if c), 126)

    def test_20_shipped_parser_agrees_gcc_and_clang(self):
        if not REAL_RECORDS:
            self.skipTest("real AnimData.d2 not staged")
        import shutil
        import tempfile
        run_dir = tempfile.mkdtemp(dir=BUILD)
        try:
            uniq = pick_unique_record(REAL_RECORDS)
            names = [DUP_NAME, uniq["name"], uniq["name"].lower(), MISS_NAME]
            names_path = os.path.join(run_dir, "names.txt")
            with open(names_path, "w") as fh:
                fh.write("\n".join(names) + "\n")
            for cc in ("gcc", "clang"):
                doc = run_c_harness(run_dir, ANIMDATA_D2, names_path, cc)
                self.assertEqual(doc["total"], 2563, cc)
                self.assertEqual(doc["offsets"], block_offsets(REAL_COUNTS),
                                 cc)
                self.assertEqual(doc["counts"], REAL_COUNTS, cc)
                for name in names:
                    hit = first_match(REAL_RECORDS, name)
                    pick = doc["picks"][name]
                    if hit is None:
                        self.assertIsNone(pick, (name, cc))
                        continue
                    block, index = pick["block"], pick["index"]
                    self.assertEqual(
                        pick["off"],
                        record_file_off(REAL_COUNTS, block, index), (name, cc))
                    self.assertEqual(pick["frames"], hit["frames"], (name, cc))
                    self.assertEqual(pick["speed"], hit["speed"], (name, cc))
                # the duplicate consumes the FIRST record (nth0, speed 256)
                dup = doc["picks"][DUP_NAME]
                self.assertEqual(dup["block"], 249)
                self.assertEqual(dup["index"], 16)
                self.assertEqual(dup["speed"], 256)
                self.assertEqual(dup["frames"], 17)
        finally:
            shutil.rmtree(run_dir, ignore_errors=True)

    def test_30_first_match_record_va_in_the_built_layout(self):
        if not REAL_RECORDS:
            self.skipTest("real AnimData.d2 not staged")
        uniq = pick_unique_record(REAL_RECORDS)
        for name in (DUP_NAME, uniq["name"]):
            hit = first_match(REAL_RECORDS, name)
            idx = _index_in_block(REAL_RECORDS, hit)
            off = record_file_off(REAL_COUNTS, hit["block"], idx)
            # the slot the built table points at holds the record verbatim
            self.assertEqual(ANIMDATA_BLOB[off:off + RECORD_STRIDE],
                             hit["raw"], name)
        # the duplicate's first record sits at file offset 376520 (block
        # 249, index 16) — the byte-exact slot the lookup must return
        self.assertEqual(record_file_off(REAL_COUNTS, 249, 16), 376520)
        hit = first_match(REAL_RECORDS, DUP_NAME)
        self.assertEqual(hit["raw"], ANIMDATA_BLOB[376520:376520 + 160])
        self.assertEqual((hit["frames"], hit["speed"]), (17, 256))


if __name__ == "__main__":
    if "--emit-fixtures" in sys.argv:
        emit_fixtures(sys.argv[sys.argv.index("--emit-fixtures") + 1])
        sys.exit(0)
    if "--extract" in sys.argv:
        run_extract(sys.argv[sys.argv.index("--extract") + 1])
        sys.exit(0)
    unittest.main(verbosity=2)
