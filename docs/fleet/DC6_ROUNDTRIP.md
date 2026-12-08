# DC6 decode → re-encode byte-parity — glm2-dc6-roundtrip (wave 44)

`tools/dc6_encode.py` is an independent clean-room Python DC6 decoder +
re-encoder (stdlib only; layout facts from docs/research/formats.md §1,
behavior cross-checked against `runtime/src/dc6.c`). Mission: prove
decode → re-encode **byte-parity** across a real DC6 corpus.

## Corpus (real bytes, gitignored, READ-ONLY: `build/glm2-dc6-roundtrip/sandbox/`)

Budget-capped extraction from the priv/game 1.14d MPQs via tools/mpq.py
`extract-subset` (17 invocations, 684 files, 6.9 MB; regex = class prefix
under `data\`; caps are per-file / total bytes):

| archive | classes | files |
|---|---|---|
| d2data | font\latin; local\ui\eng; ui\FrontEnd; Emblems; MENU; PANEL; BIGMENU; CharSelect; CURSOR; SPELLS; global\items; Monsters\*\* lit-death sheets | 14+101+8+67+5+47+11+16+15+5+185+5 |
| d2exp | items; local\UI\ENG; (jpn+kor) | 152+17+16 |
| patch_d2 | FrontEnd; local\ui\eng | 9+11 |

Structure: all version=6, flags=1, encoding=0; 9,100 unique frames, all
Flipped=0; file terminator filler is 0xEE-filled (449 files), 0xCD-filled
(201) and zeroed (34) — passed through verbatim (R5).

## Encoder rules (pinned empirically; every rule is corpus-exercised)

- R1 trailing transparency is never emitted — a scanline ends after its
  last opaque pixel (146,302 corpus rows end early).
- R2 runs cap at 127 px; longer runs split 127·k + remainder (max observed
  transparent run = capped 127 across 194 scanlines; opaque max = 127).
- R3 a scanline with no opaque pixels is a bare 0x80 EOL (34,836 rows).
- R4 scanlines stored bottom-up (Flipped=0) / top-down (Flipped=1), x
  left→right. *The real corpus is all Flipped=0; the flipped path is
  verified on authored fixtures only (structural truth).*
- R5 all metadata verbatim: version/flags/encoding, 4-byte file filler,
  pointer table (duplicates + order preserved), per-frame Unknown/NextBlock,
  3-byte frame tail.
- R6 unique frames re-serialized in ascending original-offset order, no
  inter-frame padding; pointer values unchanged.

## Results (byte-truth: whole-file equality)

- **679/684 files byte-exact (99.269% corpus-wide; ≥95% bar met).**
- **679/679 strictly-decodable files byte-exact (100.000%).**
- 5 files DECODE_REJECTED by the strict decoder — exactly as
  `runtime/src/dc6.c` rejects them (`rle overrun`, confirmed in Tier C).
  One named root cause, all `patch_d2` FrontEnd UI: **patch-era
  overhanging-transparency encoder** — scanlines carry a 44 px (0x2C)
  transparent run past the declared width (NarrowButtonBlank02's final
  scanline is `T44` whose EOL lives in the 3-byte frame tail, beyond
  `length`). 0 BYTE_DIFF files.

## Truth labels

- Byte-truth: the 679 EXACT verdicts (full-file `bytes ==`).
- Pixel-truth: Python decode == `runtime/src/dc6.c` decode on the Tier C
  sample (75 sorted files + all 5 rejects) under cc and clang — accept/
  reject agreement plus zero-filled pixel-buffer FNV-1a-64 equality.
- Structural-only: Flipped=1 encoding (fixtures); no palette/RGB claims.

## Verify

```
python3 tests/glm_wave2/dc6_roundtrip_test.py   # 15 tests OK (~6 s)
python3 tools/dc6_encode.py roundtrip --tree build/glm2-dc6-roundtrip/sandbox
# --- files=684 exact=679 decode_rejected=5 byte_diff=0 exact_pct=99.269
python3 tools/repo_guard.py tree                # clean
make poc test runtime                           # rc=0
```
