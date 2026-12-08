# status — glm2-specials-diff (wave 44)

Lane: byte-diff the pixel-identical specials.dt1 pair and fold the
finding into the census/dedup story (succeeds the glm2-dt1-full-pixel
outbox proposal). 2026-10-08.

## State: DONE

- Pair located: BOTH copies live in the d2exp LoD tome —
  `data/global/tiles/ACT4/Expansion/specials.dt1` (bi=6766) and
  `data/global/tiles/expansion/specials.dt1` (bi=6796), each 314,149 B,
  sha256 `12c52880e439f22b…` / `7cbd7a7efed9ef18…`. d2data's
  `ACT4/Lava/specials.dt1` (237,020 B, 18 tiles) is a DIFFERENT tileset,
  not part of the pair.
- Whole-file byte diff: exactly 3 differing bytes of 314,149
  (0.0010%) — 0x9c8 / 0xa28 / 0xa88, value 0x08 vs 0x01.
- Root cause: the 3 bytes are the low byte of the tile-record `type`
  i32 (96-B record offset 0x14) of consecutive floor tiles 23/24/25
  (style 40, seq 14/13/12): type 8 in ACT4/Expansion vs type 1 in
  expansion. Everything decode-relevant is byte-identical: 276-B
  header, other 34 tile records, all 757 block headers, all 757 block
  payloads, and the 212 trailing bytes.
- Classification: gameplay-metadata divergence between two in-archive
  copies (engine type-table value). Not header timestamps, not trailing
  padding, not an encoding variant. dt1.c never consumes `type`, so
  pixel identity is forced — and was independently proven by the C run
  (canvases sha256-equal, fnv_all cef3f26f).
- Census/dedup fold-in: 3 dedup opportunities now documented — 2
  cross-archive byte-identical (Kurast/sets.dt1, BigCliff/
  cliffright.dt1; byte-level dedup safe) + this pair (decode-level only;
  `type` must stay part of semantic identity if ever consumed).
- Suite: tests/glm_wave2/specials_diff_test.py — 8 tests, pins sizes/
  shas/offsets/values, header- and trailer-identity, block-header +
  payload equality, the type-field mapping, and the Lava-file guard;
  SKIPs cleanly without the sweep extract (verified rc=0, 8 skipped).

## Evidence pointers

- docs/fleet/SPECIALS_DIFF.md — findings + classification + dedup.
- build/glm2-specials-diff/analyze-20261008/ (gitignored): analysis
  script + full JSON facts (analysis.json).
- build/glm2-dt1-full-pixel/full-20261008-134604-8dc4793e/: rows
  179/268, `179-specials.c.bin` == `268-specials.c.bin` (sha256
  `8be643824772b703…`), report.json.

## Not done / next

- Nothing blocking. Optional follow-up: if a decode-cache lane lands,
  key it on decode-relevant ranges (this pair is the regression case).
