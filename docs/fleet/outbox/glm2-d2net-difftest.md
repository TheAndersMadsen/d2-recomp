# outbox — glm2-d2net-difftest (wave 44, bench #58)

FILES:
- tests/glm_wave2/d2net_difftest_test.py (owned, new; 20 fast tests:
  selection recipe on synthetic fixtures incl. the documented
  empty-ord_leaf adaptation + a control proving leaf ordinals still
  take ord_leaf, real export-directory facts incl. the ONE empty slot
  (ord 10009) and 36->36 unique-VA no-alias case, 1.14d provenance
  incl. a live patch.lst rescan, corpus artifacts with SKIP-not-fail,
  selection row/uniqueness shapes + the eligible-ordinals-subset
  invariant, prepared jsonl == selection, verdict table 60/3/0/0 at
  `--prefix 20001`, the zero-unexplained-DIVERGED invariant (zero
  DIVERGED at all) + the three named non-pass rows' seed pins, the
  ALL-35-ordinals-verified headline assertion, op coverage 37/37 over
  VERIFIED rows, the unresolved-BRANCHIND row's 4/4 pass pin, rerun
  stability x2, probe budget stability with the RA producer pin,
  2416 -> 2479 delta)
- docs/fleet/D2NET_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2net-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2net-difftest/: sandbox reflink
  D2Net.dll (sha256 `b2bf278c4f13d457…` == priv, 53,302 B),
  d2net_census.json, select_d2net.py + d2n1_*.txt strata +
  all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + tool state), patch_lst_scan.json, d2n1_pcode.json
  (filtered export, persistent project d2net114b-b44), prepared
  d2net/, d2n1-run{1,2,3}/ (runs), probe-seeds8/ (24-pair
  doubled-budget probe), d2n1_tables.md (scale.py report roll-up),
  d2n1_nonpass.txt (probe selector), run{1,2,3}.log + probe.log,
  census/pcode export logs, gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs (run.py `20180a04…`,
  compare.py `bc4146d6…`, scale.py `3096995e…`, pcodelift.py
  `fc227259df26c768`, lifter/runtime `a1eff3f044d9` — the frozen
  wave-44 state, same as every canonical family)

VERIFY:
- python3 tests/glm_wave2/d2net_difftest_test.py
  -> Ran 20 tests in 0.148s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.709s — OK (harness untouched)
