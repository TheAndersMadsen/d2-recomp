# WAV parse → re-serialize byte-parity — glm2-wav-roundtrip (wave 44)

`tools/wav_roundtrip.py` is an independent clean-room RIFF/WAVE parser +
re-serializer (stdlib only), plus a C-mirroring decoder used as an oracle
against `runtime/src/wavfile.c`. Mission: prove parse → re-serialize
**byte-parity** across a real WAV corpus extracted from the priv/game MPQs.

## The extraction problem (and its solution)

Every `.wav` in the 1.14d game MPQs is stored with MPQ **huffman+ADPCM**
(masks 0x41 mono / 0x81 stereo; d2sfx 2216/2229, d2xtalk 474/476,
d2speech ~99%, d2music 33/33) — `tools/mpq.py` implements neither, so
plain extraction reaches only 11 WAVs of ~4,900. This lane ships a
clean-room chain (FGK adaptive huffman with the nine fixed initial-weight
tables + StormLib-semantics ADPCM + StormLib-order chaining), verified
against the compiled public StormLib reference (`huff.cpp`/`adpcm.cpp`)
on every 0x41/0x81 sector of the corpus: **4,858/4,858 huffman and
4,858/4,858 ADPCM sectors byte-identical** (+133 PKWARE, +177 stored
sectors via mpq.py's proven paths).

## Corpus (real bytes, gitignored, READ-ONLY: `build/glm2-wav-roundtrip/sandbox/`)

237 WAVs, ~20 MB (fault-isolated budget-capped extraction): d2sfx 190,
d2xtalk 24, d2speech 13, d2music 2 (stereo); 18 directories. Formats:
22050 Hz/16-bit/mono (234), stereo (2), 11025 Hz 8-bit (1). Chunk zoo:
fmt+data (95), +LIST (60), +`PAD ` (32), +cue/+smpl combos (50); one
odd-sized chunk with a pad byte.

## Re-serializer rules (pinned empirically; every rule corpus-exercised)

- R1 `riff_size` RECOMPUTED as filesize−8; lying value → BYTE_DIFF, named.
- R2 chunk sizes recomputed from clamped bodies; declared-size overrun →
  named root cause (both parsers clamp identically).
- R3 odd chunks keep their pad byte VALUE verbatim; a replaced body that
  changes parity zero-fills its (new) pad.
- R4 unparseable trailing bytes preserved verbatim.
- R5 PCM data RE-ENCODED from decoded s16 samples (8/16-bit exactly
  invertible); partial trailing frames drop → BYTE_DIFF, named.
- R6 IMA ADPCM is lossy → `IMA_DECODE_TIER`: container parity +
  C-vs-Python decode agreement only (fixture-verified; no IMA in corpus).

## Results (byte-truth: whole-file equality)

- **237/237 files byte-exact (100.000%; ≥95% bar met).** 0 BYTE_DIFF,
  0 rejected, 0 IMA-tier.
- C cross-check (`runtime/src/wavfile.c`, gcc + clang): 488 files
  (corpus + IMA/rejection fixtures) — accept/reject agreement, every
  field equal (rate/channels/src_tag/src_bits/frame_count) and s16
  sample-buffer FNV-1a-64 equality. 100%. Reruns identical.

## Evidence findings (named, for the record)

- d2sfx.mpq `(attributes)`: 2,329/2,330 CRC entries ZERO — no oracle.
- d2xtalk.mpq `(attributes)`: populated but STALE — 0/476 decoded CRCs
  match (duplicates consistent). Installer-built MPQ attribute tables
  describe pre-repack content: not decode oracles.

Truth labels: byte-truth = the 237 EXACT verdicts; decode-truth =
Python == `runtime/src/wavfile.c` on all 488 driver files;
structural-only = IMA tier (fixtures).

## Verify

```
python3 tests/glm_wave2/wav_roundtrip_test.py    # 18 tests OK (~10 s)
python3 tools/wav_roundtrip.py roundtrip --tree build/glm2-wav-roundtrip/sandbox
# --- files=237 exact=237 ima_decode_tier=0 decode_rejected=0 byte_diff=0 exact_pct=100.000
python3 tools/repo_guard.py tree                 # clean
make poc test runtime                            # rc=0
```
