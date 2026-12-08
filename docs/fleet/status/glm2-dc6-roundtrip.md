# status — glm2-dc6-roundtrip (wave 44)

Lane: independent Python DC6 re-encoder + decode→re-encode BYTE-PARITY proof
over a real DC6 corpus (decoder spec docs/research/formats.md §1; behavior
cross-checked against runtime/src/dc6.c). 2026-10-08.

## State: DONE (679/684 byte-exact; 5 classified; both mission bars met)

- `tools/dc6_encode.py`: clean-room strict decoder (mirrors dc6.c error
  semantics: truncation/bad-count/bad-pointer/bad-dim/overflow) + encoder
  with the six empirically-pinned Blizzard scanline rules (R1 trailing
  transparency omitted, R2 127-cap run splitting, R3 bare-EOL empty rows,
  R4 bottom-up/top-down storage, R5 verbatim metadata pass-through, R6
  layout by ascending original frame offset). CLI: `roundtrip`, `info`.
- Corpus: 684 real DC6s (9,100 frames) extracted from priv/game/1.14d
  d2data/d2exp/patch_d2 MPQs into the gitignored sandbox under
  `build/glm2-dc6-roundtrip/sandbox/` (UI screens, font sheets, cursors,
  emblems, spell icons, item sprites, monster lit-death sheets — 12+ classes,
  3 archives). Extraction commands documented in docs/fleet/DC6_ROUNDTRIP.md.
- Results: **679/684 byte-exact (99.269%)**; **679/679 strictly-decodable
  files byte-exact (100.000%)**; 0 BYTE_DIFF.
- The 5 rejects are all patch_d2 FrontEnd UI with one named root cause
  (patch-era overhanging-transparency encoder: 44 px transparent runs past
  declared width; NarrowButtonBlank02's final EOL lives in the 3-byte frame
  tail beyond `length`). The strict decoder rejects them exactly as
  runtime dc6.c does.
- `tests/glm_wave2/dc6_roundtrip_test.py` (15 tests): synthetic encoder/
  decoder rules incl. flipped orientation and rejection paths; real-corpus
  tier (≥60 files, ≥95% bars enforced); C cross-check tier compiling
  runtime/src/dc6.c with cc AND clang — Python/C agree on accept/reject and
  zero-filled pixel-buffer FNV-1a-64 on an 80-file sample.
- Determinism: corpus verdicts identical across reruns; unique per-run
  artifact dirs under build/glm2-dc6-roundtrip/.

## Truth labels

- BYTE-truth: 679 whole-file `bytes ==` verdicts.
- PIXEL-truth (vs the C runtime decoder): Tier C FNV agreement.
- STRUCTURAL-only: Flipped=1 encoding (real corpus is 100% Flipped=0; the
  flipped path is fixture-verified), and no palette/RGB render claims.

## Evidence pointers

- docs/fleet/DC6_ROUNDTRIP.md (method, rules, results, verify)
- build/glm2-dc6-roundtrip/sandbox/ (extracted corpus, READ-ONLY)
- build/glm2-dc6-roundtrip/run-*/ (JSONL reports, crosscheck driver/binaries)

## Not done / next

- Flipped=1 real files: none exist in this corpus stratum; widening the
  corpus (e.g. d2data CHARSELECT accents or 1.14b trees) would upgrade R4's
  flipped half from fixture-truth to corpus-truth.
- Shared/duplicate frame pointers: fixture-verified; the corpus has none.
  A stratum with sheet files (e.g. boneyard-style shared frames) would
  exercise R5's duplicate-pointer path on real bytes.
