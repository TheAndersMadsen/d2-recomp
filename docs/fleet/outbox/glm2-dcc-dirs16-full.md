# outbox — glm2-dcc-dirs16-full (wave 44)

FILES:
- docs/fleet/DCC_DIRS16_FULL.md (new: method, results, per-fpd rollup, budget, honesty, reproduce; 80 lines)
- docs/fleet/status/glm2-dcc-dirs16-full.md (new)
- docs/fleet/outbox/glm2-dcc-dirs16-full.md (this file)
- tests/glm_wave2/dcc_dirs16_full_test.py (new, tracked: machinery tests on synthetics — population math, cap lifting, resume semantics + authored fixture through the driver's verify path; real run documented opt-in, SKIP without census evidence)
- build/glm2-dcc-dirs16-full/{run_dirs16_full.py,state.json,report.json,full-run.log,fresh-run.log} (untracked, gitignored: cap-lifting driver + hashes/counts only, no game bytes outside build/)

VERIFY:
- Fresh sweep headline (2026-10-08, 10 workers):
  DIRS16-FULL: 14405 files / 2843360 frames / agreement 14405/14405 = 100.000%  (disagreements 0, resume-skipped 0)
  BUDGET: 188.3s verify wall, 10 workers        [rc=0; grep -c DISAGREE fresh-run.log -> 0]
- Resume check: rerun -> `population 14405 hashed in 0.3s (sha drift 0, resume-skipped 14405, pending 0)`,
  headline `14405/14405 = 100.000%` reproduced, verify wall < 1s
- python3 tests/glm_wave2/dcc_dirs16_full_test.py -v -> `Ran 5 tests ... OK (skipped=1)`
  (real-run leg skips without DCC_DIRS16_FULL_RUN=1; machinery legs always run)
- make poc test runtime -> tail: `PASS runtime/winshim` ... `make rc=0` (pasted in report)
- python3 tools/repo_guard.py tree -> `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`

STATUS: done. The dirs=16 stratum is now pixel-tier exhaustive:
14,405/14,405 census-OK files, 2,843,360 frames, dual-decoder
byte-identical per frame via the UNMODIFIED dcc-dirs16 machinery
(stratify() simply never called); 0 disagreements, 0 census-sha
drift, 188.3 s of the 15-min budget.

PROPOSALS:
1. Same driver pattern over the remaining dirs!=1 stratum (7,082
   census-OK big-tome DCCs) would complete pixel coverage of the
   21,487 big-tome DCCs; the dirs=1 subset is already shape-homogeneous
   (patch-sweep precedent: 677/679 files dirs=1), so cost is modest.
2. tests/glm_wave2/dcc_dirs16_full_test.py's opt-in real leg
   (DCC_DIRS16_FULL_RUN=1) could join `make test` as a periodic
   regression gate after any dcc.c change — resume state makes it
   seconds when nothing changed.

NEXT: nothing blocking; optionally extend the exhaustive tier to the
dirs!=1 stratum or wire the opt-in leg into CI cadence.
