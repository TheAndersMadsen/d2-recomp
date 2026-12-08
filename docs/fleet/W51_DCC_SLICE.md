# W51 DCC slice — bounded resume of the W50 schema-2 state

Status: **PARTIAL (by design, one slice only)**. One budgeted run of
`tools/dcc16_verify.py` (hash-verified unchanged since W50) resumed the W50
schema-2 state. Result: **6,531 files / 1,306,640 frames AGREE (3,328 live
this run + 3,203 seeded), 0 disagreements, 7,874 pending**. Exit 2 =
BUDGET_STOP = partial per the tool contract — **not** a green completion.
This is decoder-agreement evidence only — no visual, gameplay, rollout or
full-sweep completion claim. The 14,405-file stratum is not complete
(7,874 / 14,405 = 54.66% still pending; 45.34% verified).

## Inputs (verified before the run)

| input | sha256 | check |
|---|---|---|
| seed `build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json` | `d0c08ba7e7392c506b34848a707a56e467c81f667cb095833ac06655ee14e538` | byte-identical pre- and post-run |
| tool `tools/dcc16_verify.py` | `f3aec641bf181e8b2fc1f058f9b717645b47f2a02b54254fd2f058e37e820554` | == W50-frozen hash (== fa82142 version) |
| driver `tests/glm_wave46/dcc16_verify_test.py` | `de2a2b04eed4745ec238567a3563a5a3d44129971e9020897bc94860b435d375` | == W50-frozen hash → suite not re-run (no changes, no failure) |

- Seed envelope: `schema=2`, kind `dcc16-verify/2`, 21-source manifest,
  combined `3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2`,
  3,215 rows (3,212 live + 3 seed origin).
- **Source identity**: live `decoder_id()` computed pre-run from the working
  tree == seed's stored manifest, byte-for-byte (21 sources, same combined
  hash) → **source drift 0**. A live source change before the run would have
  invalidated the seed; none had occurred.
- Inherited originals preserved: W47 `legacy-probe-U5WtGd7v/state.json`
  still sha256 `55df254744f051df6222d67ccefa61dd44fa8c71cd0584477973270a10d1dc53`
  (md5 `4e22cd0c8344176ee444ae5dcfecdfb8`) after the run; the W50 seed was
  likewise re-hashed identical post-run. W44/W46 evidence untouched.

## The slice (exactly one run, no auto-loop)

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w51-dcc-slice/resume-w50seed-20261008-080157 \
  --seed build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json \
  --probe 12 --workers 2 --budget-s 120
```

```text
population 14405 | identity-valid rows 3215 (seeded 3215, dropped-on-identity 0) | census-sha drift 0 | pending 11190 (forced live 12) | plan+rehash 0.3s
DCC16-VERIFY: 6531 files / 1306640 frames / agreement 6531/6531 = 100.000%  (live this run: 3328 files / 682160 frames; seeded: 3203; disagreements 0; pending 7874; BUDGET STOP)
exit=2   # 2 = partial, per tool contract
```

Whole command finished in 120s wall, inside the 150s `timeout` (exit 2, not
124 — never externally killed); verification wall 120.04s at `--budget-s
120`, plan+rehash 0.32s, 2 workers (report `budget` block). Log:
`build/w51-dcc-slice/slice-20261008-080157.log`.

## Exact metrics (cumulative / live / seed / pending / drift)

| metric | W50 prior | W51 this slice | delta |
|---|---|---|---|
| cumulative verified files | 3,215 | **6,531** | +3,316 distinct |
| cumulative frames | 625,728 | **1,306,640** | +680,912 |
| live this run | 3,212 / 625,248 f | **3,328 files / 682,160 frames** | — |
| seed-origin rows in tally | 3 | **3,203** | 3,215 admitted − 12 forced live |
| disagreements | 0 | **0** | 0 |
| pending | 11,190 / 14,405 | **7,874 / 14,405** | −3,316 |
| source drift | False | **False** (`census_sha_drift=[]`) | — |
| status | BUDGET_STOP (exit 2) | **BUDGET_STOP (exit 2)** | partial both |

The 3,328 live files include the 12 forced probe re-verifications of
prior-agreed rows, so distinct newly verified files = 3,316 (3,328 − 12);
pending dropped by exactly that count. Counts are not additive across
overlapping probe runs; the cumulative column is the report's own
`compared/agreed` from the chained schema-2 states.

## Exact report fields (`report.json`)

- `status=BUDGET_STOP`, `schema=2`, `source_drift=False`,
  `worker_error=""`, `probe_mismatch=[]`, `census_sha_drift=[]`
- `population=14405`, `compared=6531`, `agreed=6531`, `disagreed=0`,
  `agreement_pct=100.0`, `frames=1306640`
- `live_verified={files:3328, agree:3328, frames:682160}`, `seeded=3203`,
  `seed_rows_dropped_on_identity=0`, `pending_count=7874`
- `budget={budget_s:120.0, wall_s:120.04, workers:2, plan_s:0.32}`
- seed provenance: `seed_source=build/w50-dcc-slice/
  resume-w47seed-20261008-095437/state.json`, input sha256 `d0c08ba7…`,
  reason `matching schema and manifest`, `admitted_rows=3215`, seed bytes
  preserved at `build/w51-dcc-slice/resume-w50seed-20261008-080157/
  history/seed-d0c08ba7….json`
- `endpad_max=7` (in `[0,8)`), worker tree pruned; stratum `STRICT
  census-OK dirs=16 DCCs (ASSET_SWEEP_FULL census)`

Output state `build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json`
is resumable schema 2 (6,531 rows: 3,328 live + 3,203 seed origin) under the
same combined manifest `3d739218…` (21 sources).

## Constraints honoured

Decoder/verification sources read-only; the only writes were inside
`build/w51-dcc-slice/` plus this lane's three owned docs. No git writes, no
installs, no nested agents, no schedules, no boots, no aggregate build, no
driver-suite rerun (hashes unchanged; brief allowed skipping it), no sweep,
no loop. All W44/W46/W47/W50 evidence preserved byte-identical.
`tools/repo_guard.py tree`: clean (0 violations). **No full-coverage claim:
7,874 of 14,405 remain pending and exit 2 is a budget stop, not
completion.**
