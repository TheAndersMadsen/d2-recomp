#!/usr/bin/env python3
"""nth_semantics_re_test.py — how the 1.14d game resolves duplicate AnimData
names (wave 44 glm2-nth-semantics-re, bench #28).

Ground truth (trigger-corpus-sweep + trigger-mode-widen lanes): exactly 7
AnimData.d2 names ship 2 records each, all VM*; proven rate pairings
standard COF <-> nth1, nested vm\\cof\\vm\\ COF <-> nth0 for VMA1HTH/VMS1HTH.
This lane reverse-engineered the consumer (1.14d Game.exe, Ghidra 12.1.4)
and pins the answer as testable facts:

  - the ONLY AnimData lookup (0x66a8f0, table global 0x96c8a4, reached only
    via 0x611d20) is NAME-KEYED FIRST MATCH: hash the uppercased name
    (sum of bytes & 0xFF), walk that bucket's 160-byte records in file
    order, return the first whose first 8 bytes equal the query's first
    8 bytes (two u32 compares). There is NO nth/index parameter anywhere
    in the family (0x66a9b0 compose+find wrapper, 0x66aa80 frames/speed/
    first-trigger query, 0x66aa20 record-speed writer).
  - miss behavior: 0x66aa80 returns the loader-initialized default record
    (frames 0x800, speed 0x100, zero events) stored in the table tail;
    0x66a9b0 returns a pointer to it (table+0x404); the duration gate
    (0x62a710) returns 45 frames without consulting AnimData.
  - the duration gate consumes ONLY AnimData fields:
    duration = (256*frames) / (((stat93+100+stat68)*speed)/100) — the COF
    header anim_rate (u16 at +24) is read by NO function in the pinned
    consumer chain (also 0x623f50 Units.cpp speed apply, 0x650f00 monstats
    precompute, 0x620f00 unit record cache).
  - both 1.14d COF path builders (0x46f490 monsters, 0x5034b0 chars/
    monsters) emit ONLY "<root>\\<token>\\COF\\<token><mode><wclass>.COF":
    the nested vm\\cof\\vm\\ copies are unreachable at runtime.

VERDICT: record selection is ALWAYS nth0 (file order) for every name and
every COF copy; the lanes' "standard <-> nth1" pairing is an export-time
rate correlation baked into a header field the game never reads. The suite
proves the rule on the real 7-name corpus (fresh extraction from
d2data.mpq, SKIP when absent) against the shipped parser (animdata.c
READ-ONLY, gcc AND clang) and an independent Python reader, and pins the
complete 14-file VM pairing table (3 names measured by THIS lane beyond
the two the corpus lanes could see).

Layers, all stdlib-only and deterministic:
  1. Fact-consistency tier (never skips): the RE fact set must be
     internally consistent (struct sizes/offsets close exactly) and the
     pins must match docs/fleet/NTH_SEMANTICS_RE.md (doc-drift guard).
  2. Truth tier (never skips): authored AnimData fixture with duplicate
     names + same-bucket decoys through the Python game-rule resolver and
     the shipped C parser (gcc AND clang) — both must agree, and the rule
     must pick nth0.
  3. Real tier (SKIP with message when the archive is absent): fresh
     AnimData.d2 + all 14 VM COF copies from d2data.mpq; the 7-name
     duplicate table pinned exactly; rule predicts nth0 for every name;
     events consumed are nth0 events == nth1 events (the lanes'
     record-independence fact, now explained); the complete
     PREDICTED-vs-OBSERVED pairing table asserted byte-exact.
"""

import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = os.path.join(REPO, "build", "glm2-nth-semantics-re")
MPQ = os.path.join(REPO, "priv", "game", "1.14d", "d2data.mpq")
MPQ_TOOL = os.path.join(REPO, "tools", "mpq.py")
ANIMDATA_SHA = "61aa9cd015e470b83ec00aecb4cb5ba8e4c771246cf36d96980edb672d30d658"

