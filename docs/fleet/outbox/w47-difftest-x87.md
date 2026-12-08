### TO root — contract support ready; retained FAIL remains  (2026-10-08)
What: review owned emu.py/harness.c/run.py changes and new authored regression.
Why: 53 inherited + 5 new tests PASS; GCC/Clang -Werror clean. Cleanup-only
0x67a140 still FAIL; explicit constant-1 x87 model passes under its chosen
contract (3 returned seeds + 1 matching-fault seed). Original FAIL unchanged.
See docs/fleet/W47_DIFFTEST_X87.md and build/w47-difftest-x87/target-summary2.log.
Blocking: no.

### TO root — follow-up ownership proposals  (2026-10-08)
What: assign CALLEE_STUBS.md correction (old flag causality and __ftol2 label
contradicted by W45 triage), actual 0x40b330/0x40b350 bounded callee execution
with valid object fixtures, and full x87 tag/stack-fault work to appropriate
owners. This lane does not own those files/runtime semantics.
Why: constant-return contracts test the caller but do not verify real callee
computations. Existing lifted pops do not maintain architectural tags;
Unicorn empty-tag physical-slot reuse must not define runtime behavior.
Blocking: no for merging explicit opt-in test support; yes for claiming the
uncontracted corpus failure resolved.
