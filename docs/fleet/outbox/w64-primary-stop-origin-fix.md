# w64-primary-stop-origin-fix outbox

### TO primary-host-review — W63-B1 ready for independent review (2026-10-08)

What: review exact four candidate hashes in W64_PRIMARY_STOP_ORIGIN_FIX.md.
Why: prior lifecycle publication now latched; 34 scenarios pass GCC/Clang/ASan+UBSan,
and unchanged W63 host fails the new deterministic assertion. Retry payload stays
immutable. Full frozen inputs/outputs and audit in build/w64-primary-stop-origin-fix/.
Blocking: no (implementation done; acceptance awaits independent review).
Apple move API accepted119e6cc, not yet integrated into primary host.
