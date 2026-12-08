# status — w52-dcc-slice

Current task: W52 bounded DCC validation slice — COMPLETE (one run, no loop).

## Result (one budgeted run, resumed the W51 schema-2 state)

- Command:
  `PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py --out build/w52-dcc-slice/resume-w51seed-20261008-081056 --seed build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json --probe 12 --workers 2 --budget-s 120`
- Output line:
  `DCC16-VERIFY: 9912 files / 1991584 frames / agreement 9912/9912 = 100.000%  (live this run: 3393 files / 686192 frames; seeded: 6519; disagreements 0; pending 4493; BUDGET STOP)`
- Status `BUDGET_STOP`, **exit 2 = partial per tool contract** (derived
  read-only from report fields; the run was piped through `tee` so the shell
  captured tee's status — see docs/fleet/W52_DCC_SLICE.md exit-code note).
  Wall 120.11s inside the 150s timeout, 2 workers, plan 0.33s.
- Cumulative 9,912 files / 1,991,584 frames AGREE (prior 6,531 / 1,306,640);
  3,393 live this run (incl. 12 forced probes → +3,381 distinct), 6,519
  seeded, 0 disagreements. Pending 7,874 → **4,493 / 14,405** (31.19% left).
- Identity: live `decoder_id()` == seed manifest pre-run (21 sources,
  combined `3d739218…`) → source drift 0; `seed_rows_dropped_on_identity=0`.
- New resumable state:
  `build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json`
  sha256 `1e0c930d84630db64f8936ddfe926d30f2495ac1450e6f85f4d0b5e94a822f52`
  (schema 2, 9,912 rows, same combined manifest).

## Evidence preservation (re-hashed post-run, byte-identical)

- W51 seed `build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json` =
  `36d58c412e1d1d0b555e79d75d14c2285551f89825051690a437783e2f25f5bb`
- W50 seed `build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json` =
  `d0c08ba7e7392c506b34848a707a56e467c81f667cb095833ac06655ee14e538`
- W47 `build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json` =
  `55df254744f051df6222d67ccefa61dd44fa8c71cd0584477973270a10d1dc53`
  (md5 `4e22cd0c8344176ee444ae5dcfecdfb8`)
- Tool `tools/dcc16_verify.py` = `f3aec641…` and driver
  `tests/glm_wave46/dcc16_verify_test.py` = `de2a2b04…` — both unchanged →
  driver suite NOT re-run.

## READY TO COMMIT

Files (all complete and green, report at docs/fleet/W52_DCC_SLICE.md):
- `docs/fleet/W52_DCC_SLICE.md` (new)
- `docs/fleet/status/w52-dcc-slice.md` (this file)
- `docs/fleet/outbox/w52-dcc-slice.md` (new, empty — no requests)

Verify commands for the orchestrator:
```sh
sha256sum build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json \
          build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json
python3 -c "import json;r=json.load(open('build/w52-dcc-slice/resume-w51seed-20261008-081056/report.json'));print(r['status'],r['compared'],r['agreed'],r['disagreed'],r['frames'],r['pending_count'])"
python3 tools/repo_guard.py tree
```

## NOT complete — explicit non-claims

- **Partial**: exit 2 BUDGET_STOP; 4,493 / 14,405 pending. No full-coverage,
  visual, gameplay, rollout or sweep-completion claim. Even when pending
  reaches 0, the claim is decoder agreement only.
