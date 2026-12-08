# outbox — glm2-d2win-difftest (wave 44, bench #48)

FILES:
- tests/glm_wave2/d2win_difftest_test.py (owned, new; 17 fast tests:
  selection recipe on synthetic fixtures, real export-directory facts
  incl. the 206->202 unique-VA alias collapse and image base, 1.14d
  provenance incl. a live patch.lst rescan, corpus artifacts with
  SKIP-not-fail, selection row/uniqueness shapes, prepared jsonl ==
  selection, verdict table 66/3/1/0 at `--prefix 20001`, the
  zero-unexplained-DIVERGED invariant (zero DIVERGED at all) + the four
  named non-pass rows' seed pins, op coverage 39/39 over VERIFIED rows,
  rerun stability x2, probe budget stability, 1238 -> 1308 delta)
- docs/fleet/D2WIN_MODULE_DIFFTEST.md (owned, new; 70 lines, <= 70)
- docs/fleet/status/glm2-d2win-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2win-difftest/: sandbox reflink
  D2Win.dll (sha256 `5db1c83b1f57dbfc…` == priv, 163,894 B),
  d2win_census.json, select_d2win.py + d2u1_*.txt strata +
  all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + tool state), d2u1_pcode.json (filtered export,
  persistent project d2win114b-b44), prepared d2win/,
  d2u1-run{1,2,3}/ (runs), probe-seeds8/ (32-pair doubled-budget probe),
  d2u1_tables.md (scale.py report roll-up), run{1,2,3}.log, census/
  pcode export logs, gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs (run.py `20180a04…`,
  compare.py `bc4146d6…`, scale.py `3096995e…`, pcodelift.py
  `fc227259df26c768`, export_pcode.py `a30aa813e49a5a88` — the frozen
  wave-44 state, same as storm/d2game/d2common runs)

VERIFY:
- python3 tests/glm_wave2/d2win_difftest_test.py
  -> Ran 17 tests in 0.413s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 2.692s — OK (harness untouched)
- corpus (d2u1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2win | 66 | 3 | 1 | 70 |
  VERIFIED-IDENTICAL 66 (94.3%) / UNTRIAGED-LIVENESS 3 (named) /
  RECORD-ARTIFACT 1 (named) / DIVERGED 0 / UNSUPPORTED-OPS 0; per
  stratum ord_leaf 23/23, nonleaf 8/8, small 11/12, medium 11/12,
  ord_call 13/15; mean pass coverage 66.9%; op-type coverage 100%
  (39/39 distinct ops in VERIFIED rows); 49/70 run a seed to function
  end
- rerun stability x2: d2u1-run2 + d2u1-run3 (fresh workdirs) == run1 on
  all 70 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the 4 non-pass rows, all classified:
  RECORD-ARTIFACT 0x6f90c380 (ord 10124, ord_call): seeds 0/1 carry a
  lifted flag record after the add @ 0x6f90c3b5 UNSAT for its own
  operand images (PF/SF claims), pc/register/write/call stream
  identical — FLAG_POLICY.md class; seeds 2/3 pass. UNTRIAGED-LIVENESS
  (budget-edge dead-flag): _strncpy 0x6f914570 (seed 0, PF/SF/ZF
  prefix; 3 seeds pass), 0x6f90f5d0 (ord 10168: seeds 0/2 prefix
  dead-flag; seeds 1/3 the deterministic HL-003 oracle `fault-esp @
  0x6f90f760` — named for the record), _memset 0x6f9172d0 (seeds 0-2,
  24-insn prefix; seed 3 passes). ZERO DIVERGED anywhere
- probe (32 seed-pairs at --seeds 8 --prefix 40001): no seed exits its
  classified class; every record-artifact seed names the SAME add
  producer; the doubled prefix stays dead-flag-image-only
- delta vs the canonical combined corpus: 958 (17-family canonical
  table) + 280 (landed d2common-w1) = 1238 -> 1308 rows (1231 V / 22
  VD / 38 UL / 14 RA / 2 classified D / 1 INC / 0 UO); D2Win module
  corpus 0 -> 70
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2Win.dll; patch.lst
  scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 d2win targets — the
  sandbox's 1.14b D2Win.dll IS the D2Win.dll a 1.14d install runs
  (base-install reuse, now proven for four DLLs)
- export-table facts, documented: 206 code-bearing ordinal slots
  resolve to 202 unique code VAs (4 intra-table aliases, none picked
  into the frozen strata); ordinals 10056/10059 point at VAs without a
  Ghidra function entry (the storm ord-561 / d2common 16-row class —
  excluded by the census-backed filter, zero recipe deviation); 1 thunk
  ordinal and 2 >400-insn ordinals excluded the same way
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)
- note: run.py exits 1 on any non-pass verdict by design (run.py:1396
  counts record-artifact/untriaged-liveness as non-pass); all three
  runs and the probe alike

