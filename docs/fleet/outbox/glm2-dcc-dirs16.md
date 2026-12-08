# outbox — glm2-dcc-dirs16 (wave 44)

FILES:
- docs/fleet/DCC_DIRS16.md
- tests/glm_wave2/dcc_dirs16_test.py
- docs/fleet/status/glm2-dcc-dirs16.md
- docs/fleet/outbox/glm2-dcc-dirs16.md
- build/glm2-dcc-dirs16/run_dirs16.py (untracked driver, game-derived
  outputs under build/glm2-dcc-dirs16/ only)

VERIFY:
- python3 tests/glm_wave2/dcc_dirs16_test.py -v
  -> Ran 5 tests in 6.007s OK
  -> dcc dirs16: 18/18 files AGREE, 3552 frames
- python3 build/glm2-dcc-dirs16/run_dirs16.py --fresh
  -> DIRS16: 18 files / 3552 frames / agreement 18/18 = 100.000%
     (disagreements 0, sha drift 0); BUDGET: 3.9s wall
- make poc test runtime (tail pasted in final report)
- python3 tools/repo_guard.py tree (clean, pasted in final report)

STATUS: done.

PROPOSALS: none — no files outside OWNED needed changes.

NEXT: exhaustive dirs=16 pixel tier (all 14,405) reusing the
dcc-full-sweep driver pattern, or extend to the remaining dirs!=1
stratum (7,082 files: dirs=1/4/8/32).
