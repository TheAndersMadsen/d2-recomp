# outbox — glm2-d2win-widen2 (wave 44, bench #52b, finalize r2)

Lane: the d2win-difftest NEXT — D2Win.dll's non-leaf ordinal band taken
WHOLE (178 ordinal rows -> 174 unique bodies, 157 NEW rows). This lane
is the r2 finalization: the prior attempt was restart-cancelled
MID-FINALIZATION with doc + status + full evidence tree already on
disk; r2 re-verified every claimed number by fresh execution BEFORE
writing this report. Every number below was reproduced (or would have
been corrected); none was taken on faith.

## What r2 re-ran (fresh, post-restart)

1. **Frozen selection re-derived** — `python3
   build/glm2-d2win-widen2/select/select_widen2.py`: pools byte-for-byte
   identical to the frozen `selection.json` (206 slots / 202 unique VAs
   / 23 leaf / band pool 178 -> 174 bodies / 17 overlap / 157 new / 0
   float / census-missing 10056+10059). `diff` vs the pre-restart copy:
   selection.json, band_entries.txt, new_entries.txt all IDENTICAL.
2. **Corpus re-run x2** with the exact frozen recipe (`run.py --funcs
   all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`, tool state
   sha16 run `20180a04…` / compare `bc4146d6…` / scale `3096995e…` /
   pcodelift `fc227259…` — all still matching provenance.json) into NEW
   dirs `d2w2-verify-r2-run1/-run2`:
   both give **167 pass / 2 record-artifact / 5 untriaged-liveness /
   0 everything else**, coverage mean 71.2%, 52 rows at 100%, 126/174
   seed-to-end — the headline table exactly as documented.
3. **Five-way stability** (`verify-r2/compare_runs.py`): per-function
   (verdict + per-seed outcomes) of d2w2-run1 == run2 == run3 ==
   verify-r2-run1 == verify-r2-run2 on ALL 174 rows; non-pass set ==
   the seven named rows; zero DIVERGED/fail/flags. STABILITY: PASS.
4. **w1 overlap cross-check** (suite test): the 17 overlap rows ==
   w1's independent d2u1-run1, verdict + per-seed, still true.

FILES:
- docs/fleet/outbox/glm2-d2win-widen2.md (this file — THE missing
  deliverable from the cancelled attempt)
- docs/fleet/D2WIN_WIDEN2.md (owned, landed by the prior attempt;
  re-verified against fresh runs — NO corrections needed, every
  claimed number reproduced)
- docs/fleet/status/glm2-d2win-widen2.md (owned, landed; appended the
  finalize-r2 verification note)
- tests/glm_wave2/d2win_widen2_test.py (owned, landed; unchanged — 23
  tests, all green as-is)
