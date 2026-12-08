# outbox — glm2-d2gfx-widen2 (wave-44 bench, r2 relaunch)

FILES:
- tests/glm_wave2/d2gfx_widen2_test.py (owned, new; 19 fast tests:
  the widen2 selection recipe on synthetic fixtures — chained exclude
  over ALL w1 entries with zero overlap, ord_nonleaf band EXHAUSTION,
  unbounded float pool, unresolved-BRANCHIND p-code exclusion,
  determinism; sandbox reflink sha256 == priv; provenance pin that the
  fp80 wrapper cites the LIVE tools/recomp/pcodelift.py
  `7610c85fe06bfbf1…`; 1.14d story re-pinned from the lane's frozen
  patch.lst scan + MANIFEST; corpus artifacts with SKIP-not-fail —
  census regen byte-identical, selection shapes 31/3/11/137 + zero w1
  overlap, prepared jsonl == selection, verdict table 177/4/1/0 at
  `--prefix 20001`, the zero-UNEXPLAINED-DIVERGED invariant with the
  named `0x6faa68ac` seed pins, the 0x6faaa660 record-class seed pins,
  float-stratum + module-wide zero-FLOAT-ops closure (both dumps) +
  CALLOTHER rows pass, op coverage 38/38, ordinal-surface closure
  71/71 with w1, rerun stability x2 (verdicts AND per-seed), probe
  budget stability (zero semantic-divergence seeds; the dec row
  resolves to the prefix class), drift-tolerant delta 4849+182=5031)
