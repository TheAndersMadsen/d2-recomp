# status — glm2-dcc-roundtrip (wave 44)

Lane: independent Python DCC re-encoder + decode→re-encode BYTE-PARITY
proof over a real DCC corpus (decoder spec docs/research/formats.md §2;
behavior cross-checked against runtime/src/dcc.c). 2026-10-08.
Mirrors the landed glm2-dc6-roundtrip conventions.

## State: DONE (189/189 byte-exact, 100.000%; every mission bar met)

- `tools/dcc_encode.py`: clean-room strict decoder (mirrors dcc.c error
  semantics and check order: signature/tag/truncated/bad-count/bad-dim/
  bad-offset/overflow/unsupported) + two-tier re-encoder:
  - structure tier: every stream re-emitted from decode transcripts
    (bit-accounting proof);
  - semantic tier: pixel-code/raw-code streams re-derived from decoded
    value stacks + pixels (rule E5), pixel mask + encoding type re-derived
    under pinned rules (E6), equal-cell bits replayed (pure policy).
  CLI: `roundtrip`, `probe` (rule pinning), `info`.
- Pinned rules (corpus-exercised): minimal pixel mask 776,160/776,160
  cells; encoding type raw-iff-`chain > 2*len(stack)+stop`
  516,880/516,880 cells (100.0000%); displacement chains (15-chunks +
  final [0,14], stop marker) 1,754/1,754 directions; pass-2 smallest-slot
  pixel codes 1,754/1,754 directions. Equal-cell: eq=0-with-entry==prev
  occurs (73,028/654,106), so eq bits are replayed, not derived — the
  decoder output is identical either way.
- Corpus: 189 real DCCs (1,754 directions; 5 asset classes: chars,
  monsters, objects, missiles, overlays; archives d2char/d2data/d2exp/
  patch_d2; dirs bands 1/4/8/16/32) staged with `cp --reflink=always`
  into the gitignored `build/glm2-dcc-roundtrip/sandbox/` (READ-ONLY).
  Staging commands in docs/fleet/DCC_ROUNDTRIP.md.
- Results: **189/189 byte-exact (100.000% corpus-wide, 100.000% of
  strictly-decodable), 0 rejects, 0 semantic gaps, structure_verified
  189/189.** Rerun-stable (identical verdict records across reruns).
- `tests/glm_wave2/dcc_roundtrip_test.py` (18 tests): authored-fixture
  tier (bit machinery, displacement rules, pinned rules, rejection paths
  with runtime errstr strings, synthetic property loop over all
  compression-flag combos, shared direction payloads); real-corpus tier
  (>=40 files / >=2 classes bars, 100%-of-decoded byte-exact gate,
  classified rejects, rerun stability); C cross-check tier compiling
  runtime/src/dcc.c with cc AND clang — Python/C agree on accept/reject,
  errstr, all 23 direction fields, and per-frame pixel FNV-1a-64.

## Honesty notes

- Byte-truth for the 189 EXACT verdicts; pixel-truth = Python decode
  FNV-equal to runtime dcc.c on the 30-file sample (structural, not
  visual); equal-cell policy bits and any stream padding are replayed
  verbatim (not re-derived) — labeled as such in the tool docstring and
  DCC_ROUNDTRIP.md; no palette/RGB render claims.
- Per-file 300 KB cap bounds the sample away from the largest
  monster sheets (runtime headroom, documented in the stage script); the
  corpus still spans all dirs bands and every census-OK family.
- Corpus provenance: build/glm2-asset-sweep + build/glm2-asset-census
  extracts (both gitignored sandbox trees of real 1.14d MPQ bytes).

## Verify

See docs/fleet/DCC_ROUNDTRIP.md §Verify; headline:
`python3 tests/glm_wave2/dcc_roundtrip_test.py` -> 18 tests OK;
`python3 tools/dcc_encode.py roundtrip --tree
build/glm2-dcc-roundtrip/sandbox` -> exact=189/189 exact_pct=100.000;
`make poc test runtime` rc=0; `python3 tools/repo_guard.py tree` clean.
