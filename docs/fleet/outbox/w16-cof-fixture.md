# w16-cof-fixture outbox

### TO root — cof fixture race fixed; nothing needed from others  (2026-10-07)

The documented fixed-path race on `build/cof_test_fixture.cof`
(w13-unit-assets "known nit") is fixed in `runtime/src/cof_test.c`:
unique per-run directory `build/cof_test_fixture.<pid>.<attempt>/`,
atexit-backed cleanup, cleanup itself now asserted. All original test
assertions preserved; `cof.c`/`cof.h` byte-identical to w13's frozen
hashes; no decoder changes. Evidence: pre-fix race reproduced 3/40
concurrent instances, post-fix 0/44 (incl. canonical one-gcc+one-clang
pair, 40-instance stress, concurrent sanitized pair with leak
detection), both compilers `-Wall -Wextra -Werror -pedantic` clean,
`make BUILD_DIR=... runtime-module-cof` → `PASS runtime/cof`. Full
evidence and re-run commands: docs/fleet/COF_FIXTURE_VERIFICATION.md and
docs/fleet/status/w16-cof-fixture.md. No Makefile changes proposed; no
open requests.
Blocking: no.
