# outbox — glm2-wav-roundtrip (wave 44)

FILES:
- tools/wav_roundtrip.py (NEW: clean-room RIFF/WAVE parser + byte-parity
  re-serializer; C-mirroring decoder; fault-isolated MPQ extractor with a
  clean-room MPQ huffman (0x01) + ADPCM (0x40/0x80) chained decompressor;
  stdlib only; roundtrip/info/extract CLI)
- tests/glm_wave2/wav_roundtrip_test.py (NEW: 18 tests — Tier A synthetic
  rules/fixtures, Tier B real-corpus byte-parity, Tier C cross-check vs
  runtime/src/wavfile.c; SKIP convention per sandbox/compiler absence)
- docs/fleet/WAV_ROUNDTRIP.md (NEW: corpus, extraction-chain verification,
  rules R1-R6, results, truth labels, verify)
- docs/fleet/status/glm2-wav-roundtrip.md (NEW)
- docs/fleet/outbox/glm2-wav-roundtrip.md (this file)
- build/glm2-wav-roundtrip/ (UNTRACKED: sandbox corpus — 237 real WAVs,
  ~20 MB, from d2sfx/d2xtalk/d2speech/d2music, READ-ONLY; per-run
  artifacts: roundtrip.jsonl, fnv_table.jsonl, c_python_agreement.jsonl,
  wav_driver.c)

VERIFY:
- python3 tests/glm_wave2/wav_roundtrip_test.py
  -> Ran 18 tests ... OK
  -> wav roundtrip corpus: files=237 exact=237 (100.000%) dirs=18
  -> wav C cross-check: 488 files x 2 compiler(s) ['/usr/bin/cc', 'clang'],
     100% field agreement (rate/channels/tag/bits/frame_count + sample FNV)
- python3 tools/wav_roundtrip.py roundtrip --tree build/glm2-wav-roundtrip/sandbox
  -> --- files=237 exact=237 ima_decode_tier=0 decode_rejected=0 byte_diff=0 exact_pct=100.000
- make poc test runtime -> rc=0
- python3 tools/repo_guard.py tree -> clean (0 violations)
- determinism: full suite + CLI rerun x2, verdicts and FNVs identical

STATUS: done.
- Mission bars: ≥40 real WAVs across ≥3 dirs (237 across 18); ≥95%
  byte-exact (100.000%); every non-exact class named (none on corpus;
  four root-cause classes fixture-proven: lying riff_size, chunk-size
  overrun clamp, partial trailing frame, strict rejects); C-vs-Python
  field agreement table written (488 rows); per-file FNV table written
  (237 rows); rerun stable ×2.
- Beyond the bar: the entire 1.14d WAV stratum is MPQ huffman+ADPCM
  packed (masks 0x41/0x81) and unreachable by tools/mpq.py — this lane
  shipped a clean-room chained decompressor and verified it PER SECTOR
  against the compiled public StormLib reference: 4,858/4,858 huffman
  and 4,858/4,858 ADPCM sectors byte-identical. Two port bugs were caught
  exactly this way (NYT literal not written; sparse flag is a full-byte
  datatype compare) and fixed before any VERIFIED claim.
- Honesty: byte-truth for the 237 EXACT verdicts; decode-truth vs
  runtime wavfile.c (gcc+clang) incl. IMA fixtures; IMA re-encode is
  decode-tier only (lossy codec, fixture-verified; corpus has no IMA);
  the installer-built MPQ `(attributes)` tables proved unusable as CRC
  oracles (d2sfx ~all-zero CRCs; d2xtalk 0/476 match, stale pre-repack
  content) — the reference-identity check replaced them.
- Brief-correction note: the mission named d2data.mpq/d2char.mpq sfx
  trees; both were listfile-verified to contain ZERO .wav files — the
  real audio trees are d2sfx/d2speech/d2xtalk/d2music (all scanned; see
  docs/fleet/WAV_ROUNDTRIP.md for the per-archive mask breakdown).

PROPOSALS (files I do not own):
- tools/mpq.py: add huffman (0x01) + ADPCM (0x40/0x80) chained
  decompression — ~2,200 of d2sfx's 2,329 files and 474/476 of d2xtalk
  are 0x41/0x81; today extract-subset aborts on the first of them. My
  implementation in tools/wav_roundtrip.py (HuffmanDecoder,
  adpcm_decompress, decompress_masked_chained, read_block_chained) can be
  lifted nearly verbatim; its 9 weight tables are machine-verified
  against the public StormLib reference. (Would also make
  extract-subset's abort-on-first-unsupported unnecessary.)
- docs/research/mpq-notes.md (or the mpq-attributes lane's doc): record
  that the 1.14d installer-built MPQs (d2data/d2char/d2sfx/d2speech/
  d2music/d2xtalk/d2exp) carry STALE `(attributes)` tables (d2sfx ~all
  zero; d2xtalk populated but matching pre-repack content, 0/476). The
  lane's "1509/1509 CRC-OK" result applies to the patcher MPQs + installer
  tome only; installer OUTPUT archives must not be CRC-oracles.
- tests/glm_wave2/ conventions: the "block arrow1.wav"-style names (real
  archive filenames contain spaces) break space-split driver protocols —
  wav_roundtrip_test.py uses tab-separated driver output; worth copying
  in future C-driver suites.

NEXT:
- Lift the chain into tools/mpq.py (PROPOSAL 1) and re-run asset-sweep
  full over the newly reachable ~4,900 WAVs (decode census + (attributes)
  cross-check for the whole audio stratum).
- IMA ADPCM corpus tier: if any IMA-tagged WAV surfaces (none in the
  1.14d sfx/speech/music trees), the roundtrip already carries the
  IMA_DECODE_TIER verdict path; widen the corpus toward d2xmusic trailer
  audio for stereo breadth.
- Feed tools/wav_roundtrip.py as the independent oracle into a future
  WAV writer path (mixer render export), mirroring dc6_encode.py's role.
