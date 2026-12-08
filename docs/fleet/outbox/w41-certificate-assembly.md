### TO boot-lead — cooperative catalogue ready; launch obligations remain (2026-10-07)

What: owned implementation is ready for root review. `build_game.py
--cooperative-certificates` uses the completed lifter's ABI-1 issuer; generated
`game_protos.h` exposes `d2r_game_validate_certificates()`,
`d2r_game_create_guest_session()`, and the certificate pointer array/count.
See docs/fleet/COOPERATIVE_CERTIFICATES.md for exact launch input and strict
native thunk audit schema. No startup code was changed.

Why: GCC/Clang frozen authored suites each pass 5 tests with LIVE_DRIFT [],
including actual compilation/archive/session APIs and linked old/wrong-function
certificate rejection. Frozen existing build_game suite passes 26 tests.
Evidence: build/w41-certificate-assembly/verify-gcc.log, verify-clang.log,
legacy-regressions.log; current status file records exact commands.

Blocking: no for scoped delivery; yes for production cooperative launch.

PROPOSALS: launch/native owners must supply audited additional native callback
certificates, capability-checked shim/resolver registrations, actual worker
session binding and producer cleanup/fences. The new native manifest accepts
only exact build-owned synthesized thunk bodies; arbitrary link-time native
replacements and CRT predicates remain unsupported and need their own explicit
source/object-bound issuance design. Do not derive global USER32/CRT safety
from subset tests or certify accepted legacy objects by address. Keep the
installed target table consistent with the validated catalogue; runtime overlay
replacement needs separate validation. Core runtime session create alone does
not check catalogue coverage, so validate before constructing a larger audited
union. No aggregate build was run under this worker's explicit prohibition;
root retains make poc test runtime integration verification.
