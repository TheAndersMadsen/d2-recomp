# w32-build-finish status

Identity: w32-build-finish (GLM Flash). Sole build-rules owner succeeding
terminal w29-build-register per FLEET_WAVE29/32: `Makefile`,
`tools/check_all.sh`, `docs/BUILD.md`, `docs/fleet/FLEET_STATUS.md`. I do
NOT use the privatebuild status/outbox identity. No canonical/boot work.

## Current task (terminal round, 2026-10-07)

Collect the aggregate the prior owner left running (do NOT launch another),
collect exit/result evidence, recount categories, compare the wave-25
baseline, publish final immutable source hashes/drift/limitations, and
route the portable-runner initial-save duplicate-`main` finding to the
active runner owner.

## What was done (all verified this session)

1. Located the inherited process: bash wrapper PID 557646, driver PID
   557647 (`tools/check_all.sh --out-parent build/privatebuild/aggregate
   --baseline build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4`),
   console log `build/privatebuild/aggregate-console.log`, run dir
   `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/`. Collected it
   to normal completion — **no second aggregate launched, no detached
   watcher**; completion evidence is the wrapper's own output:
   `AGGREGATE EXIT 1` and
   `RESULT 117 passed, 4 failed/incomplete; …summary.tsv`.
2. Recount from `summary.tsv`: **121 rows = 117 PASS / 0 FAIL /
   4 INCOMPLETE**. The 4 INCOMPLETE are exactly `test-save-header` ×2
   (`OK (skipped=3)`, authored game-bytes fixture) and `test-d2s-bundle` ×2
   (`OK (skipped=2)`, private tree not copied) — row exit 0 each, true
   structural INCOMPLETE semantics preserved, never converted to PASS.
3. Baseline comparison: join on target name shows **0 status changes on
   all 105 shared rows** vs `20261007T185621Z-v5an03e4` (103 PASS /
   2 INCOMPLETE there); the only delta is the 16 new-lane rows.
   Expected-121-rows is not treated as proof — the recount above is.
4. Eight lanes frozen green: `test-d2s-initial{,-sanitize}` PASS ×4 →
   w24-initial-save; `test-save-itemdb` PASS ×2 →
   w20-save-integration-check; `test-dispatch-integration{,-sanitize}`
   PASS ×4 → w25-dispatch-check; `test-game-input-path{,-sanitize}` PASS ×4
   → w28-input-fix; `test-d2s-bundle` INCOMPLETE ×2 → w23-bundle-guard
   (structural).
5. Drift vs baseline: sources **1053 unchanged / 28 changed / 156 added /
   0 removed** (no `runtime/src/*.c` changes); fixtures **3/3 unchanged,
   0 drift**. Immutable hashes: run manifest 1237 source files + 3
   fixtures; frozen `Makefile`
   `e58a3d90183d105175b13d6ea323f6ea17bf4acd886fe8ebaa124b26d7d8e694`
   byte-matches the live tree; frozen `tools/check_all.sh`
   `c41292e2556732209b0b0f5d69955bbc90db51b653ef09fa92b9faff4b578551`,
   `docs/BUILD.md`
   `740f4e85e704dc3bd64e17a8486d8ccd307428d3b767de7413436288f150db7b`.
6. Live focused re-checks (gcc, unique `build/w32-build-finish/…` dirs)
   reproduce every published number: 5897/0 initial-save; dispatch
   `sessions=3 checked_transfers=27 shim_calls=12`; input `2091 checks,
   0 failures (all contracts)`; save-itemdb `VERIFY: PASS (unit 119 /
   integration 139 / sanitize 139 / baseline 199, 0 failures)`; bundle
   live `Ran 29 tests … OK`.
7. Owned fix: extended `tools/check_all.sh` roster parsing (+ `docs/BUILD.md`
   description) to `FLEET_WAVE30/31/32.md` (attribution only). Focused
   verify: `tools/check_all.sh --cc gcc --target cine --out-parent
   build/w32-build-finish/check` → `cine` attributes to w31-cine-rate
   (was `orchestrator/unassigned` at wave-25 baseline), PASS 0.53s;
   repo-guard PASS 0.06s; `RESULT 2 passed, 0 failed/incomplete`.
8. Routed the inherited finding to the active owner via my outbox
   (`docs/fleet/outbox/w32-build-finish.md` → w31-fixture-extension):
   `tools/run_fleet_fixture.py` `initial-save` spec lists
   `runtime/src/d2s_test.c` → duplicate `main` at link (reproduced:
   `multiple definition of main`, exit 1; correct link set passes 5897/0).
   Did not edit their tool. (Root also routed it in
   `docs/fleet/outbox/root-wave32.md`.)
9. Published the final record in `docs/fleet/FLEET_STATUS.md` (successor
   verification under the wave-29 section the prior owner wrote at
   19:50Z; figures independently re-derived, all matching).

## READY TO COMMIT — exact file list

- `Makefile` (unchanged this round; hash-bound to the run verdicts)
- `tools/check_all.sh` (roster waves 30/31/32 added)
- `docs/BUILD.md` (roster description updated; lane docs unchanged)
- `docs/fleet/FLEET_STATUS.md` (wave-29/32 title + successor verification)
- `docs/fleet/status/w32-build-finish.md`, `docs/fleet/outbox/w32-build-finish.md`

Verify commands:

```sh
tools/repo_guard.py tree                                   # clean
tools/check_all.sh --list                                  # parses
python3 - <<'EOF'
import json,collections
rows=[l.split('\t') for l in open('build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/summary.tsv').read().splitlines()[1:]]
print(collections.Counter(r[2] for r in rows), len(rows))
EOF
awk -F'\t' 'NR>1 && $3!="PASS"' build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/summary.tsv
```

## Limits (honest)

- The frozen aggregate verdicts bind to the 19:33:07Z snapshot; my
  post-freeze `check_all.sh`/`docs/BUILD.md` edits (roster attribution) and
  any later peer edits are live drift for the NEXT aggregate, recorded as
  such in the dashboard.
- Attribution in the frozen run reflects rosters through wave 29 (e.g.
  `cine` → w28-cine-metadata-query); only the focused post-freeze run
  shows the wave-31/32-aware attribution.
- `test-save-itemdb`'s driver wrote its self-freeze run dir under
  `build/w20-save-integration-check/` (its own published mechanism;
  gitignored). My other outputs are under `build/w32-build-finish/`.
- No probe, no canonical/boot builds, no Apple device runs, no CI edits.
- The prior owner's focused gcc console evidence was preserved in its own
  run dir; my live re-checks cover all five published numbers on gcc only
  (clang is covered by the frozen aggregate rows).