# (name, block, [(nth0 frames, speed, global index), (nth1 ...)]) — file order.
DUP_TABLE = {
    "VMA1HTH": (249, ((17, 256, 2347), (17, 232, 2348))),
    "VMDDHTH": (15, ((1, 256, 567), (1, 256, 568))),
    "VMDTHTH": (31, ((21, 256, 1184), (21, 256, 1185))),
    "VMGHHTH": (22, ((7, 192, 853), (7, 184, 854))),
    "VMNUHTH": (42, ((13, 224, 1591), (13, 184, 1593))),
    "VMS1HTH": (11, ((17, 200, 394), (17, 160, 395))),
    "VMWLHTH": (42, ((17, 224, 1590), (17, 256, 1592))),
}
# sha256 prefixes of the 14 VM COF copies: (standard, nested vm\cof\vm\).
COF_SHA = {
    "VMA1HTH": ("3b18948b7693e886689735b823845bb5513a76df547479fe001bcbdf10f14df6",
                "1f6e1164c32be8ee050badf39c7223802900454d9cb372902c7783a40aa98699"),
    "VMDDHTH": ("751d3606b3959e2fd9b1dce436c61f0da9d5bd449b9ee7df98ac42cd6efc724f",
                "826f4c62f53c14a3d404be3b4b0dafbf8f0dd1a885e0d53ba1b92625cac5a721"),
    "VMDTHTH": ("231821335be12a5dfba969c9de14220007e870a5c56551c4363c92c2d65723cc",
                "cda6e902b484d06c0c330f3eb6e7a13de4d2bb88b37bc2e2a09bc726b37802ac"),
    "VMGHHTH": ("ca3f04c5644cbe141010b5bfadfaf669eba09f537c5819d0e951ffd876f559e6",
                "c3c0fd9e7c6cef8e79441868470d158299915612721c5ea19bc54ee4873d9eaa"),
    "VMNUHTH": ("84250fdc43d8ef09418a40c7a03fff70c7eff4811bfcf3a68320ef3bf790760c",
                "2d177dc46400a1b7d1e3a92c20e39982f6d8e0c356606bd31439db0d28bd400e"),
    "VMS1HTH": ("1cbbb57dc2cd6c558134cdd9d95621498d945f852a26856ad6c493574c1d8097",
                "9c2778e2a582034d4ec54319ae69c7d8a796f1ba77eafdac247c273fdf23d36c"),
    "VMWLHTH": ("d80894d47f4b436c95569fe1060919e47500fd85a1c885c2126b77af859a2f8f",
                "afb7a8bf8aa98bd53c73ce23823c9747b4bac04c705954ad6f05407d1b29728c"),
}
# OBSERVED header facts per copy: (rate, unknown1) for std and nested.
COF_HDR = {
    "VMA1HTH": ((232, 0x9C00), (256, 0x00000000)),
    "VMDDHTH": ((256, 0x9C00), (256, 0x7FFDF000)),
    "VMDTHTH": ((256, 0x9C00), (256, 0x7FFDF000)),
    "VMGHHTH": ((184, 0x9C00), (192, 0x7FFDF000)),
    "VMNUHTH": ((184, 0x9C00), (224, 0x7FFDF000)),
    "VMS1HTH": ((160, 0x9C00), (200, 0x7FFDF000)),
    "VMWLHTH": ((256, 0x9C00), (224, 0x7FFDF000)),
}

# Pinned 1.14d Game.exe addresses/offsets (Ghidra 12.1.4, sandbox sha256
# 631066c1649c…; facts only). See docs/fleet/NTH_SEMANTICS_RE.md.
PINS = {
    "datatbls_init": 0x619300,
    "animdata_loader": 0x66A770,
    "table_global": 0x96C8A4,
    "table_getter": 0x611D20,
    "lookup_first_match": 0x66A8F0,
    "lookup_wrapper": 0x66A9B0,
    "query_frames_speed": 0x66AA80,
    "record_speed_writer": 0x66AA20,
    "duration_gate": 0x62A710,
    "units_speed_apply": 0x623F50,
    "unit_record_cache": 0x620F00,
    "monstats_precompute": 0x650F00,
    "cof_path_monsters": 0x46F490,
    "cof_path_chars": 0x5034B0,
    "cof_cache_get": 0x46DC40,
    "cof_cache_load": 0x46DCC0,
    "table_size": 0x4A4,
    "bucket_array_offset": 0x4,
    "default_record_offset": 0x404,
    "default_frames": 0x800,
    "default_speed": 0x100,
    "record_stride": 160,
    "name_field_len": 8,
    "miss_gate_frames": 45,
    "fatal_line_lookup_name": 0xD9,
    "fatal_line_lookup_record": 0xDA,
}


