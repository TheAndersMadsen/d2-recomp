#!/usr/bin/env python3
"""datahash.py — the realm hello version/dataHash gate's hash (slice 1).

BUNDLES §1.4 (protocol spec, clean-room source): d2o's dataHash is
FNV-1a-32 (basis 2166136261, prime 16777619) over the concatenated raw text
of the excel tables, rendered as 8 hex chars; the realm checks it on hello
and answers `dataMismatch` on mismatch (§1.7.1).

ADOPTION §6 pins ours: dataHash = FNV over OUR COMPILED excel corpus (the
excel_compile.c output), with the dataProfile naming the MPQ set + version.

Slice 2 pinned the CALL-SITE policy in dataprofile.py (WHICH tables — the
36 k_schemas[] entries — in WHICH order, over the COMPILED .bin bytes, and
the hello.data dataProfile schema; slice 3 added the mpq/version pins and
the full-profile gate). This module stays the hash itself: data_hash()
takes an explicit ordered iterable so the policy lives at the call site.

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

# BUNDLES §1.4: FNV-1a-32 basis and prime, verbatim constants.
FNV_BASIS = 2166136261
FNV_PRIME = 16777619
FNV_MASK = 0xFFFFFFFF


def fnv1a32(data: bytes, *, basis: int = FNV_BASIS) -> int:
    """FNV-1a 32-bit over bytes (the algorithm named in BUNDLES §1.4)."""
    h = basis & FNV_MASK
    for byte in data:
        h ^= byte
        h = (h * FNV_PRIME) & FNV_MASK
    return h


def data_hash(tables) -> str:
    """dataHash over an ORDERED iterable of raw table texts (bytes).

    Concatenation order is the caller's policy (TODO above, ADOPTION §9 Q9);
    this function only fixes the hash: FNV-1a-32 over the concatenation,
    rendered as 8 lowercase hex chars (BUNDLES §1.4).
    """
    h = FNV_BASIS
    for blob in tables:
        h = fnv1a32(bytes(blob), basis=h)
    return f"{h:08x}"


# ADOPTION §6: `dataMismatch` is the hello-refusal code when hashes differ.
ERROR_DATA_MISMATCH = "dataMismatch"


if __name__ == "__main__":
    # Self-check against the standard FNV-1a vectors the spec's constants
    # imply (basis/primes are the public FNV-1a defaults, BUNDLES §1.4).
    assert fnv1a32(b"") == 0x811C9DC5
    assert fnv1a32(b"a") == 0xE40C292C
    assert fnv1a32(b"foobar") == 0xBF9CF968
    assert data_hash([b"a", b"b"]) == data_hash([b"ab"])
    assert data_hash([b"ab"]) != data_hash([b"ba"])  # order matters
    print("datahash: self-check ok")
