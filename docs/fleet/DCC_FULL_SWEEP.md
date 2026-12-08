# DCC full sweep — exhaustive pixel-tier coverage of every census-OK DCC

Lane: wave 44 `glm2-dcc-full-sweep` (succeeds glm2-dcc-pixel-tier's
16-file spot-check). Same dual-decoder protocol, ALL census-OK DCCs.

## Method

1. Population: census OK list (`build/glm2-asset-census/run-001/census.json`, format=dcc, verdict=OK) resolved onto the census extract; 679/679 resolve, 0 sha256 drift (every file re-hashed).
2. Machinery reused via import, ZERO harness changes (`tests/glm_wave2/dcc_spotcheck_test.py`): generated C helper (links only `runtime/src/dcc.c + d2pal.c + address_space.c`; gcc AND clang clean at `-Wall -Wextra -Werror`) decodes EVERY direction/frame; `tools/celview.py`'s independent Python decoder decodes the same bytes.
3. Compared per file: frame counts (C == Python == dirs*fpd == census detail), full pixel blob BYTE-identical, per-frame dims + FNV-1a, streams_exact == 1, every sub-stream read == declared, trailing-bit endpad in [0,8) and C == Python.
4. Driver `build/glm2-dcc-sweep/sweep.py` (untracked, stdlib only), resumable sha-keyed `state.json`; a disagreement would be reduced to file sha256 + frame index + first differing byte offset. None occurred.

## Results (run 2026-10-08, fresh)

679 files / 6456 frames / agreement 679/679 = 100.000% / 0 disagreements / 0 unresolved / 0 census-sha drift.
All v6; 677 files dirs=1 (fpd 6/8/10/12/16), 2 files dirs=16 (fpd 8, 10). Worst trailing pad 7 bits; all 8 residues occur.

| family | files | frames | agree | | family | files | frames | agree |
|---|---|---|---|---|---|---|---|---|
| AI/HD | 18 | 180 | 18 | | DZ/LA | 42 | 486 | 42 |
| AI/LA | 36 | 360 | 36 | | DZ/LG | 6 | 48 | 6 |
| AI/LG | 6 | 60 | 6 | | DZ/LH | 14 | 112 | 14 |
| AI/LH | 24 | 240 | 24 | | DZ/RA | 48 | 384 | 48 |
| AI/RA | 41 | 408 | 41 | | DZ/RH | 94 | 752 | 94 |
| AI/RH | 96 | 960 | 96 | | DZ/S1 | 48 | 384 | 48 |
| AI/S1 | 39 | 516 | 39 | | DZ/S2 | 41 | 330 | 41 |
| AI/S2 | 36 | 360 | 36 | | DZ/SH | 12 | 96 | 12 |
| AI/SH | 12 | 120 | 12 | | DZ/TR | 6 | 48 | 6 |
| AI/TR | 6 | 60 | 6 | | NE/S3 | 6 | 72 | 6 |
| AM/LH | 4 | 48 | 4 | | PA/SH | 6 | 72 | 6 |
| AM/RH | 2 | 24 | 2 | | SO/RH | 6 | 72 | 6 |
| BA/HD | 6 | 72 | 6 | | **total** | **679** | **6456** | **679** |

## Budget

Cap 10 min; actual fresh sweep 3.2 s wall (compile 1.0 s, C decode 0.4 s, Python 1.7 s) — ~210x under cap. Resume rerun: 1.0 s, 679/679 state-skips, identical headline. State file holds hashes/counts, never game bytes.

## Honesty notes

- Sample = the patch-payload DCCs that survived the census: 100% `data/global/chars/<CLASS>/<ARMOR>` class animations (7 classes; AI 314 + DZ 335 dominate). Monster/item art ships as DC6 (celview lane's tier).
- Cross-implementation + invariant evidence, NOT human visual confirmation; shared-misreading risk is what dcc_test.c paper fixtures + the spot-check's hand-derived golden address.
- The sweep ran gcc (clang agreement + rerun determinism are the spot-check's own legs; both compilers built the sweep harness clean); equality is byte-level over the full blob, not hash-only.

## Reproduce

    python3 build/glm2-dcc-sweep/sweep.py --fresh    # full tier, ~3 s
    python3 tests/glm_wave2/dcc_spotcheck_test.py -v # 16-sample tier + golden
    # needs build/glm2-asset-census/{run-001,extract-001}; else SKIP
