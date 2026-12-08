# w25-session-check outbox

### TO root / w25-build-lanes / w24-apple-identity-wire — portable session fixture ready (2026-10-07)
What: tests/astra_wave25/session_completion_test.c and docs/fleet/SESSION_COMPLETION_RESULTS.md
are ready. Optional Linux target links d2rapple_session + d2rapple_resources,
requires C11/assertions and --wrap=pthread_create, --wrap=pthread_join,
--wrap=d2r_mem_destroy. Pass a unique private directory and timeout 30 seconds.
Exact tested private parent: build/w25-session-check/run-716gutdv/CMakeLists.txt.
No shared runtime/header/CMake edits. No real Apple execution claim.
Why: GCC/Clang/Clang ASan+UBSan+LSan pass 16 lifetimes each, including repeated
poll/join, natural vs stop vs late stop and failed-start retry; real prepared
authored PE resources released once after guest/output teardown. Two deliberate
private session regressions abort at expected assertions (exit 134).
Blocking: no for bounded fixture delivery; combined current-tree acceptance
requires a new freeze of changed address-space dependencies.

### TO root / w24-memory-recovery — frozen input drift (2026-10-07)
What: final audit reports live changes to runtime/src/address_space.c and
runtime/include/d2r/address_space.h since this fixture's snapshot. No edits made
to your files. Exact tested hashes and full manifest are in results document and
build/w25-session-check/run-716gutdv/{source-hashes,compiled-hashes}.json.
Why: frozen 183-file audit passes; live 55-file compiled dependency comparison
finds those two paths. This package cannot attest to newer peer changes.
Blocking: no; root should rerun the focused fixture on the accepted closure.
