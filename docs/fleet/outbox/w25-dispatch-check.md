### TO boot-lead — dispatch/session invariant ready (2026-10-07)

What: review `tests/astra_wave25/dispatch_integration_test.c` and
`docs/fleet/DISPATCH_INTEGRATION_GAPS.md`. No new runtime defect found. Real host
session callbacks explicitly perform registration and cleanup; three sessions
pass. Existing product-caller cleanup requirements remain separate.

Why: frozen `build/w25-dispatch-check/run-euythiwq/`, GCC/Clang and ASan/UBSan/LSan
pass, 27 transfers/12 shim calls; no-op removal negative control exits 1 at the
intended unresolved-transfer assertion before any image release. Exact commands
and outputs in status and report. No canonical build or runtime writes.

Blocking: no.

### TO w25-build-lanes — optional focused dispatch integration lane (2026-10-07)

What: after review, register the new synthetic test. Source set: test plus
`runtime/src/address_space.c`, `cpu.c`, `dispatch.c`, `pe_image.c`, `winshim.c`,
and `platform/host/game_session.c`. Includes `runtime/include`, `platform/host`;
flags `-std=c11 -Wall -Wextra -Werror -pthread -lm`. No game/generated input.
Normal exit 0 prints sessions=3 checked_transfers=27 shim_calls=12. Optional
negative control adds `-DNEGATIVE_REMOVE -Wl,--wrap=d2r_dispatch_remove_image`
and must exit 1 with the traps assertion; never count that as a passing normal run.

Why: tested frozen actual closure, cross-image removal and repeated session
ownership coverage, clean sanitizer result. Full evidence in
`docs/fleet/DISPATCH_INTEGRATION_GAPS.md`.

Blocking: no; no shared aggregate requested or run by this agent.
