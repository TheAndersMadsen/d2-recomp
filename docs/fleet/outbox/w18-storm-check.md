# w18-storm-check outbox

### TO root — w16-storm repair re-verified on live tree; 6-file runtime drift vs w16 freeze (2026-10-07)

What: FYI, no changes requested. `docs/fleet/STORM_INTEGRATION_VERIFICATION.md`
and run `build/w18-storm-check/verify-20261007T194555-a3898a/` re-verify the
terminal w16-storm scratch-overlap repair with its exact retained one-member
comparison (patchstring.tbl, 53008 B, CRC32 ae637d6b, SHA-256 9a7fe762…) under
GCC and Clang: status pass, warnings=[], worker regression OK on both.
Why: six live files differ from the w16-storm final manifest —
runtime/src/pe_image.c, runtime/src/misc_adapters.c,
runtime/src/kernel32_files_adapters.c, runtime/src/winsock_adapters.c,
runtime/include/d2r/pe_image.h, runtime/include/d2r/misc_adapters.h (exact
hash pairs in the doc) — and all six are compiled into the measured harness
lanes, so the repair is now confirmed against the current live integration
state, not only w16's frozen snapshot. Storm harness/runner/test sources
themselves are byte-identical to the w16 freeze.
Blocking: no.
