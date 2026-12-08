# COF animation timelines — real-byte verification (wave 44, glm2-cof-anim-timeline)

Status: DONE 2026-10-08. Suite: `tests/glm_wave2/cof_anim_timeline_test.py`
(12 stdlib unittests). Evidence: `build/glm2-cof-anim-timeline/run-*`
(regenerable; sha256 manifests inside). Format lore: UNIT_ASSETS.md;
shipped parsers cof.c/animdata.c (READ-ONLY, compiled never modified).

## Corpus (real bytes, staged fresh per run)

- `priv/game/1.14d/d2char.mpq` via `tools/mpq.py extract-subset` over
  `data\global\CHARS\(AM|BA|NE|PA|SO)\COF\`: **524 COFs / 881,640 B**
  (cap 8 MB, nothing skipped). Plus the w13 tree (`build/assets`,
  reflink-copied): its 2 char COFs are byte-identical dups of d2char
  twins (asserted); FA adds 2 monster rows outside char scope.
- `AnimData.d2` 411,104 B -> 2,563 records (sha256 61aa9cd0…d658).

Coverage: 5 classes (AM 95 / BA 150 / NE 94 / PA 91 / SO 94), 79
(token,mode) pairs, 12 weapon classes, frames 1–28, 16 directions only,
layer_count 1 (DD/DT corpse COFs) / 8 / 9, speed 80–288, version 20.

## Method — fleet independent-cross-check rule

An embedded C harness (gcc AND clang, `-std=c11 -O2 -Wall -Wextra
-Werror`) parses every file with the SHIPPED parsers; an independent
Python reader written from the format doc re-parses the same bytes.
VERIFIED requires agreement on EVERY field: header (10) + layers
(6/layer) + keyframes (F) + full priority table (D·F·L) + AnimData join
(count, nth0 name/frames/speed/block/index + all 144 event bytes).

## Results (run-20261008-181008-5281a9; rerun 181012 identical)

| check | result |
| --- | --- |
| C-vs-Python field agreement | 528/528 files, 945,292 fields, 0 mismatches |
| priority row = permutation of the COF's layers | every (dir, frame), 528/528 |
| COF anim_rate == AnimData speed | 528/528 |
| COF frames == AnimData frames_per_dir | 528/528 |
| COF keyframes == AnimData event row | 528/528 |
| AnimData events beyond frames_per_dir all zero | 528/528 |
| header pad u16 (ofs 26) == 0 | 528/528 |
| RH/TR draw-order front/back flip present | 403/404 COFs with both comps |
| facts sha256 (gcc == clang == fresh rerun) | `f7f22dc0d5d98a6e…` |
| timeline sha256 (same triple) | `0c889716d6e4f9e7…` |
| truth tier (authored fixture) | truncate 0..119 + garble 0..119 sweeps: C/Py verdicts identical at every offset |

## Timeline shape

Timing is uniform per animation: fps = speed·25/256 (truncated),
per-frame duration exactly 256000/speed ms — BATNHTH: speed 80 -> 7 fps,
3200 ms/frame, 16-frame cycle = 51.2 s. Events are per-frame trigger
bytes, sparse (221 nonzero frames corpus-wide; e.g. AMA11HS/A1 fires on
frame 10); the COF keyframe row equals the AnimData event row everywhere
tested. Draw order is per (direction, frame): 5,500 of 8,278 char
dir-rows hold ONE order for the whole cycle, the rest switch per-frame
pose layering (up to 68 distinct orders in one COF). The classic flip is
real — RH over TR in front directions, under in back — BAWLHTH
(8 layers, 8 frames, 16 dirs, speed 168 = 16 fps):

    dir 0: RA LG TR LA S1 HD S2 SH   (front)
    dir 4: RA LG TR LA S1 HD S2 SH   (front)
    dir 8: SH LA LG TR RA S2 HD S1   (back: near-exact reverse)
    dir12: SH LA LG TR RA S2 HD S1   (back)

## Limits / notes

- Trigger-code semantics, speed interpolation and shadow rendering stay
  out of scope (UNIT_ASSETS scope guard). COF `unknown1` opaque.
- 1.14d packaging: BA/PA/SO/AM/NE char COFs live only in d2char.mpq;
  d2exp.mpq instead ships one 1,278,822-B `data\global\chars_cof.d2`
  pack (unexplored — NEXT candidate); monster COFs live in d2data.mpq.