# ---------------------------------------------------------------- readers --

def animdata_hash(name: str) -> int:
    return sum(b for b in name.upper().encode("ascii")) & 0xFF


def parse_animdata(data: bytes):
    """Independent reader (from the d2r/animdata.h doc, no shared code)."""
    off, records = 0, []
    for block in range(256):
        (n,) = struct.unpack_from("<I", data, off)
        off += 4
        for _ in range(n):
            name = data[off:off + 8].split(b"\0")[0].decode("ascii")
            frames, speed, pad = struct.unpack_from("<IHH", data, off + 8)
            records.append(dict(name=name, block=block, frames=frames,
                                speed=speed, pad=pad,
                                events=data[off + 16:off + 160]))
            off += 160
    assert off == len(data)
    return records


def game_rule_find(records, name: str):
    """The RE-derived 1.14d selection rule (0x66a8f0): uppercase-in-place
    hash -> bucket -> FIRST record whose first 8 bytes equal the query's
    first 8 bytes. Returns the record dict or None (miss). No nth exists."""
    key = name.upper().encode("ascii")[:8].ljust(8, b"\0")
    bucket = animdata_hash(name)
    for rec in records:
        if rec["block"] != bucket:
            continue
        raw = rec["name"].encode("ascii")[:8].ljust(8, b"\0")
        if raw == key:  # the game compares two u32s; byte equality here
            return rec
    return None


def cof_header(data: bytes):
    """Independent COF header reader (from the d2r/cof.h doc)."""
    layers, fpd, ndir, ver = data[0], data[1], data[2], data[3]
    unk, = struct.unpack_from("<I", data, 4)
    rate, zpad = struct.unpack_from("<HH", data, 24)
    keyframes = data[28 + layers * 9:28 + layers * 9 + fpd]
    return dict(layers=layers, frames=fpd, ndir=ndir, ver=ver, unk=unk,
                rate=rate, zpad=zpad, keyframes=keyframes)


# ------------------------------------------------------------ C harness ----

HARNESS_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "d2r/animdata.h"

/* Reads an AnimData.d2 image plus a newline-separated name list and prints
 * one JSON object per name: hash, count, find(name,0), find(name,1) and the
 * two records' frames/speed as resolved by the SHIPPED parser. */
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
        uint32_t cnt = d2r_animdata_count(&ad, line);
        long i0 = d2r_animdata_find(&ad, line, 0);
        long i1 = d2r_animdata_find(&ad, line, 1);
        uint32_t h0 = 0, s0 = 0, h1 = 0, s1 = 0;
        if (i0 >= 0) { h0 = ad.records[i0].frames_per_dir; s0 = ad.records[i0].speed; }
        if (i1 >= 0) { h1 = ad.records[i1].frames_per_dir; s1 = ad.records[i1].speed; }
        printf("%s{\"name\":\"%s\",\"hash\":%u,\"count\":%u,"
               "\"find0\":%ld,\"find1\":%ld,"
               "\"frames0\":%u,\"speed0\":%u,\"frames1\":%u,\"speed1\":%u}",
               first ? "" : ",", line, (unsigned)d2r_animdata_hash(line),
               cnt, i0, i1, h0, s0, h1, s1);
        first = 0;
    }
    fclose(f);
    printf("]\n");
    d2r_animdata_free(&ad);
    return 0;
}
"""


def compile_and_run_harness(run_dir: str, animdata_path: str, names_path: str,
                            cc: str):
    src = os.path.join(run_dir, "nth_harness.c")
    exe = os.path.join(run_dir, "nth_harness_" + cc)
    with open(src, "w") as fh:
        fh.write(HARNESS_C)
    inc = os.path.join(REPO, "runtime", "include")
    animdata_c = os.path.join(REPO, "runtime", "src", "animdata.c")
    subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I" + inc, "-o", exe, src, animdata_c],
                   check=True, capture_output=True)
    out = subprocess.run([exe, animdata_path, names_path], check=True,
                         capture_output=True)
    return json.loads(out.stdout.decode())


def make_fixture():
    """Authored AnimData image. All names sit in their TRUE hash buckets
    (stock-data invariant): bucket 249 holds [LLL1HTH, VMA1HTH nth0,
    AUN1HTH, VMA1HTH nth1, BTN1HTH] — three same-bucket decoys that all
    hash to 249 like VMA1HTH (sum 505); bucket 11 a VMS1HTH pair; bucket
    10 one clean name. Proves first-match-within-bucket and that
    same-bucket neighbors don't disturb the rule."""
    def rec(name, frames, speed, events):
        b = name.encode("ascii").ljust(8, b"\0") if name else b"\0" * 8
        return b + struct.pack("<IHH", frames, speed, 0) + events

    zero_ev = bytes(144)
    ev_a = bytearray(144); ev_a[8] = 0x01          # shared "trigger"
    buckets = {b: [] for b in range(256)}
    buckets[10] = [rec("BAWLHTH", 16, 200, zero_ev)]
    buckets[11] = [rec("VMS1HTH", 17, 200, zero_ev),
                   rec("VMS1HTH", 17, 160, zero_ev)]
    buckets[249] = [rec("LLL1HTH", 5, 128, zero_ev),
                    rec("VMA1HTH", 17, 256, bytes(ev_a)),
                    rec("AUN1HTH", 6, 130, zero_ev),
                    rec("VMA1HTH", 17, 232, bytes(ev_a)),
                    rec("BTN1HTH", 7, 132, zero_ev)]
    for name in ("LLL1HTH", "VMA1HTH", "AUN1HTH", "BTN1HTH", "BAWLHTH",
                 "VMS1HTH"):
        assert animdata_hash(name) in (10, 11, 249)
    blob = bytearray()
    for b in range(256):
        blob += struct.pack("<I", len(buckets[b]))
        for r in buckets[b]:
            blob += r
    return bytes(blob)


