# status — w53-dcc-slice

Current task: W53 DCC slice — one budgeted resume of the W52 schema-2 state.
**Complete (partial by design).**

## Result

One run of `tools/dcc16_verify.py`, seeded exclusively from
`build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json`
(sha256 `1e0c930d…`, schema 2, 21-source manifest `3d739218…`, byte-identical
pre/post; live `decoder_id()` == stored manifest → source drift 0):

- **13,821 files / 2,728,352 frames AGREE (3,921 live this run + 9,900
  seeded), 0 disagreements, 584 pending** (was 4,493 → −3,909 distinct).
- **exit=2 captured directly** (plain redirection, no tee — W52's masked-exit
  mistake not repeated); agrees with `main()` logic on report fields.
- `status=BUDGET_STOP`, wall 120.13s / budget 120s, 2 workers, plan 0.35s,
  `probe_mismatch=[]`, `census_sha_drift=[]`, `worker_error=""`,
  `endpad_max=7`.

Run (unique dirs, spaced args):

```sh
PYTHONDONTWRITEBYTECODE=1 timeout 150s nice -n 10 python3 tools/dcc16_verify.py \
  --out build/w53-dcc-slice/resume-w52seed-20261008-082833 \
  --seed build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json \
  --probe 12 --workers 2 --budget-s 120
# exit=2  (2 = partial / BUDGET_STOP per tool contract — NOT a green completion)
```

No full-coverage claim: 584 / 14,405 pending (4.05%); even at 0 pending the
claim would be decoder agreement only.

## READY TO COMMIT

Files (all owned by this lane):

- `docs/fleet/W53_DCC_SLICE.md` (new)
- `docs/fleet/status/w53-dcc-slice.md` (new)
- `docs/fleet/outbox/w53-dcc-slice.md` (new)
- `build/w53-dcc-slice/resume-w52seed-20261008-082833/{state.json,report.json,history/}` (new, gitignored)
- `build/w53-dcc-slice/slice-20261008-082833.log` (new, gitignored)

Verify commands:

```sh
sha256sum tools/dcc16_verify.py tests/glm_wave46/dcc16_verify_test.py \
  build/w52-dcc-slice/resume-w51seed-20261008-081056/state.json
# f3aec641… / de2a2b04… / 1e0c930d…  (all unchanged)
sha256sum build/w53-dcc-slice/resume-w52seed-20261008-082833/state.json
# ecdfe3552eff11324daed64bfada69b71c1f33f349b5959f9703d39828e249d5
python3 tools/repo_guard.py tree   # clean — 0 violations
grep -h "DCC16-VERIFY" build/w53-dcc-slice/slice-20261008-082833.log
# 13821 files / 2728352 frames / agreement 100.000% … pending 584; BUDGET STOP
```
