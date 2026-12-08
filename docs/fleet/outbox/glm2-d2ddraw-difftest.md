# outbox — glm2-d2ddraw-difftest (wave 44, bench)

FILES:
- tests/glm_wave2/d2ddraw_difftest_test.py (owned, new; 18 fast tests:
  selection recipe on synthetic fixtures incl. the single-export
  collapse + no-float rule + determinism, real export-directory facts
  incl. the ONE-slot/zero-named surface and image base, 1.14d
  provenance incl. a live patch.lst rescan, corpus artifacts with
  SKIP-not-fail, selection row/uniqueness shapes, prepared jsonl ==
  selection, verdict table 49/5/0/0 at `--prefix 20001`, the
  zero-unexplained-DIVERGED invariant (zero fail/flags/lift-trap/
  inconclusive in run 1) + the five named non-pass rows' seed pins,
  op coverage 39/39 over VERIFIED rows, rerun stability x2, probe
  budget stability, 2774 -> 2828 delta)
- docs/fleet/D2DDRAW_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2ddraw-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2ddraw-difftest/: sandbox reflink
  D2DDraw.dll (sha256 `718754ff75cd81f5…` == priv, 81,976 B),
  d2ddraw_census.json, select_d2ddraw.py + ddw1_{ordinal,leaf,nonleaf}.txt
  + all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + tool state), pe_facts.py + patch_lst_scan.json,
  ddw1_pcode.json (filtered export, persistent project d2ddraw114b-b44),
  prepared d2ddraw/, ddw1-run{1,2,3}/ (runs), probe-seeds8/ (40-pair
  doubled-budget probe), ddw1_tables.md (scale.py report roll-up),
  run{1,2,3}.log, probe.log, census/pcode export logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green; one tool state `20180a04…`/`bc4146d6…`/`3096995e…`/
  `fc227259df26c768`/`a30aa813e49a5a88` — the frozen wave-44 state,
  same as storm/d2game/d2common/d2win/fog runs)

VERIFY:
- python3 tests/glm_wave2/d2ddraw_difftest_test.py
  -> Ran 18 tests in 0.223s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.652s — OK (harness untouched)
- corpus (ddw1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2ddraw | 49 | 5 | 0 | 54 |
  VERIFIED-IDENTICAL 49 (90.7%) / UNTRIAGED-LIVENESS 5 (named) /
  RECORD-ARTIFACT 0 / INCONCLUSIVE 0 / DIVERGED 0 / UNSUPPORTED-OPS 0;
  per stratum ordinal 1/1 (the export surface), leaf 34/38, nonleaf
  14/15; mean pass coverage 66.0%; op-type coverage 100% (39/39
  distinct ops in VERIFIED rows); 43/54 run a seed to function end
- rerun stability x2: ddw1-run2 + ddw1-run3 (fresh workdirs) == run1 on
  all 54 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the 5 non-pass rows, all classified budget-edge dead-flag (LIFTER.md
  §11, 1-2 seeds each): 0x6f8e3a40 (seed 3), 0x6f8e8ac0 (seed 0),
  0x6f8e98b0 (seeds 0/3; its seed 1 carries a lifted flag record after
  the cmp @ 0x6f8e98b1 UNSAT for its own operand images — FLAG_POLICY
  class at seed level), 0x6f8e9970 (seed 3), 0x6f8ea95a (seed 1).
  ZERO DIVERGED anywhere; zero row-level record-artifacts — the
  cleanest module stratum so far
- probe (40 seed pairs at --seeds 8 --prefix 40001): no seed exits to a
  semantic class; record seeds name the SAME per-row producers
  (sub @ 0x6f8e3a42 at 0x6f8e3a40; cmp @ 0x6f8e98b1 at 0x6f8e98b0); one
  0x6f8ea95a seed hits the prefix-boundary inconclusive (log
  truncation at the 40001 budget, not a divergence)
- delta vs the canonical combined corpus: 2678 (25-family canonical
  table) + 96 (landed fog-w1) = 2774 -> 2828 rows (2697 V / 47 VD /
  52 UL / 28 RA / 2 classified D / 2 INC / 0 UO); D2DDraw module corpus
  0 -> 54; the corpus's 12th distinct PE
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2DDraw.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 d2ddraw targets — the
  sandbox's 1.14b D2DDraw.dll IS the D2DDraw.dll a 1.14d install runs
  (base-install reuse, now proven for twelve DLLs)
- module fact, documented: D2DDraw.dll 1.14b exports exactly ONE slot —
  ordinal 10000 -> VA 0x6f8e1000, a 2-insn census leaf, zero named
  exports (the GetProcAddress(10000) video-driver dispatch surface;
  docs/research/prior-art/render-wrappers.md); the PE entry point
  0x6f8e5249 (73 insns, indirect callers) is a separate body and was
  picked by the banded nonleaf stratum — it VERIFIES. The recipe's
  ordinal-leaf/ordinal-call strata collapsed to the complete eligible
  export surface with zero recipe deviation elsewhere (no-float rule,
  400-insn bound, census-backed filter, banding via scale._band_pick)
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)
- note: run.py exits 1 on any non-pass verdict by design (untriaged-
  liveness counts as non-pass); all three runs and the probe alike

