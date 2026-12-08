### TO root — focused registration ready (2026-10-08)

What: READY TO COMMIT exactly Makefile, tests/astra_wave61/registration_test.py,
docs/fleet/W61_BUILD_REGISTRATION.md, docs/fleet/status/w61-build-registration.md,
and docs/fleet/outbox/w61-build-registration.md.
Why: both accepted recipes run through new focused Make targets in a private
snapshot; GCC/Clang/sanitizer matrices exit 0, no drift. Real compiler-exit-23
negative controls fail both targets with make exit 2. Six nearby registration
checks and 20 census unit tests pass; repo_guard clean. Full commands and SHA256
results are in W61_BUILD_REGISTRATION.md. Existing Makefile content preserved
byte-for-byte around 15 additive lines. Ordinary defaults remain unchanged.
Blocking: no. No production/recipe changes, aggregate claim, or CI-coverage claim.
