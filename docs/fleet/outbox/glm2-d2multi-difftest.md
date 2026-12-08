# outbox — glm2-d2multi-difftest (wave 44 bench, r2 finalize)

FILES:
- tests/glm_wave2/d2multi_difftest_test.py (owned, new; 20 fast tests:
  the exhaustive-ordinal selection recipe on synthetic fixtures incl.
  the sizing-extension property (8-row nonleaf stalls at 33 < 40, the
  raised 16 clears 41) and the non-leaf-ordinal branch, real
  export-directory facts (image base 0x6fa00000, ordinal base 1, ONE
  slot, named `QueryInterface` -> 0x6fa0e7b0, sandbox sha256 == priv
  pin), 1.14d provenance incl. a live patch.lst rescan via
  tools/intake.py, corpus artifacts with SKIP-not-fail, the frozen
  recipe re-derived in memory == selection.json, prepared jsonl ==
  selection + pcode facts (41/16,159/37/BRANCHIND 1), census facts
  (324/122/31), verdict table 39/2/0 at `--prefix 20001` + the
  report.md coverage pins (62.6% / 8@100% / 32 seed-to-end), the
  zero-unexplained-DIVERGED invariant + the two named rows' seed pins,
  op coverage 37/37 over VERIFIED rows, rerun stability x2 PLUS fresh
  run4, probe budget stability (16 pairs, prefix 40001), 3226 -> 3267
  delta with the category partition asserted)
- docs/fleet/D2MULTI_MODULE_DIFFTEST.md (owned; the first instance's
  landed doc, corrected + kept at exactly 70 lines: the delta fold now
  carries d2launch's placement row as its own doc's witnessed +5 UL
  classification so every row's categories sum (the landed version's
  category columns dropped that row: 3225/3266 vs 3226/3267), names
  all seven folded families, and records the fold scope honestly)
- docs/fleet/status/glm2-d2multi-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2multi-difftest/ (prior instance,
  re-verified read-only): sandbox reflink D2Multi.dll (sha256
  `a5d7baf947a9ae47…` == priv, 151,608 B), d2multi_census.json,
  select_d2multi.py + d2mu1_*.txt strata + selection.json +
  all_entries.txt, provenance.json (incl. the 1.14d patch.lst scan +
  tool state), d2mu1_pcode.json (filtered export, project
  d2multi114b-b44), prepared d2multi/, d2mu1-run{1,2,3}/, probe-seeds8/,
  d2mu1_tables.md, run{1,2,3}.log — PLUS this lane's fresh
  d2mu1-run4/ + run4.log (independent determinism proof)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  intake.py all read-only; tool state re-hashed at r2 == the frozen
  wave-44 chain (run `20180a04…`, compare `bc4146d6…`, scale
  `3096995e…`, pcodelift `fc227259…`, export_pcode `a30aa813…`)

VERIFY:
- python3 tests/glm_wave2/d2multi_difftest_test.py
  -> Ran 20 tests in 0.163s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.529s — OK (harness untouched)
- make poc test -> exit 0 (24 tests OK); make runtime -> exit 0
- python3 tools/repo_guard.py tree
  -> clean — no Blizzard binaries/assets tracked (0 violations)
