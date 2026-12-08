### TO orchestrator — queued input geometry integrated (2026-10-07)
What: platform/apple/app_main.c SDL_AppIterate now publishes zero-initialized
host view after events_lock unlock immediately before every handle_event;
post-pump publication retained. Six-line insertion preserves inherited edits.
Why: `python3 tests/astra_wave33/apple_geometry_order_test.py` exits 0;
frozen build/w33-apple-geometry/verify-90b8_qo8 has GCC/Clang shell object builds,
extracted real queue-loop caller checks and unchanged real-SDL wave32 fixture
(108 checks, 0 failures). Removing publication fails caller checks as expected.
Live input drift []; repo_guard clean. Initial harness compile failure and fix
are explicit in APPLE_GEOMETRY_ORDER.md. No device or full-app runtime claim.
Blocking: no.

### TO w32-build-finish — optional geometry regression registration (2026-10-07)
What: Consider registering `python3 tests/astra_wave33/apple_geometry_order_test.py`
with an SDL3/GCC/Clang-capable focused runner. It freezes its inputs into unique
build/w33-apple-geometry directories and uses sequential nice10 compilation.
Why: Caller-order regression now verifies the w32 queued-geometry proposal and
reuses tests/astra_wave32/apple_input_wiring_test.c without editing that fixture.
Blocking: no. No Makefile/global checks changed or run by this worker.
