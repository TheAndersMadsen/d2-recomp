# W55 DCC tail — bounded resume of the W53 schema-2 state (stratum completion)

Status: **COMPLETE for the STRICT dirs=16 stratum — decoder agreement only.**
Exactly one budgeted run of `tools/dcc16_verify.py` (hash-verified unchanged
since W50) resumed the W53 schema-2 state
`build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json`
(sha256 `ecdfe355…`, 13,821 rows, 584 pending) and verified the remaining
584 files live. Result: **14,405 files / 2,843,360 frames AGREE
(596 live this run + 13,809 seeded), 0 disagreements, 0 pending**. Exit 0
captured directly from the process; report `status=COMPLETE`,
`budget_stop=False` (wall 25.98 s of the 120 s budget — the run finished on
its own; the spare budget was **not** re-spent on another sweep).

**Scope, stated honestly**: this is the tool's stratum status — every file
of the STRICT census-OK `dirs=16` population (14,405 of the 21,487
census-OK DCCs) now carries dual-decoder agreement evidence. It is
**decoder-agreement evidence only**: no visual inspection, no gameplay, no
rollout, no claim about the `dirs∈{1,4,8,32}` strata (incl. the 4,204-file
remainder tail, other lanes), and **no game-completion claim** of any kind.

## Inputs (verified before the run)

| input | sha256 | check |
|---|---|---|
| seed `build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json` | `ecdfe3552eff11324daed64bfada69b71c1f33f349b5959f9703d39828e249d5` | byte-identical pre- and post-run; preserved in run `history/` |
| tool `tools/dcc16_verify.py` | `f3aec641bf181e8b2fc1f058f9b717645b47f2a02b54254fd2f058e37e820554` | == W50-frozen hash (== W51/W52/W53-recorded hash) |
| driver `tests/glm_wave46/dcc16_verify_test.py` | `de2a2b04eed4745ec238567a3563a5a3d44129971e9020897bc94860b435d375` | == W50-frozen hash → suite not re-run (no changes, no failure) |

- Seed envelope: `schema=2`, kind `dcc16-verify/2`, 21-source manifest,
  combined `3d739218e99665acafbe8a0ec29ec11f385d994066b0900204b2083d025e96b2`,
  13,821 rows (3,921 live + 9,900 seed origin), all `AGREE`,
  2,728,352 frames — matching the W53 record exactly.
- **Pre-run independent validation** (not the tool's own gate — a separate
  read-only verifier, see below): recomputed the live `decoder_id()` from
  the working tree byte-for-byte == seed's stored manifest (source drift 0);
  re-hashed all 14,405 stratum inputs on disk (census-sha drift 0); proved
  all 13,821 seed rows pass the full schema-2 identity gate with
  `sha256 == census_sha == fresh disk rehash`; recomputed the pending set
  from scratch == the W53 report's 584-entry list, exactly and in order.
- Inherited originals preserved (re-hashed post-run, byte-identical):
  W47 `build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json`
  sha256 `55df2547…`; W50 seed `d0c08ba7…`; W51 seed `36d58c41…`;
  W52 seed `1e0c930d…`; W53 state `ecdfe355…` (+ its `report.json`
  `704b4149…`). W44/W46 evidence untouched.

## The slice (exactly one run, no auto-loop)

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w55-dcc-tail/resume-w53seed-20261008-104127 \
  --seed build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json \
  --probe 12 --workers 2 --budget-s 120
```

```text
population 14405 | identity-valid rows 13821 (seeded 13821, dropped-on-identity 0) | census-sha drift 0 | pending 584 (forced live 12) | plan+rehash 0.4s