STATUS: done. Evidence bar exceeded with honest numbers: 70 new D2Win
rows (>= 40 required), 5 frozen strata, verdict table above, delta
table vs the canonical 1238-row combined corpus, rerun stable x2, ZERO
unexplained DIVERGED (zero DIVERGED at all; all 4 non-pass rows named
with seed-level pins + a doubled-budget probe). D2Win functions did
NOT resist the harness: the entire census-leaf ordinal surface (23/23)
and the nonleaf stratum (8/8) verified 100%, including static-CRT
bodies (_strrchr/_strlen/_strchr/__allmul/__aulldiv/__aullrem) and 7/7
resolved BRANCHIND records. The mission's "which D2Win.dll bytes a
1.14d install loads" question is answered by evidence, not assumption:
no MANIFEST row, zero patch.lst targets — base-install 1.14b bytes,
sha256-pinned.

PROPOSALS:
1. difftest-lane successors: the untouched D2Win surface is the wide
   non-leaf ordinal band — 178 non-leaf ordinals <=400 insns (the
   ord_call stratum sampled 15) and ~390 census non-ordinal bodies;
   the select_d2win.py recipe + frozen census reuse needs no new
   tooling. A `d2win-widen2` could take a banded non-leaf ordinal
   selection (the gameexe-widen recipe applies unchanged). D2Win has
   zero float-hinted ordinals, so the float stratum is empty here.
2. the 2 HL-003 oracle fault-esp seeds inside 0x6f90f5d0 recur at the
   SAME site (0x6f90f760) across both budgets — an oracle-side stack
   fault, not a divergence; worth a named note in the next
   canonical/harness doc if it recurs in other modules (d2common's
   48-seed reduction saw the same class).
3. deadflag lever stays default-policy here (historical): zero rows
   were upgraded to VERIFIED-DEADFLAG; any successor upgrading the 3
   budget-edge rows must freeze witnesses per DEADFLAG_COMPARATOR.md.
4. canonical roll-up succession: per canonical-corpus-report PROPOSAL
   2, landing this family = add one (label, report-path) row to
   FAMILIES in canonical_corpus_report_test.py + the two total
   constants (958 -> 1238 -> 1308 with d2common folded in first); the
   suite then re-proves the reconciliation. Owner-style edit, not made
   by this lane.

NEXT: `d2win-widen2` on the 178-row non-leaf ordinal band (rows are
cheap: 70 rows cost ~13 s of emu wall; export+prepare is the only
fixed cost), or point the recipe at the remaining 1.14b DLLs
(D2Client.dll in flight on bench #47, then D2Net.dll / D2CMP.dll /
Fog.dll / D2Gdi.dll — same zero-new-machinery path).

FLEET_COORDINATION: bench #47 (d2client-difftest) runs in parallel —
its Ghidra project d2client114b-b44 and build dir were never touched;
my persistent project is d2win114b-b44 (separate lock file). If both
lanes land, the canonical succession in PROPOSAL 4 should fold BOTH
families in one suite edit (958 + 280 + 70 + d2client's rows).
