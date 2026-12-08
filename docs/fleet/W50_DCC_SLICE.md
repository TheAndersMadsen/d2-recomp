# W50 DCC slice — bounded resume of the W47 schema-2 probe

Status: **PARTIAL (by design, one slice only)**. One budgeted run of the
repaired `tools/dcc16_verify.py` (unchanged since `fa82142`) resumed the
schema-2 W47 legacy-probe state. Result: **3,215 files / 625,728 frames
AGREE (3,212 live this run + 3 seeded), 0 disagreements, 11,190 pending**.
This is decoder-agreement evidence only — no visual, gameplay, rollout or
full-sweep completion claim. The 14,405-file stratum is not complete.

## Inputs (hashes frozen before any run)

| input | sha256 |
|---|---|
| seed `build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json` | `55df254744f051df6222d67ccefa61dd44fa8c71cd0584477973270a10d1dc53` |
| tool `tools/dcc16_verify.py` (== fa82142 version, working tree clean) | `f3aec641bf181e8b2fc1f058f9b717645b47f2a02b54254fd2f058e37e820554` |
| driver `tests/glm_wave46/dcc16_verify_test.py` | `de2a2b04eed4745ec238567a3563a5a3d44129971e9020897bc94860b435d375` |

- Seed envelope: `schema=2`, kind `dcc16-verify/2`, 21-source manifest,
  combined `3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2`.
- Live `decoder_id()` computed pre-run: **identical combined hash, 21
  sources → no source fingerprint drift**. The W44/W46 legacy seeds were
  never touched and never offered to the tool.

## Driver checks (before seeding)

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 120s nice -n 10 python3 tests/glm_wave46/dcc16_verify_test.py -v
```

```text
Ran 12 tests in 7.393s
OK
DCC16-VERIFY: 3 files / 480 frames / agreement 3/3 = 100.000%  (live this run: 3 files / 480 frames; seeded: 0; disagreements 0; pending 14402)
```

Full log: `build/w50-dcc-slice/driver-tests-20261008-095236.log`. The suite
cleans all synthetic dirs itself and retained its own probe under
`build/w47-dcc16-provenance/probe-20261008-095239-1fd6396d` (suite-designed
behaviour; the `legacy-probe-U5WtGd7v` evidence stayed byte-identical,
re-verified by md5 `4e22cd0c8344176ee444ae5dcfecdfb8` before and after).

## The slice (exactly one run, no auto-loop)

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w50-dcc-slice/resume-w47seed-20261008-095437 \
  --seed build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json \
  --probe 12 --workers 2 --budget-s 120
```

```text
population 14405 | identity-valid rows 3 (seeded 3, dropped-on-identity 0) | census-sha drift 0 | pending 14402 (forced live 12) | plan+rehash 0.3s
DCC16-VERIFY: 3215 files / 625728 frames / agreement 3215/3215 = 100.000%  (live this run: 3212 files / 625248 frames; seeded: 3; disagreements 0; pending 11190; BUDGET STOP)
exit=2   # 2 = partial, per tool contract
```

Whole command finished inside the 150s `timeout` (not killed); verification
wall 120.06s at `--budget-s 120`, plan+rehash 0.31s, 2 workers.

## Exact report fields (`report.json`)

- `status=BUDGET_STOP`, `schema=2`, `source_drift=False`,
  `worker_error=""`, `probe_mismatch=[]`, `census_sha_drift=[]`
- `population=14405`, `compared=3215`, `agreed=3215`, `disagreed=0`,
  `agreement_pct=100.0`, `frames=625728`
- `live_verified={files:3212, agree:3212, frames:625248}`, `seeded=3`,
  `seed_rows_dropped_on_identity=0`, `pending_count=11190`
- seed provenance: reason `matching schema and manifest`, `admitted_rows=3`,
  seed bytes preserved at
  `build/w50-dcc-slice/resume-w47seed-20261008-095437/history/seed-55df2547…json`
- `endpad_max=7` (in `[0,8)`), worker tree pruned.

Output state `build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json`
is resumable schema 2 (3,215 rows: 3,212 live + 3 seed origin) under the same
combined manifest.

## Constraints honoured

Decoder/verification sources read-only; no file outside
`build/w50-dcc-slice/` + this lane's three owned docs was written. No git
writes, no installs, no nested agents, no schedules, no other compilation,
no sweep, no boot, no aggregate. All W44/W46/W47 evidence preserved.
`tools/repo_guard.py tree`: clean (0 violations). No 21k/full-coverage
claim: 11,190 of 14,405 remain pending.
