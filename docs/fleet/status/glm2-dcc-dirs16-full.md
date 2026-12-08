# status — glm2-dcc-dirs16-full (wave 44)

Lane: exhaustive dirs=16 pixel tier — EVERY census-OK dirs=16 DCC of
the ASSET_SWEEP_FULL census (14,405 files), succeeding
glm2-dcc-dirs16's 18-file stratified sample.

## DONE

- Population from `build/glm2-asset-sweep/state.json`: 14,405
  census-OK `fmt=dcc` records with dirs EXACTLY 16 (strict parse), 0
  missing on disk, 0 sha256 drift on re-hash; first-archive-owns
  sha-dedupe (sweep rule). Sample cap (`stratify`, TARGET_FILES=18)
  lifted by never calling it.
- Dual-decoder verification of all 14,405 files / 2,843,360 frames via
  the sample lane's machinery UNCHANGED (import; `lane.verify_sample`):
  byte-identical full pixel blobs C (runtime/src/dcc.c) vs Python
  (tools/celview.py), per-frame dims + FNV-1a, streams_exact == 1,
  sub-stream read == declared, endpad C == Python in [0,8), census
  detail match. Parallel driver (10 workers, one gcc+clang harness
  each, per-worker run dirs), resumable state keyed by path+sha.
- docs/fleet/DCC_DIRS16_FULL.md (80-line cap honored);
  tests/glm_wave2/dcc_dirs16_full_test.py (population math, cap
  lifting, resume semantics on synthetics + authored fixture; real run
  opt-in, SKIP without census evidence);
  build/glm2-dcc-dirs16-full/run_dirs16_full.py (driver, untracked) +
  state/report/logs under build/glm2-dcc-dirs16-full/ only.
- dcc.c, celview.py and all other lanes' files untouched; no git
  writes; stdlib only.

## HEADLINE (2026-10-08, fresh, 10 workers)

14,405 files / 2,843,360 frames / agreement 14,405/14,405 = 100.000%
/ 0 disagreements / 0 unresolved / 0 census-sha drift / 188.3 s verify
wall (~15,100 frames/s; budget 15 min). Resume rerun: 14,405/14,405
state-skips, identical headline, < 1 s. All 27 fpd values (1..40), all
4 size bands, all 3 archives at 100%; worst trailing pad 7 bits.

## Honesty

- Cross-implementation + invariant evidence, not visual confirmation.
- A mid-run REPORTING bug (30 resume-skipped AGREE rows miscounted as
  disagreements in the headline aggregation) was found via the run log
  (0 DISAGREE lines) and state (14,405 AGREE rows); aggregation now
  derives from per-file rows and was re-proven by a clean --fresh run.
- fpd 22, 26, 29–39 have no dirs=16 files in this census (absent, not
  skipped); population = the full stratum.

## NEXT

Nothing blocking. Natural follow-on: the remaining dirs!=1 stratum
(7,082 files: dirs=1 + the rest) via the same driver pattern, or
fold the dirs=16 full tier into a tracked regression gate behind
dcc.c changes.
