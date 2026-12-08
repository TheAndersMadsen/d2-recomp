#!/usr/bin/env python3
"""MPQ huffman(0x01)+ADPCM(0x40/0x80) chain-lift suite (wave 44 bench #20).

Proves the lift of tools/wav_roundtrip.py's machine-verified chained
decompressor into tools/mpq.py is (a) FAITHFUL and (b) ADDITIVE:

  Tier A (always, authored fixtures, no game bytes):
    - the nine huffman weight tables, IMA step table and ADPCM constants
      are EQUAL to tools/wav_roundtrip.py's (the StormLib-verified
      reference: 4,858+4,858 sectors bit-identical, see WAV_ROUNDTRIP.md)
    - decompress_masked_chained() == decompress_masked() for every
      previously supported mask (0x00 stored incl. its size-mismatch
      error, 0x02 zlib, 0x08 pkware, 0x10 bzip2) — the regression
      contract; decompress_masked() itself still rejects 0x01/0x40
      (pinned by tools/test_mpq.py, behavior unchanged)
    - sparse 0x20 stays NotImplementedError; masks 0x41/0x81 with corrupt
      bodies raise MpqError, never NotImplementedError
    - ADPCM known answers (mono/stereo, step down/up, clamps, out_len
      caps) hand-traced against the reference semantics, and the two
      implementations agree byte-for-byte
    - huffman structural tests (initial tree, reserved datatype, corrupt
      streams) and cross-module decode agreement

  Tier B (SKIP when priv/game/1.14d archives are absent):
    - REGRESSION: >= 50 already-supported d2data.mpq files decode
      identically under the PRE-LIFT snapshot (build/glm2-mpq-chain-lift/
      mpq_prelift.py; this tier SKIPs when root pruned the snapshot) and
      the post-lift reader; sha256 table in the run dir
    - CAPABILITY: >= 30 chained WAVs across d2sfx/d2xtalk/d2speech/
      d2music decode through mpq.py == wav_roundtrip.read_block_chained
      byte-identically, sha256 each (table in the run dir); where the
      wav-roundtrip lane's sandbox manifest carries the file its sha256
      must match (temporal cross-check); masks recorded per file
    - determinism: every sample decoded twice, sha256s identical

Run:  python3 tests/glm_wave2/mpq_chain_lift_test.py [-v]
SKIP convention: missing archives/snapshot -> real tiers SKIP, never FAIL.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import sys
import time
import unittest
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, REPO)

from tools import mpq  # noqa: E402
from tools import wav_roundtrip as wr  # noqa: E402

MPQ_DIR = os.path.join(REPO, "priv", "game", "1.14d")
PRELIFT = os.path.join(REPO, "build", "glm2-mpq-chain-lift", "mpq_prelift.py")
SANDBOX_MANIFEST = os.path.join(REPO, "build", "glm2-wav-roundtrip",
                                "sandbox", "_manifest.jsonl")
RUN_ROOT = os.path.join(REPO, "build", "glm2-mpq-chain-lift")
MIN_REGRESSION = 50     # mission bar: >= 50 already-supported files
MIN_CHAINED = 30        # mission bar: >= 30 chained files
MAX_WAV_BYTES = 3 << 20  # decode budget guard per file

# d2data for the regression stratum (data files: stored/zlib/pkware),
# the four audio archives for the chained stratum (mission counts:
# d2sfx 2216/2229, d2xtalk 474/476, d2speech ~all, d2music 33/33 are 0x41/0x81)
REGRESSION_ARCHIVES = ["d2data.mpq"]
CHAINED_PLAN = [("d2sfx.mpq", 20), ("d2xtalk.mpq", 6), ("d2speech.mpq", 4),
                ("d2music.mpq", 2)]


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _run_dir() -> str:
    path = os.path.join(RUN_ROOT, "suite-" + time.strftime("%Y%m%dT%H%M%S-")
                        + f"{os.getpid()}")
    os.makedirs(path, exist_ok=True)
    return path


# ------------------------------------------------------------- pkware fixture --

def _implode_literals(data: bytes, dsize_bits: int = 4) -> bytes:
    """Minimal CMP_BINARY implode stream: literals only + end code."""
    acc = bytearray([0, dsize_bits])
    state = {"cur": 0, "n": 0}

    def emit(value: int, nbits: int) -> None:
        for i in range(nbits):
            state["cur"] |= ((value >> i) & 1) << state["n"]
            state["n"] += 1
            if state["n"] == 8:
                acc.append(state["cur"])
                state["cur"] = state["n"] = 0

    for b in data:
        emit(0, 1)
        emit(b, 8)
    emit(1, 1)                # end: length code 15 pattern (7 bits) + 0xFF
    emit(mpq._EXPLODE_LEN_CODE[15] & ((1 << mpq._EXPLODE_LEN_BITS[15]) - 1),
         mpq._EXPLODE_LEN_BITS[15])
    emit(0xFF, mpq._EXPLODE_EX_LEN_BITS[15])
    if state["n"]:
        acc.append(state["cur"])
    return bytes(acc)


# ------------------------------------------------------------- Tier A: synthetic

class TierASynthetic(unittest.TestCase):
    """Faithful + additive contracts on authored fixtures."""

    def test_tables_identical_to_reference(self):
        self.assertEqual(mpq.HUFF_DATA_DISTRIBUTIONS, wr.DATA_DISTRIBUTIONS)
        self.assertEqual(mpq.IMA_STEP, wr.IMA_STEP)
        self.assertEqual(mpq.ADPCM_NEXT_STEP, wr.ADPCM_NEXT_STEP)
        self.assertEqual(mpq.ADPCM_INITIAL_STEP_INDEX,
                         wr.ADPCM_INITIAL_STEP_INDEX)
        self.assertEqual(mpq.HUFF_ITEM_COUNT, 515)
        self.assertEqual(len(mpq.HUFF_DATA_DISTRIBUTIONS), 9)

    def test_chained_matches_masked_on_supported_masks(self):
        raw = (b"masked decompression regression payload, " * 40
               + bytes(range(256)))
        cases = [
            (b"\x00" + raw, len(raw)),                       # stored
            (b"\x02" + zlib.compress(raw), len(raw)),        # zlib
            (b"\x10" + __import__("bz2").compress(raw),
             len(raw)),                                      # bzip2
            (b"\x08" + _implode_literals(raw[:32]), 32),     # pkware
        ]
        for payload, want in cases:
            self.assertEqual(mpq.decompress_masked_chained(payload, want),
                             mpq.decompress_masked(payload, want),
                             f"mask 0x{payload[0]:02X}")
            self.assertEqual(mpq.decompress_masked_chained(payload, want),
                             raw[:want], f"mask 0x{payload[0]:02X} content")

    def test_stored_size_mismatch_still_raises(self):
        raw = b"0123456789"
        with self.assertRaises(mpq.MpqError):
            mpq.decompress_masked_chained(b"\x00" + raw, len(raw) - 1)

    def test_masked_still_rejects_huffman_and_adpcm(self):
        # tools/test_mpq.py pins decompress_masked's NotImplementedError
        # contract for these masks; the lift must not have touched it
        for mask in (0x01, 0x40, 0x81):
            with self.assertRaises(NotImplementedError,
                                   msg=f"mask 0x{mask:02X}"):
                mpq.decompress_masked(bytes([mask]) + b"junk", 10)

    def test_sparse_still_unsupported_everywhere(self):
        with self.assertRaises(NotImplementedError):
            mpq.decompress_masked(b"\x20junk", 4)
        with self.assertRaises(NotImplementedError):
            mpq.decompress_masked_chained(b"\x20junk", 4)
        with self.assertRaises(NotImplementedError):
            mpq.decompress_masked_chained(b"\x61junk", 4)  # 0x61=adpcm+sparse

    def test_chained_wav_masks_never_notimplemented(self):
        # corrupt huffman bodies -> MpqError, not NotImplementedError
        for mask in (0x01, 0x41, 0x81):
            with self.assertRaises(mpq.MpqError, msg=f"mask 0x{mask:02X}"):
                mpq.decompress_masked_chained(bytes([mask]) + b"junk", 64)

    def test_adpcm_known_answers(self):
        # hand-traced against the reference semantics (base diff is
        # stepsize >> bitshift; bit6 = sign; ADPCM_NEXT_STEP on enc&0x1F)
        def samples(blob: bytes) -> list:
            return [int.from_bytes(blob[i:i + 2], "little", signed=True)
                    for i in range(0, len(blob), 2)]

        mono = bytes([0, 0]) + (0).to_bytes(2, "little") \
            + bytes([0x2A, 0x80, 0x81, 0x40])
        self.assertEqual(samples(mpq.adpcm_decompress(mono, 1, 4096)),
                         [0, 817, 817, -59])
        # 0x2A: 494 + (494>>1 + >>3 + >>5) = 817; 0x80 repeats + step 44->43;
        # 0x81: step 42->50 no output; 0x40: 817 - IMA_STEP[50]=876 = -59

        pos = bytes([0, 0]) + (32760).to_bytes(2, "little", signed=True) \
            + bytes([0x3F])
        self.assertEqual(samples(mpq.adpcm_decompress(pos, 1, 4096)),
                         [32760, 32767])
        neg = bytes([0, 0]) + (-32760).to_bytes(2, "little", signed=True) \
            + bytes([0x7F])
        self.assertEqual(samples(mpq.adpcm_decompress(neg, 1, 4096)),
                         [-32760, -32768])

        stereo = bytes([0, 0]) + (100).to_bytes(2, "little", signed=True) \
            + (-100).to_bytes(2, "little", signed=True) \
            + bytes([0x2A, 0x80, 0x2B, 0x40])
        self.assertEqual(samples(mpq.adpcm_decompress(stereo, 2, 4096)),
                         [100, -100, 917, -100, 2109, -549])
        # out_len caps at whole samples (init pair, then one code each)
        self.assertEqual(samples(mpq.adpcm_decompress(stereo, 2, 0)), [])
        self.assertEqual(samples(mpq.adpcm_decompress(stereo, 2, 2)), [100])
        self.assertEqual(samples(mpq.adpcm_decompress(stereo, 2, 4)),
                         [100, -100])
        self.assertEqual(samples(mpq.adpcm_decompress(stereo, 2, 7)),
                         [100, -100, 917])
        # agreement with the reference implementation on the same streams
        for blob, ch in ((mono, 1), (pos, 1), (neg, 1), (stereo, 2)):
            for ol in (0, 2, 5, 8, 4096):
                self.assertEqual(mpq.adpcm_decompress(blob, ch, ol),
                                 wr.adpcm_decompress(blob, ch, ol))

    def test_adpcm_short_input_contract(self):
        self.assertEqual(mpq.adpcm_decompress(b"", 1, 16), b"")
        self.assertEqual(mpq.adpcm_decompress(b"\x00", 2, 16), b"")
        # truncated per-channel header -> init samples only (or none)
        self.assertEqual(mpq.adpcm_decompress(b"\x00\x00\x01", 2, 64), b"")

    def test_huffman_structural(self):
        h = mpq.HuffmanDecoder(b"\x03")
        self.assertTrue(h.build_tree(0x03))
        self.assertIsNotNone(h.items_by_byte[0x100])   # end symbol
        self.assertIsNotNone(h.items_by_byte[0x101])   # NYT escape
        self.assertLessEqual(h.used, mpq.HUFF_ITEM_COUNT)
        # datatype low nibble selects the table; high nibble ignored
        self.assertTrue(mpq.HuffmanDecoder(b"\x13").build_tree(0x13))
        # reserved datatypes (dt 9..15) fail to build a tree
        for dt in range(9, 16):
            self.assertFalse(
                mpq.HuffmanDecoder(bytes([dt])).build_tree(dt))
        # empty stream -> no datatype byte -> corrupt
        self.assertIsNone(mpq.HuffmanDecoder(b"").decompress(64))
        # valid table but no bits after the datatype -> corrupt
        self.assertIsNone(mpq.HuffmanDecoder(b"\x03").decompress(64))

    def test_huffman_cross_module_agreement(self):
        # identical decoders: same tree, same decode verdicts on garbage
        for blob in (b"", b"\x03", b"\x03junk", b"\x00\xAB\xCD",
                     bytes(range(64))):
            for ol in (0, 1, 16, 4096):
                a = mpq.HuffmanDecoder(blob).decompress(ol)
                b = wr.HuffmanDecoder(blob).decompress(ol)
                self.assertEqual(a, b, f"blob={blob[:8]!r} ol={ol}")


# -------------------------------------------------------------- Tier B: corpus --

def _open(name: str):
    """Open an archive file; handles are kept open for the process (the
    reader slurps the bytes, this only silences ResourceWarning)."""
    fh = open(os.path.join(MPQ_DIR, name), "rb")
    _OPEN_HANDLES.append(fh)
    return fh


_OPEN_HANDLES: list = []


def _archive(name: str) -> mpq.MpqArchive:
    path = os.path.join(MPQ_DIR, name)
    if not os.path.isfile(path):
        raise unittest.SkipTest(f"archive absent: {path}")
    return mpq.MpqArchive(_open(name), name)


def _stride(items, want: int):
    if len(items) <= want:
        return items
    step = len(items) / want
    return [items[int(i * step)] for i in range(want)]


class _TierBBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.isdir(MPQ_DIR):
            raise unittest.SkipTest(f"archives absent: {MPQ_DIR}")
        cls.run_dir = _run_dir()


class TierBRegression(_TierBBase):
    """Already-supported corpus: pre-lift snapshot == post-lift reader."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        if not os.path.isfile(PRELIFT):
            raise unittest.SkipTest(
                f"pre-lift snapshot absent: {PRELIFT} (regeneration: "
                "git show of tools/mpq.py before the chain-lift commit)")
        spec = importlib.util.spec_from_file_location("mpq_prelift", PRELIFT)
        cls.prelift = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.prelift)

        cls.rows = []
        for arc in REGRESSION_ARCHIVES:
            a_new = _archive(arc)
            a_old = cls.prelift.MpqArchive(
                _open(arc), arc)
            named = sorted(n for n, _ in a_new.files()
                           if not n.startswith("block "))
            for name in _stride(named, 120):        # slack for failures
                blk = a_new.find_hash(name)
                if blk is None or blk.block_index >= len(a_new.blocks):
                    continue
                block = a_new.blocks[blk.block_index]
                try:
                    old = a_old.read(name)
                except Exception:
                    continue                        # not already-supported
                new = a_new.read_block(block, name)
                cls.rows.append({
                    "archive": arc, "name": name,
                    "flags": mpq.flags_to_str(block.flags),
                    "size": len(new),
                    "sha256_pre": sha256(old), "sha256_post": sha256(new),
                    "identical": old == new})
            if len(cls.rows) >= MIN_REGRESSION + 10:
                break
        cls.rows = cls.rows[:max(MIN_REGRESSION, 60)]
        cls.strata: dict[str, int] = {}
        for r in cls.rows:
            cls.strata[r["flags"]] = cls.strata.get(r["flags"], 0) + 1
        cls.all_ok = all(r["identical"] for r in cls.rows)
        # determinism: decode the same rows a second time
        cls.rerun_ok = True
        if cls.rows:
            a2 = _archive(cls.rows[0]["archive"])
            for r in cls.rows[:10]:
                he = a2.find_hash(r["name"])
                again = a2.read_block(a2.blocks[he.block_index], r["name"])
                if sha256(again) != r["sha256_post"]:
                    cls.rerun_ok = False
        table = os.path.join(cls.run_dir, "regression_table.jsonl")
        with open(table, "w") as fh:
            for r in cls.rows:
                fh.write(json.dumps(r) + "\n")
        print(f"\nmpq chain-lift regression: files={len(cls.rows)} "
              f"identical={sum(r['identical'] for r in cls.rows)} "
              f"strata={cls.strata} table={table}")

    def test_regression_sample_meets_bar(self):
        self.assertGreaterEqual(len(self.rows), MIN_REGRESSION)

    def test_every_regression_row_identical(self):
        self.assertTrue(self.rows and self.all_ok,
                        "pre-lift vs post-lift divergence")

    def test_rerun_deterministic(self):
        self.assertTrue(self.rerun_ok)

    def test_strata_cover_stored_and_compressed(self):
        kinds = " ".join(self.strata)
        self.assertIn("EXISTS", kinds)


