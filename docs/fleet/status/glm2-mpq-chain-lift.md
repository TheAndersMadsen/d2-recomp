# status — glm2-mpq-chain-lift (wave 44, bench #20)

LANDED (pending root commit).

- tools/mpq.py: additive chain lift complete. New section (huffman tables
  + HuffmanDecoder + ADPCM + decompress_masked_chained) lifted near-verbatim
  from tools/wav_roundtrip.py; single callsite switch in _decode_unit;
  decompress_masked untouched (NotImplementedError contract intact).
- tools/mpq.py extract-subset: extracts chained (0x41/0x81) WAVs with no
  flag needed; previously aborted the whole run on the first one.
- Suite: tests/glm_wave2/mpq_chain_lift_test.py — 19 tests OK (~21 s):
  Tier A synthetic (table identity vs wav_roundtrip, masked==chained on
  supported masks, rejections pinned, ADPCM known answers, huffman
  structural + cross-module agreement); Tier B regression (60 pre-lift ==
  post-lift files) + capability (32 chained files mpq.py==wav_roundtrip,
  1,835 chain sectors) with SKIP convention.
- Gates: make poc test runtime rc=0; repo_guard tree clean; rerun stable
  x2 (table sha256s identical).
- Doc: docs/fleet/MPQ_CHAIN_LIFT.md. Evidence tables under
  build/glm2-mpq-chain-lift/ (gitignored).
