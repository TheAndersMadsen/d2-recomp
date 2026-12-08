# outbox — glm2-d2client-difftest (wave 44, bench #47)

FILES:
- tests/glm_wave2/d2client_difftest_test.py (owned, new; 16 fast tests:
  selection recipe on synthetic fixtures incl. the leafwide band, real
  export-directory facts (4 code-bearing ordinals, base 10001, named
  export "QueryInterface", image base 0x6fad0000), 1.14d provenance incl.
  a live patch.lst rescan, corpus artifacts with SKIP-not-fail,
  selection shapes + disjointness, prepared jsonl == selection, verdict
  table 62/2 at `--prefix 20001`, zero-DIVERGED invariant + the two
  budget-edge rows' seed pins, op coverage 39/39 over VERIFIED rows,
  rerun stability x2 (verdicts AND per-seed outcomes), doubled-budget
  probe class stability, canonical+1 delta arithmetic 958+280+64=1302)
- docs/fleet/D2CLIENT_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2client-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2client-difftest/: sandbox reflink
  D2Client.dll (sha256 `f9cb265e6bda…` == priv, 1,175,609 B),
  d2client_census.json, select_d2client.py + d2l1_*.txt strata +
  all_entries.txt + selection.json (frozen pre-run), provenance.json
  (incl. the 1.14d patch.lst scan + tool state), d2l1_pcode.json
  (filtered export, persistent project d2client114b-b44), prepared
  d2client/, d2l1-run{1,2,3}/ (runs), probe-seeds8/ (doubled-budget
  probe), d2l1_tables.md, run{1,2,3}.log + probe.log, census/pcode
  export logs, gate log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 canonical
  set (scale.py `3096995e…`, run.py `20180a04…`, compare.py `bc4146d6…`,
  pcodelift.py `fc227259…`, lifter/runtime `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/d2client_difftest_test.py
  -> Ran 16 tests in 0.423s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 2.784s — OK (harness untouched)
- corpus (d2l1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  TOTAL  62  0  0  2  0  0  0  0  0  0  0  0
  VERIFIED-IDENTICAL 62 (96.9%) / UNTRIAGED-LIVENESS 2 / RECORD-ARTIFACT
  0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum ord_leaf 2/2, ord_call
  2/2, small 12/12, medium 12/12, leafwide 22/24, nonleaf 12/12; mean
  pass coverage 64.5% (14 rows at 100%); op coverage 39/39 distinct ops
  in VERIFIED rows; 57/64 rows run a seed to function end; run.py wall
  8.3 s (run.py exits non-zero by design while a non-pass verdict
  exists, all three runs alike)
- rerun stability x2: d2l1-run2 + d2l1-run3 (fresh workdirs) == run1 on
  all 64 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the two non-pass rows, named (leafwide, standard budget-edge prefix
  dead-flag class, LIFTER.md §11; zero pc/register/write/call
  differences): `0x6fb9af70` seed 2 CF/PF/SF/ZF (3 seeds complete);
  `0x6fb9e740` seeds 0/3 CF/OF/PF/SF/ZF + PF/SF/ZF (2 seeds complete).
  Doubled-budget probe (--seeds 8 --prefix 40001, both rows): ALL 16
  seeds stay pass / untriaged-liveness — UL at seeds {2,5} and
  {0,3,6}; no seed exits the classified classes at 2x budget
- ZERO DIVERGED rows in the corpus — the flag honestly needs no
  explanation row: fails == [] asserted by test_zero_diverged_and_
  named_budget_edge
- delta vs the combined corpus: canonical 958 (17 families,
  CANONICAL_CORPUS_REPORT.md) + d2common-w1 280 (landed after that
  snapshot, its own family) = 1238 before; +64 here -> **1302 unique
  rows** (1227 V / 22 VD / 37 UL / 13 RA / 2 classified D / 1 INC /
  0 UO); zero overlap possible (every family a distinct module/
  selection)
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2Client.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 d2client targets — the
  sandbox's 1.14b D2Client.dll IS the D2Client.dll a 1.14d install
  runs (base-install reuse, now proven for FOUR DLLs: storm, d2game,
  d2common, d2client); sandbox sha256 pinned `f9cb265e6bda8437a474bf53
  436ea782515620c4b64d84bb62ef1b8cbcc13b7a` == priv
- module-fact surprise, documented: D2Client.dll exports only 4 slots
  (ordinal base 10001, ALL code-bearing, 1 named "QueryInterface") vs
  D2Common's 1246 — the frozen selection widens the census bands
  (leafwide 24, nonleaf 12) so the corpus clears the >=40-row bar with
  module-appropriate strata; recipe otherwise unchanged from
  d2common-w1
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar exceeded with honest numbers: 64 new
D2Client rows (>= 40 required), 6 frozen strata, verdict table above,
delta table vs the canonical 958 + d2common 280 combined corpus, rerun
stable x2, ZERO unexplained anything (zero DIVERGED, zero
RECORD-ARTIFACT; the only 2 non-pass rows are the named budget-edge
dead-flag class, probe-stable at doubled budget). D2Client functions
did NOT resist the harness: 35/35 BRANCHIND resolved (157 targets, 5
functions — largest a 16-site switch in `0x6fb9af70`, which itself
verifies on 3 of 4 seeds), static-CRT `_strncpy`/`_strchr` verified,
the 1,840-op biggest body verified. The mission's "which D2Client.dll
bytes a 1.14d install loads" question is answered by evidence, not
assumption: no MANIFEST row, zero patch.lst targets — base-install
1.14b bytes, sha256-pinned.

PROPOSALS:
1. canonical roll-up refresh (canonical-corpus-report lane or root):
   CANONICAL_CORPUS_REPORT.md's 17-family table predates d2common-w1
   (280) and now d2client-w1 (64); a refresh would move the citable
   denominator 958 -> 1302 and retire the 863->1143 all-track line
   d2common cited. Its suite's FAMILIES list + DRIFT dict are the only
   edits needed (this lane did not touch them).
2. difftest-lane successors: D2Client's untouched surface is large —
   327 census leaves (this lane took 50 across bands), 1,423 non-leaf
   census bodies <=200 insns pool (took 12), zero float-hinted rows
   selected. A `d2client-widen2` could take a wide non-leaf band via
   scale.py --count (gameexe-widen recipe) reusing the frozen census +
   prepared jsonl; rows are cheap (64 rows ~8 s emu wall).
3. lifter owners (pcodelift.py): both budget-edge rows are prefix
   dead-flag elisions, no new class; `0x6fb9af70` pairs a 16-site
   switch dispatcher with 3/4 clean seeds — a clean specimen if the
   DEADFLAG judge-widening needs a switch-heavy witness. No comparator
   change made by this lane.
4. the deadflag lever stays default-policy here (historical): zero
   rows were upgraded to VERIFIED-DEADFLAG; any successor upgrading the
   2 budget-edge rows must freeze witnesses per DEADFLAG_COMPARATOR.md.

NEXT: `d2client-widen2` on the non-leaf census bands (biggest pool,
1,423 bodies), or point the recipe at the remaining 1.14b modules —
D2Win.dll / D2Net.dll / Fog.dll / D2CMP.dll / D2gfx.dll all sit in the
same tree with the same zero-new-machinery path. The render/input
module now has its verification beachhead next to the Game.exe side.
