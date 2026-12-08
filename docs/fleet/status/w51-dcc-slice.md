# w51-dcc-slice — status

Task: one bounded slice of `tools/dcc16_verify.py` (hash-verified unchanged,
`f3aec641…`), seeding only the schema-2 W50 state
`build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json` after
verifying its envelope (schema 2, 21-source manifest, combined
`3d739218…`) matched the live `decoder_id()` (zero source drift). DONE this
pass; terminal for this lane.

Last verified results (exact):

- Slice: `PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3
  tools/dcc16_verify.py --out build/w51-dcc-slice/resume-w50seed-20261008-080157
  --seed build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json
  --probe 12 --workers 2 --budget-s 120` → exit 2 (partial), BUDGET_STOP,
  120s wall (inside the 150s timeout, not killed):
  `6531 files / 1306640 frames / agreement 6531/6531 = 100.000% (live this
  run: 3328 files / 682160 frames; seeded: 3203; disagreements 0; pending
  7874; BUDGET STOP)`.
- Cumulative moved 3,215 → 6,531 files (+3,316 distinct), 625,728 →
  1,306,640 frames; pending 11,190 → 7,874 of 14,405. `source_drift=False`,
  `probe_mismatch=[]`, `census_sha_drift=[]`, `worker_error=""`,
  `seed_rows_dropped_on_identity=0`; seed gate `matching schema and
  manifest`, all 3,215 rows admitted, seed bytes preserved under the run's
  `history/`.
- Driver suite not re-run per brief: tool + driver hashes still equal the
  W50-frozen values and no failure occurred.
- Preservation: W47 `legacy-probe-U5WtGd7v/state.json` (sha `55df2547…`,
  md5 `4e22cd0c…`) and the W50 seed (sha `d0c08ba7…`) byte-identical after
  the run; `tools/repo_guard.py tree` clean (0 violations).
- Honest partial: exit 2 is a budget stop, not green completion — 7,874 of
  14,405 pending. No completion/rollout claim.

READY TO COMMIT — files (all new, all owned by this lane):

- `docs/fleet/W51_DCC_SLICE.md`
- `docs/fleet/status/w51-dcc-slice.md`
- `docs/fleet/outbox/w51-dcc-slice.md`
- `build/w51-dcc-slice/` (gitignored evidence tree: run dir
  `resume-w50seed-20261008-080157/` with report.json, resumable
  state.json, preserved seed history copy; run + meta logs)

Verify commands for the orchestrator: read
`build/w51-dcc-slice/resume-w50seed-20261008-080157/report.json` and
`state.json` (schema 2, 6,531 rows: 3,328 live + 3,203 seed) rather than
re-running — another slice run would create a NEW run dir and consume
another 120s budget. Re-hash checks:
`sha256sum tools/dcc16_verify.py` → `f3aec641…`,
`sha256sum build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json` →
`55df2547…`.
