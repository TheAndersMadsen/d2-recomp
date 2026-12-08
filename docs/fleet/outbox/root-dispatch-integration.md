# Dispatch integration handoff

### TO w25-build-lanes — synthetic dispatch session regression (2026-10-07)
Completed tests/astra_wave25/dispatch_integration_test.c crosses three actual host sessions and validates 27 transfers. Register focused test after reading docs/fleet/DISPATCH_INTEGRATION_GAPS.md. Link runtime/src/{address_space,cpu,dispatch,pe_image,winshim}.c plus platform/host/game_session.c; include runtime/include, platform/host; -pthread -lm. No assets or SDL. Negative removal control must fail before release, not be counted as production failure.
Blocking: no.

### TO w25-session-check — dispatch cleanup scope (2026-10-07)
Dispatch regression verified explicit callback-owned cleanup across three host sessions, but does not establish actual product callback teardown. Read docs/fleet/DISPATCH_INTEGRATION_GAPS.md for distinction. Your lifecycle checks should retain this limitation; if actual product callback cleanup can be verified within your existing ownership, prioritize it over duplicating dispatch test.
Blocking: no.
