#!/usr/bin/env python3
"""Tests for tools/realm/datahash.py (realm slice 1: hello dataHash gate).

Pure stdlib unittest on SYNTHETIC fixtures, mirroring tests/glm_wave2/ style:

  * FNV-1a-32 against the public test vectors implied by the constants
    pinned in BUNDLES §1.4 (basis 2166136261, prime 16777619),
  * data_hash() concatenation semantics (order-sensitive, streaming),
  * the 8-hex-char rendering the realm compares on hello,
  * the `dataMismatch` refusal-code constant (BUNDLES §1.7.1).

Run:  python3 tests/realm/datahash_test.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import datahash  # noqa: E402


class Fnv1a32Tests(unittest.TestCase):
    def test_public_vectors(self):
        # Standard FNV-1a 32-bit vectors — the constants BUNDLES §1.4 pins
        # are the public FNV-1a defaults, so these must hold exactly.
        self.assertEqual(datahash.fnv1a32(b""), 2166136261)
        self.assertEqual(datahash.fnv1a32(b"a"), 0xE40C292C)
        self.assertEqual(datahash.fnv1a32(b"foobar"), 0xBF9CF968)

    def test_matches_reference_inline_loop(self):
        h = 2166136261
        for b in b"hello world":
            h = ((h ^ b) * 16777619) & 0xFFFFFFFF
        self.assertEqual(datahash.fnv1a32(b"hello world"), h)

    def test_explicit_basis_chaining(self):
        # data_hash chains per-table by feeding each result as next basis.
        chained = datahash.fnv1a32(b"b", basis=datahash.fnv1a32(b"a"))
        self.assertEqual(chained, datahash.fnv1a32(b"ab"))


class DataHashTests(unittest.TestCase):
    def test_renders_eight_lowercase_hex_chars(self):
        out = datahash.data_hash([b"data\\global\\excel\\levels.txt"])
        self.assertRegex(out, r"^[0-9a-f]{8}$")

    def test_concatenation_is_order_sensitive(self):
        ab = datahash.data_hash([b"levels", b"monstats"])
        ba = datahash.data_hash([b"monstats", b"levels"])
        joined = datahash.data_hash([b"levelsmonstats"])
        self.assertEqual(ab, joined)
        self.assertNotEqual(ab, ba)

    def test_empty_table_set_is_the_fnv_basis(self):
        self.assertEqual(datahash.data_hash([]), "811c9dc5")

    def test_distinct_corpora_distinct_hashes(self):
        ours = datahash.data_hash([b"compiled 1.14b corpus tables"])
        theirs = datahash.data_hash([b"compiled 1.14d corpus tables"])
        self.assertNotEqual(ours, theirs)

    def test_data_mismatch_code_pinned(self):
        # BUNDLES §1.7.1: hello with a differing dataHash -> dataMismatch.
        self.assertEqual(datahash.ERROR_DATA_MISMATCH, "dataMismatch")


if __name__ == "__main__":
    unittest.main(verbosity=2)
