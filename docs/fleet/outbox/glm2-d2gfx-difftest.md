# outbox — glm2-d2gfx-difftest (wave-44 bench)

FILES:
- tests/glm_wave2/d2gfx_difftest_test.py (owned, new; 19 fast tests:
  selection recipe on synthetic fixtures incl. the alias-dedupe
  (lowest ordinal wins) + float-hinted-ordinal exclusion + strata
  shapes + determinism, real export-directory facts incl. image base
  0x6faa0000 and the 83-slots/82-unique-VAs/zero-named shape, 1.14d
  provenance incl. a live patch.lst rescan via tools/intake.py, corpus
  artifacts with SKIP-not-fail, selection row/uniqueness shapes,
  prepared jsonl == selection, verdict table 68/2/1/0 at
  `--prefix 20001`, zero-unexplained-DIVERGED invariant (zero DIVERGED
  at all) + the three named non-pass rows' seed pins incl. the record
  producer identity (`sub` at its own entry), ordinal-surface-fully-
  verified pin (39/39), op coverage 38/38 over VERIFIED rows, rerun
  stability x2 (verdicts AND per-seed outcomes), probe budget
  stability with the placement-drift pins, 2838 -> 2909 delta)
- docs/fleet/D2GFX_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2gfx-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2gfx-difftest/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2gfx.dll (sha256
  `e0368aa1…` == priv, 81,974 B), d2gfx_census.json, select_d2gfx.py +
  d2f1_*.txt strata + all_entries.txt + selection.json, provenance.json
  (incl. the 1.14d patch.lst scan + PE/census/selection/prepared/run
  facts) + patch_lst_scan.json, d2f1_pcode.json (filtered export,
  persistent project d2gfx114b-b44), prepared d2gfx/,
  d2f1-run{1,2,3}/ (runs), probe-seeds8/ (24-pair doubled-budget
  probe), d2f1_tables.md (scale.py report roll-up), run{1,2,3}.log,
  census/pcode export logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259…`, lifter/runtime `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/d2gfx_difftest_test.py        # 19/19 OK
- make poc test runtime                                  # exit 0
- python3 tools/repo_guard.py tree                       # clean
- corpus rerun contract (build/glm2-d2gfx-difftest/):
  MAXMEM=8G tools/ghidra/run_headless.sh -k d2gfx114b-b44 \
    build/glm2-d2gfx-difftest/sandbox/D2gfx.dll \
    tools/ghidra/export_pcode.py --census build/glm2-d2gfx-difftest/d2gfx_census.json
  python3 build/glm2-d2gfx-difftest/select_d2gfx.py
  python3 tools/recomp/difftest/scale.py prepare --name d2gfx \
    --pe build/glm2-d2gfx-difftest/sandbox/D2gfx.dll \
    --pcode-json build/glm2-d2gfx-difftest/d2f1_pcode.json \
    --out build/glm2-d2gfx-difftest/d2gfx
  python3 tools/recomp/difftest/run.py \
    --pcode build/glm2-d2gfx-difftest/d2gfx/d2gfx_pcode.jsonl \
    --meta build/glm2-d2gfx-difftest/d2gfx/d2gfx_meta.json \
    --pe build/glm2-d2gfx-difftest/d2gfx/inputs/D2gfx.dll \
    --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001 \
    --workdir build/glm2-d2gfx-difftest/d2f1-runN \
    --report build/glm2-d2gfx-difftest/d2f1-runN/report.json   # N=1..3
  python3 tools/recomp/difftest/scale.py report \
    d2gfx=build/glm2-d2gfx-difftest/d2f1-run1/report.json \
    --md build/glm2-d2gfx-difftest/d2f1_tables.md

STATUS: done. Evidence bar exceeded with honest numbers: 71 new D2gfx
rows (>= 40 required), verdict table 68 VERIFIED-IDENTICAL (95.8%) /
2 named budget-edge UNTRIAGED-LIVENESS / 1 FLAG_POLICY RECORD-ARTIFACT
(noted; no verified upgrade attempted — default flag policy held, the
deadflag lever stays available to a successor with frozen witnesses) /
0 DIVERGED unexplained (zero at all); rerun stable x2 (verdicts +
per-seed); delta 2838 -> 2909 vs the current combined corpus
(canonical 25-family denominator + landed post-canonical fog-w1 and
d2client-widen2); provenance pre-run pinned (base-install carryover
re-proven, sha256 `e0368aa1…`). D2gfx functions did NOT resist the
harness: the entire census-eligible 39-ordinal export surface (24/24
leaf + 15/15 call) verified 100%, including static-CRT bodies
(_strcmp/_strlen/_strchr/_strncmp/_strncpy/__aullrem — note _strncpy,
budget-edge in D2Win, verifies here). The mission's "which D2gfx.dll
bytes a 1.14d install loads" question is answered by evidence, not
assumption: no MANIFEST row, zero patch.lst targets — base-install
1.14b PC-100x bytes, sha256-pinned. Honest scope notes: isolated
bodies under the harness stub policy; a first stratum (71 of 278
non-thunk bodies, 26%), not a whole-module claim.

PROPOSALS:
1. Canonical-refresh succession (owner-style lane): fold fog-w1 (96) +
   d2client-widen2 (64) + d2gfx-w1 (71) into CANONICAL_CORPUS_REPORT.md
   -> 28 families / 2909 rows / 12 PEs; until then this lane's doc
   carries the delta table (canonical-refresh-3 was already in flight
   for fog when this lane landed — coordinate to avoid a second
   refresh race).
2. d2gfx-w2 (family continuation): the untouched surface is wide —
   46 non-leaf ordinals in the ord_call pool beyond the 15 sampled,
   9 computed-jump ordinals (the census filter excludes them; the
   gameexe corpus resolves BRANCHIND records, so a w2 could admit them
   the way storm-w1 did), plus ~207 census non-ordinal bodies. The
   select_d2gfx.py recipe + frozen census reuse needs no new tooling.
3. Cross-module static-CRT note for the next canonical/harness doc:
   `_strncpy` budget-edge in D2Win but VERIFIED here (and `_memset`
   the reverse) — the "static-CRT body class" is not uniformly
   budget-edge across modules; worth a sentence where LIFTER.md §11 or
   the canonical report names the class.
4. Probe-drift bookkeeping (no action needed, pattern confirmed 3rd
   time): the 20001 record row (0x6faa2570, all 4 seeds RA) resolves
   to the prefix dead-flag class for ALL 8 seeds at 40001 — same
   adjacent-bucket placement drift d2gdi (0x6f895f50) and fog
   (0x6ff71880, reverse direction) recorded. If a fourth module shows
   it, a doc note naming the drift as expected behavior would stop
   each lane re-deriving it.

NEXT: d2gfx-w2 on the wide non-leaf ordinal band + computed-jump
ordinals (rows are cheap: 71 rows cost ~6 s of emu wall; export+
prepare is the only fixed cost), or the remaining DLL families
(D2Lang/D2Launch/D2sound/D2Glide/Bnclient/D2MCPClient/D2Multi — same
zero-new-machinery path) so the whole shipped PE set reaches
differential coverage.

FLEET_COORDINATION: this lane ran on the persistent Ghidra project
d2gfx114b-b44 (own lock file) and its own build dir only; no other
lane's project or build tree was touched. The three in-flight corpus
lanes named in the delta (d2common-w3, canonical-refresh-3,
gameexe-sweep) were NOT folded — their owners' numbers will supersede
the "combined after" row at the next canonical refresh.
