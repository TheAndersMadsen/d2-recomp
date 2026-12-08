# outbox — glm2-difftest-round5 (wave 44)

FILES:
- tests/glm_wave2/difftest_round5_test.py (owned, new; 14 fast tests)
- docs/fleet/DIFFTEST_ROUND5.md (owned, new; 70 lines)
- docs/fleet/status/glm2-difftest-round5.md (owned, new)
- this outbox
- untracked scratch under build/glm2-difftest-round5/: reflink sandbox
  Game.exe, prior_all_entries.txt (412), stratum_{f,s,m,n}_*.txt +
  all_entries.txt (96), gameexe_widen5_b{0..3}_pcode.json, prepared
  gameexe114d-widen5/, pcodelift_fp80.py (regenerated wrapper,
  3006113ef605… byte-identical to round 4), widen5-run1/,
  widen5-run2-fallback/ (merged), widen5-run3-rerun/, widen4-r5-run1/
  (fresh widen4 control), widen5_tables.md (7-module roll-up)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (flag policy already landed in
  run.py; RECORD-ARTIFACT already in scale.py's report order)

VERIFY:
- python3 tests/glm_wave2/difftest_round5_test.py
  -> Ran 14 tests in 0.1s — OK (0 skips; artifact checks live)
- round 5 (96 rows, seeds 0-3, jobs 3, cache off, --prefix 20001):
  primary run1: pass=89 untriaged-liveness=7 fail=0 flags=0
  lift-trap=0 record-artifact=0 skipped=0 (wall 6.5 s, coverage mean
  59.8%); fallback --only-failed --merge (7 binary64 re-tests): no
  recovery. Merged: 89 VERIFIED (92.7%) / 7 UNTRIAGED-LIVENESS / 0
  DIVERGED / 0 RECORD-ARTIFACT.
- per stratum (rows/verified/untriaged/diverged): float 32/29/3/0
  (leaf float pool TRUE zero — all 32 slots controls, float-reserved
  0 of 0); small 24/23/1/0; medium 32/29/3/0; non-leaf 8/8/0 — both
  nonleaf-float rows PASS (0x00473090, 0x0068e7c1; the latter CALLIND,
  no --stub pins needed).
- 7 non-pass rows, all untriaged-liveness (budget-bound 20,001-insn
  prefixes, only liveness-elided dead-flag images differ; every row
  passes >=2 of 4 seeds): 0x00410c40 0x0042be10 0x0042c6a0 0x005452c0
  0x006072f0 0x00607680 0x006b1e30
- rerun stability: widen5-run3-rerun (fresh workdir) verdicts ==
  merged run verdicts, 96/96 identical (89/7/0)
- widen4 fresh control: widen4-r5-run1 (the frozen 96 re-run under
  today's harness) == frozen widen4-run2-fallback verdicts 96/96
  (86 pass / 1 record-artifact / 9 untriaged)
- cumulative roll-up (scale.py report over SEVEN reports; frozen prior
  verdict sets + this round) -> build/glm2-difftest-round5/
  widen5_tables.md:
  | total | 530 rows | 479 VERIFIED-IDENTICAL (90.4%) | 37
  UNTRIAGED-LIVENESS | 1 RECORD-ARTIFACT | 9 DIVERGED | 4
  UNSUPPORTED-OPS |
  delta vs round 4: +96 rows (530), +89 newly verified, +7
  untriaged-liveness, 0 new DIVERGED; 89.9% -> 90.4%.
- ZERO unexplained DIVERGED (invariant): the 9 cumulative DIVERGED
  rows are exactly the classified set — 7 record-artifact class
  (widen1 0x004b7180; widen2 0x00674920/0x00512930/0x006082e0; widen3
  0x0047f8c0/0x004f7850/0x00607480; UNSAT lifted flag records,
  FLAG_POLICY.md reductions), 1 fixed upstream (widen1 0x00604fe0
  DT-010, passes under the fresh fp80 wrapper), 1 named root cause
  (float 0x0069d0be, real fistp STORE divergence at 0x69d0cf —
  flipped to verified by fist-recognizer). Executable check:
  test_zero_unexplained_diverged_cumulative pins every fail row to
  that set over all seven reports.
- make poc test -> exit 0 (24 tests OK)
- make runtime -> exit 0 (all module PASSes)
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0
  violations); sandbox Game.exe lives only under gitignored build/

STATUS: done. Corpus grown 434 -> 530 rows (target >=500 met, honest
count, no rounding); the full round re-run primary+fallback+fresh
rerun; zero unexplained DIVERGED kept (0 new DIVERGED; the 9 frozen
rows all carry their classification); rerun stable (round 5 and the
widen4 fresh control both reproduce exactly). Sandbox discipline: the
only game bytes this lane created are reflink clones under
build/glm2-difftest-round5/ (gitignored); priv/ untouched; the throwaway
Ghidra project at /tmp/opencode/ghidra-proj/round5 is removed at lane
close.

PROPOSALS:
1. difftest-lane successors: widen5's 7 untriaged-liveness rows are the
   same budget-edge class as round 4's (20,001-insn prefixes, dead-flag
   images only). If a future lane wants them closed, the widen4 recipe
   applies unchanged (--seeds 8 probes; --prefix 40001 for boundary
   crossing). No comparator change needed.
2. nonleaf-float pool still has 133 uncovered candidates <=200 insns
   (took 2 of 139 this round; round 4 took 2) — both rounds' rows
   passed, so the fp80-standalone + default stubbing recipe scales; a
   float-frontier successor could take a bigger slice without new
   machinery.
3. (carried) priv/manifest.json Game.exe stale sha256 — still open.

NEXT: the leaf-control pool remains large (1,658 qualifying <=200-insn
leaves after this round's takes); a round 6 with the identical recipe
would land ~89 more verified bodies. Higher-value alternative: point
the harness at a SECOND module (the difftest machinery is
module-agnostic; Storm.dll's SStr ordinals were proven by
difftest-recover) instead of deepening the single-module corpus.
