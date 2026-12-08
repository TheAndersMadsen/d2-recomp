# outbox — glm2-d2gdi-widen2 (wave 44, rate-limit requeue)

FILES:
- tests/glm_wave2/d2gdi_widen2_test.py (owned, new; 22 fast tests:
  the widen recipe on synthetic census fixtures — exhaustive
  remainder strata over a chained w1 exclude, closure partition,
  disjointness, determinism, >=40-row bar, the float-hint shape —
  real module facts incl. sandbox sha256 == priv and the fresh-census
  132/18/30 reproduction and the module-wide zero-FLOAT_*-ops pin,
  1.14d provenance incl. a live patch.lst rescan via tools/intake.py,
  corpus artifacts with SKIP-not-fail: selection shapes + zero w1
  overlap + 114/114 closure, prepared jsonl == selection, verdict
  table 70/2/0 at `--prefix 20001`, zero-unexplained-DIVERGED
  invariant (zero DIVERGED / record-artifact / lift-trap anywhere) +
  the two named rows' per-seed dead-flag pins, per-stratum verdicts
  (float 2/2, nonleaf 67/67, leaf 1/3), op coverage 36/36 over
  VERIFIED rows with the 1,844-op biggest pin, rerun stability x2
  (verdicts AND per-seed outcomes), doubled-budget probe pins
  (40001, 8 seeds, zero semantic-class seeds), 3760 -> 3832 delta)
- docs/fleet/D2GDI_WIDEN2.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2gdi-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2gdi-widen2/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2Gdi.dll (sha256
  `8a630729…` == priv, 53,302 B), provenance.json (pre-run pin: PE
  facts + live 1.14d intake scan; post-run census/selection/prepared/
  run/probe facts appended), d2w2_census.json (fresh census, project
  d2gdi114b-w2, reproduces w1's 132/18/30), select_d2gdi_w2.py +
  d2w2_*.txt strata + selection.json (frozen pre-run; exclude_w1 =
  the 42 landed entries), d2w2_pcode.json (filtered export: 72 fns /
  17,160 ops / 36 distinct / 34 BRANCHIND 32 resolved), prepared
  d2gdiw2/, d2w2-run{1,2,3}/ (runs 1-3), probe-seeds8/ (2 rows x 8
  seeds @ --prefix 40001), d2w2_tables.md (scale.py report), run{1,
  2,3}.log, probe.log, nonpass.txt, census/pcode export logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green; lifter/runtime `a1eff3f044d9`, the frozen wave-44 state)

VERIFY:
- python3 tests/glm_wave2/d2gdi_widen2_test.py        # 22/22 OK
- make poc test runtime                               # exit 0
- python3 tools/repo_guard.py tree                    # clean
- corpus rerun contract (build/glm2-d2gdi-widen2/):
  MAXMEM=8G tools/ghidra/run_headless.sh -k d2gdi114b-w2 \
    build/glm2-d2gdi-widen2/sandbox/D2Gdi.dll \
    tools/ghidra/export_pcode.py --census build/glm2-d2gdi-widen2/d2w2_census.json
  python3 build/glm2-d2gdi-widen2/select_d2gdi_w2.py
  MAXMEM=8G tools/ghidra/run_headless.sh -k d2gdi114b-w2 \
    build/glm2-d2gdi-widen2/sandbox/D2Gdi.dll \
    tools/ghidra/export_pcode.py build/glm2-d2gdi-widen2/d2w2_pcode.json \
    $(cat build/glm2-d2gdi-widen2/d2w2_float_cen.txt \
         build/glm2-d2gdi-widen2/d2w2_cen_leaf.txt \
         build/glm2-d2gdi-widen2/d2w2_cen_nonleaf.txt)
  python3 tools/recomp/difftest/scale.py prepare --name d2gdiw2 \
    --pe build/glm2-d2gdi-widen2/sandbox/D2Gdi.dll \
    --pcode-json build/glm2-d2gdi-widen2/d2w2_pcode.json \
    --out build/glm2-d2gdi-widen2/d2gdiw2
  python3 tools/recomp/difftest/run.py \
    --pcode build/glm2-d2gdi-widen2/d2gdiw2/d2gdiw2_pcode.jsonl \
    --meta build/glm2-d2gdi-widen2/d2gdiw2/d2gdiw2_meta.json \
    --pe build/glm2-d2gdi-widen2/d2gdiw2/inputs/D2Gdi.dll \
    --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001 \
    --workdir build/glm2-d2gdi-widen2/d2w2-runN \
    --report build/glm2-d2gdi-widen2/d2w2-runN/report.json   # N=1..3
  python3 tools/recomp/difftest/run.py ... \
    --funcs 0x6f894930,0x6f8967f0 --seeds 8 --prefix 40001 \
    --workdir build/glm2-d2gdi-widen2/probe-seeds8            # probe
  python3 tools/recomp/difftest/scale.py report \
    d2gdiw2=build/glm2-d2gdi-widen2/d2w2-run1/report.json \
    --md build/glm2-d2gdi-widen2/d2w2_tables.md

STATUS: done. 72 new rows (>=40 bar met — in fact the ENTIRE census
remainder), verdict table 70 VERIFIED-IDENTICAL (97.2%) / 2 named
budget-edge UNTRIAGED-LIVENESS / 0 RECORD-ARTIFACT / 0 DIVERGED / 0
UNSUPPORTED-OPS; rerun stable x2 (verdicts + per-seed); probe at
doubled budget clean (zero semantic-class seeds, run-1 seeds 0-3
byte-stable); non-thunk census CLOSED at 114/114 with w1 (union 109 V
/ 5 named budget-edge / 0 DIVERGED); float question closed conclusive
(zero FLOAT_* p-code ops module-wide); delta 3760 -> 3832 vs the
canonical 40-family denominator (zero w1 overlap, asserted). All
gates green.

PROPOSALS:
1. Canonical-refresh successor (owner-style lane): fold d2gdi-w2 (72)
   into CANONICAL_CORPUS_REPORT.md -> 41 families / 3832 rows; until
   then this lane's doc + status carry the delta table.
2. Family closure note for the dashboard: D2Gdi joins Storm/D2Glide/
   d2sound/Fog as a census-CLOSED family (114/114 non-thunk bodies;
   export surface was already 4/4). The 18 import thunks are the only
   uncovered census rows module-wide — a named out-of-scope class
   (1-insn import jmp stubs) unless a future lane wants import-stub
   dispatch coverage; no recipe change needed.
3. Census-hint refinement note for the export lane (export_pcode.py
   owner, succession): D2Gdi proves the float hint can flag bodies
   that carry zero FLOAT_* p-code ops (x87 control/status mnemonics);
   a one-line census field (`float_pcode_ops`) would let widen lanes
   pre-sort true-float from control-only strata without a run.

NEXT: bench a canonical refresh (PROPOSALS 1) so the denominator
absorbs d2gdi-w2; D2Gdi needs no further difftest lanes — the module
is closed. If a sixteenth family is wanted, the same census-closure
recipe (chained exclude over ALL prior entries) is proven on
d2glide/d2sound/fog/d2gdi.
