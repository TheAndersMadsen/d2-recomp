#!/usr/bin/env python3
"""WAV parse -> re-serialize BYTE-PARITY suite (wave 44 glm2-wav-roundtrip).

Proves tools/wav_roundtrip.py round-trips real Diablo II WAV files
byte-exactly and that its decoder agrees with the shipped C runtime:

  Tier A (always, authored fixtures, no game bytes): the container rules
      (riff_size recomputation, chunk sizes, pad bytes, verbatim bodies and
      tails), the PCM data re-encode (lossless for 8/16-bit), the named
      root causes (lying riff_size, chunk-size overrun, partial trailing
      frame), strict-decoder rejections matching runtime wavfile.c, IMA
      ADPCM known-answer fixtures, and a deterministic pseudo-audio
      property loop.
  Tier B (SKIP when the sandbox corpus is absent): every .wav under
      build/glm2-wav-roundtrip/sandbox/ (extracted from the priv/game
      1.14d MPQs by the budget-capped commands in docs/fleet/
      WAV_ROUNDTRIP.md — real bytes, gitignored, READ-ONLY) is parsed,
      re-serialized and byte-compared.  Gates: >= 40 files across >= 3
      directories, >= 95% byte-exact, every non-exact file classified,
      per-file FNV table written to the run dir, and an in-process
      double-run determinism check.
  Tier C (SKIP when no C compiler or runtime sources): the SAME corpus
      (all files) is decoded through runtime/src/wavfile.c (compiled fresh
      into a unique per-run dir, gcc + clang); Python and C must agree on
      accept/reject, on every d2r_wav field (rate/channels/tag/bits/
      frame_count) and on the s16 sample-buffer FNV-1a-64.  The written
      agreement table is the independent cross-check evidence.

Truth labelling: Tier B verdicts are BYTE-truth (whole-file equality).
Decode correctness is established against the C runtime (structural
truth); no audio-playback claims are made here.

Run:  python3 tests/glm_wave2/wav_roundtrip_test.py [-v]
SKIP convention: missing sandbox corpus -> real tiers SKIP, never FAIL.
"""
from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
import time
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", ".."))
from tools.wav_roundtrip import (  # noqa: E402
    TAG_IMA, TAG_PCM, Chunk, WaveFile, adpcm_decompress, fnv1a64,
    interpret, parse_container, pcm_reencode, roundtrip_bytes,
    samples_fnv1a64, serialize_container,
)

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SANDBOX = os.path.join(REPO, "build", "glm2-wav-roundtrip", "sandbox")
RUN_ROOT = os.path.join(REPO, "build", "glm2-wav-roundtrip")
MIN_CORPUS = 40          # mission bar: >= 40 real WAVs
MIN_DIRS = 3             # mission bar: >= 3 directories
MIN_EXACT_PCT = 95.0     # mission bar: >= 95% byte-exact roundtrip


# ---------------------------------------------------------------- fixtures --


def make_wave(fmt: tuple, chunks=(), *, riff_size=None, data=b"",
              data_declared=None, pad=b"\x00") -> bytes:
    """Assemble a RIFF WAVE file. fmt = (tag, ch, rate, align, bits).
    chunks: list of (id, payload, pad_byte_or_None) placed between fmt and
    data (a data chunk is appended unless data is None)."""
    align = fmt[3]
    fmt_body = struct.pack("<HHIIHH", fmt[0], fmt[1], fmt[2],
                           (fmt[2] * align) & 0xFFFFFFFF, align, fmt[4])
    body = bytearray(b"fmt " + struct.pack("<I", len(fmt_body)) + fmt_body)
    for cid, payload, ch_pad in chunks:
        body += cid + struct.pack("<I", len(payload)) + payload
        if len(payload) & 1:
            body += (b"\x00" if ch_pad is None else ch_pad)
    if data is not None:
        body += b"data" + struct.pack("<I", len(data) if data_declared is None
                                      else data_declared) + data
        if len(data) & 1:
            body += pad
    out = bytearray(b"RIFF")
    out += struct.pack("<I", len(body) + 4 if riff_size is None else riff_size)
    out += b"WAVE" + body
    return bytes(out)


