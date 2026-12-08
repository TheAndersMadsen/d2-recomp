# W53 DCC slice — bounded resume of the W52 schema-2 state

Status: **PARTIAL (by design, one slice only)**. One budgeted run of
`tools/dcc16_verify.py` (hash-verified unchanged since W50) resumed the W52
schema-2 state. Result: **13,821 files / 2,728,352 frames AGREE (3,921 live
this run + 9,900 seeded), 0 disagreements, 584 pending**. Exit 2 =
BUDGET_STOP = partial per the tool contract — **not** a green completion.
This is decoder-agreement evidence only — no visual, gameplay, rollout or
full-sweep completion claim. The 14,405-file stratum is not complete
(584 / 14,405 = 4.05% still pending; 95.95% verified).

## Inputs (verified before the run)

| input | sha256 | check |
|---|---|---|
| seed `build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json` | `1e0c930d84630db64f8936ddfe926d30f2495ac1450e6f85f4d0b5e94a822f52` | byte-identical pre- and post-run |
| tool `tools/dcc16_verify.py` | `f3aec641bf181e8b2fc1f058f9b717645b47f2a02b54254fd2f058e37e820554` | == W50-frozen hash (== W51/W52-recorded hash) |
| driver `tests/glm_wave46/dcc16_verify_test.py` | `de2a2b04eed4745ec238567a3563a5a3d44129971e9020897bc94860b435d375` | == W50-frozen hash → suite not re-run (no changes, no failure) |

- Seed envelope: `schema=2`, kind `dcc16-verify/2`, 21-source manifest,
  combined `3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2`,
  9,912 rows (3,393 live + 6,519 seed origin), all `AGREE`,
  1,991,584 frames — matching the W52 record exactly.
- **Source identity**: live `decoder_id()` computed pre-run from the working
  tree == seed's stored manifest, byte-for-byte (21 sources, same combined
  hash) → **source drift 0**. A live source change before the run would have
  invalidated the seed; none had occurred.
- Inherited originals preserved (re-hashed post-run, byte-identical):
  W47 `build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json`
  sha256 `55df254744f051df6222d67ccefa61dd44fa8c71cd0584477973270a10d1dc53`;
  W50 seed `build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json`
  sha256 `d0c08ba7e7392c506b34848a707a56e467c81f667cb095833ac06655ee14e538`;
  W51 seed `build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json`
  sha256 `36d58c412e1d1d0b555e79d75d14c2285551f89825051690a437783e2f25f5bb`;
  the W52 seed itself `1e0c930d…` as above. W44/W46 evidence untouched.

## The slice (exactly one run, no auto-loop)

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w53-dcc-slice/resume-w52seed-20261008-082833 \
  --seed build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json \
  --probe 12 --workers 2 --budget-s 120
```

```text
population 14405 | identity-valid rows 9912 (seeded 9912, dropped-on-identity 0) | census-sha drift 0 | pending 4493 (forced live 12) | plan+rehash 0.3s

DCC16-VERIFY: 13821 files / 2728352 frames / agreement 13821/13821 = 100.000%  (live this run: 3921 files / 738016 frames; seeded: 9900; disagreements 0; pending 584; BUDGET STOP)
exit=2   # captured directly from the python process (see exit-code note)
```

Verification wall 120.13s at `--budget-s 120`, plan+rehash 0.35s, 2 workers
(report `budget` block). Log:
`build/w53-dcc-slice/slice-20261008-082833.log`.

**Exit-code note (honesty, fixed vs W52)**: stdout/stderr went to the log by
plain **redirection — no pipe**, so `$?` is the tool's own return code:
**exit=2 measured directly**, not inferred. It independently agrees with the
report fields via the exact `main()` decision logic: `probe_mismatch=[]`,
`disagreed=0`, `source_drift=False`, `worker_error=""`,
`pending_count=584 ≠ 0` → 2 (partial); `report.status=BUDGET_STOP`,
`report.budget_stop=True` agree. The run was not externally killed
(wall 120.13s inside the 150s timeout).

## Exact metrics (cumulative / live / seed / pending / drift)

| metric | W52 prior | W53 this slice | delta |
|---|---|---|---|
| cumulative verified files | 9,912 | **13,821** | +3,909 distinct |
| cumulative frames | 1,991,584 | **2,728,352** | +736,768 |
| live this run | 3,393 / 686,192 f | **3,921 files / 738,016 frames** | — |
| seed-origin rows in tally | 6,519 | **9,900** | 9,912 admitted − 12 forced live |
| disagreements | 0 | **0** | 0 |
| pending | 4,493 / 14,405 | **584 / 14,405** | −3,909 |
| source drift | False | **False** (`census_sha_drift=[]`) | — |
| status | BUDGET_STOP (exit 2) | **BUDGET_STOP (exit 2)** | partial both |

The 3,921 live files include the 12 forced probe re-verifications of
prior-agreed rows, so distinct newly verified files = 3,909 (3,921 − 12);
pending dropped by exactly that count (4,493 → 584). Frames: 738,016 live
this run vs +736,768 cumulative — the 1,248-frame difference is the 12 probe
rows re-tallying frames already counted. Counts are not additive across
overlapping probe runs; the cumulative column is the report's own
`compared/agreed` from the chained schema-2 states.

## Exact report fields (`report.json`)

- `status=BUDGET_STOP`, `budget_stop=True`, `schema=2`, `source_drift=False`,
  `worker_error=""`, `probe_mismatch=[]`, `census_sha_drift=[]`
- `population=14405`, `compared=13821`, `agreed=13821`, `disagreed=0`,
  `agreement_pct=100.0`, `frames=2728352`
- `live_verified={files:3921, agree:3921, frames:738016}`, `seeded=9900`,
  `seed_rows_dropped_on_identity=0`, `pending_count=584`
- `budget={budget_s:120.0, wall_s:120.13, workers:2, plan_s:0.35}`
- seed provenance: `seed_source=build/w52-dcc-slice/
  resume-w51seed-20261008-081056/state.json`, input sha256 `1e0c930d…`,
  reason `matching schema and manifest`, `admitted_rows=9912`, seed bytes
  preserved at `build/w53-dcc-slice/resume-w52seed-20261008-082833/
  history/seed-1e0c930d….json` (re-hashed identical)
- `endpad_max=7` (in `[0,8)`)

Output state `build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json`
(sha256 `ecdfe3552eff11324daed64bfada69b71c1f33f349b5959f9703d39828e249d5`)
is resumable schema 2 (13,821 rows: 3,921 live + 9,900 seed origin, all
`AGREE`) under the same combined manifest `3d739218…` (21 sources).

## Constraints honoured

Decoder/verification sources read-only; the only writes were inside
`build/w53-dcc-slice/` plus this lane's three owned docs
(`docs/fleet/W53_DCC_SLICE.md`, `docs/fleet/status/w53-dcc-slice.md`,
`docs/fleet/outbox/w53-dcc-slice.md`). No git writes, no installs, no nested
agents, no schedules, no boots, no aggregate build, no driver-suite rerun
(hash unchanged; brief allowed skipping it), no sweep, no loop. All
W44/W46/W47/W50/W51/W52 evidence preserved byte-identical (hashes above).
`tools/repo_guard.py tree`: clean (0 violations), checked pre- and post-run.
**No full-coverage claim: 584 of 14,405 remain pending and exit 2 is a
budget stop, not completion. Even at 0 pending the claim would be decoder
agreement only.**
