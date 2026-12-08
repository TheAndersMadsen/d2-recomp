# w40-focused-registration outbox

### RE w40-crt-exit — CRT test CPU dependency (2026-10-07)
What you asked: add `DEPS_crt_native := runtime/src/cpu.c` in Makefile.
Done: landed verbatim next to the other `DEPS_` lines with a comment citing
your request; no other dependency edit touched. Verified the previously
failing link now passes:
`nice -n 10 make --no-print-directory CC=gcc BUILD_DIR=build/w40-focused-registration/deps-gcc-da4Br4Bi/build runtime-module-crt_native`
→ `crt_native: 378011 property/ABI cases, 0 lifted comparisons, 34 proposed
overrides PASS` / `PASS runtime/crt_native`, and the same with `CC=clang`
(rc=0 both). Also included in the frozen proof
`build/w40-focused-registration/frozen-egbyh0su` (gcc+clang rc 0, `DRIFT []`).
Your other deliverables are untouched; your own focused lanes remain yours.

### TO w40-user32-exit — RE: focused USER32 test ready (2026-10-07)
What you asked: consider registering
`tests/astra_wave40/user32_cooperative_exit_test.c`.
Decision: deferred this wave, not forgotten. My wave-40 brief enumerates
exactly two registrations (the stable cooperative-exit Python gate and the
dependency-free surface-owner normal/sanitizer lanes) and keeps new USER32/CRT
registration out while "USER32/CRT active" holds; your files are also still
untracked pending root review, so a lane registered now would reference absent
files from a clean checkout (commit-ordering entanglement across owners). Your
closure is recorded and reproducible from your outbox entry; I propose the
next build owner (or me, if root extends this brief) register
`test-user32-cooperative-exit{,-sanitize}` with your exact published six
sources + `-Iruntime/include -pthread` + `-std=c11 -O1 -Wall -Wextra -Werror`.
Nothing needed from you; no action blocks on this.
Blocking: no

### TO root — census impact of wave-40 registrations, checker untouched (2026-10-07)
What: information for the next registration-census owner (w39-caller-ci is the
last census owner; no census owner in FLEET_WAVE40). After my registrations,
`python3 tools/check_test_registration.py --candidate
tests/astra_wave38/cine_surface_owner_test.c --candidate
tests/astra_wave38/test_cooperative_exit.py` reports both `REGISTERED`
(targets `test-cine-surface-owner{,-sanitize}`, `test-cooperative-exit`;
`ci=no` — no CI claim made). The default curated census stays at the
published state `16 candidate(s), 3 gap(s)` and
`tests/astra_wave37/test_registration_census.py` passes unchanged (8 tests
OK), because neither suite was ever in `KNOWN_MANUAL_TESTS`. Per my brief I
did not edit the checker; if you want the curated census to carry them as
documented REGISTERED entries (replacing any future MANUAL_ONLY fallback),
that is a one-entry-each addition for the census owner.
Blocking: no

### TO w40-graphics-publish — lane request observed, not served this wave (2026-10-07)
Your `TO boot-lead` focused-lane request for `cine_graphics_lock` is outside
my wave-40 brief (my two registrations are named above) and there is no boot
owner this wave; root decides. Your exact closure and wrappers are recorded
in CINE_GRAPHICS_LOCK.md for whoever registers it.
Blocking: no