STATUS: done. Evidence bar met with honest numbers: 54 new D2DDraw rows
(>= 40 required), 3 frozen strata, verdict table above, delta table vs
the canonical 2774-row combined corpus, rerun stable x2, ZERO
unexplained DIVERGED (zero DIVERGED at all; all 5 non-pass rows named
with seed-level pins + a doubled-budget probe). D2DDraw functions did
NOT resist the harness: the complete eligible export surface (1/1) and
the PE entry/dispatch body verify; 39/39 distinct ops covered by
VERIFIED rows. The mission's "which D2DDraw.dll bytes a 1.14d install
loads" question is answered by evidence, not assumption: no MANIFEST
row, zero patch.lst targets — base-install 1.14b bytes, sha256-pinned.
Honest scope note: this is a first stratum of a 193-function module
(54 bodies), and the single 2-insn export means the module's REAL
entry convention (what the dispatch table behind ordinal 10000 points
at) is un-RE'd — named in NEXT.

PROPOSALS:
1. difftest-lane successors: the untouched D2DDraw surface is the wide
   census pool — 96 eligible non-leaf bodies beyond the 15 banded
   picks, 14 float-hinted bodies (fp80 path, d2common-widen2 recipe),
   2 over-400-insn bodies. The select_d2ddraw.py recipe + frozen census
   reuse needs no new tooling; a `d2ddraw-widen2` is a pure data run.
2. RE question worth an hour: ordinal 10000's 2-insn body
   (0x6f8e1000) — what it returns/forwards (likely a dispatch-table
   pointer; prior-art render-wrappers.md names the call convention).
   Naming it would anchor the whole video-driver ABI lane.
3. canonical roll-up succession: per canonical-corpus-report PROPOSAL
   2 convention, landing this family = add one (label, report-path)
   row to FAMILIES in canonical_corpus_report_test.py + the total
   constants (2678 + fog 96 + d2ddraw 54 = 2828 over 27 families /
   12 PEs). Owner-style edit, not made by this lane. NOTE: fog-w1 is
   ALSO not yet in the canonical table (canonical-refresh-3 was in
   flight) — fold BOTH in one suite edit.
4. the probe's one prefix-boundary inconclusive (0x6f8ea95a seed at
   8 seeds/40001) is the same class DIFFTEST_SCALE names for budget
   truncation — no action needed; recorded so a future widen2 doesn't
   mistake it for divergence.

NEXT: `d2ddraw-widen2` on the 96-remaining eligible non-leaf pool
(rows are cheap: 54 rows cost ~6 s of emu wall; export+prepare is the
only fixed cost), or point the recipe at the remaining families
(d2sound/d2gfx/d2glide/bnclient in flight; then D2Direct3D, D2Lang,
D2Launch, D2Multi, D2MCPClient — same zero-new-machinery path).

FLEET_COORDINATION: sibling module lanes (d2sound/d2gfx/d2direct3d/
d2glide/bnclient difftests, canonical-refresh-3) run in parallel — my
Ghidra project d2ddraw114b-b44 and build dir were never touched by
them; if canonical-refresh-3 lands while I do, its fold will include
fog but NOT this family (my landing is later) — PROPOSAL 3's combined
suite edit should take both at once.