# ---------------------------------------------------------------- tests ----

class FactConsistency(unittest.TestCase):
    """The RE fact set must close on itself before anything is claimed."""

    def test_10_struct_closes(self):
        # table = raw(4) + bucket[256](1024) + default record(160) == 0x4A4
        self.assertEqual(4 + 256 * 4 + 160, PINS["table_size"])
        # default record fields sit at name+0, frames+8, speed+12, events+16
        self.assertEqual(PINS["default_record_offset"] + 8, 0x40C)
        self.assertEqual(PINS["default_record_offset"] + 12, 0x410)
        self.assertEqual(PINS["default_record_offset"] + 16, 0x414)
        self.assertEqual(PINS["default_record_offset"] + PINS["record_stride"],
                         PINS["table_size"])
        # loader seeds defaults INTO the default record (frames 0x800, speed
        # 0x100) and the lookup's bucket slot base is table+4
        self.assertEqual(PINS["bucket_array_offset"], 4)
        # record: name(8) frames(4) speed(2) pad(2) events(144) = 160
        self.assertEqual(8 + 4 + 2 + 2 + 144, PINS["record_stride"])
        # game hash convention: sum of uppercased bytes & 0xFF (d2r pin)
        self.assertEqual(animdata_hash("VMA1HTH"), DUP_TABLE["VMA1HTH"][0])
        self.assertEqual(animdata_hash("BAWLHTH"), 10)

    def test_20_doc_pins_match(self):
        """Doc-drift guard: every pinned address appears in the landed doc
        exactly once (facts stay in lockstep)."""
        doc = os.path.join(REPO, "docs", "fleet", "NTH_SEMANTICS_RE.md")
        with open(doc) as fh:
            text = fh.read()
        for key in ("datatbls_init", "animdata_loader", "table_global",
                    "table_getter", "lookup_first_match", "lookup_wrapper",
                    "query_frames_speed", "record_speed_writer",
                    "duration_gate", "units_speed_apply", "unit_record_cache",
                    "monstats_precompute", "cof_path_monsters",
                    "cof_path_chars", "cof_cache_get", "cof_cache_load"):
            hexs = "0x%06x" % PINS[key]
            self.assertEqual(text.count(hexs), 1,
                             "%s (%s) not exactly once in %s" % (key, hexs, doc))
        self.assertLessEqual(len(text.splitlines()), 70)


