# status — w55-dcc-tail

Current task: W55 DCC tail — exactly ONE bounded resume of the W53 schema-2
state. **Complete. The STRICT dirs=16 stratum is fully verified:
14,405/14,405 files AGREE, 0 disagreements, 0 pending — decoder agreement
only (no visual/gameplay/other-strata/game-completion claim).**

## Result

One run of `tools/dcc16_verify.py` (hash unchanged since W50: `f3aec641…`),
seeded exclusively from
`build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json`
(sha256 `ecdfe355…`, schema 2, 21-source manifest `3d739218…`, byte-identical
pre/post; live `decoder_id()` == stored manifest → source drift 0; all
14,405 inputs re-hashed pre-run, census-sha drift 0):

- **14,405 files / 2,843,360 frames AGREE (596 live this run + 13,809
  seeded), 0 disagreements, 0 pending** (was 584 → −584; stratum complete).
- **exit=0 captured directly** (plain redirection, no tee); agrees with
  `main()` decision logic; `status=COMPLETE`, `budget_stop=False`,
  `probe_mismatch=[]`, `census_sha_drift=[]`, `worker_error=""`,
  `endpad_max=7`.
- Wall 25.98 s of the 120 s budget — finished on its own; spare budget not
  re-spent (exactly one run, no sweep, no loop).

Run (unique dirs, spaced args):

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w55-dcc-tail/resume-w53seed-20261008-104127 \
  --seed build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json \
  --probe 12 --workers 2 --budget-s 120
# exit=0  (0 = COMPLETE per tool contract — stratum-level decoder agreement)
```

## Standalone verifier for root (no re-sweep needed)

`build/w55-dcc-tail/verify_w55_tail.py` (read-only, stdlib-only,
replicates manifest/population/row-gate/rollups/exit-logic; also re-hashes
the whole frozen W47→W53 chain):

```sh
PYTHONDONTWRITEBYTECODE=1 python3 build/w55-dcc-tail/verify_w55_tail.py \
  --run-dir build/w55-dcc-tail/resume-w53seed-20261008-104127 \
  --seed build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json \
  --captured-exit 0
# → 52/52 checks passed, 0 FAILED; VERDICT: STRATUM COMPLETE (decoder
#   agreement on all 14405 dirs=16 files, 2843360 frames)
```

## READY TO COMMIT

Files (all owned by this lane):

- `docs/fleet/W55_DCC_TAIL.md` (new)
- `docs/fleet/status/w55-dcc-tail.md` (new)
- `docs/fleet/outbox/w55-dcc-tail.md` (new)
- `build/w55-dcc-tail/resume-w53seed-20261008-104127/{state.json,report.json,history/}` (new, gitignored)
- `build/w55-dcc-tail/slice-20261008-104127.log` (new, gitignored)
- `build/w55-dcc-tail/verify_w55_tail.py` (new, gitignored — standalone verifier)

Verify commands:

```sh
sha256sum tools/dcc16_verify.py tests/glm_wave46/dcc16_verify_test.py \
  build/w47-dcc16-provenance/legacy-probe-U5WtGd7v/state.json \
  build/w50-dcc-slice/resume-w47seed-20261008-095437/state.json \
  build/w51-dcc-slice/resume-w50seed-20261008-080157/state.json \
  build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json \
  build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json
# f3aec641… / de2a2b04… / 55df2547… / d0c08ba7… / 36d58c41… / 1e0c930d… / ecdfe355…  (all unchanged)
sha256sum build/w55-dcc-tail/resume-w53seed-20261008-104127/state.json
# e4640b3110a80d7b0bda4b5dfa8b2fd95a8f5a36a2215ddc66b03efd1908d217
PYTHONDONTWRITEBYTECODE=1 python3 build/w55-dcc-tail/verify_w55_tail.py \
  --run-dir build/w55-dcc-tail/resume-w53seed-20261008-104127 \
  --seed build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json \
  --captured-exit 0
# 52/52 checks passed, 0 FAILED
python3 tools/repo_guard.py tree   # clean — 0 violations
grep -h "DCC16-VERIFY" build/w55-dcc-tail/slice-20261008-104127.log
# 14405 files / 2843360 frames / agreement 100.000% … pending 0
```

Scope note for the record: "COMPLETE" is the tool's STRICT dirs=16 stratum
status (14,405 of 21,487 census-OK DCCs). The dirs∈{1,4,8,32} strata are
other lanes. Decoder-agreement evidence only — no game-completion claim.
