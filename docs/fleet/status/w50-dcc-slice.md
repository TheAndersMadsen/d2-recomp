# w50-dcc-slice — status

Task: one bounded slice of `tools/dcc16_verify.py` (repaired at fa82142,
unchanged in working tree), seeding only the schema-2 W47
`legacy-probe-U5WtGd7v/state.json`. DONE this pass; terminal for this lane.

Last verified results (exact):

- Driver checks: `PYTHONDONTWRITEBYTECODE=1 timeout 120s nice -n 10 python3
  tests/glm_wave46/dcc16_verify_test.py -v` → `Ran 12 tests in 7.393s / OK`.
- Slice: `PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3
  tools/dcc16_verify.py --out build/w50-dcc-slice/resume-w47seed-20261008-095437
  --seed build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json
  --probe 12 --workers 2 --budget-s 120` → exit 2 (partial), BUDGET_STOP:
  `3215 files / 625728 frames / agreement 3215/3215 = 100.000% (live this
  run: 3212 files / 625248 frames; seeded: 3; disagreements 0; pending 11190)`.
- probe_mismatch `[]`, source_drift `False`, census-sha drift `0`,
  worker_error none; seed gate `matching schema and manifest`, 3 rows
  admitted; no source fingerprint drift (seed manifest combined
  `3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2` ==
  live decoder_id).
- Honest partial: 11,190 of 14,405 pending. No completion/rollout claim.

READY TO COMMIT — files (all new, all owned by this lane):

- `docs/fleet/W50_DCC_SLICE.md`
- `docs/fleet/status/w50-dcc-slice.md`
- `docs/fleet/outbox/w50-dcc-slice.md`
- `build/w50-dcc-slice/` (gitignored evidence tree; logs, report.json,
  resumable state.json, preserved seed history copy)

Verify commands for the orchestrator: the two commands above (driver suite
is deterministic ~7s; re-running the slice would create a NEW run dir and
consume another 120s budget — prefer reading
`build/w50-dcc-slice/resume-w47seed-20261008-095437/report.json` instead).
