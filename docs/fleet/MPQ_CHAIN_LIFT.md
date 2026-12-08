# MPQ chain lift — huffman(0x01)+ADPCM(0x40/0x80) in tools/mpq.py
# glm2-mpq-chain-lift (wave 44, bench #20)

Lifts wav-roundtrip's machine-verified chained decompressor into the
fleet's standard extractor (wav-roundtrip PROPOSAL 1). Mission: make the
~4,900-file WAV stratum (~2,200 of d2sfx's 2,329 files are masks
0x41/0x81) reachable through `tools/mpq.py` without regressing the
already-supported corpus.

## What changed (strictly additive)

- NEW section in `tools/mpq.py` (after `decompress_masked`): the nine
  fixed initial-weight huffman tables, `HuffmanDecoder` (FGK adaptive,
  515-item pool), `IMA_STEP` + `adpcm_decompress`, and
  `decompress_masked_chained` (StormLib chain order: huffman -> zlib ->
  pkware -> bzip2 -> adpcm, each stage capped at the sector size).
  Lifted near-verbatim from `tools/wav_roundtrip.py`, where every chain
  sector was verified byte-identical against the compiled public
  StormLib reference (`huff.cpp`/`adpcm.cpp`): 4,858/4,858 huffman +
  4,858/4,858 ADPCM sectors.
- ONE callsite switch: `MpqArchive._decode_unit` now calls
  `decompress_masked_chained` instead of `decompress_masked`. The chained
  function delegates masks 0x00 (stored) and single 0x02/0x08/0x10 to
  `decompress_masked` UNCHANGED, so already-supported payloads are
  byte-identical by construction. `decompress_masked` itself keeps its
  old behavior including the NotImplementedError contract pinned by
  `tools/test_mpq.py`.
- Masks 0x20 (sparse) / lzma still raise NotImplementedError everywhere.
- `extract-subset` needed NO flag change: chained WAVs simply decode
  now (abort-on-first-unsupported only remains for truly unknown masks).

## Sector-method reality (named, sampled)

Blizzard's WAV sectors mix methods per sector: chain masks 0x41 (mono) /
0x81 (stereo), PKWARE 0x08, and verbatim-stored sectors (no mask byte —
`read_block` takes them when `len(chunk) >= want`; their first byte is
raw payload data, e.g. 'R'). Sample census (32 files, 1,879 sectors):
1,835 chained / 26 pkware / 16 stored / 2 other.

## Results (all commands run in this worktree; tables under
`build/glm2-mpq-chain-lift/suite-*/`, gitignored)

- REGRESSION (pre-lift snapshot `build/glm2-mpq-chain-lift/mpq_prelift.py`
  vs post-lift reader, d2data.mpq): 60/60 files sha256-identical
  (strata: 16 EXISTS|COMPRESS + 44 EXISTS). Rerun table sha256-identical.
- CAPABILITY (d2sfx 20 / d2xtalk 6 / d2speech 4 / d2music 2): 32/32
  chained files extracted via `mpq.py` == `wav_roundtrip.read_block_chained`
  bytes, sha256 each (table written); 7 rows additionally match the
  wav-roundtrip lane's recorded sandbox manifest sha256 (temporal
  cross-check). Rerun identical, in-process double-decode identical.
- StormLib spot check: NOT feasible in-lane (no StormLib sources/binary
  on this host) — StormLib identity is inherited via byte-equality with
  the per-sector StormLib-verified reference implementation.

## Truth labels

Byte-truth = the 60 + 32 whole-file sha256 equalities above. Decode
correctness is inherited from the wav-roundtrip lane's StormLib
verification; no audio-quality claims are made here.

## Verify

```
python3 tests/glm_wave2/mpq_chain_lift_test.py    # 19 tests OK (~21 s)
python3 tools/mpq.py extract-subset priv/game/1.14d/d2sfx.mpq \
    --match '(bat[12]|wren[12])\.wav$' --out DIR  # 3 chained WAVs, rc=0
python3 tools/repo_guard.py tree                  # clean
make poc test runtime                             # rc=0
```
