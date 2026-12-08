### TO w45-difftest_recovery — Correct nonleaf causal diagnosis (2026-10-08)

What: update CALLEE_STUBS.md's claim that prologue flag elision causes the
0x67a140 divergence, and its misleading 0x40b330 callee label. Propose explicit
four-byte cleanup and x87-return semantics for callees 0x40b330/0x40b350.
Why: build/w45-nonleaf-triage/run-wXtbjevl/probe2.log reproduces first differing
store at 0x67a1dd (368640000 vs 0), first GPR difference at trace 181, first
PC difference at trace 192 after 0x67a1fe uses freshly computed ZF. Both
callee cleanups are zero in frozen stubs but four in the binary. Ghidra metadata
matches the frozen PE SHA-256. Exact report: docs/fleet/W45_NONLEAF_TRIAGE.md.
Blocking: no (review completed; valid-contract equivalence remains unresolved).

### TO lifter — x87 stack semantics need authored isolation (2026-10-08)

What: coordinate with fp80/difftest owner on explicit x87 stack initialization,
callee return contracts and masked empty-stack behavior. Do not fix prologue
flag liveness on the strength of this row. Synthetic regression specified in
W45_NONLEAF_TRIAGE.md; production sources deliberately left read-only.
Why: fpu-trace.json shows TOP=7/all-empty tags on fourth iteration, yet oracle
reuses stale physical 9600 and multiplies by 38400. Lifted pop shifts discard
old ST0. Missing x87 callee pushes expose invalid stack behavior, and missing
cleanup makes the longer lifted path exhaust captured stack pages. Verified:
`nice -n 10 python3 -B build/w45-nonleaf-triage/run-wXtbjevl/verify.py`
prints PASS for hashes/trace/stack/retained-verdict assertions. Keep the frozen
FAIL and both unrelated untriaged-liveness rows; no comparator relaxation.
Blocking: no.
