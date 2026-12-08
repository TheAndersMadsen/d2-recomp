# outbox — glm2-d2gdi-difftest (wave 44, bench #60)

FILES:
- tests/glm_wave2/d2gdi_difftest_test.py (owned, new; 18 fast tests:
  selection recipe on synthetic fixtures incl. the exhaustive 4-ordinal
  strata + the nonleaf 8->14 sizing note and the >=40-row bar, real
  export-directory facts incl. image base 0x6f890000 and the
  4-slots/4-unique-VAs/zero-named shape, 1.14d provenance incl. a live
  patch.lst rescan via tools/intake.py, corpus artifacts with
  SKIP-not-fail, selection row/uniqueness shapes, prepared jsonl ==
  selection, verdict table 39/3/0 at `--prefix 20001`,
  zero-unexplained-DIVERGED invariant (zero DIVERGED at all) + the
  three named non-pass rows' seed pins incl. record producer identity,
  ordinal-surface-fully-verified pin (4/4), op coverage 40/40 over
  VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
  probe budget stability with producer-site identity, 2416 -> 2458
  delta)
- docs/fleet/D2GDI_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2gdi-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2gdi-difftest/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2Gdi.dll (sha256
  `8a630729…` == priv, 53,302 B), d2gdi_census.json, select_d2gdi.py +
  d2g1_*.txt strata + all_entries.txt + selection.json, provenance.json
  (incl. the 1.14d patch.lst scan + PE/census/selection/prepared/run
  facts) + patch_lst_scan.json, d2g1_pcode.json (filtered export,
  persistent project d2gdi114b-b44), prepared d2gdi/,
  d2g1-run{1,2,3}/ (runs), probe-seeds8/ (24-pair doubled-budget
  probe), d2g1_tables.md (scale.py report roll-up), run{1,2,3}.log,
  census/pcode export logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259…`, lifter/runtime `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/d2gdi_difftest_test.py        # 18/18 OK
- make poc test runtime                                  # exit 0
- python3 tools/repo_guard.py tree                       # clean
- corpus rerun contract (build/glm2-d2gdi-difftest/):
  MAXMEM=8G tools/ghidra/run_headless.sh -k d2gdi114b-b44 \
    build/glm2-d2gdi-difftest/sandbox/D2Gdi.dll \
    tools/ghidra/export_pcode.py --census build/glm2-d2gdi-difftest/d2gdi_census.json
  python3 build/glm2-d2gdi-difftest/select_d2gdi.py
  python3 tools/recomp/difftest/scale.py prepare --name d2gdi \
    --pe build/glm2-d2gdi-difftest/sandbox/D2Gdi.dll \
    --pcode-json build/glm2-d2gdi-difftest/d2g1_pcode.json \
    --out build/glm2-d2gdi-difftest/d2gdi
  python3 tools/recomp/difftest/run.py \
    --pcode build/glm2-d2gdi-difftest/d2gdi/d2gdi_pcode.jsonl \
    --meta build/glm2-d2gdi-difftest/d2gdi/d2gdi_meta.json \
    --pe build/glm2-d2gdi-difftest/d2gdi/inputs/D2Gdi.dll \
    --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001 \
    --workdir build/glm2-d2gdi-difftest/d2g1-runN \
    --report build/glm2-d2gdi-difftest/d2g1-runN/report.json   # N=1..3
  python3 tools/recomp/difftest/scale.py report \
    d2gdi=build/glm2-d2gdi-difftest/d2g1-run1/report.json \
    --md build/glm2-d2gdi-difftest/d2g1_tables.md

STATUS: done. 42 rows (>=40 bar met), verdict table 39 VERIFIED /
3 named budget-edge UNTRIAGED-LIVENESS (two carrying embedded
record-artifact seeds with stable producer sites) / 0 FLAG_POLICY
function rows / 0 DIVERGED unexplained (zero at all); rerun stable x2
(verdicts + per-seed); delta 2416 -> 2458 vs the current combined
corpus (canonical 21-family denominator + landed d2cmp-w1); provenance
pre-run pinned (base-install carryover re-proven, sha256 `8a630729…`).
All gates green.

PROPOSALS:
1. Canonical-refresh successor (owner-style lane): fold d2cmp-w1 (67)
   + d2gdi-w1 (42) into CANONICAL_CORPUS_REPORT.md -> 23 families /
   2458 rows; until then this lane's doc carries the delta table.
2. d2gdi-w2 (family continuation): the 2 float-hinted census bodies
   through the fp80 path + the ≥200-insn tail (72 bodies, max 275) —
   the module is 29% stratified; a w2 could push past 60% coverage of
   all 114 non-thunk bodies in one small run.
3. Module-graph note for the dashboard: 9 PEs / 12 module corpora;
   D2Gdi is the smallest surface seen (4 exports) — the family recipe
   needs its exhaustive-ordinal mode only here so far (no recipe change
   required for any prior module).

NEXT: bench a canonical refresh (PROPOSALS 1) before more module
families so the denominator stays single-sourced; then d2gdi-w2 or the
D2Net/Fog families (d2win-widen2's bench note) on the same recipe.
