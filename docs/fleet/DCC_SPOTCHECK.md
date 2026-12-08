# DCC spot-check — pixel verification of census-OK DCC assets

Lane: wave 44 `glm2-dcc-pixel-tier` (succeeds glm2-celview-spotcheck).
The census (docs/fleet/ASSET_CENSUS.md) proved all 679 real DCCs DECODE
with `streams_exact=1`; this lane adds the pixel tier. Read-only over
`priv/**` + production decoders; artifacts under gitignored
`build/glm2-dcc-pixel/`; `tools/celview.py` NOT touched (read-only oracle).

## Method

1. `tests/glm_wave2/dcc_spotcheck_test.py` generates a C helper into a
   unique per-run dir linking ONLY `runtime/src/dcc.c + d2pal.c +
   address_space.c`; gcc AND clang build clean at `-Wall -Wextra -Werror`
   and agree byte-for-byte. It decodes EVERY direction/frame, prints
   stats, concatenates all frame pixels into `<out>.allbin` (+ one PPM).
2. Sampling: census OK list (`run-001/census.json`, verdict OK, dcc);
   quotas: both `dirs=16` files + one per `chars/CLASS/ARMOR` family,
   top-up to 14 => 16 files (>= 12 required); priv/ fallback; SKIP if no
   evidence source.
3. Structural invariants per file: (a) decoded directions == header
   `directions`, frames per direction == `fpd`; (b) `streams_exact == 1`,
   read == declared on every sized sub-stream; (c) trailing-bit
   accounting: an INDEPENDENT rebuild of each direction's bit layout
   (fixed 62-bit header + crazy-width frame-header bits + stream-size
   fields + 256-bit palette bitmap + consumed bits) must land within
   [0, 8) bits of the payload end — C helper and Python walk agree;
   (d) census detail match.
4. Agreement + determinism: celview.py decodes the SAME bytes; the full
   pixel blob (every direction, every frame) must be BYTE-IDENTICAL to
   the helper's allbin; dims, per-frame FNV, Python exact/pcd/endpad,
   the CLI idxhash, and helper PPM vs pure-Python recomposition must
   all match; stable across reruns and gcc/clang.

## Golden case (hand-computed, honestly scoped)

A byte-exact golden IS achievable for DCC and is included: the test
authors a minimal DCC byte-by-byte (1 direction, 1 frame, 6x6 box, 2x2
cells, displacement coding only); the expected 36 indices were derived
BY HAND from `docs/reversing/GFX_FORMATS.md` §DCC BEFORE any decoder
ran (dcc_test.c fixture-A anchoring, different geometry: 2-bit-code ring
with transparent slots, 1-bit-code cell, 15-continuation chain to raw
code 27 at palette count 29, 0-displacement uniform-transparent).
Asserted: `.bin`/allbin == Python oracle == hand literals under both
compilers; pcd 84 bits, endpad 5, palette 29, CLI idxhash equal. Scope:
authored paths only; seen-cell masks/raw streams covered by leg 4 +
dcc_test.c (unit tier).

## Sample table (run spotcheck-20261008-014217-d89bb22c, gcc+clang, 2.2 s)

sha256 8-hex; box0/pal0 = direction 0; endpad = worst trailing bits (< 8 clean). All 16 PASS.

| family | sha256 | file | dirs×fpd | frames | box0 | pal0 | endpad | fnv0 |
|---|---|---|---|---|---|---|---|---|
| AI/S1 | 26c5ce6b | data/global/chars/AI/S1/AIS1MEDNUBOW.dcc | 16x8 | 128 | 10x8 | 26 | 6 | 2b1ab978 |
| DZ/LA | 6da52f78 | data/global/chars/DZ/LA/DZLALITTN2HS.dcc | 16x10 | 160 | 9x32 | 46 | 7 | dd0ceddc |
| AI/HD | 939b11a1 | data/global/chars/AI/HD/AIHDBHMNUHTH.dcc | 1x8 | 8 | 22x14 | 45 | 6 | f43c2160 |
| AI/LA | c84308da | data/global/chars/AI/LA/AILAHVYNU2HS.dcc | 1x8 | 8 | 13x18 | 39 | 5 | 472c6937 |
| AI/LG | a2dfc12e | data/global/chars/AI/LG/AILGHVYNUHTH.dcc | 1x8 | 8 | 21x54 | 59 | 0 | e3b14625 |
| AI/LH | 15ddf918 | data/global/chars/AI/LH/AILHAXFNUHT2.dcc | 1x8 | 8 | 13x14 | 51 | 3 | f0d28bd6 |
| AI/RA | 3f71cbaf | data/global/chars/AI/RA/AIRAHVYNU1HT.dcc | 1x8 | 8 | 10x13 | 38 | 6 | 584bed24 |
| AI/RH | 605a7be5 | data/global/chars/AI/RH/AIRHAXENU1HS.dcc | 1x8 | 8 | 31x23 | 66 | 4 | 1d9b11e9 |
| AI/S1 | 01dd5064 | data/global/chars/AI/S1/AIS1HVYNU2HS.dcc | 1x8 | 8 | 13x12 | 22 | 3 | f48a880d |
| AI/S2 | 32a06278 | data/global/chars/AI/S2/AIS2HVYNU2HS.dcc | 1x8 | 8 | 12x15 | 54 | 4 | 4115a728 |
| AI/SH | 140dab9c | data/global/chars/AI/SH/AISHBSHNUHTH.dcc | 1x8 | 8 | 23x37 | 69 | 7 | ba8bc5bf |
| AI/TR | 16229f6d | data/global/chars/AI/TR/AITRHVYNUHTH.dcc | 1x8 | 8 | 16x25 | 73 | 5 | c50cf6bd |
| AM/LH | 0d8faf5f | data/global/chars/AM/LH/AMLHam1NUBOW.dcc | 1x8 | 8 | 39x24 | 74 | 0 | 1963fe57 |
| AM/RH | 4ac2959f | data/global/chars/AM/RH/AMRHAM3NU2HT.dcc | 1x8 | 8 | 17x26 | 56 | 2 | 07319452 |
| BA/HD | c7e82bc4 | data/global/chars/BA/HD/BAHDBA1NUHTH.dcc | 1x8 | 8 | 15x16 | 60 | 3 | 39f754f8 |
| DZ/HD | 0cbc5f06 | data/global/chars/DZ/HD/DZHDBHMNUHTH.dcc | 1x6 | 6 | 24x15 | 43 | 0 | 81f5c844 |

## Agreement totals

16 files / 46 directions / 398 frames: the shipped C decoder and
celview.py agree on EVERY byte (full-blob compare), all dimensions, all
stream accounting. Exercised: 4410 equal-cell bits + 1531 encoding/
raw-stream bits; flags 1, 2, 3 all occur. No disagreement => nothing to
classify. (Theoretical top-first vs bottom-first equal-cell divergence
never triggered; dcc_test.c covers overlaps at the unit tier.)

## Honesty notes

- Cross-implementation + invariant evidence, NOT human visual
  confirmation; shared-misreading risk mitigated by dcc_test.c paper
  fixtures + the golden. DCCs sampled are 100% `chars/` animations.
- endpad < 8 fails on trailing junk; census-OK inputs; no game bytes in git.

## Reproduce

    python3 tests/glm_wave2/dcc_spotcheck_test.py -v
    # needs build/glm2-asset-census/{run-001,extract-001}; else SKIP
