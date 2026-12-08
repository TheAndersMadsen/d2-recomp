# outbox — glm2-difftest-round6 (wave 44)

FILES:
- tests/glm_wave2/difftest_round6_test.py (owned, new; 15 fast tests)
- docs/fleet/DIFFTEST_ROUND6.md (owned, new; 70 lines)
- docs/fleet/status/glm2-difftest-round6.md (owned, new)
- this outbox
- untracked scratch under build/glm2-difftest-round6/: reflink sandbox
  Game.exe, prior_all_entries.txt (508), batch_{0..3}.txt +
  stratum_{f,s,m,n}_*.txt + all_entries.txt (96), gameexe_widen6_b{0..3}_pcode.json,
  prepared gameexe114d-widen6/, pcodelift_fp80.py (regenerated wrapper,
  3006113ef605… byte-identical to rounds 4-5), widen6-run1/,
  widen6-run2-fallback/ (merged), widen6-run3-rerun/, widen5-r6-run1/
  (fresh round-5 control), probe-carryover/ (the 7 round-5 rows under
  --seeds 8 --prefix 40001), widen6_tables.md (8-module roll-up)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py all
  read-only this lane (Ghidra exports via throwaway-lock persistent
  project /tmp/opencode/ghidra-keep/difftest-round6, sequential, removed
  at lane close)

VERIFY:
- python3 tests/glm_wave2/difftest_round6_test.py
  -> Ran 15 tests in 0.1s — OK (0 skips; artifact checks live)
- round 6 (96 rows, seeds 0-3, jobs 3, cache off, --prefix 20001,
  --funcs leaf:all,nonleaf:all):
  primary run1: pass=92 untriaged-liveness=4 fail=0 flags=0
  lift-trap=0 record-artifact=0 skipped=0 (wall 5.4 s, coverage mean
  61.7%); fallback --only-failed --merge --verdicts untriaged-liveness
  (4 re-tests, same fp80 lifter): no change. Merged: 92 VERIFIED
  (95.8%) / 4 UNTRIAGED-LIVENESS / 0 DIVERGED.
- per stratum (rows/verified/untriaged/diverged): float 32/29/3 (leaf
  float pool TRUE zero again — float-reserved 0 of 0, all 32 slots
  controls); small 24/23/1; medium 32/32/0; non-leaf 8/8/0 — both
  nonleaf-float rows PASS (0x00477760, 0x0069c9ab; rounds 4-6
  nonleaf-float now 2/2/2).
- 4 non-pass rows, all untriaged-liveness (budget-bound 20,001-insn
  prefixes, only liveness-elided dead-flag images differ; every row
  passes >=2 of 4 seeds): 0x0042b660 0x004be0b0 0x00607e20 0x006b1dc0
- carryover probe (MISSION closure lever): the 7 round-5 budget-edge
  rows under --seeds 8 --prefix 40001 — **0 of 7 closed at the row
  level** (each row keeps >=1 seed that runs to the 40,001-insn limit;
  a row verdict is its worst seed). Honest per-row (seeds pass/8,
  remaining non-pass seeds):
    0x00410c40  7/8   1 limit-bound
    0x0042be10  5/8   2 limit-bound + 1 RECORD-ARTIFACT (stale record
                after sub @0x42be13; FLAG_POLICY class, not divergence)
    0x0042c6a0  7/8   1 limit-bound
    0x005452c0  6/8   2 limit-bound (coverage 100%)
    0x006072f0  6/8   2 limit-bound
    0x00607680  7/8   1 limit-bound
    0x006b1e30  6/8   2 limit-bound
  Material strengthening, zero divergence: 44/56 probe seeds pass
  outright (frozen 4-seed runs: 19/28); every remaining non-pass seed
  is a classified non-divergence (budget-bound prefix agreement / the
  one stale record). Probe NEVER produced fail/flags/lift-trap
  (executable check: test_carryover_probe_outcomes).
- rerun stability: widen6-run3-rerun (fresh workdir) verdicts ==
  merged run verdicts, 96/96 identical (92/4/0)
- round-5 fresh control: widen5-r6-run1 (the frozen 96 re-run under
  today's harness) == frozen widen5-run2-fallback verdicts 96/96
  (89 pass / 7 untriaged)
- cumulative roll-up (scale.py report over EIGHT reports; frozen prior
  verdict sets + this round) -> build/glm2-difftest-round6/
  widen6_tables.md:
  | total | 626 rows | 571 VERIFIED-IDENTICAL (91.2%) | 41
  UNTRIAGED-LIVENESS | 1 RECORD-ARTIFACT | 9 DIVERGED | 4
  UNSUPPORTED-OPS |
  delta vs round 5: +96 rows (626, target >=626 met exactly), +92
  newly verified, +4 untriaged-liveness, 0 new DIVERGED; 90.4% -> 91.2%.
- ZERO unexplained DIVERGED (invariant): the 9 cumulative DIVERGED rows
  are exactly the classified set carried from DIFFTEST_ROUND5.md (7
  record-artifact class, 1 fixed upstream DT-010, 1 named fistp STORE
  root cause). Executable check:
  test_zero_unexplained_diverged_cumulative pins every fail row to
  that set over all eight reports (626 rows).
- make poc test -> exit 0 (24 tests OK)
- make runtime -> exit 0 (all module PASSes)
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0
  violations); sandbox Game.exe lives only under gitignored build/

STATUS: done. Corpus grown 530 -> 626 rows (target >=626 met, honest
count, no rounding); the full round re-run primary+fallback+fresh
rerun; zero unexplained DIVERGED kept (0 new DIVERGED; the 9 frozen
rows all carry their classification); rerun stable (round 6 and the
round-5 fresh control both reproduce exactly). Carryover lever
executed and honestly reported: no closure at the row level, material
per-seed strengthening, zero divergence under the stronger recipe.
Sandbox discipline: the only game bytes this lane created are reflink
clones under build/glm2-difftest-round6/ (gitignored); priv/ untouched;
the Ghidra project at /tmp/opencode/ghidra-keep/difftest-round6 is
removed at lane close. Process note recorded in the doc: an initial
pass ran the default leaf:500 selector (88 rows), caught by the
row-count check and fully re-run with the recipe's
leaf:all,nonleaf:all — all published artifacts are from the correct
selector.

PROPOSALS:
1. The 11 cumulative budget-edge rows (4 from round 6, 7 from round 5)
   all share the same shape: every seed that terminates passes; the
   only non-pass seeds hit the instruction limit with prefix agreement
   except liveness-elided dead-flag images. Prefix length is not the
   lever (40,001 did not close any row). The actual lever is a
   comparator rule treating liveness-elided dead-flag images as
   identical (compare.py edit — difftest-lane succession owner's call),
   which would upgrade all 11 to VERIFIED in one move; FLAG_POLICY's
   record-artifact rule is the precedent.
2. nonleaf-float pool still has 137 uncovered candidates <=200 insns
   (round 6 took 2; all six nonleaf-float rows so far passed), so the
   fp80-standalone + default stubbing recipe scales; a float-frontier
   successor could take a bigger slice without new machinery.
3. (carried) priv/manifest.json Game.exe stale sha256 — still open.

NEXT: the qualifying leaf-control pool after this round's takes is
~1,573 <=200-insn leaves (the non-leaf selection's own pool printout:
1,573 qualifying leaves post-exclude), so a round 7 with the identical
recipe remains viable; higher-value per this lane's round-5 NEXT:
point the harness at a SECOND module (Storm.dll SStr ordinals already
proven by difftest-recover) instead of deepening the single-module
corpus.
