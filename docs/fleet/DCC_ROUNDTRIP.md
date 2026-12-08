# DCC decode → re-encode byte-parity — glm2-dcc-roundtrip (wave 44)

`tools/dcc_encode.py` is an independent clean-room Python DCC decoder +
re-encoder (stdlib only; layout facts from docs/research/formats.md §2,
behavior cross-checked against `runtime/src/dcc.c`). Mirrors the landed
dc6-roundtrip conventions (tools/dc6_encode.py + DC6_ROUNDTRIP.md): strict
decoder with runtime error semantics, byte-parity re-encoder, classified
rejects. DCC is harder than DC6 (variable-bit-width coding, per-cell value
stacks, five bit-phase sub-streams) — the result is a full parity landing.

## Corpus (real bytes, gitignored, READ-ONLY: `build/glm2-dcc-roundtrip/sandbox/`)

Deterministic stratified sample of the 21,487 census-OK DCCs in
`build/glm2-asset-sweep/state.json` (patch stratum from the census
extract), staged by `build/glm2-dcc-roundtrip/stage.py` via
`cp --reflink=always`. **189 files, 5 asset classes** (chars, monsters,
objects, missiles, overlays), 4 archives (d2char/d2data/d2exp/patch_d2),
dirs bands 1/4/8/16/32, cap 300 KB/file; compression flags 0/1/2/3 =
679/130/444/501 directions, all version 6.
## Pinned encoder rules (every rule corpus-exercised)

- E1-E2 header + direction offsets + direction-header fields verbatim;
  frame headers re-pack at declared widths, offsets two's-complement.
- E3 256-bit palette bitmap re-derives from the compacted palette list.
- E5 pass-1 displacement chains: delta d = k copies of 15 + one final code
  in [0,14] (a trailing 15 keeps the chain running); popcount(mask) >
  len(stack) adds one 0 stop code. Pass-2 pixel code = lowest entry slot
  holding the pixel's value. Raw codes = the value stack + stop byte.
- E6 pixel mask = exactly the changed slots (first touch implicit 0xF,
  never emitted): **776,160/776,160 cells**. Encoding type = raw iff
  `chain_cost(stack) > 2*len(stack) + stop` (nibbles vs bytes+stop-byte):
  **516,880/516,880 cells, 100.0000%**. Equal-cell bits are pure policy
  (decoder output identical either way when the entry matches the cell's
  previous entry) and are replayed; "eq=0 requires entry != prev" was
  tested and does NOT hold universally (581,078/654,106) — hence replay.
- E7 stream padding + trailing pixel-code pad captured verbatim.

## Results (byte-truth: whole-file equality)

- **189/189 files byte-exact (100.000% corpus-wide, 100.000% of
  strictly-decodable, 0 rejects, 0 semantic gaps).** 1,754 directions,
  801,846 equal-cell replays. Structure tier (every stream re-emitted
  from decode transcripts): 189/189 — the decode accounts for every bit.
- C-vs-Python: 30-file sample + 8 malformed fixtures through
  `runtime/src/dcc.c` (gcc AND clang, fresh compile): accept/reject,
  errstr, all 23 direction fields (flags, widths, box, palette count,
  stream read/declared counters, streams_exact) and per-frame pixel FNV
  agree everywhere.

## Truth labels

Byte-truth: the 189 EXACT verdicts (full-file `bytes ==`). Pixel-truth:
Python decode == `runtime/src/dcc.c` on the Tier C sample (fields +
zero-filled pixel-buffer FNV-1a-64 per frame). Structural-only:
equal-cell policy (replayed); no palette/RGB claims.

## Verify

```
python3 tests/glm_wave2/dcc_roundtrip_test.py     # 18 tests OK (~68 s)
python3 tools/dcc_encode.py roundtrip --tree build/glm2-dcc-roundtrip/sandbox
# --- files=189 exact=189 semantic_gap=0 reserialize_diff=0
#     decode_rejected=0 parse_rejected=0 exact_pct=100.000
#     decoded_exact_pct=100.000 structure_verified=189/189
python3 tools/dcc_encode.py probe --tree build/glm2-dcc-roundtrip/sandbox
python3 tools/repo_guard.py tree                # clean
make poc test runtime                           # rc=0
```
Staging: `python3 build/glm2-dcc-roundtrip/stage.py` (needs the
build/glm2-asset-sweep + census extracts; both gitignored).
