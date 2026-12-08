# status — glm2-dcc-dirs16 (wave 44)

Lane: dirs=16-stratified DCC pixel tier over the ASSET_SWEEP_FULL census
(21,487 census-OK big-tome DCCs; 14,405 are dirs=16).

## DONE

- Sample selection (deterministic, recorded): 18 files spanning 14
  distinct frames_per_dir values (1..28 of the population's 1..40), all
  4 size bands, 3 archives (d2data/d2char/d2exp); population 14,405,
  0 missing on disk, 0 sha drift on re-hash.
- Dual-decoder verification (spot-check machinery, unchanged via
  import): every frame of every direction, C (runtime/src/dcc.c) vs
  Python (tools/celview.py) byte-identical full blobs, per-frame dims +
  FNV-1a, streams_exact == 1, sub-stream read == declared, endpad
  C == Python in [0,8), census detail cross-check.
- Authored 975-byte 16-direction DCC fixture: hand-derived pixels exact
  under gcc, clang, Python oracle, celview CLI; determinism legs.
- docs/fleet/DCC_DIRS16.md (70-line cap honored);
  tests/glm_wave2/dcc_dirs16_test.py (SKIP convention);
  build/glm2-dcc-dirs16/run_dirs16.py (explicit real-run driver,
  resumable) + run artifacts under build/glm2-dcc-dirs16/ only.
- dcc.c and all other lanes' files untouched; no git writes; stdlib
  only.

## HEADLINE (2026-10-08, fresh)

18 files / 3,552 frames / agreement 18/18 = 100.000% / 0 disagreements /
0 census-sha drift / 3.9 s wall (resume rerun 0.1 s, 18/18 state-skips).

## Honesty

- Cross-implementation + invariant evidence, not visual confirmation.
- Stratified sample (0.12% of the stratum), not exhaustive; the
  dirs=16 population is dominated by data/global/missiles/ projectile
  art (12 of 18 picks), chars/ covered by 5 picks, monsters 1.
- Suite real-run leg skips cleanly without build/glm2-asset-sweep
  evidence (authored fixture + selection machinery always run).

## NEXT

Full-sweep style exhaustive pixel tier over all 14,405 dirs=16 DCCs
(the sweep lane's protocol generalizes; ~6 min at measured rates), or
the remaining 7,082 dirs!=1 stratum files.