- corpus (d2mu1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2multi | 39 | 2 | 0 | 41 |
  VERIFIED-IDENTICAL 39 (95.1%) / UNTRIAGED-LIVENESS 2 (named) /
  row-level RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per
  stratum ord_leaf 1/1 (the module's ENTIRE export surface), small
  10/12, medium 12/12, nonleaf 16/16; mean pass coverage 62.6% (8 rows
  at 100%); op-type coverage 100% (37/37 distinct ops in VERIFIED
  rows); 32/41 run a seed to function end
- rerun stability x2: d2mu1-run2 + d2mu1-run3 == run1 on all 41
  verdicts AND per-seed outcomes; PLUS a fresh independent d2mu1-run4
  run by this lane == run1 exactly (test_rerun_stable_x2_plus_fresh_run4)
- the 2 non-pass rows, both classified (zero DIVERGED anywhere):
  `_memset 0x6fa16310` (small): seeds 0/2 budget-edge dead-flag
  prefixes (37/33 insns, "prefix agrees ... except the CF/OF/PF/SF/ZF
  images"), seeds 1/3 pass — the static-CRT `_memset` class, now eight
  modules wide. `FUN_6fa12ce0` (small): seed 0 RECORD-ARTIFACT —
  "lifted flag record after 0x6fa12ce1 (cmp) is UNSAT for its own
  operand images: PF...", stream identical, FLAG_POLICY.md class;
  seed 1 the 2,562-insn prefix; seeds 2/3 pass
- probe (16 pairs, --seeds 8 --prefix 40001): zero fail/flags/lift-trap;
  0x6fa12ce0's record seeds (0/4) name the SAME producer 0x6fa12ce1;
  0x6fa16310 stays budget-edge (5/8 UL); no seed exits its class
- 1.14d provenance (re-proven live this lane, not trusted from the
  artifact): priv/game/1.14d/MANIFEST.txt has zero D2Multi rows;
  tools/intake.py patch.lst rescan — D2Patch_114d.exe 1153 lines / 0
  bad / 0 d2multi targets, LODPatch_114d.exe 215 / 0 / 0 — the
  sandbox's 1.14b D2Multi.dll IS the D2Multi.dll a 1.14d install runs
  (base-install carryover, sha256-pinned == priv)
- selection reproducibility: re-ran select_d2multi.py — selection.json
  + all five strata files + all_entries.txt byte-identical
  (sha256sum -c OK); the suite re-derives the frozen strata in memory
- export facts, documented: ordinal base 1 (NOT the family-typical
  10000), exactly ONE slot, named `QueryInterface` ord 1 -> 0x6fa0e7b0
  (`b8 e4 da a1 6f c3` = `mov eax,imm32; ret`, the 2-insn COM
  passthrough), zero empty slots — verified by an independent stdlib
  PE walk in the suite
- delta vs the canonical combined corpus: 2838 (canonical refresh-3) +
  388 (seven post-refresh-3 w1 families: d2sound 86 / d2gfx 71 /
  d2glide 41 / d2ddraw 54 / d2direct3d 41 / d2launch 41 / bnclient 54)
  = 3226 -> 3267 rows (3107 V / 47 VD / 79 UL / 30 RA / 2 classified D
  / 2 INC / 0 UO); D2Multi module corpus 0 -> 41
- note: run.py exits 1 on any non-pass verdict by design; all four runs
  behave identically (39 pass / 2 UL each)

STATUS: done. Evidence bar met honestly: 41 new D2Multi rows (>= 40
required), a first D2Multi stratum that covers 100% of the module's
export surface, verdict table above, delta table vs the canonical
3226-row combined corpus (categories sum — the first-instance doc's
fold dropped one row; fixed), rerun stable x2 + a fresh independent
run4, zero unexplained DIVERGED (zero DIVERGED at all; both non-pass
rows named with seed-level pins + the doubled-budget probe). The
mission's "which D2Multi.dll bytes does a 1.14d install load" is
answered by evidence: no MANIFEST row, zero patch.lst targets —
base-install 1.14b bytes, sha256-pinned == priv. Successor-lane
corrections: the first instance's select_d2multi.py DOCSTRING is stale
(it describes ord 1 as a 66-insn non-leaf at 0x6fa01000 — that is
FUN_6fa01000; the REAL ord-1 target is the 2-insn QueryInterface leaf
at 0x6fa0e7b0, and the script's CODE + all frozen artifacts + this
doc + the suite all agree on the real fact; the stale prose is in an
untracked build/ scratch file, left as-is per file ownership).

PROPOSALS:
1. canonical roll-up succession (owner-style, not made here): add one
   (label, report-path) row for `d2multi-w1` to FAMILIES in
   canonical_corpus_report_test.py + the total constants (the current
   canonical 2838-fold base should also fold the seven w1 families +
   d2lang + d2mcpclient + d2cmp-widen2/d2sound-widen2/fog-w3 widen
   families per their docs — this lane's 3267 excludes those, stated
   in the doc); the suite then re-proves the reconciliation.
2. the D2Multi untouched surface is large (283 non-selected census
   bodies; 152-strong non-leaf pool beyond the 16 picked; 5 over-400
   ord-class bodies excluded by the <=400 bound): a `d2multi-widen2`
   could take the gameexe-widen recipe over the census pool with the
   frozen census/meta reused (no new Ghidra work needed).
3. `_memset` budget-edge is eight modules wide at this doc's fold scope
   (D2Win/Fog/D2Net/D2Glide/D2Launch/D2Sound/D2Gfx before D2Multi;
   d2lang + d2mcpclient landed after, making it ten today) — a
   cross-module reduction note in LIFTER.md §11's successor could name
   the per-module seed classes (37/33-insn prefixes here) as one
   family; the deadflag lever (opt-in verified policy) upgrades them
   if a successor freezes witnesses per DEADFLAG_COMPARATOR.md.
4. run.py's seed-to-end metric counted 32 in report.md vs 33 by a naive
   `seeds_returned>0 or noreturn_seeds>0` read of report.json — a
   one-line definitional note in DIFFTEST_SCALE.md would save the next
   lane the same reconciliation (run.py's own counting is authoritative
   and is what the doc + suite pin).

NEXT: the remaining module families for full-DLL-set coverage are
closed by the roster's D2Net/D2Gdi/Fog/D2Lang/D2Launch/D2MCPClient/
D2Multi landings — the highest-value follow-up is PROPOSAL 1's
canonical refresh folding ALL post-refresh-3 families in one suite
edit, then a module-graph completion note in DIFFTEST_SCALE.md.

FLEET_COORDINATION: no shared tool edits; my persistent Ghidra project
d2multi114b-b44 + build dir were never touched by other lanes; suite
convention follows the wave-44 standalone glm_wave2 rule (not
registered in make wildcards — the outbox reproduce lines are the
runnable contract).
