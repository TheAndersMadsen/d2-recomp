# outbox — glm2-dcc-full-sweep (wave 44)

FILES:
- docs/fleet/DCC_FULL_SWEEP.md (new: method, 26-family rollups, budget, honesty, reproduce)
- docs/fleet/status/glm2-dcc-full-sweep.md (new)
- docs/fleet/outbox/glm2-dcc-full-sweep.md (this file)
- build/glm2-dcc-sweep/{sweep.py,state.json,report.json} (untracked, gitignored: driver + hashes/counts only)

VERIFY:
- Sweep headline (fresh, 2026-10-08):
  SWEEP: 679 files / 6456 frames / agreement 679/679 = 100.000%  (disagreements 0, resume-skipped 0)
  BUDGET: compile 1.0s  C 0.4s  Python 1.7s  total 3.2s
- Resume check (state file exercised): rerun -> agreement 679/679 = 100.000% (resume-skipped 679), total 1.0s
- make poc test runtime -> tail: `PASS runtime/winshim` ... `make rc=0`
- python3 tools/repo_guard.py tree -> (clean, no output)

STATUS: done. All 679 census-OK DCCs (6456 frames) dual-decoder
verified byte-identical via the UNMODIFIED dcc-pixel-tier machinery;
zero disagreements, zero census-sha drift; budget cap never approached.

PROPOSALS:
1. Promote build/glm2-dcc-sweep/sweep.py to
   tests/glm_wave2/dcc_full_sweep_test.py (tracked) so the exhaustive
   tier is reproducible from a fresh clone; at 3.2 s it can join
   `make test`. Driver stays untracked this wave (lane ownership =
   docs only; dcc_spotcheck_test.py untouched per brief).
2. If glm2-asset-sweep-full extends the census into the big-data MPQs,
   rerun this sweep driver against the enlarged OK list (it reads
   census.json generically; state file auto-keys new paths).

NEXT: nothing blocking; optionally fold sweep.py into the tracked
test suite and re-run after any dcc.c change as a regression gate.