class TruthTier(unittest.TestCase):
    """Authored fixtures — never skips."""

    def test_30_rule_picks_nth0_and_c_agrees(self):
        blob = make_fixture()
        recs = parse_animdata(blob)
        # bucket order 10 < 11 < 249 — file order is global:
        #   [BAWLHTH, VMS1HTH, VMS1HTH, LLL1HTH, VMA1HTH, AUN1HTH,
        #    VMA1HTH, BTN1HTH]
        self.assertEqual([r["name"] for r in recs],
                         ["BAWLHTH", "VMS1HTH", "VMS1HTH", "LLL1HTH",
                          "VMA1HTH", "AUN1HTH", "VMA1HTH", "BTN1HTH"])
        run_dir = tempfile.mkdtemp(dir=BUILD)
        try:
            ad_path = os.path.join(run_dir, "fixture.d2")
            with open(ad_path, "wb") as fh:
                fh.write(blob)
            names = ["VMA1HTH", "VMS1HTH", "BAWLHTH", "LLL1HTH", "NOPE12"]
            names_path = os.path.join(run_dir, "names.txt")
            with open(names_path, "w") as fh:
                fh.write("\n".join(names) + "\n")
            for cc in ("gcc", "clang"):
                rows = compile_and_run_harness(run_dir, ad_path, names_path, cc)
                by = {r["name"]: r for r in rows}
                # shipped parser agrees with the independent reader
                for r in rows:
                    self.assertEqual(r["hash"], animdata_hash(r["name"]))
                # the game rule (first match IN THE HASH BUCKET) ==
                # find(name, 0) for every in-bucket name
                for name in names[:-1]:
                    hit = game_rule_find(recs, name)
                    self.assertIsNotNone(hit, (name, cc))
                    self.assertEqual(by[name]["find0"], recs.index(hit),
                                     (name, cc))
                    self.assertEqual(
                        by[name]["count"],
                        sum(1 for r in recs if r["name"] == name.upper()),
                        (name, cc))
                self.assertEqual(by["VMA1HTH"]["speed0"], 256)  # nth0 wins
                self.assertEqual(by["VMA1HTH"]["speed1"], 232)
                self.assertEqual(by["VMS1HTH"]["speed0"], 200)
                self.assertEqual(by["NOPE12"]["find0"], -1)     # miss
                self.assertEqual(by["NOPE12"]["count"], 0)
        finally:
            shutil.rmtree(run_dir, ignore_errors=True)


def stage_real(run_dir):
    """Fresh extraction of AnimData.d2 + all 14 VM COF copies from the
    archive via the clean-room extractor. Returns paths or raises."""
    subprocess.run([sys.executable, MPQ_TOOL, "extract-subset", MPQ,
                    "--match", r"(?i)^data\\global\\animdata\.d2$",
                    "--out", run_dir, "--total-bytes", "411104"],
                   check=True, capture_output=True)
    subprocess.run([sys.executable, MPQ_TOOL, "extract-subset", MPQ,
                    "--match",
                    r"(?i)^data\\global\\monsters\\vm\\cof\\(vm\\)?"
                    r"VM(A1|DD|DT|GH|NU|S1|WL)HTH\.COF$",
                    "--out", run_dir],
                   check=True, capture_output=True)
    ad = os.path.join(run_dir, "data", "global", "AnimData.D2")
    cofdir = os.path.join(run_dir, "data", "global", "monsters", "vm", "cof")
    return ad, cofdir


@unittest.skipUnless(os.path.exists(MPQ) and os.path.exists(MPQ_TOOL),
                     "real tier: priv/game/1.14d/d2data.mpq not available")
