# outbox — glm2-d2mcpclient-widen2 (wave 44, bench; first widen round)

FILES:
- tests/glm_wave2/d2mcpclient_widen2_test.py (owned, new; 11 fast
  tests: x4 generation identity incl. the scan-vs-pinned lifter
  equivalence, shape 79 V + 2 ORACLE-REPLEAK + 1 UL with all 3 non-pass
  rows named, zero-w1-overlap + census arithmetic 79+82=161/162 with the
  named gap 0x6fa54298, selection-frozen == all_entries.txt, repleak
  byte pins 81 FA / F3 A4 / 72 in the REAL bytes at site−8 for both
  witnessed jb sites (disjoint from w1's six), float question closed
  (zero float p-code ops corpus-wide, both hint rows verify), per-stratum
  results, doubled-budget probe behavior, op coverage 36/36,
  provenance pins (sandbox == priv == w1 bytes; live lifter 7d15b2ff…;
  delta 5704 + 82 = 5786), 1.14d patch.lst scan carried; SKIP-not-fail
  when build/ evidence is pruned)
- docs/fleet/D2MCPCLIENT_WIDEN2.md (owned, new; exactly 70 lines — the
  lane-doc budget)
- docs/fleet/status/glm2-d2mcpclient-widen2.md (owned, new)
- this outbox (owned, new)
- untracked scratch under build/glm2-d2mcpclient-widen2/: sandbox
  reflink D2MCPClient.dll (sha256 `7d759347355e3f25…` == priv, 49,212 B),
  cand_entries.txt (83 candidates), d2m2_pcode_cand.json (candidate
  export via persistent project d2mcpclient114b-b44: 83 functions /
  19,656 ops / 36 distinct ops / branchind 34 resolved 32), d2m2_meta.json
  (180 functions / 64 exports / 74 imports), select_widen2.py +
  pcodelift_fp80.py (lane-local; shared tools untouched),
  d2m2_{float,cen_nonleaf,cen_leaf}.txt + all_entries.txt + selection.json
  (frozen pre-run), prepared d2m2/, d2m2-run1 (scan), d2m2-run1b-realenv
  (D2R_PCODELIFT_REAL pinned to tools/recomp/pcodelift.py sha 7d15b2ff… —
  identical to run1 on all 82 rows), d2m2-run2/-run3 (fresh workdirs),
  probe-seeds8/ (1 row x 8 seeds at prefix 40001), d2m2_tables.md
  (scale.py report roll-up over w1-repleak + w2), provenance.json,
  run{1,1b,2,3,probe}.log, gate_poc_test_runtime.log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane; the w1 evidence tree
  build/glm2-d2mcpclient-difftest/ reused READ-ONLY (census, w1
  all_entries, patch_lst_scan.json)

VERIFY:
- python3 tests/glm_wave2/d2mcpclient_widen2_test.py
  -> Ran 11 tests in 0.118s — OK
- corpus (d2m2-run1, seeds 0-3, jobs 3, cache off, prefix 20001,
  --oracle-repleak verified, wrapper lifter):
  | d2mcpclient2 | 79 pass | 2 pass-oracle-repleak | 1 UL | 82 |
  zero fail / lift-trap / lift-error / record-artifact / inconclusive /
  driver-error / unsupported-ops; per stratum float 2/2, cen_nonleaf
  78/78, cen_leaf 1/2; mean pass coverage 70.0% (29 rows at 100%);
  72/82 run a seed to function end; op coverage 36/36 distinct ops in
  VERIFIED rows
- rerun stability: d2m2-run2 + d2m2-run3 (fresh workdirs) == run1 on
  all 82 verdicts AND per-seed outcomes; d2m2-run1b-realenv (the
  wrapper scan replaced by an env-pinned real lifter) == run1 — the
  scan provably loaded the live tools/recomp/pcodelift.py (sha256
  7d15b2ff9b3a98da…, the SHR/SHL twin flag-record repair generation;
  the run-snapshot copy hash d3b19987… is the WRAPPER's, recorded in
  provenance)
- the 3 non-pass rows, all classified:
  ORACLE-REPLEAK x2 — `0x6fa51fe0` (upgraded seeds 0/1/2, witness jb
  site 0x6fa52070) and `0x6fa520b0` (upgraded seeds 0-3, witness
  0x6fa52124): the EMU-REP-FLAG-LEAK oracle class, same as w1's six;
  bytes at site−8 == 81 FA FF FF 00 00 F3 A4 72 in the real file
  (suite-asserted); the module has 10 tail copies, 8 now pinned across
  w1+w2. UNTRIAGED-LIVENESS x1 — `0x6fa544e0` (cen_leaf): LIFTER.md §11
  budget-edge dead-flag prefix class; probe at 8 seeds / prefix 40001:
  verdict stays UL, 4 seeds close outright (pass), 4 stay the
  identical-stream dead-flag class, zero fail/trap/inconclusive seeds
- float question closed CONCLUSIVE module-wide: candidate export has
  ZERO FLOAT_*/conversion p-code ops anywhere; the census float hint
  (0x6fa540eb: 6 x87 mnemonics, 0x6fa54315: 3) reduces to data movement;
  both rows verify; the fp80-standalone wrapper path is prepared but
  exercised by no row (p-code-truth x87 pick, the d2gdi-widen2 shape)
- selection frozen pre-run: float 2 + cen_nonleaf 78 + cen_leaf 2 = 82,
  chained exclusion over ALL 79 w1 entries, zero overlap (asserted in
  select_widen2.py AND the suite); out of scope: 18 thunks, the ONE
  unresolved-BRANCHIND body 0x6fa54298; zero over-400 / computed-jump
  remain
- delta vs the canonical corpus: refresh-15 (54 families / 22 PEs,
  5704 rows) + this lane (+82 = 79 V / 2 ORACLE-REPLEAK / 1 UL / 0 VD /
  0 RA / 0 D / 0 INC / 0 UO) -> **5786 pre-fold**; D2MCPClient family
  corpus 79 -> 161 of 162 non-thunk census bodies (the gap is exactly
  the named unresolved-BRANCHIND body); the refresh successor folds the
  55th family
- 1.14d provenance: reused w1 scan (read-only) — both 1.14d patch.lst
  files (1153 + 215 lines, 0 bad) carry ZERO D2MCPClient targets; the
  sandbox's 1.14b bytes ARE what a 1.14d install runs
- make poc test runtime -> exit 0 (no C touched); log:
  build/glm2-d2mcpclient-widen2/gate_poc_test_runtime.log
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)
- note: run.py exits 1 on any non-pass verdict by design; all four
  corpus runs and the probe alike