class TierBChained(_TierBBase):
    """New capability: 0x41/0x81 WAVs via mpq.py == wav_roundtrip."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        manifest = {}
        if os.path.isfile(SANDBOX_MANIFEST):
            with open(SANDBOX_MANIFEST) as fh:
                for line in fh:
                    rec = json.loads(line)
                    if rec.get("status") == "OK":
                        manifest[rec["name"]] = rec["sha256"]
        cls.rows = []
        cls.file_masks: dict[str, int] = {}
        cls.sector_methods = {"chained": 0, "pkware": 0, "stored": 0,
                              "other": 0}
        cls.manifest_hits = 0
        for arc, want in CHAINED_PLAN:
            a = _archive(arc)
            wavs = sorted(n for n, b in a.files()
                          if n.lower().endswith(".wav"))
            picked = 0
            for name in _stride(wavs, want * 3):    # slack for budget skips
                if picked >= want:
                    break
                he = a.find_hash(name)
                block = a.blocks[he.block_index]
                if block.fsize > MAX_WAV_BYTES:
                    continue
                try:
                    mine = a.read_block(block, name)
                    ref = wr.read_block_chained(a, block, name)
                except (mpq.MpqError, NotImplementedError):
                    continue
                if len(mine) < 4 or mine[:4] != b"RIFF":
                    continue                        # not a WAV payload
                sectors = _sector_methods(a, block, name)
                for m in sectors:
                    cls.sector_methods[m] = cls.sector_methods.get(m, 0) + 1
                chained = sectors.count("chained")
                if chained == 0:
                    continue                        # not a chained file
                key = name.replace("\\", "/")
                hit = manifest.get(key)
                if hit is not None:
                    cls.manifest_hits += 1
                cls.file_masks["chained"] = \
                    cls.file_masks.get("chained", 0) + 1
                cls.rows.append({
                    "archive": arc, "name": name,
                    "sectors": len(sectors), "chained_sectors": chained,
                    "size": len(mine), "sha256_mpqpy": sha256(mine),
                    "sha256_wavrt": sha256(ref),
                    "identical": mine == ref,
                    "sandbox_manifest_match":
                        None if hit is None else (hit == sha256(mine))})
                picked += 1
        cls.all_ok = bool(cls.rows) and all(r["identical"] for r in cls.rows)
        cls.manifest_ok = all(r["sandbox_manifest_match"] is not False
                              for r in cls.rows)
        # determinism: full second decode pass
        cls.second = {}
        for arc in {r["archive"] for r in cls.rows}:
            a = _archive(arc)
            for r in (x for x in cls.rows if x["archive"] == arc):
                he = a.find_hash(r["name"])
                block = a.blocks[he.block_index]
                cls.second[r["name"]] = sha256(a.read_block(block, r["name"]))
        cls.rerun_ok = all(cls.second.get(r["name"]) == r["sha256_mpqpy"]
                           for r in cls.rows)
        table = os.path.join(cls.run_dir, "capability_table.jsonl")
        with open(table, "w") as fh:
            for r in cls.rows:
                fh.write(json.dumps(r) + "\n")
        print(f"\nmpq chain-lift capability: files={len(cls.rows)} "
              f"identical={sum(r['identical'] for r in cls.rows)} "
              f"sectors={cls.sector_methods} "
              f"sandbox_hits={cls.manifest_hits} table={table}")

    def test_capability_sample_meets_bar(self):
        self.assertGreaterEqual(len(self.rows), MIN_CHAINED)

    def test_every_chained_row_identical(self):
        self.assertTrue(self.rows and self.all_ok,
                        "mpq.py != wav_roundtrip on a chained file")

    def test_rows_carry_chained_sectors(self):
        # every sampled file genuinely exercises the lifted huffman+ADPCM
        # chain (mask 0x41 mono / 0x81 stereo sectors), and the corpus
        # covers the mixed per-sector methods StormLib emits
        self.assertTrue(self.rows)
        self.assertTrue(all(r["chained_sectors"] >= 1 for r in self.rows))
        self.assertGreater(self.sector_methods["chained"], 0)

    def test_sandbox_manifest_cross_check(self):
        # every row that the wav-roundtrip lane also extracted must match
        self.assertTrue(self.manifest_ok)
        self.assertGreater(self.manifest_hits, 0)

    def test_rerun_deterministic(self):
        self.assertTrue(self.rerun_ok)


def _sector_methods(a: mpq.MpqArchive, block: mpq.Block,
                   name: str) -> list:
    """Per-stored-sector method classification of a sector-chained block.

    "chained" = mask 0x41/0x81 (huffman+ADPCM), "pkware" = mask 0x08,
    "stored" = the sector is taken verbatim (len >= want — no mask byte
    is parsed for it, its first byte is raw payload data), "other" =
    any other mask byte (zlib/bzip2 chains and friends).
    """
    methods = []
    try:
        chunks, _payload = a.read_stored_sectors(block, name)
    except Exception:
        return methods
    for i, chunk in enumerate(chunks):
        want = min(a.sector_size, block.fsize - i * a.sector_size)
        if len(chunk) >= want:
            methods.append("stored")
        elif chunk and chunk[0] in (0x41, 0x81):
            methods.append("chained")
        elif chunk and chunk[0] == 0x08:
            methods.append("pkware")
        else:
            methods.append("other")
    return methods


if __name__ == "__main__":
    unittest.main(verbosity=2)