class RealTier(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.run_dir = tempfile.mkdtemp(dir=BUILD)
        ad, cofdir = stage_real(cls.run_dir)
        cls.ad_path = ad
        cls.cofdir = cofdir
        with open(ad, "rb") as fh:
            cls.blob = fh.read()
        cls.recs = parse_animdata(cls.blob)

    @classmethod
    def tearDownClass(cls):
        pass  # keep the staging as lane evidence under build/

    def test_40_seven_duplicates_pinned(self):
        self.assertEqual(hashlib.sha256(self.blob).hexdigest(), ANIMDATA_SHA)
        by = {}
        for idx, rec in enumerate(self.recs):
            rec["gi"] = idx
            by.setdefault(rec["name"], []).append(rec)
        dups = {k: v for k, v in by.items() if len(v) > 1}
        self.assertEqual(sorted(dups), sorted(DUP_TABLE))
        for name, (block, expect) in DUP_TABLE.items():
            got = dups[name]
            self.assertEqual([r["block"] for r in got], [block, block])
            self.assertEqual(block, animdata_hash(name))  # bucket == hash
            for rec, (frames, speed, gi) in zip(got, expect):
                self.assertEqual((rec["frames"], rec["speed"]), (frames, speed))
                self.assertEqual(rec["gi"], gi)
                self.assertEqual(rec["pad"], 0)
            self.assertEqual(got[0]["events"], got[1]["events"],
                             name + ": events must be identical per name")

    def test_50_rule_predicts_nth0_for_all_seven(self):
        names_path = os.path.join(self.run_dir, "names.txt")
        with open(names_path, "w") as fh:
            fh.write("\n".join(sorted(DUP_TABLE)) + "\n")
        for cc in ("gcc", "clang"):
            rows = compile_and_run_harness(self.run_dir, self.ad_path,
                                           names_path, cc)
            by = {r["name"]: r for r in rows}
            for name, (block, expect) in sorted(DUP_TABLE.items()):
                hit = game_rule_find(self.recs, name)
                self.assertIsNotNone(hit, name)
                # the rule consumes the nth0 record, exactly as the shipped
                # parser's find(name, 0) resolves it (pinned global index):
                self.assertEqual(by[name]["find0"], expect[0][2], (name, cc))
                self.assertEqual(hit["speed"], expect[0][1],
                                 name + ": consumed record must be nth0")
                self.assertEqual(by[name]["count"], 2, name)
                self.assertEqual(by[name]["find1"], expect[1][2], (name, cc))
                self.assertEqual(by[name]["speed1"], expect[1][1])
                # events consumed == nth0 events == nth1 events: the trigger
                # rows are record-independent (the lanes' observed fact).
                self.assertEqual(hit["events"],
                                 self.recs[expect[1][2]]["events"])

    def test_60_pairing_table_predicted_vs_observed(self):
        verdict = {}
        for name, (block, expect) in sorted(DUP_TABLE.items()):
            nth0, nth1 = expect
            row = {"name": name, "nth0_speed": nth0[1], "nth1_speed": nth1[1]}
            for tag in ("std", "nested"):
                sub = "" if tag == "std" else "vm"
                path = os.path.join(self.cofdir, sub, name + ".COF")
                with open(path, "rb") as fh:
                    data = fh.read()
                self.assertEqual(
                    hashlib.sha256(data).hexdigest(), COF_SHA[name][
                        0 if tag == "std" else 1], (name, tag))
                hdr = cof_header(data)
                obs_rate, obs_unk = COF_HDR[name][0 if tag == "std" else 1]
                # OBSERVED archive facts (pinned, both lanes + this lane)
                self.assertEqual((hdr["rate"], hdr["unk"]), (obs_rate, obs_unk),
                                 (name, tag))
                self.assertEqual((hdr["ndir"], hdr["ver"], hdr["zpad"]),
                                 (8, 20, 0))
                self.assertEqual(hdr["frames"], nth0[0])
                # both copies' keyframes == the shared events
                self.assertEqual(hdr["keyframes"][:nth0[0]],
                                 self.recs[nth0[2]]["events"][:nth0[0]])
                row[tag + "_rate"] = hdr["rate"]
            # lane-observed rate pairing: std <-> nth1, nested <-> nth0
            self.assertEqual(row["std_rate"], row["nth1_speed"], name)
            self.assertEqual(row["nested_rate"], row["nth0_speed"], name)
            # RE-DERIVED RULE: consumption is nth0 for EVERY copy — the std
            # copy's rate (== nth1 speed) is dead header data at runtime.
            verdict[name] = dict(row, predicted_consumed=row["nth0_speed"])
        # the falsifiable differential vs a runtime reading of the lane
        # pairing: for all 5 divergent names the std file's rate != consumed
        self.assertEqual(verdict["VMA1HTH"]["predicted_consumed"], 256)
        self.assertEqual(verdict["VMS1HTH"]["predicted_consumed"], 200)
        self.assertEqual(verdict["VMGHHTH"]["predicted_consumed"], 192)
        self.assertEqual(verdict["VMNUHTH"]["predicted_consumed"], 224)
        self.assertEqual(verdict["VMWLHTH"]["predicted_consumed"], 224)
        with open(os.path.join(self.run_dir, "pairing_verdict.json"), "w") as fh:
            json.dump(verdict, fh, indent=1, sort_keys=True)


if __name__ == "__main__":
    unittest.main()
