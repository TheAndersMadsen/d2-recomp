# Celview spot-check — pixel verification of census-OK DC6 assets

Lane: wave 44 `glm2-celview-spotcheck`. The asset census
(docs/fleet/ASSET_CENSUS.md) proved 951/971 real files DECODE; this lane
adds the next tier: the decoded PIXELS are verified. Read-only over
`priv/**` and production decoders; PPMs/binaries stay in the gitignored
per-run dir under `build/glm2-celview/` (hashes/dimensions/invariants only
here). `tools/celview.py` ALREADY EXISTED at lane start (the pure-Python
oracle named in runtime/src/dc6_test.c) — per brief NOT touched; the lane
lives in test-owned code and reuses it read-only as the oracle.

## Method

1. `tests/glm_wave2/celview_spotcheck_test.py` generates a small C helper
   into a unique per-run dir, linking ONLY shipped production sources
   `runtime/src/dc6.c + d2pal.c + address_space.c` (the generic runtime
   test link set; build convention from asset_census_harness.c). gcc AND
   clang must build it clean at `-Wall -Wextra -Werror` and agree
   byte-for-byte. The helper decodes every frame through the production
   decoder, applies a palette via `d2r_pal_from_dat_file`, writes a P6 PPM
   for the selected frame and prints per-frame stats:
   `w h npix fnv zeros opaque skip lit0 eol leftover palrt`.
2. Sampling: the census OK list (`run-001/census.json`, verdict OK, dc6)
   mapped onto the census extract; deterministic quotas (font: all,
   monster: all, item: 4, ui: 8) => 14 files, >= 12 required; paths resolve
   case-insensitively with backtracking (case-variant siblings exist:
   `data/LOCAL` vs `data/local`). Palette: census `ACT1/pal.dat` (BGR).
3. Invariants per frame (all MUST hold):
   - a. canvas semantics: `npix == w*h` and file
     `frame_count == directions * frames_per_direction`;
   - b. transparency accounting: `zeros(index buffer) == w*h - opaque +
     lit0`, with counts from an INDEPENDENT RLE walk in the helper (not
     `d2r_dc6_decode_frame`), and the walk clean: `eol == h`, no scanline
     overflow, `leftover == 0`; `lit0` = literal 0x00 bytes inside opaque
     runs (pixel VALUE 0 — the vicious case dc6_test.c exercises);
   - c. palette roundtrip: applied twice -> identical RGB;
   - d. determinism: FNV-1a of the index buffer stable across reruns and
     gcc/clang builds, and equal to `tools/celview.py`'s independent
     decode (import + the documented CLI `celview.py dc6 FILE --hash`);
   - e. end-to-end: the helper's PPM bytes equal a pure-Python
     recomposition (celview.py indices + a palette application in the test).

## Golden case (hand-computed, not round-tripped)

The helper authors a 7x5 DC6 byte-by-byte (v6/flags=1/enc=1, 1x1 frame,
bottom-up storage, mixed runs) with an in-code palette; the test holds the
expected 35 indices as hand-written literals and asserts the production path
(`d2r_dc6_parse` + `d2r_dc6_decode_frame` + `d2r_pal_from_dat`) yields EXACT
PPM bytes (116) plus FNV/walk numbers opaque=20 skip=8 lit0=1 eol=5
zeros=16=35-20+1, identical under both compilers. Indices authored here —
no Blizzard bytes.

## Sample table (run spotcheck-20261008-010852-29e2a623, gcc+clang, 1.7 s)

sha256 = file hash (8 hex); dims/fnv0 = frame 0; all rows PASS. 14 files /
300 frames pixel-verified: buffers exactly w*h, transparency closes to the
byte, C (both compilers) and Python (celview.py) agree on every byte.

| family | sha256 | file | dims | frames | fnv0 |
|---|---|---|---|---|---|
| font | dd740f21 | data/local/font/latin/fontformal10.DC6 | 15x15 | 256 | a0f0720b |
| monster | 5ff1b8c9 | data/global/monsters/OY/TR/OYTRLITTNHTH.dc6 | 56x66 | 12 | c6a98af3 |
| item | 317d28ed | data/global/items/inv9sbu.dc6 | 28x84 | 1 | a06ee22e |
| item | d42f0eb7 | data/global/items/invbet.dc6 | 28x28 | 1 | 66790c05 |
| item | 057931fa | data/global/items/invceh.dc6 | 28x28 | 1 | 090b940e |
| item | 9c9a81d4 | data/global/items/invfed.dc6 | 28x28 | 1 | 90bfafea |
| ui | 9929597a | data/global/ui/BIGMENU/LadderChoiceEXP.dc6 | 256x256 | 4 | 6902f26a |
| ui | 1ff35477 | data/global/ui/BIGMENU/assassintab.dc6 | 36x29 | 2 | 522c76aa |
| ui | 714939f9 | data/global/ui/BIGMENU/barbariantab.dc6 | 36x29 | 2 | 33d6c754 |
| ui | d299543d | data/global/ui/BIGMENU/bnet.DC6 | 256x256 | 12 | 2e5e3ce5 |
| ui | 7a5938fa | data/global/ui/BIGMENU/necromancertab.dc6 | 36x29 | 2 | 0f494159 |
| ui | 3bd838d8 | data/global/ui/BIGMENU/overalltab.dc6 | 85x29 | 2 | a072fe35 |
| ui | ec03e9a8 | data/global/ui/BIGMENU/paladintab.dc6 | 36x29 | 2 | 5b8c6349 |
| ui | 23cc1db7 | data/global/ui/BIGMENU/sorceresstab.dc6 | 36x29 | 2 | 70cb0e74 |

## Honesty notes

- Invariant + cross-implementation + determinism evidence, NOT human visual
  confirmation: a wrong palette would still pass (both legs apply the SAME
  palette to the SAME indices).
- Sample bias: the extract is the 1.14d `patch_d2.mpq` decodable payload —
  what a repack tool touched, mostly rebuilt UI screens (140/151 of
  census-OK DC6), so fonts/items/monsters are thinly represented here.
- Census-OK inputs only (the 20 census-FAIL files do not decode end-to-end);
  no game bytes left the gitignored run dir.

## Reproduce

    python3 tests/glm_wave2/celview_spotcheck_test.py -v
    # needs build/glm2-asset-census/{run-001,extract-001}; else SKIP
