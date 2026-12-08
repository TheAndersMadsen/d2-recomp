# W45 — DT1 full pixel comparison, closed (w45-dt1_full)

Wave 45 closure of the bounded exhaustive DT1 pixel comparison. The
wave 44 lane `glm2-dt1-full-pixel` already ran the whole census three
times identically; this lane re-proved it at HEAD 1e0de94 with FROZEN
input and output hashes, via an owned regression test, with zero
redundant reruns of the baseline itself.

## Verdict

**268/268 files PASS — fleet FNV `00d3ce11`, zero drift** (per-row,
positional, against the wave 44 baseline and across four total runs).

- Population: all **262 census-OK v7.6 DT1s** + the **6 shipped v4.1
  tilesets** = 268 files, 16,944 tiles, 16,836 decoded,
  109,152 nonzero subtile flags, 8,105 iso25 tiles,
  **133,295,082 decoded pixels**, 342,760,704 canvas bytes.
- Every file: full decode through the SHIPPED production decoder
  (`runtime/src/dt1.c`, read-only) via the generated C helper (links
  only `dt1.c + d2pal.c + address_space.c`), **gcc AND clang at
  `-Wall -Wextra -Werror`, identical decode records and canvas bytes**;
  the pixel tier's `check_invariants` (size classes, orientation range,
  block coords, decoded-count coherence, 5x5 subtile-cover
  permutations); census-detail agreement (v7.6) and DT1_V41.md shipped
  counts (v4.1); `ppm_smoke` against the real ACT1 `pal.dat` (PPM
  payload == Python recomposition of the helper's indices + palette).

## Frozen golden (tracked facts, in tests/glm_wave45/dt1_full_pixel_test.py)

| field | value |
| --- | --- |
| population | 262 v7.6 + 6 v4.1 = 268 files |
| tiles / decoded | 16,944 / 16,836 |
| subtiles(flagsnz) / iso25 | 109,152 / 8,105 |
| decoded pixels / canvas bytes | 133,295,082 / 342,760,704 |
| fleet FNV over per-file `fnv_all` words | `00d3ce11` |

The fleet FNV is FNV-1a over the newline-joined per-file `fnv_all`
words in deterministic run order (6 v4.1, then the v7.6 census sorted
by path, duplicates adjacent). Any pixel-affecting change to any file,
the decoder, or the population changes a word and therefore the fleet
FNV -> the test fails and the drift table in `report.json` names the
row.

## Frozen inputs (this run, build/w45-dt1_full/full-20261008-085008-099f56e9/report.json)

- sha256 of all **268** DT1s (archive-attributed; the 3 names shipped
  by both `d2data` and `d2exp` are hashed separately) — **all
  byte-identical to their sweep-census records** (262/262 v7.6 census
  matches, 0 drift).
- sha256 of the read-only decoder sources `runtime/src/{dt1,d2pal,
  address_space}.c` (clean at HEAD; no dirty edits inherited).

## Drift vs the wave 44 baseline: NONE

All four runs row-for-row identical (268 rows each): baseline
`full-20261008-062428-b16f203e`, reruns `…-062452-9954454e` and
`…-081651-03fb3a1c` (glm2-dt1-full-pixel), this lane's
`build/w45-dt1_full/full-20261008-085008-099f56e9`.

Corrections this comparison surfaces (facts, measured):

1. Three archive-relative names ship TWICE with **different sha256**
   from `d2data` + `d2exp` (not byte-identical, contrary to the w44
   status wording; census sha == on-disk extract sha both sides):
   - `ACT2/BigCliff/cliffright.dt1` `67779c65459b86a5` / `2d0b1d3dc668ad08`
     — decodes pixel-identical (`fnv_all fba562fc` both) but the
     subtile flag tables differ (1618 vs 1621 nonzero flags).
   - `ACT3/Kurast/sets.dt1` `16b8a39f74c7fdfd` / `d0ace65b7915369c`
     — pixel-identical (`f9541edd`), flags differ (325 vs 277).
   - `ACT3/Spider/lair.dt1` `d1b9687c6707c554` / `bd0170a59090b882`
     — **decodes differ**: `fnv_all b3cea9ed` vs `3fb6578d`,
     first-tile PPM `33834279` vs `36b136a5` (same tile/decoded/px
     counts, 109/109/905,005).
   Row keys are therefore NOT unique; drift must be compared
   positionally (the test does both; positional is authoritative).
2. The w44 headline "6.6 s wall" reproduces (this run 6.5 s).

## Machinery (reused unmodified, nothing in shared paths touched)

- `tests/glm_wave2/dt1_pixel_tier_test.py` — imported, never edited
  (generator of the C helper, invariants, ppm_smoke, SKIP semantics).
- `tests/glm_wave45/dt1_full_pixel_test.py` (owned, new) — the
  regression wrapper: one fleet pass, frozen golden assert, duplicate-
  aware drift report, sha256 input manifest, unique per-run output dir
  under `build/w45-dt1_full/` (gitignored), private artifacts only
  (no golden bytes tracked — hashes and counts are facts).
- SKIP (exit 0, never FAIL) when the asset-sweep extract or a compiler
  is absent (`DT1_PIXEL_EVIDENCE` honored via the tier module).
- No aggregate beyond this lane; nothing else was rebuilt or booted.

## Verify

```
python3 tests/glm_wave45/dt1_full_pixel_test.py -v
# OK — 268 files, fleet fnv 00d3ce11,
# drift vs baseline: 3 by path, 0 positional (authoritative)
python3 tools/repo_guard.py tree          # clean
DT1_PIXEL_EVIDENCE=/tmp/... python3 tests/glm_wave45/dt1_full_pixel_test.py
# OK (skipped=1), rc=0 — SKIP semantics
```

## Not done / next

- True pixel correctness vs the original game's renderer is still the
  render lane's scope (unchanged from w44): this proves decoder
  determinism + structural invariants + palette-apply coherence at
  fleet scale, not equivalence to Blizzard's rasterizer.
- `ACT3/Spider/lair.dt1`'s two copies decode differently — worth a
  census/dedup-lane look at WHICH copy the game actually loads
  (archive priority), before any render-lane comparison uses it.
- Optional: register the w45 test in a make evidence target together
  with the tier test + w44 driver (all SKIP cleanly, ~2 s + ~7 s).
