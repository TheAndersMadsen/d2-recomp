# W52 DCC slice — bounded resume of the W51 schema-2 state

Status: **PARTIAL (by design, one slice only)**. One budgeted run of
`tools/dcc16_verify.py` (hash-verified unchanged since W50) resumed the W51
schema-2 state. Result: **9,912 files / 1,991,584 frames AGREE (3,393 live
this run + 6,519 seeded), 0 disagreements, 4,493 pending**. Exit 2 =
BUDGET_STOP = partial per the tool contract — **not** a green completion.
This is decoder-agreement evidence only — no visual, gameplay, rollout or
full-sweep completion claim. The 14,405-file stratum is not complete
(4,493 / 14,405 = 31.19% still pending; 68.81% verified).

## Inputs (verified before the run)

| input | sha256 | check |
|---|---|---|
| seed `build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json` | `36d58c412e1d1d0b555e79d75d14c2285551f89825051690a437783e2f25f5bb` | byte-identical pre- and post-run |
| tool `tools/dcc16_verify.py` | `f3aec641bf181e8b2fc1f058f9b717645b47f2a02b54254fd2f058e37e820554` | == W50-frozen hash (== W51-recorded hash) |
| driver `tests/glm_wave46/dcc16_verify_test.py` | `de2a2b04eed4745ec238567a3563a5a3d44129971e9020897bc94860b435d375` | == W50-frozen hash → suite not re-run (no changes, no failure) |

- Seed envelope: `schema=2`, kind `dcc16-verify/2`, 21-source manifest,
  combined `3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2`,
  6,531 rows (3,328 live + 3,203 seed origin), all `AGREE`,
  1,306,640 frames.
- **Source identity**: live `decoder_id()` computed pre-run from the working
  tree == seed's stored manifest, byte-for-byte (21 sources, same combined
  hash) → **source drift 0**. A live source change before the run would have
  invalidated the seed; none had occurred.
- Inherited originals preserved (re-hashed post-run, byte-identical):
  W47 `build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json`
  sha256 `55df254744f051df6222d67ccefa61dd44fa8c71cd0584477973270a10d1dc53`
  (md5 `4e22cd0c8344176ee444ae5dcfecdfb8`); W50 seed
  `build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json`
  sha256 `d0c08ba7e7392c506b34848a707a56e467c81f667cb095833ac06655ee14e538`;
  the W51 seed itself `36d58c41…` as above. W44/W46 evidence untouched.

## The slice (exactly one run, no auto-loop)

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w52-dcc-slice/resume-w51seed-20261008-081056 \
  --seed build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json \
  --probe 12 --workers 2 --budget-s 120
```

```text
population 14405 | identity-valid rows 6531 (seeded 6531, dropped-on-identity 0) | census-sha drift 0 | pending 7874 (forced live 12) | plan+rehash 0.3s

DCC16-VERIFY: 9912 files / 1991584 frames / agreement 9912/9912 = 100.000%  (live this run: 3393 files / 686192 frames; seeded: 6519; disagreements 0; pending 4493; BUDGET STOP)
exit=2   # 2 = partial, per tool contract (see exit-code note below)
```

Verification wall 120.11s at `--budget-s 120`, plan+rehash 0.33s, 2 workers
(report `budget` block). Log:
`build/w52-dcc-slice/slice-20261008-081056.log`.

**Exit-code note (honesty)**: the run was piped through `tee` for the log,
so the shell captured `tee`'s status (0), not the tool's. The exit code is
therefore re-derived **read-only** from the report fields with the exact
`main()` decision logic: `probe_mismatch=[]`, `disagreed=0`,
`source_drift=False`, `worker_error=""`, `pending_count=4493 ≠ 0` → **2
(partial)**; `report.status=BUDGET_STOP`, `report.budget_stop=True` agree.
The run was not externally killed (wall 120.11s inside the 150s timeout).

## Exact metrics (cumulative / live / seed / pending / drift)

| metric | W51 prior | W52 this slice | delta |
|---|---|---|---|
| cumulative verified files | 6,531 | **9,912** | +3,381 distinct |
| cumulative frames | 1,306,640 | **1,991,584** | +684,944 |
| live this run | 3,328 / 682,160 f | **3,393 files / 686,192 frames** | — |
| seed-origin rows in tally | 3,203 | **6,519** | 6,531 admitted − 12 forced live |
| disagreements | 0 | **0** | 0 |
| pending | 7,874 / 14,405 | **4,493 / 14,405** | −3,381 |
| source drift | False | **False** (`census_sha_drift=[]`) | — |
| status | BUDGET_STOP (exit 2) | **BUDGET_STOP (exit 2)** | partial both |

The 3,393 live files include the 12 forced probe re-verifications of
prior-agreed rows, so distinct newly verified files = 3,381 (3,393 − 12);
pending dropped by exactly that count (7,874 → 4,493). Counts are not
additive across overlapping probe runs; the cumulative column is the
report's own `compared/agreed` from the chained schema-2 states.

## Exact report fields (`report.json`)

- `status=BUDGET_STOP`, `budget_stop=True`, `schema=2`, `source_drift=False`,
  `worker_error=""`, `probe_mismatch=[]`, `census_sha_drift=[]`
- `population=14405`, `compared=9912`, `agreed=9912`, `disagreed=0`,
  `agreement_pct=100.0`, `frames=1991584`
- `live_verified={files:3393, agree:3393, frames:686192}`, `seeded=6519`,
  `seed_rows_dropped_on_identity=0`, `pending_count=4493`
- `budget={budget_s:120.0, wall_s:120.11, workers:2, plan_s:0.33}`
- seed provenance: `seed_source=build/w51-dcc-slice/
  resume-w50seed-20261008-080157/state.json`, input sha256 `36d58c41…`,
  reason `matching schema and manifest`, `admitted_rows=6531`, seed bytes
  preserved at `build/w52-dcc-slice/resume-w51seed-20261008-081056/
  history/seed-36d58c41….json` (re-hashed identical)
- `endpad_max=7` (in `[0,8)`)

Output state `build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json`
(sha256 `1e0c930d84630db64f8936ddfe926d30f2495ac1450e6f85f4d0b5e94a822f52`)
is resumable schema 2 (9,912 rows: 3,393 live + 6,519 seed origin, all
`AGREE`) under the same combined manifest `3d739218…` (21 sources).

## Constraints honoured

Decoder/verification sources read-only; the only writes were inside
`build/w52-dcc-slice/` plus this lane's three owned docs
(`docs/fleet/W52_DCC_SLICE.md`, `docs/fleet/status/w52-dcc-slice.md`,
`docs/fleet/outbox/w52-dcc-slice.md`). No git writes, no installs, no nested
agents, no schedules, no boots, no aggregate build, no driver-suite rerun
(hash unchanged; brief allowed skipping it), no sweep, no loop. All
W44/W46/W47/W50/W51 evidence preserved byte-identical (hashes above).
`tools/repo_guard.py tree`: clean (0 violations), checked pre- and post-run.
**No full-coverage claim: 4,493 of 14,405 remain pending and exit 2 is a
budget stop, not completion. Even at 0 pending the claim would be decoder
agreement only.**