STATUS: done. Evidence bar met with honest numbers: 82 new rows
(>= 48 required), verdict table above, delta vs the refresh-15 canonical
(5704 -> 5786 pre-fold), rerun x2 stable (x4 with the equivalence run),
zero unexplained DIVERGED — zero DIVERGED at all; the only non-pass
rows are 2 witnessed ORACLE-REPLEAK (existing named class, comparator-
rule verified) + 1 §11 budget-edge UL (holds at doubled budget). The
float-hinted stratum lifted via the pcodelift_fp80 wrapper pattern as
briefed; the honest headline is that the module has NO float p-code
compute ops at all, so the float question closes conclusive rather than
producing fp80 verdicts.

PROPOSALS:
1. canonical refresh successor: fold d2mcpclient-w2 as the 55th family
   (5704 -> 5786; family 79 -> 161 non-thunk bodies), per the
   established FAMILIES-row recipe.
2. D2MCPClient census gap: the single uncovered body 0x6fa54298 carries
   an unresolved BRANCHIND (jump-table dispatcher). Covering it needs
   harness jump-table support in the filtered-export/lift path — a
   difftest-harness capability lane, not a re-run. Precedent: the
   d2launch-widen2 CJ gap (232/233).
3. EMU-REP-FLAG-LEAK tail-copy map: the module has exactly 10 MSVC
   block-copy tails, ALL inside covered bodies (8 in w1 rows,
   2 in w2 rows); 8 of the 10 are pinned witnessed sites (w1's six +
   w2's two). The 2 unpinned copies live in w1 bodies 0x6fa52160 /
   0x6fa52910 — they never fired on w1's seeds (tail not reached, or
   the copy count stayed <= the no-rep path); harmless, but a future
   re-seeding of those two rows would either pin or explain them.
4. zero-float modules set: D2MCPClient joins D2Gdi (and the D2Launch /
   zero-float closures) — the canonical report could carry a
   "float question" column so the closure state stops living only in
   per-family docs.

NEXT: fold this lane via the next canonical refresh (PROPOSAL 1); the
D2MCPClient module is otherwise census-closed at 161/162 — the only
remaining work is the harness jump-table capability (PROPOSAL 2), which
also unlocks the d2launch CJ body and any future unresolved-dispatcher
corpses.

FLEET_COORDINATION: no other lane's files touched; the w1 tree used
read-only; unique run dirs (d2m2-*) cannot collide with any other lane.