- corpus (d2n1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  VERIFIED-IDENTICAL 60 (95.2%) / UNTRIAGED-LIVENESS 3 (named) /
  RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum
  ord_call 35/35 (the ENTIRE export surface), nonleaf 8/8, small
  10/12, medium 7/8; mean pass coverage 76.3% (31 rows at 100%);
  op-type coverage 100% (37/37 distinct ops in VERIFIED rows); 57/63
  run a seed to function end
- run.py exit 1 on all three runs + the probe is BY DESIGN (run.py
  counts untriaged-liveness as non-pass; run.py:1396)
- rerun stability x2: d2n1-run2 + d2n1-run3 (fresh workdirs) == run1
  on all 63 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the 3 non-pass rows, all classified, ZERO record-artifacts in run 1
  (first module family with zero RA rows) — budget-edge dead-flag
  class only (LIFTER.md §11, no trace divergence): `0x6fc34940` small
  seeds 1-3 (2,562-insn prefix; seed 0 passes), `_strncpy 0x6fc35870`
  medium seeds 1-2 (seeds 0/3 pass — the static-CRT row now hitting
  d2common/d2win/d2cmp/d2net), `_memset 0x6fc35b60` small seeds 1-2
  (seeds 0/3 pass; 24-insn prefix named in the why). ZERO DIVERGED,
  zero fail/flags/lift-trap anywhere
- probe (24 seed-pairs at --seeds 8 --prefix 40001 over all 3 rows):
  no seed exits the classified classes; ONE seed drifts UL->RA
  (0x6fc34940 seed 4, lifted cmp record @ `0x6fc34941` UNSAT for its
  own operand images — the adjacent FLAG_POLICY bucket, placement not
  semantics); zero fail/flags/lift-trap at doubled budget
- delta vs the current combined corpus: 2349 (21-family canonical
  table) + 67 (landed d2cmp-w1, D2CMP_MODULE_DIFFTEST.md) = 2416
  before -> 2479 rows after (2374 V / 47 VD / 29 UL / 26 RA / 2
  classified D / 1 INC / 0 UO); D2Net module corpus 0 -> 63; module
  graph now 9 PEs (Game.exe, DSETUP, Storm, D2Game, D2Common, D2Win,
  D2Client, D2CMP, D2Net)
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2Net.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines
  + LODPatch_114d.exe 215 lines, 0 bad, 0 d2net targets — the
  sandbox's 1.14b D2Net.dll IS the D2Net.dll a 1.14d install runs
  (base-install reuse, now proven for seven DLLs; sha256
  `b2bf278c4f13d457aee701795ebdf3abe5668e8476399c598d272a1fd4028eb2`
  pinned in provenance.json + asserted by the suite)
- export-table facts, documented: 37 slots, 36 code-bearing, ONE empty
  (ord 10009 — D2Net's first empty slot in the module graph), zero
  named exports, 36 unique VAs, zero aliases, zero census-missing
  ordinals, 1 thunk ordinal (10024), zero computed-jump/float/over-400
  ordinals; ZERO census-leaf ordinals — the documented recipe
  adaptation keeps ord_leaf empty and widens ord_call to the FULL
  eligible pool (35), so the w1 selection covers 100% of the module's
  export surface; ord 10001 (`0x6fc31240`) carries the module's one
  Ghidra-unresolved indirect branch and verified 4/4 under the stub
  policy; ord 10030's 10-target switch resolved and verified
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar exceeded with honest numbers: 63 new D2Net
rows (>= 40 required), 5 frozen strata covering 100% of the export
surface, verdict table above, delta table vs the current 2416-row
combined corpus, rerun stable x2, ZERO unexplained DIVERGED (zero
DIVERGED at all; all 3 non-pass rows are the named budget-edge
dead-flag class with seed-level pins + a doubled-budget probe). The
mission's state-heavy warning was scouted honestly: D2Net functions
did NOT resist the harness — zero fail/flags/lift-trap/RA in run 1;
connection-struct reads are deterministic lazy pages under the stub
policy, and the packet helpers are pure computation. The mission's
"which D2Net.dll bytes a 1.14d install loads" question is answered by
evidence: no MANIFEST row, zero patch.lst targets — base-install
1.14b bytes, sha256-pinned.

PROPOSALS:
1. d2net-widen2 or whole-module closure: the untouched surface is the
   non-ordinal census bodies — 113 non-leaves <=400 insns exist, 75 of
   them NOT selected (the nonleaf stratum sampled 8); select_d2net.py
   + the frozen census reuse needs no new tooling (gameexe-widen
   banding applies). D2Net is small enough (173 fns) for an
   exhaustive-module lane like d2common-w2's ordinal closure.
2. static-CRT note (d2cmp PROPOSAL 4 recurrence): `_strncpy` hit the
   UL class in d2common, d2win, d2cmp AND now d2net — the recurring
   static-CRT row deserves its one-line LIFTER.md §11 note.
3. canonical roll-up succession: landing this family = add one
   (label, report-path) row to the canonical suite's FAMILIES + the
   two total constants (2349 -> 2479, folding d2cmp-w1 and d2net-w1 in
   one suite edit per the d2win/d2cmp PROPOSAL-4 chain — now THREE
   families pending fold-in; owner-style edit, not made by this lane).
4. fog/d2gdi coordination: benches #60/#61 run in parallel — if all
   three of us land, the canonical fold-in should cover all three
   families at once (the FAMILIES row + constants pattern extends).

NEXT: the module graph's remaining unclaimed DLLs after fog/d2gdi land
(D2Lang, D2Launch, D2sound, D2gfx, D2Direct3D, D2DDraw, D2Glide,
Bnclient, D2MCPClient, D2Multi) — same zero-new-machinery path; or the
d2net whole-module closure in PROPOSAL 1 (smallest module in the graph,
173 functions).

FLEET_COORDINATION: ran concurrently with d2gdi (#60), fog (#61),
d2common-w3 and the native wave-44 lanes; my persistent Ghidra project
is d2net114b-b44 (separate lock file, never touched other projects);
build dir glm2-d2net-difftest only. No shared runtime/src or
tools/recomp/difftest files modified.