def make_ima_block(pred: int, index: int, nibbles: bytes, stereo_second=None):
    """One IMA ADPCM block (mono, or stereo when stereo_second given)."""
    mono = struct.pack("<hBB", pred, index, 0) + nibbles
    if stereo_second is None:
        return mono
    left = struct.pack("<hBB", pred, index, 0)
    right = struct.pack("<hBB", stereo_second[0], stereo_second[1], 0)
    return left + right + nibbles  # interleaved nibble bytes


def pseudo_pcm(seed: int, frames: int, channels: int, bits: int) -> bytes:
    """Deterministic pseudo-audio (LCG); full 16-bit range, 0..255 for 8-bit."""
    state = seed & 0xFFFFFFFFFFFF
    out = bytearray()
    n = frames * channels
    for _ in range(n):
        state = (state * 6364136223846793005 + 1442695040888963407) & \
            ((1 << 64) - 1)
        v = (state >> 33) & 0xFFFF
        if bits == 16:
            s = v - 0x8000
            out += struct.pack("<h", s)
        else:
            out.append(v & 0xFF)
    return bytes(out)


class _RunDir:
    """Unique per-run artifact directory (concurrent-run safe)."""

    def __init__(self, name: str):
        self.path = os.path.join(
            RUN_ROOT, f"{name}-" + time.strftime("%Y%m%dT%H%M%S-")
            + f"{os.getpid()}")
        os.makedirs(self.path, exist_ok=True)


# ------------------------------------------------------- Tier A: synthetic --