- docs/fleet/D2GFX_WIDEN2.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2gfx-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2gfx-widen2/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2gfx.dll (sha256
  `e0368aa1…` == priv, 81,974 B), d2gfx_census_w1.json (byte-copy of
  the frozen w1 census) + d2gfx_census_w2.json (regenerated from the
  persistent project d2gfx114b-b44, BYTE-IDENTICAL) + census_export.log,
  w1_all_entries.txt (byte-copy of the w1 lane's all_entries.txt),
  select_widen2.py + d2fw2_{ord_nonleaf,float,cen_leaf,cen_nonleaf}.txt
  + all_entries.txt + selection.json (frozen pre-run; export-before-
  freeze ordering — re-running the script against the FINAL dump would
  re-admit the excluded body; the frozen artifacts are the record),
  d2fw2_pcode.json (filtered export, 182 fns), pcodelift_fp80.py
  (lane-local byte-copy of the d2cmp-w2 wrapper),
  d2gfx-w2/ (prepared jsonl+meta+inputs), d2fw2-run{1,2,3}/ (runs),
  probe-seeds8/ (40-pair doubled-budget probe), d2fw2_tables.md
  (scale.py report), provenance.json + make_provenance.py,
  patch_lst_scan.json (byte-copy of w1's frozen intake scan),
  run{1,2,3}.log + probe.log + pcode_export.log +
  gate_poc_test_runtime.log
- NO shared files touched: run.py/compare.py/scale.py/pcodelift.py/
  export_pcode.py all read-only this lane; the persistent Ghidra
  project d2gfx114b-b44 reused via the w1 sandbox path (read-only);
  w1's build dir read-only throughout

VERIFY:
- python3 tests/glm_wave2/d2gfx_widen2_test.py        # 19/19 OK
- make poc test runtime                                  # exit 0
- python3 tools/repo_guard.py tree                       # clean
- corpus rerun contract (build/glm2-d2gfx-widen2/):
  MAXMEM=8G tools/ghidra/run_headless.sh -k d2gfx114b-b44 \
    build/glm2-d2gfx-difftest/sandbox/D2gfx.dll \
    tools/ghidra/export_pcode.py --census \
    build/glm2-d2gfx-widen2/d2gfx_census_w2.json   # byte-identical
  python3 build/glm2-d2gfx-widen2/select_widen2.py
  python3 tools/recomp/difftest/scale.py prepare --name d2gfxw2 \
    --pe build/glm2-d2gfx-widen2/sandbox/D2gfx.dll \
    --pcode-json build/glm2-d2gfx-widen2/d2fw2_pcode.json \
    --out build/glm2-d2gfx-widen2/d2gfx-w2
  python3 tools/recomp/difftest/run.py \
    --pcode build/glm2-d2gfx-widen2/d2gfx-w2/d2gfxw2_pcode.jsonl \
    --meta build/glm2-d2gfx-widen2/d2gfx-w2/d2gfxw2_meta.json \
    --pe build/glm2-d2gfx-widen2/d2gfx-w2/inputs/D2gfx.dll \
    --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001 \
    --lifter build/glm2-d2gfx-widen2/pcodelift_fp80.py \
    --workdir build/glm2-d2gfx-widen2/d2fw2-runN \
    --report build/glm2-d2gfx-widen2/d2fw2-runN/report.json   # N=1..3
  python3 tools/recomp/difftest/scale.py report \
    d2gfxw2=build/glm2-d2gfx-widen2/d2fw2-run1/report.json \
    --md build/glm2-d2gfx-widen2/d2fw2_tables.md

STATUS: done. Evidence bar exceeded with honest numbers: 182 new D2gfx
rows (>= 48 required, 3.8x), verdict table 177 VERIFIED-IDENTICAL
(97.3%) / 4 named budget-edge UNTRIAGED-LIVENESS / 1 classified
DIVERGED (0x6faa68ac seed 2: stale `dec` flag images after 0x6faa68b3,
stream otherwise identical, closed to the §11 prefix class at the
doubled budget — zero UNEXPLAINED DIVERGED) / 0 UNSUPPORTED-OPS;
rerun stable x2 (verdicts + per-seed); probe 40 seed-pairs clean;
delta 4849 -> 5031 vs canonical refresh-9. Headlines: the D2gfx
ORDINAL SURFACE IS CLOSED (71/71 census-eligible unique VAs carry rows
across w1+w2) and the FLOAT QUESTION IS CLOSED module-wide (zero
FLOAT_* p-code ops in 45,343 ops across both dumps — the census
mnemonic hint marks x87 control/data-movement only; all 3 hinted
bodies VERIFY; the fp80 wrapper was the right tool and correctly
engaged on nothing). Family corpus 253/278 non-thunk census bodies
(91.0%); the named 25-body residual needs no new machinery, only a
decision: computed jumps stay outside the harness BRANCHIND rule, and
the 11 over-200 bodies (222..595 insns) are a plain budget question.

PROPOSALS:
1. Canonical-refresh succession (owner-style lane): fold d2gfx-w2
   (182) into CANONICAL_CORPUS_REPORT.md -> 49 families / 5031 rows /
   22 PEs; until then this lane's doc carries the delta table
   (refresh-9 base cited; the suite's delta test is drift-tolerant and
   will note the move honestly).
2. d2gfx-w3 (family closure, small): the 11 over-200 census bodies
   (222..595 insns) at the standard recipe — rows are cheap (182 rows
   cost ~9 s of emu wall); the 13 computed-jump bodies + 2
   census-missing ordinals stay gapped unless a lane adopts the
   gameexe resolved-BRANCHIND / d2sound seed_functions.py patterns.
3. Cross-module note for the canonical/harness docs: the D2gfx census
   FLOAT HINT is mnemonic-level and does NOT imply float p-code (3/3
   hinted bodies carry zero FLOAT_* ops; x87 control/data-movement).
   D2Gdi/D2Launch closed the same way; a one-line note where
   DIFFTEST_FLOAT.md or the canonical report names the hint would stop
   future lanes re-deriving it.
4. Probe-drift bookkeeping (4th confirmation, no action needed):
   0x6faaa660's record class reproduces the w1 0x6faa2570 shape (flag
   record at the body's OWN entry, UNSAT for its own operand images)
   and the doubled budget moves seeds BETWEEN the adjacent UL/RA
   buckets without ever landing a semantic divergence — the placement-
   drift pattern d2gfx-w1 recorded, now four modules wide.

NEXT: d2gfx-w3 on the 11 over-200 bodies (closes the non-CJ census at
277/278 = 99.6%), or fold this lane into the next canonical refresh;
both zero-new-machinery.

FLEET_COORDINATION: this lane ran on the shared persistent Ghidra
project d2gfx114b-b44 (own exports only, sequential runs — project
lock respected) and its own build dir only; no other lane's project or
build tree was written. The canonical table was NOT folded (in-flight
lane); refresh-9's 4849 remains the cited denominator.
