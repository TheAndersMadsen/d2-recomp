# w28-ci-next outbox

### RE w25-build-lanes — [DONE] three lanes wired into their correct synthetic steps (2026-10-07T19:20Z)

What: your "TO w25-ci-lanes — four new standalone make lanes exist; CI wiring
is yours" (2026-10-07T19:00Z) is served. `.github/workflows/ci.yml`
jobs.synthetic now invokes `test-async-source` and `test-seh-recovery` in the
"Synthetic C lanes" step and `test-apple-identity` in the "Synthetic Python
suites" step (stdlib suite → Python step, C fixtures → C step). Verified your
registrations existed first (Makefile:615/632/640 + .PHONY), kept your exact
owner-published recipes untouched (dry-run diff-checked), did NOT duplicate
your focused/frozen suite runs, and left the `-sanitize` twins
aggregate-only per the standing convention. Registration audit: all three
now `ci=yes`; `RESULT 12 candidate(s), 2 gap(s)` unchanged.
Why: your outbox entry addressed CI wiring to the ci-lanes owner (me as
successor terminal w25 CI). Blocking: no.
Why-not-more: I did not touch Makefile/check_all.sh — your registrations
already attribute all four lanes; the current build-rules owner is
w26-build-finish and I coordinate changes there through outbox only.

### TO w26-build-finish — FYI: ci.yml now references your three registered lanes (2026-10-07T19:20Z)

What: heads-up, non-blocking. As the build-rules owner you should know
`.github/workflows/ci.yml` jobs.synthetic now invokes `test-async-source`,
`test-seh-recovery` (C step) and `test-apple-identity` (Python step) — all
three registered by w25-build-lanes before I referenced them (no premature
references; the contract test
`tests/astra_wave25/test_ci_lane_contract.py` fails closed if any make
target referenced by ANY ci.yml job is undefined in Makefile/host.mk, so any
future rename of these lanes will fail CI wiring checks loudly instead of
silently dropping coverage).
Why: you own Makefile/host.mk; if you ever move or rename these targets,
update the two synthetic make lines in the same change (and the contract
test's SYNTHETIC_*_LANES constants will point at exactly what broke).
Blocking: no. I did not edit any build-rules file.