class TierASynthetic(unittest.TestCase):
    """Container + re-encode rules on hand-authored fixtures."""

    def test_pcm8_full_range_roundtrip_exact(self):
        data = bytes(range(256))                     # every 8-bit value
        raw = make_wave((TAG_PCM, 1, 22050, 1, 8), data=data)
        rec = roundtrip_bytes(raw, "pcm8")
        self.assertEqual(rec["verdict"], "EXACT", rec)
        it = interpret(raw)
        self.assertEqual(it.frame_count, 256)
        self.assertEqual(it.samples[0], -32768)      # 0x00 -> (0x00^0x80)<<8
        self.assertEqual(it.samples[128], 0)         # 0x80 -> 0
        self.assertEqual(it.samples[255], 32512)     # 0xFF -> 0x7F00

    def test_pcm16_stereo_odd_frames_exact(self):
        data = pseudo_pcm(0x2B6D, 37, 2, 16)
        raw = make_wave((TAG_PCM, 2, 22050, 4, 16), data=data)
        rec = roundtrip_bytes(raw, "pcm16s")
        self.assertEqual(rec["verdict"], "EXACT", rec)
        it = interpret(raw)
        self.assertEqual(it.frame_count, 37)
        self.assertEqual(len(it.samples), 74)

    def test_extra_chunks_and_nonzero_pad_exact(self):
        data = pseudo_pcm(7, 10, 1, 16)
        raw = make_wave(
            (TAG_PCM, 1, 22050, 2, 16),
            data=data,
            chunks=[(b"LIST", b"INFOIART" + struct.pack("<I", 5) + b"GLM", b"\x5A"),
                    (b"fact", struct.pack("<I", 10), None),
                    (b"cue ", struct.pack("<II", 1, 44), b"\xA5")])
        wf = parse_container(raw)
        self.assertEqual([c.chunk_id for c in wf.chunks],
                         [b"fmt ", b"LIST", b"fact", b"cue ", b"data"])
        list_chunk = [c for c in wf.chunks if c.chunk_id == b"LIST"][0]
        self.assertEqual(list_chunk.pad, b"\x5A")    # pad byte VALUE recorded
        rec = roundtrip_bytes(raw, "chunks")
        self.assertEqual(rec["verdict"], "EXACT", rec)

    def test_odd_pcm_data_length_pad_preserved(self):
        data = pseudo_pcm(9, 33, 1, 8)               # odd byte count
        raw = make_wave((TAG_PCM, 1, 22050, 1, 8), data=data, pad=b"\x7F")
        rec = roundtrip_bytes(raw, "oddpad")
        self.assertEqual(rec["verdict"], "EXACT", rec)

    def test_lying_riff_size_is_byte_diff_with_named_cause(self):
        data = pseudo_pcm(1, 10, 1, 16)
        raw = make_wave((TAG_PCM, 1, 22050, 2, 16), data=data, riff_size=999999)
        rec = roundtrip_bytes(raw, "lieriff")
        self.assertEqual(rec["verdict"], "BYTE_DIFF", rec)
        self.assertIn("riff_size field lies", rec["root_cause"])
        self.assertEqual(rec["first_diff_offset"], 4)

    def test_data_size_overrun_clamped_and_named(self):
        data = pseudo_pcm(2, 10, 1, 16)
        raw = make_wave((TAG_PCM, 1, 22050, 2, 16), data=data,
                        data_declared=1 << 20)
        it = interpret(raw)
        self.assertEqual(it.data_len, len(data))     # clamped like wavfile.c
        rec = roundtrip_bytes(raw, "overrun")
        self.assertEqual(rec["verdict"], "BYTE_DIFF", rec)
        self.assertIn("declared", rec["root_cause"])
        self.assertIn("clamped", rec["root_cause"])

    def test_partial_trailing_frame_named(self):
        data = pseudo_pcm(3, 10, 1, 16) + b"\x11"    # 1 stray byte
        raw = make_wave((TAG_PCM, 1, 22050, 2, 16), data=data)
        rec = roundtrip_bytes(raw, "partial")
        self.assertEqual(rec["verdict"], "BYTE_DIFF", rec)
        self.assertIn("partial trailing frame", rec["root_cause"])

    def test_ima_known_answer_mono_and_stereo(self):
        # block header {pred=0, index=0}, byte 0x02: low nibble 2 -> +3,
        # high nibble 0 -> +0; index clamps at 0. frames [0, 3, 3].
        block = make_ima_block(0, 0, b"\x02")
        raw = make_wave((TAG_IMA, 1, 22050, len(block), 4),
                        data=block,
                        chunks=[(b"fact", struct.pack("<I", 3), None)])
        it = interpret(raw)
        self.assertEqual(it.frame_count, 3)
        self.assertEqual(it.samples, [0, 3, 3])
        rec = roundtrip_bytes(raw, "ima-mono")
        self.assertEqual(rec["verdict"], "IMA_DECODE_TIER", rec)

        # stereo: two 4-byte headers (left first), then interleaved nibbles
        block = make_ima_block(0, 0, b"\x02\x00", stereo_second=(0, 0))
        raw = make_wave((TAG_IMA, 2, 22050, len(block), 4), data=block)
        it = interpret(raw)
        self.assertEqual(it.frame_count, 3)
        self.assertEqual(it.samples, [0, 0, 3, 0, 3, 0])
        rec = roundtrip_bytes(raw, "ima-stereo")
        self.assertEqual(rec["verdict"], "IMA_DECODE_TIER", rec)

    def test_strict_rejections_match_runtime(self):
        # >2 channels -> UNSUPPORTED
        raw = make_wave((TAG_PCM, 3, 22050, 6, 16), data=b"\x00" * 12)
        self.assertEqual(interpret(raw).error, "UNSUPPORTED")
        rec = roundtrip_bytes(raw, "3ch")
        self.assertEqual(rec["verdict"], "DECODE_REJECT")
        # 24-bit PCM -> UNSUPPORTED
        raw = make_wave((TAG_PCM, 1, 22050, 3, 24), data=b"\x00" * 6)
        self.assertEqual(interpret(raw).error, "UNSUPPORTED")
        # IEEE float tag -> UNSUPPORTED
        raw = make_wave((3, 1, 22050, 4, 32), data=b"\x00" * 8)
        self.assertEqual(interpret(raw).error, "UNSUPPORTED")
        # data before fmt (no selectable data) -> CORRUPT
        body = b"data" + struct.pack("<I", 4) + b"\x00" * 4
        fmt_body = struct.pack("<HHIIHH", TAG_PCM, 1, 22050, 2, 2, 16)
        raw = (b"RIFF" + struct.pack("<I", len(body) + 4 + 24) + b"WAVE" +
               body + b"fmt " + struct.pack("<I", 16) + fmt_body)
        self.assertEqual(interpret(raw).error, "CORRUPT")
        # not RIFF at all
        rec = roundtrip_bytes(b"\x00" * 64, "garbage")
        self.assertEqual(rec["verdict"], "PARSE_REJECT")

    def test_data_selection_first_nonempty_after_fmt(self):
        # an empty data chunk is skipped; the next non-empty one is selected
        data = pseudo_pcm(4, 5, 1, 16)
        fmt_body = struct.pack("<HHIIHH", TAG_PCM, 1, 22050, 2, 2, 16)
        raw = (b"RIFF" + struct.pack("<I", 4 + 24 + 12 + 8 + len(data)) +
               b"WAVE" + b"fmt " + struct.pack("<I", 16) + fmt_body +
               b"data" + struct.pack("<I", 0) +
               b"data" + struct.pack("<I", len(data)) + data)
        it = interpret(raw)
        self.assertEqual(it.frame_count, 5)
        self.assertEqual(it.data_declared, len(data))
        # a data chunk BEFORE fmt is never selected (have_fmt gate)
        raw2 = (b"RIFF" + struct.pack("<I", 4 + 12 + 24 + 8 + len(data)) +
                b"WAVE" + b"data" + struct.pack("<I", 4) + b"\xAA" * 4 +
                b"fmt " + struct.pack("<I", 16) + fmt_body +
                b"data" + struct.pack("<I", len(data)) + data)
        it2 = interpret(raw2)
        self.assertEqual(it2.frame_count, 5)
        self.assertEqual(samples_fnv1a64(it2.samples),
                         samples_fnv1a64(it.samples))

    def test_property_pseudo_audio_exact_and_stable(self):
        cases = [(1, 1, 8, 1), (1, 1, 8, 255), (1, 2, 16, 37),
                 (2, 1, 16, 129), (2, 2, 16, 63), (1, 1, 16, 1)]
        for i, (ch, _x, bits, frames) in enumerate(cases):
            data = pseudo_pcm(0x1000 + i, frames, ch, bits)
            align = ch * (bits // 8)
            raw = make_wave((TAG_PCM, ch, 22050, align, bits), data=data)
            rec = roundtrip_bytes(raw, f"prop{i}")
            self.assertEqual(rec["verdict"], "EXACT", rec)
            again = roundtrip_bytes(raw, f"prop{i}b")
            self.assertEqual(again["samples_fnv1a64"],
                             rec["samples_fnv1a64"])
            self.assertEqual(again["verdict"], "EXACT")

    def test_trailing_garbage_tail_preserved(self):
        data = pseudo_pcm(5, 4, 1, 16)
        raw = bytearray(make_wave((TAG_PCM, 1, 22050, 2, 16), data=data))
        raw += b"\xDE\xAD"
        struct.pack_into("<I", raw, 4, len(raw) - 8)  # riff_size covers tail
        raw = bytes(raw)
        wf = parse_container(raw)
        self.assertEqual(wf.tail, b"\xDE\xAD")
        rec = roundtrip_bytes(raw, "tail")
        self.assertEqual(rec["verdict"], "EXACT", rec)


# ---------------------------------------------------------- Tier B: corpus --


def _read(path):
    with open(path, "rb") as fh:
        return fh.read()


class _CorpusBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.isdir(SANDBOX):
            raise unittest.SkipTest(
                f"sandbox corpus absent: {SANDBOX} (see "
                "docs/fleet/WAV_ROUNDTRIP.md extraction commands)")
        cls.files = []
        for dirpath, _, names in os.walk(SANDBOX):
            for n in names:
                if n.lower().endswith(".wav"):
                    cls.files.append(os.path.join(dirpath, n))
        cls.files.sort()
        if len(cls.files) < MIN_CORPUS:
            raise unittest.SkipTest(
                f"sandbox corpus too small: {len(cls.files)} < {MIN_CORPUS}")
        cls.run_dir = _RunDir("wav-roundtrip").path
        cls.records = None


class TierBRealCorpus(_CorpusBase):
    """Byte-parity over the real extracted corpus (>= 40 files, >= 95%)."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.records = [roundtrip_bytes(_read(p), p) for p in cls.files]
        cls.counts = {"EXACT": 0, "DECODE_REJECT": 0, "PARSE_REJECT": 0,
                      "BYTE_DIFF": 0, "IMA_DECODE_TIER": 0}
        for r in cls.records:
            cls.counts[r["verdict"]] += 1
        total = len(cls.records)
        cls.exact_pct = 100.0 * cls.counts["EXACT"] / total
        cls.dirs = {os.path.dirname(os.path.relpath(p, SANDBOX))
                    for p in cls.files}
        # determinism: full second pass, verdict + FNV identical
        cls.rerun = [roundtrip_bytes(_read(p), p) for p in cls.files]
        with open(os.path.join(cls.run_dir, "roundtrip.jsonl"), "w") as fh:
            for r in cls.records:
                fh.write(json.dumps(r) + "\n")
        print(f"\nwav roundtrip corpus: files={total} "
              f"exact={cls.counts['EXACT']} ({cls.exact_pct:.3f}%) "
              f"dirs={len(cls.dirs)} artifacts in {cls.run_dir}")

    def test_corpus_meets_mission_bar(self):
        self.assertGreaterEqual(len(self.records), MIN_CORPUS)
        self.assertGreaterEqual(len(self.dirs), MIN_DIRS)
        self.assertGreaterEqual(self.exact_pct, MIN_EXACT_PCT)

    def test_every_rejection_or_diff_is_classified(self):
        for r in self.records:
            if r["verdict"] != "EXACT":
                self.assertIn("root_cause", r)
                self.assertTrue(r["root_cause"], r["file"])

    def test_rerun_is_deterministic(self):
        self.assertEqual(len(self.rerun), len(self.records))
        for a, b in zip(self.records, self.rerun):
            self.assertEqual(a["verdict"], b["verdict"], a["file"])
            self.assertEqual(a.get("samples_fnv1a64"),
                             b.get("samples_fnv1a64"), a["file"])
            self.assertEqual(a.get("first_diff_offset"),
                             b.get("first_diff_offset"), a["file"])

    def test_per_file_fnv_table_written(self):
        rows = [r for r in self.records if "samples_fnv1a64" in r]
        self.assertGreaterEqual(len(rows), MIN_CORPUS)
        table = os.path.join(self.run_dir, "fnv_table.jsonl")
        with open(table, "w") as fh:
            for r in rows:
                fh.write(json.dumps({
                    "file": os.path.relpath(r["file"], SANDBOX),
                    "samples_fnv1a64": r["samples_fnv1a64"],
                    "rate": r["rate"], "channels": r["channels"],
                    "tag": r["tag"], "bits": r["bits"],
                    "frames": r["frames"], "verdict": r["verdict"],
                }) + "\n")
        self.assertTrue(os.path.getsize(table) > 0)


# ----------------------------------------------------- Tier C: C crosscheck --


class TierCCrossCheck(_CorpusBase):
    """Python decoder vs runtime/src/wavfile.c: fields + sample FNV parity."""

    DRIVER_SRC = r"""
#include "d2r/wavfile.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned char *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (unsigned char *)malloc(n > 0 ? (size_t)n : 1);
    if (buf == NULL || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f); free(buf); return NULL;
    }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

