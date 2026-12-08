# status — glm2-txt-bin-structs (wave 44)

2026-10-08 — DONE.

- `tools/bin_struct_map.py`: census-class → prior-C-type field maps,
  census↔probe stem join, budget-capped extraction via `tools/mpq.py`
  (0.3 s / 1,187,156 B of a 600 s / 8 MiB budget), validation axes
  (count field, body÷count divisibility → derived record size, word-model
  size match, best class-cost calibration fit, record-shape sniff).
- `tests/glm_wave2/bin_struct_map_test.py`: 28 stdlib unittests on
  synthetic fixtures (map derivation, unknown classes, alignment, bin
  parsing incl. truncated/zero-count, verdicts, join, calibration fit,
  e2e main() over synthetic census+probe+bins-dir; real tier SKIPS
  without staged inputs, verifies word2=0 across real payloads when
  present). 28/28 OK.
- `docs/fleet/BIN_STRUCTS.md`: methodology + per-table map (36 tables) +
  D2Common-lane value + honesty notes.
- Outputs: `build/glm2-txt-bin/run-001/{struct_map.json,struct_map.md,
  bins/*.bin}` (gitignored).

Headline: JOINED 36/42 named .bins · count 25 exact + 11 rows−1 = 36/36
explained · body÷count divisible 36/36 (derived record sizes exact) ·
word-model size match 0/36 · best class-cost fit 11/36 · shapes: 4×
u16-index, 4× ascii-inline. formats.md §7's "u16 record length ÷ 4" is
always 0 in these 1.14b bins (correction proposed, not applied — file
not owned).
