# status — glm2-wav-roundtrip (wave 44)

Lane: WAV decode → re-serialize BYTE-PARITY over real game audio,
mirroring the dc6-roundtrip evidence conventions. **done.**

## Deliverables

- `tools/wav_roundtrip.py` — clean-room RIFF/WAVE parser + re-serializer
  (roundtrip/info CLI) + C-mirroring decoder (`interpret`, field-for-field
  with `runtime/src/wavfile.c`) + fault-isolated MPQ extractor with its own
  clean-room MPQ huffman (0x01) + ADPCM (0x40/0x80) chained decompression.
- `tests/glm_wave2/wav_roundtrip_test.py` — 18 tests: Tier A synthetic
  rules (12), Tier B real corpus (4, SKIP w/o sandbox), Tier C cross-check
  vs `runtime/src/wavfile.c` (2, SKIP w/o compiler).
- `docs/fleet/WAV_ROUNDTRIP.md` — corpus, rules R1–R6, results, truth
  labels, verify.
- `build/glm2-wav-roundtrip/` (UNTRACKED): sandbox corpus (237 real WAVs,
  ~20 MB, READ-ONLY), per-run artifacts: `roundtrip.jsonl` (per-file
  verdicts), `fnv_table.jsonl` (per-file sample FNV-1a-64), 
  `c_python_agreement.jsonl` (C-vs-Python field agreement table),
  `wav_driver.c` (cross-check driver).

## Evidence bar (mission)

- ≥40 real WAVs across ≥3 directories: **237 across 18 directories**
  (d2sfx 190, d2xtalk 24, d2speech 13, d2music 2).
- ≥95% byte-exact roundtrip: **237/237 = 100.000%**.
- Non-exact files classified: none needed on the corpus; the four named
  root-cause classes are all fixture-proven (lying riff_size, chunk-size
  overrun, partial trailing frame, strict rejects).
- C-vs-Python field agreement table: **488 files × {cc, clang}, 100%**
  (rate/channels/tag/bits/frame_count + sample FNV).
- Per-file FNV table: 237 rows (`fnv_table.jsonl`).
- Rerun stable ×2: yes (full suite + CLI rerun, identical verdicts/FNVs).

## Extraction-chain verification

Every 0x41/0x81 sector of the corpus was decoded by the lane's clean-room
MPQ huffman+ADPCM chain AND by the compiled public StormLib reference
(huff.cpp/adpcm.cpp, built locally in /tmp only): 4,858/4,858 huffman
sectors and 4,858/4,858 ADPCM sectors byte-identical. Two port bugs were
found and fixed this way (NYT literal not written to output; sparse-mode
detection must compare the FULL datatype byte, `DataType == 0x00`).

## Findings worth keeping

- The entire 1.14d WAV stratum (~4,900 files) is huffman+ADPCM-packed;
  shared `tools/mpq.py` reaches 11 of them (extraction lane terminal).
- Installer-built MPQ `(attributes)` tables are stale: d2sfx CRCs ~all
  zero, d2xtalk 0/476 match decoded content (duplicates internally
  consistent). Not decode oracles. See PROPOSALS.
- In-scope tool bug found by fixtures: stereo IMA nibble order
  (ch0=low, ch1=high per byte) — fixed; corpus is mono so no evidence
  impact.