- untracked evidence under build/glm2-d2win-widen2/ (gitignored):
  sandbox reflink D2Win.dll (sha256 `5db1c83b1f57dbfc…` == priv,
  163,894 B), d2win_census.json, select/select_widen2.py +
  selection.json + band/new_entries.txt (frozen pre-run), d2w2_pcode.json
  (174 fns / 33,886 ops / 37 distinct / 5/5 BRANCHIND resolved),
  prepared d2win/ (203 imports), d2w2-run{1,2,3}/ (prior runs),
  **d2w2-verify-r2-run{1,2}/ + verify-r2/** (this round's fresh re-runs,
  compare script + selection_rerun/gates logs), probe-seeds8/ (8-seed
  doubled-budget probe), d2w2_tables.md, provenance.json (frozen
  wave-44 tool state), run logs
- NO shared files touched: run/compare/scale/pcodelift/export_pcode
  read-only this lane; no git writes; no boot; priv/ read-only

VERIFY:
- python3 tests/glm_wave2/d2win_widen2_test.py
  -> Ran 23 tests in 0.253s — OK
- python3 tests/glm_wave2/d2win_difftest_test.py
  -> Ran 17 tests in 0.202s — OK (w1 suite, overlap partner)
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.726s — OK (harness untouched)
- make poc test runtime -> exit 0
- python3 tools/repo_guard.py tree
  -> clean — no Blizzard binaries/assets tracked (0 violations)
- frozen-selection re-run:
  band: 178 rows -> 174 bodies; overlap: 17 new: 157 float: []
  diff selection.json -> IDENTICAL (band/new entries likewise)
- corpus re-run (fresh d2w2-verify-r2-run1, then -run2):
  all  167 pass-prefix 0  record-artifact 2  untriaged-liveness 5
       fail 0  flags 0  lift-trap 0  lift-error 0  compile-error 0
       inconclusive 0  driver-error 0  skipped 0
  passing functions: 167; coverage mean 71.2%, 100% covered: 52;
  seed-to-end 126; run.py exit 1 (by design: non-pass verdicts exist)
- five-way stability (verify-r2/compare_runs.py):
  d2w2-run2 == run3 == verify-r2-run1 == verify-r2-run2 == d2w2-run1:
  IDENTICAL (verdict + per-seed outcomes, all 174 rows)
  non-pass rows == named seven: True
  DIVERGED/fail/flags rows: []
  STABILITY: PASS

## Row counts and verdict table

174 unique-body rows (178 ordinal rows; alias body `0x6f910900`
carries ordinals 10064/10085/10092/10103/10181). Of the 174, 17
overlap w1's rows (re-verified independently: == w1 d2u1-run1) and
**157 are NEW** (>= 60 bar).

| category | all 174 | of 157 NEW |
|---|---|---|
| VERIFIED-IDENTICAL | **167 (96.0%)** | 152 (96.8%) |
| UNTRIAGED-LIVENESS (named) | 5 | 4 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 2 | 1 |
| DIVERGED | **0** | 0 |
| UNSUPPORTED-OPS | 0 | 0 |

Coverage: mean pass coverage 71.2%; 52 rows at 100%; 126/174 run a
seed to function end; op-type coverage 37/37 distinct ops inside
VERIFIED rows.

**Zero-unexplained-DIVERGED statement: the corpus contains zero
DIVERGED rows at all** (five independent runs agree), and every one of
the seven non-pass rows is classified and named:
- RECORD-ARTIFACT (stale dead-write flag records, stream identical —
  FLAG_POLICY class): `0x6f90c380` seeds 0/1 (producer `add @
  0x6f90c3b5`, the SAME row AND producer w1 named — reproduced),
  `0x6f90d220` seed 1 (NEW, `test @ 0x6f90d27c`). The doubled-budget
  probe (`--seeds 8 --prefix 40001`) names the SAME producers.
- UNTRIAGED-LIVENESS (budget-edge elided dead-flag prefixes,
  LIFTER.md §11): `0x6f90cd40` (0), `0x6f90e8d0` (0/2/3),
  `0x6f90cf20` (3), `0x6f913c70` (1), `0x6f90f5d0` (0/2); seeds 1/3
  (+probe 7) are the documented HL-003 oracle class — `fault-esp @
  0x6f90f760`, the exact site w1 recorded. Probe: no seed exits its
  class.

## Delta vs the combined corpus

| scope | rows | VERIFIED | VD | UNTRI | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (17 families) | 958 | 892 | 22 | 31 | 11 | 1 | 1 | 0 |
| d2common-w1 + d2common-w2 | +1257 | +1237 | 0 | +15 | +4 | +1 | 0 | 0 |
| d2win-w1 + d2client-w1 | +134 | +128 | 0 | +5 | +1 | 0 | 0 | 0 |
| combined before | **2349** | 2257 | 22 | 51 | 16 | 2 | 1 | 0 |
| d2win-widen2 NEW (this lane) | +157 | +152 | 0 | +4 | +1 | 0 | 0 | 0 |
| combined after | **2506** | 2409 | 22 | 55 | 17 | 2 | 1 | 0 |

D2Win module corpus 70 -> 227 unique rows. Ordinal closure: 23 leaf
(w1) + 178 non-leaf rows (this lane) = 201 of 206 slots witnessed; the
5 unseen are 2 census-missing (10056/10059), 1 thunk, 2 over-400
bodies — nothing cheap remains.

## Rerun stability

Rerun x2 (prior attempt: d2w2-run2/-run3) + finalize-r2 re-run x2
(d2w2-verify-r2-run1/-run2, fresh post-restart session): all five runs
identical on all 174 rows at BOTH granularity levels (function verdict
and per-seed outcome); the 17 overlap rows == w1's independent run;
the 8-seed/40001-prefix probe stays in-class. Reproduce any of it from
`build/glm2-d2win-widen2/` (recipe + tool state in provenance.json;
r2 scripts + logs in `verify-r2/`).

STATUS: done. The cancelled attempt's doc and numbers were verified
REAL by fresh execution (selection byte-identical, corpus re-run x2
identical, stability 5-way PASS); the missing outbox is now written.
All gates green. No corrections to D2WIN_WIDEN2.md were needed.

PROPOSALS:
1. docs/fleet/FLEET_WAVE44.md (root): mark glm2-d2win-widen2 LANDED
   (finalize r2) — combined corpus now 2506 rows / 22 families, D2Win
   70 -> 227; the d2win NEXT item can be closed.
2. Canonical-report lane (#39 owner, landed): when d2win-widen2 is
   folded into the canonical denominator, use 2349 + 157 = 2506 (the
   exact arithmetic + per-category deltas are the table above).
3. tools/repo_guard.py owner: none needed — tree clean; recorded only
   that all lane evidence lives under gitignored build/ (per rule 5b,
   manifests/hashes are the provenance).

NEXT: bench #36 already covers the follow-on lever (deadflag-verify-all
sweeps this lane's 2 RA + 5 UL rows under the opt-in verified policy —
the four budget-edge UL rows are exactly its target class). After that
the D2Win ordinal band is closed; the only deeper D2Win work would be
the 2 census-missing ordinals (10056/10059) via Ghidra re-creation, as
done for d2common-w3 — low value, not recommended soon.
