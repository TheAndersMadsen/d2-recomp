# outbox — glm2-difftest-scale (wave 44)

FILES:
- tools/recomp/difftest/scale.py (new)
- tests/glm_wave2/difftest_scale_test.py (new)
- docs/reversing/DIFFTEST_SCALE.md (new)
- docs/fleet/status/glm2-difftest-scale.md (new)

VERIFY:
- python3 tools/recomp/difftest/test_difftest.py → Ran 23 tests ... OK
- python3 tests/glm_wave2/difftest_scale_test.py → Ran 6 tests ... OK
- corpus: 60 fns / 240 seeds / 2 modules → 58 VERIFIED-IDENTICAL,
  1 DIVERGED (reference-policy), 1 UNSUPPORTED-OPS; op-type coverage 100%
  on both modules (dsetup 40/40, storm 17/17)
- python3 tools/repo_guard.py tree → clean

STATUS: done. No lifter emit bug found in the corpus; both non-passing
functions diagnosed (one comparator-policy case reported, one
filtered-export limitation). No boot, no git writes, priv/ untouched.

PROPOSALS:
1. compare.py/known.py (triage owners): define a policy for
   liveness-elided intermediate flag writes in prefix/trace comparison —
   e.g. mask SF/ZF/PF at instructions whose flag writes the lifted TU
   provably elides (dead-until-next-write), or classify this pattern in
   known.py (HL-003/w13 family, currently `untriaged` for __chkstk
   0x00407e50 in the dsetup corpus). Evidence: docs/reversing/
   DIFFTEST_SCALE.md §"The two non-passing functions".
2. tools/ghidra/export_pcode.py (export owners): emit `jumptables[]`
   (or accept entry filters for the JSONL exporter) so filtered exports
   can verify BRANCHIND functions like dsetup 0x0040abd0.
3. build_game.py/whole-game owners (optional): scale.py's `prepare` is
   the reusable piece for verifying any additional module (Bnclient,
   ijl11, SmackW32 ...) — a third module would take one prepare + one
   run.py invocation.

NEXT: re-export dsetup 0x0040abd0 with the JSONL exporter to recover its
jump table and convert the corpus to 59/60; then extend the corpus to a
third module (Storm.dll's crypto exports — SStrHash/SGdat classes — are
the highest-value non-leaf targets).