DCC16-VERIFY: 14405 files / 2843360 frames / agreement 14405/14405 = 100.000%  (live this run: 596 files / 116256 frames; seeded: 13809; disagreements 0; pending 0)
exit=0   # captured directly from the python process (see exit-code note)
```

Verification wall 25.98 s at `--budget-s 120` (finished under budget),
plan+rehash 0.36 s, 2 workers (report `budget` block). Log:
`build/w55-dcc-tail/slice-20261008-104127.log`.

**Exit-code note (honesty, as fixed in W53)**: stdout/stderr went to the
log by plain **redirection — no pipe, no tee**, so `$?` is the tool's own
return code: **exit=0 measured directly**. It independently agrees with the
report fields via the exact `main()` decision logic: `probe_mismatch=[]`,
`disagreed=0`, `source_drift=False`, `worker_error=""`,
`pending_count=0` → 0 (complete); `report.status=COMPLETE`,
`report.budget_stop=False` agree. The run was not externally killed (wall
25.98 s, far inside the 150 s timeout). The 12 forced probes re-decoded
previously-agreed rows and produced identical `fnv_all`/`box0`/`endpad_max`
(`probe_mismatch=[]`) — a live seed-validation pass, not new coverage.

## Exact metrics (cumulative / live / seed / pending / drift)

| metric | W53 prior | W55 this run | delta |
|---|---|---|---|
| cumulative verified files | 13,821 | **14,405** | +584 distinct (stratum complete) |
| cumulative frames | 2,728,352 | **2,843,360** | +115,008 |
| live this run | 3,921 / 738,016 f | **596 files / 116,256 frames** | 584 new + 12 probes |
| seed-origin rows in tally | 9,900 | **13,809** | 13,821 admitted − 12 forced live |
| disagreements | 0 | **0** | 0 |
| pending | 584 / 14,405 | **0 / 14,405** | −584 |
| source drift | False | **False** (`census_sha_drift=[]`) | — |
| status | BUDGET_STOP (exit 2) | **COMPLETE (exit 0)** | stratum done |

Arithmetic cross-check: live 596 files − 12 forced probe rows = 584
distinct newly verified = the pending drop (584 → 0). Live 116,256 frames
− 1,248 probe re-tallied frames = 115,008 = the cumulative frame delta.
Counts are not additive across overlapping probe runs; the cumulative
column is the report's own `compared/agreed` from the chained schema-2
states (W47→W50→W51→W52→W53→W55).

## Exact report fields (`report.json`)

- `status=COMPLETE`, `budget_stop=False`, `schema=2`,
  `source_drift=False`, `worker_error=""`, `probe_mismatch=[]`,
  `census_sha_drift=[]`
- `population=14405`, `compared=14405`, `agreed=14405`, `disagreed=0`,
  `agreement_pct=100.0`, `frames=2843360`
- `live_verified={files:596, agree:596, frames:116256}`, `seeded=13809`,
  `seed_rows_dropped_on_identity=0`, `pending=[]`, `pending_count=0`
- `budget={budget_s:120.0, wall_s:25.98, workers:2, plan_s:0.36}`
- seed provenance: `seed_source=build/w53-dcc-slice/
  resume-w52seed-20261008-082833/state.json`, input sha256 `ecdfe355…`,
  reason `matching schema and manifest`, `admitted_rows=13821`, seed bytes
  preserved at `build/w55-dcc-tail/resume-w53seed-20261008-104127/
  history/seed-ecdfe355….json` (re-hashed identical)
- `endpad_max=7` (in `[0,8)`); worker tree pruned post-run
  (`retention.worker_tree_pruned=true`)

Output state `build/w55-dcc-tail/resume-w53seed-20261008-104127/state.json`
(sha256 `e4640b3110a80d7b0bda4b5dfa8b2fd95a8f5a36a2215ddc66b03efd1908d217`)
is resumable schema 2 (14,405 rows: 596 live + 13,809 seed origin, all
`AGREE`) under the same combined manifest `3d739218…` (21 sources).

## Standalone verifier (root can re-prove this without another sweep)

`build/w55-dcc-tail/verify_w55_tail.py` — read-only, stdlib-only, imports
nothing from the repo. It independently replicates (from the hash-frozen
tool's definitions) the decoder manifest, the STRICT dirs=16 population +
fresh full-input rehash, the schema-2 row identity gate, every report
counter (compared/agreed/frames/seeded/live/endpad/rollups/pending), the
frozen provenance chain (tool, driver, W47/W50/W51/W52/W53 states), and
the `main()` exit-code decision — then compares the captured exit:

```sh
PYTHONDONTWRITEBYTECODE=1 python3 build/w55-dcc-tail/verify_w55_tail.py \
  --run-dir build/w55-dcc-tail/resume-w53seed-20261008-104127 \
  --seed build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json \
  --captured-exit 0
# → 52/52 checks passed, 0 FAILED; VERDICT: STRATUM COMPLETE —
#   decoder agreement on all 14405 dirs=16 files (2843360 frames).
```

(Adding `--captured-exit` re-checks the process exit against the decision
logic. The same script validated the W53 run dir 51/51 pre-run, which was
the schema-2/full-manifest/input-identity gate for the seed.)

## Constraints honoured

Decoder/verification sources read-only; the only writes were inside
`build/w55-dcc-tail/` plus this lane's three owned docs
(`docs/fleet/W55_DCC_TAIL.md`, `docs/fleet/status/w55-dcc-tail.md`,
`docs/fleet/outbox/w55-dcc-tail.md`). Exactly one run — the remaining
~94 s of budget were not re-spent (no sweep, no loop). No git writes, no
installs, no nested agents, no schedules, no boots, no aggregate build, no
driver-suite rerun (hash unchanged; brief allowed skipping it). All
W44/W46/W47/W50/W51/W52/W53 evidence preserved byte-identical (hashes
above). `tools/repo_guard.py tree`: clean (0 violations), checked pre- and
post-run. **The claim is decoder agreement on the dirs=16 stratum only —
not a full-sweep claim over the other strata, and not game completion.**
