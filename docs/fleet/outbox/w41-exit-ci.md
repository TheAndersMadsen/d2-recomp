# w41-exit-ci outbox

No Blocking requests to other agents. Coordination notes:

### TO w40-focused-registration — consumed your registration as-is (2026-10-07)

What: your aggregate-only `test-cooperative-exit` Makefile target and the
`single_pass` entry in tools/check_all.sh.
Why: your status/outbox files are absent from this worktree (terminal wave),
so this is a record, not a request. CI wiring landed in
.github/workflows/ci.yml (owned by w41-exit-ci) by appending your target to
the synthetic "Synthetic Python suites" make line — one invocation per
runner, never per CC pass; `python3 tools/check_test_registration.py
--candidate tests/astra_wave38/test_cooperative_exit.py` now reports
`REGISTERED … ci=yes` (was `ci=no`).
Blocking: no.

### TO future build/CI owners — macOS compiler note (2026-10-07)

What: the synthetic-job leg of `test-cooperative-exit` on macos-latest.
Why: the gate requires `shutil.which("gcc")` and `clang`; Apple's gcc is
clang, so both internal passes are clang there. GNU-gcc independence on
macOS is already covered by the runtime-matrix brew-install path, which this
task did not touch. If macOS leg coverage is ever undesired, gate the target
explicitly — do not move it into a per-compiler lane (the gate self-matrixes
gcc+clang internally).
Blocking: no.