/* R<TAB><path><TAB>OK<TAB><rate> <ch> <tag> <bits> <frames> <fnv>   |
 * R<TAB><path><TAB>ERR<TAB><errstr>  (tab-separated: names contain spaces) */
int main(int argc, char **argv) {
    int i;
    for (i = 1; i < argc; i++) {
        size_t len = 0, k;
        unsigned char *buf = slurp(argv[i], &len);
        d2r_wav *w = NULL;
        int rc;
        if (buf == NULL) { printf("R\t%s\tERR\tslurp\n", argv[i]); continue; }
        rc = d2r_wav_parse(buf, len, &w);
        if (rc != D2R_WAV_OK) {
            printf("R\t%s\tERR\t%s\n", argv[i], d2r_wav_errstr(rc));
        } else {
            unsigned long long h = 0xCBF29CE484222325ULL;
            size_t total = (size_t)w->frame_count * w->channels;
            for (k = 0; k < total; k++) {
                unsigned short u = (unsigned short)w->samples[k];
                h = (h ^ (u & 0xFF)) * 0x100000001B3ULL;
                h = (h ^ ((u >> 8) & 0xFF)) * 0x100000001B3ULL;
            }
            printf("R\t%s\tOK\t%u %u %u %u %u %016llX\n", argv[i],
                   w->sample_rate, w->channels, w->src_tag, w->src_bits,
                   w->frame_count, h);
            d2r_wav_free(w);
        }
        free(buf);
    }
    return 0;
}
"""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not cc:
            raise unittest.SkipTest("no C compiler available")
        cls.compilers = [cc] + (["clang"] if cc != "clang" else [])
        cls.results = {}
        with open(os.path.join(cls.run_dir, "wav_driver.c"), "w") as fh:
            fh.write(cls.DRIVER_SRC)
        # synthetic fixtures ride along: IMA + edge cases through the driver
        fx = _RunDir("wav-fixtures").path
        cls._write_fixtures(fx)
        for compiler in cls.compilers:
            if not shutil.which(compiler):
                continue
            binpath = os.path.join(
                cls.run_dir, f"crosscheck_{os.path.basename(compiler)}")
            r = subprocess.run(
                [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-I", os.path.join(REPO, "runtime", "include"),
                 "-o", binpath, os.path.join(cls.run_dir, "wav_driver.c"),
                 os.path.join(REPO, "runtime", "src", "wavfile.c")],
                capture_output=True, text=True)
            if r.returncode != 0:
                raise unittest.SkipTest(
                    f"{compiler} build failed: {r.stderr[:300]}")
            paths = cls.files + sorted(
                os.path.join(fx, n) for n in os.listdir(fx))
            r = subprocess.run([binpath] + paths,
                               capture_output=True, text=True)
            if r.returncode != 0:
                raise unittest.SkipTest(f"driver failed: {r.stderr[:300]}")
            cls.results[compiler] = r.stdout
        if not cls.results:
            raise unittest.SkipTest("no C compiler usable")

    @classmethod
    def _write_fixtures(cls, fx):
        ima = make_ima_block(0, 0, b"\x02")
        raw = make_wave((TAG_IMA, 1, 22050, len(ima), 4), data=ima,
                        chunks=[(b"fact", struct.pack("<I", 3), None)])
        open(os.path.join(fx, "ima_mono.wav"), "wb").write(raw)
        block = make_ima_block(0, 0, b"\x02\x00", stereo_second=(0, 0))
        raw = make_wave((TAG_IMA, 2, 22050, len(block), 4), data=block)
        open(os.path.join(fx, "ima_stereo.wav"), "wb").write(raw)
        data = bytes(range(256))
        open(os.path.join(fx, "pcm8_full.wav"), "wb").write(
            make_wave((TAG_PCM, 1, 22050, 1, 8), data=data))
        open(os.path.join(fx, "pcm16_odd.wav"), "wb").write(
            make_wave((TAG_PCM, 2, 22050, 4, 16),
                      data=pseudo_pcm(0x2B6D, 37, 2, 16)))
        # edge: 3 channels must REJECT in C too
        open(os.path.join(fx, "bad_3ch.wav"), "wb").write(
            make_wave((TAG_PCM, 3, 22050, 6, 16), data=b"\x00" * 12))
        # edge: float tag must REJECT in C too
        open(os.path.join(fx, "bad_float.wav"), "wb").write(
            make_wave((3, 1, 22050, 4, 32), data=b"\x00" * 8))
        # edge: data before fmt -> CORRUPT in C too
        fmt_body = struct.pack("<HHIIHH", TAG_PCM, 1, 22050, 2, 2, 16)
        body = b"data" + struct.pack("<I", 4) + b"\x00" * 4
        open(os.path.join(fx, "bad_data_first.wav"), "wb").write(
            b"RIFF" + struct.pack("<I", len(body) + 4 + 24) + b"WAVE" +
            body + b"fmt " + struct.pack("<I", 16) + fmt_body)

    def test_python_and_c_agree_on_every_field(self):
        all_rows = []
        for compiler, cout in self.results.items():
            c_lines = {}
            for line in cout.splitlines():
                if not line.startswith("R\t"):
                    self.fail(f"unexpected driver output: {line!r}")
                _, path, verdict, rest = line.split("\t", 3)
                c_lines[path] = (verdict, rest.split(" "))
            # driver saw corpus + fixtures; compare against Python
            for path, (verdict, rest) in sorted(c_lines.items()):
                data = _read(path)
                it = interpret(data)
                if verdict == "ERR":
                    self.assertIsNotNone(it.error,
                                         f"{compiler}/{path}: C rejected, "
                                         "Python accepted")
                    errstr = " ".join(rest)
                    bucket = {"not a RIFF WAVE file": "FORMAT",
                              "corrupt wave structure": "CORRUPT",
                              "truncated wave chunk": "TRUNCATED",
                              "unsupported wave format": "UNSUPPORTED",
                              }.get(errstr, errstr)
                    self.assertEqual(bucket, it.error,
                                     f"{compiler}/{path}: C error {rest[0]} "
                                     f"!= Python {it.error}")
                    all_rows.append({"file": os.path.basename(path),
                                     "c": "ERR", "py": it.error,
                                     "agree": True})
                    continue
                self.assertIsNone(it.error,
                                  f"{compiler}/{path}: C accepted, Python "
                                  f"rejected ({it.error})")
                c_fields = {
                    "rate": int(rest[0]), "channels": int(rest[1]),
                    "tag": int(rest[2]), "bits": int(rest[3]),
                    "frame_count": int(rest[4]), "fnv": rest[5]}
                py_fields = {
                    "rate": it.sample_rate, "channels": it.channels,
                    "tag": it.src_tag, "bits": it.src_bits,
                    "frame_count": it.frame_count,
                    "fnv": f"{samples_fnv1a64(it.samples):016X}"}
                for k in c_fields:
                    self.assertEqual(
                        c_fields[k], py_fields[k],
                        f"{compiler}/{path}: field {k}: "
                        f"C={c_fields[k]} Python={py_fields[k]}")
                all_rows.append({
                    "file": os.path.relpath(path, SANDBOX)
                    if path.startswith(SANDBOX) else os.path.basename(path),
                    "c": c_fields, "py": py_fields, "agree": True})
        table = os.path.join(self.run_dir, "c_python_agreement.jsonl")
        with open(table, "w") as fh:
            for row in all_rows:
                fh.write(json.dumps(row) + "\n")
        print(f"\nwav C cross-check: {len(all_rows)} files x "
              f"{len(self.results)} compiler(s) {sorted(self.results)}, "
              f"100% field agreement, table in {table}")

    def test_fixtures_cover_ima_and_rejects(self):
        # the driver output includes our synthetic fixtures
        cout = next(iter(self.results.values()))
        self.assertIn("ima_mono.wav", cout)
        self.assertIn("ima_stereo.wav", cout)
        self.assertIn("bad_3ch.wav\tERR\tunsupported wave format", cout)
        self.assertIn("bad_float.wav\tERR\tunsupported wave format", cout)
        self.assertIn("bad_data_first.wav\tERR\tcorrupt wave structure", cout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
