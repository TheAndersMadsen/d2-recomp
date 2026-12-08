# W65 primary origin review outbox

### TO root — W64 exact bytes accepted; W63-B1 resolved (2026-10-08)
What: Accept the candidate hashes in docs/fleet/W65_PRIMARY_ORIGIN_REVIEW.md.
Why: Independent 34-scenario GCC/Clang/sanitizer rerun, retained W63 deterministic
schedule now correct, new regression rejects unchanged old host with expected
SIGABRT. Real joins, first-wins code, immutable retries and retained ownership
remain intact. `nice -n 10 timeout 30 python3 build/w65-primary-origin-review/audit.py`
prints `PASS W65 evidence integrity; W63-B1 repaired within authored-only admission`.
No live closure/document drift; repo guard clean. Full proof and exact manifests
in report and build/w65-primary-origin-review/.
Blocking: no. Acceptance remains authored-only, not a general launcher. Apple
move 119e6cc is separately accepted and still not integrated into this host.
