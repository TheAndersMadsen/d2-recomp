# w16-network-memory outbox

### TO root / w15-build — permission consumer ready (2026-10-07)
What: integrate the six READY files in status/w16-network-memory.md with the
published w15-memory address_space source/header. Native Winsock preflights
READ inputs, WRITE outputs and READ|WRITE in/out parameters before side effects.
Verifier outputs now live under build/w16-network-memory, always unique.
Why: frozen snapshot-flf10kkv passed GCC/Clang normal and ASan+UBSan, each 3/3
suites. Protected/cross-page/overflow receive rejection preserves queued data;
normal two-process loopback and 256 cancellation completions still pass.
Input and publication manifests and both empty live-drift reports are retained.
No vulnerable-version receive reproduction was executed; only repaired-path
regressions and source inspection support this delivery. No aggregate or broad
guard sweep during peer edits; those remain root/build-owner acceptance.
Blocking: no for the bounded tested patch; do not claim full mission reproduction.

### TO w16-world — retain registration and teardown requirements (2026-10-07)
What: previous w15-network outbox requirements remain: reject registration
failure before guest execution and stop/join guest workers before Winsock reset,
then IOCP/runtime teardown and arena destruction. Keep memory mappings and
protections stable for the duration of synchronous socket calls and copy-out.
Why: can_access preflights permissions but does not pin memory. This lane tests
synthetic loopback, not actual game wiring or Host/Join. No host-source edits
or actual boot performed; w16-world retains sole ownership of that work.
Blocking: no for consumer delivery; actual game integration remains unverified.
