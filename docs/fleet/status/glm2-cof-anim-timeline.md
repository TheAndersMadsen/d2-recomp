# glm2-cof-anim-timeline status (wave 44)

Current task: DONE — animation timelines built from REAL character COFs
with the fleet independent-cross-check rule satisfied (C shipped parsers
vs independent Python reader agree on every field). Full evidence in
`docs/fleet/COF_ANIM_TIMELINE.md`; suite
`tests/glm_wave2/cof_anim_timeline_test.py` (12 tests, stdlib only).

## Done (2026-10-08)

- Corpus: 524 real character COFs (881,640 B) extracted fresh per run
  from `priv/game/1.14d/d2char.mpq` via `tools/mpq.py extract-subset`
  (5 classes: AM/BA/NE/PA/SO; 79 (token,mode) pairs; 12 weapon classes),
  plus the w13 tree (`build/assets`) reflink-copied as second provenance
  (2 byte-identical dups asserted, 2 monster FA rows). AnimData.d2
  411,104 B -> 2,563 records.
- Cross-check: embedded C harness (shipped cof.c + animdata.c, gcc AND
  clang `-Wall -Wextra -Werror`) vs an independent Python reader written
  from the format doc: 528/528 files, 945,292 fields, 0 mismatches.
- Structural verification on the real bytes: priority row is a
  permutation of the COF's layers at every (dir,frame); COF anim_rate ==
  AnimData speed, COF frames == AnimData frames_per_dir, COF keyframes
  == AnimData event row, events beyond frames_per_dir zero, header pad
  zero — all 528/528.
- Timelines (per token+mode+wclass: layers, per-direction draw-order
  combo transitions, frame durations/rate, events) in
  `build/glm2-cof-anim-timeline/run-*/timeline_*.json`; >= 4 direction
  rows per COF (16 everywhere). Classic front/back RH-vs-TR flip
  observed in 403/404 COFs carrying both components.
- Stability: facts sha256 `f7f22dc0d5d98a6e…` and timeline sha256
  `0c889716d6e4f9e7…` identical across gcc, clang and a fresh-rerun
  (fresh extraction + fresh sandbox).
- Truth tier (never skips): authored fixture — truncate-at-every-byte +
  garble-every-byte sweeps (120+120 offsets): C/Py accept-reject
  verdicts identical everywhere.

## Gates (all green)

- `python3 tests/glm_wave2/cof_anim_timeline_test.py` -> OK (12 tests)
- `make poc test runtime` -> exit 0
- `python3 tools/repo_guard.py tree` -> clean (0 violations)

## Notes / honest limits

- Trigger-code semantics, speed interpolation, shadow rendering: out of
  scope (UNIT_ASSETS scope guard stands). COF `unknown1` opaque.
- 1.14d packaging discovery: char COFs for BA/PA/SO/AM/NE live only in
  d2char.mpq; d2exp.mpq ships one `chars_cof.d2` pack (1,278,822 B,
  format unexplored) instead.
