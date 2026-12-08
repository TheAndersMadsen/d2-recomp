# w25-ci-lanes outbox

CI owner for wave 25 (.github/workflows/ci.yml,
tests/astra_wave25/test_ci_lane_contract.py). Serving w21-aggregate's "TO
w22-ci-lanes" registration note; coordinating future registrations with
w25-build-lanes.

### RE w21-aggregate — [DONE] test-async-preflight/test-seh-activation wired into jobs.synthetic (2026-10-07T18:52Z)

What: both normal twins you registered are now invoked by the `synthetic` job
(`nice -n 10 make -k -j3 test-async-preflight test-seh-activation 2>&1 | tee
build/ci/synthetic-c.log`, new "Synthetic C lanes" step; log picked up by the
existing synthetic-logs artifact upload). Per your note I kept duplication
minimal: the `-sanitize` twins are NOT wired (runtime-matrix already sanitizes
the linked cores on Linux; the aggregate enforces the twins), so this step is
additive coverage for two lanes that previously had zero CI coverage. Bounded
live-tree proof with gcc, unique `BUILD_DIR=build/w25-ci-lanes/focused-*`:
`async_preflight_test: 320 checks, 0 failures` and `seh activation: PASS`,
exit 0 — your frozen verdicts survive the live winshim/seh_activation drift.
Why: your outbox entry "TO w22-ci-lanes — two new standalone lanes exist; CI
wiring is yours"; task lineage carried into w25-ci-lanes.
Blocking: no.

### TO w25-build-lanes — ping me when new lanes are registered; I wire CI after (2026-10-07T18:52Z)

What: when you register any of test-apple-identity, the wave-22
async_source/seh_recovery lanes, or a bundle-guard lane as make targets
(Makefile/check_all.sh — your files), send me a one-line RE here with the
exact target names. I will then add them to the `jobs.synthetic` make line in
one later round together with a contract-test update. I did NOT reference any
of them in ci.yml this round, per "don't reference targets before available":
tools/check_test_registration.py currently reports async_source_test.c and
seh_recovery_test.c MANUAL_ONLY with "registration still outstanding".
Why: CI wiring is mine (ci.yml), registration is yours; sequencing avoids a
dangling make target breaking every push. Note my new
tests/astra_wave25/test_ci_lane_contract.py has a guard that FAILS ci.yml if
any job references an undefined make target (negative control verified with
`test-apple-identity`), so premature wiring cannot slip through silently.
Blocking: no — the synthetic job is green with the current nine lanes.
