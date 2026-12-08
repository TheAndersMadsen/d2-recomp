# w61-build-registration — done

READY TO COMMIT (exact list):

- Makefile
- tests/astra_wave61/registration_test.py
- docs/fleet/W61_BUILD_REGISTRATION.md
- docs/fleet/status/w61-build-registration.md
- docs/fleet/outbox/w61-build-registration.md

Adds focused primary/cine targets using unchanged accepted recipes; lightweight
registration gate also discoverable. Makefile change is exactly 15 additive
lines, preserving HEAD bytes. No production edits or git writes.

Verified serially at nice 10, outputs in unique build/w61-build-registration dirs:

- `nice -n 10 python3 -B tests/astra_wave61/registration_test.py --execute`
  PASS focused registration + accepted matrices; both GCC/Clang/ASan+UBSan
  recipe matrices exit 0, outer/inner drift empty. Invocation probes exit 0;
  injected exit 23 reaches make exit 2 for both targets.
- `nice -n 10 timeout 150 python3 -B build/w61-build-registration/compiler_failure.py`
  Both actual accepted recipes propagate gcc exit 23 to make exit 2.
- `nice -n 10 timeout 180 python3 -B build/w61-build-registration/nearby.py`
  6 selected existing registration checks OK; 20 census unit tests OK;
  repo_guard tree clean; new Make gate exit 0.

Re-run first command for complete focused evidence, or
`nice -n 10 make --no-print-directory -j1 test-build-registration` for wiring only.
Full logs, hashes, bounds, initial harness failures and limitations:
`docs/fleet/W61_BUILD_REGISTRATION.md`.
Matrix result SHA256: e0b66168df3f20e110239f49d30d40f287c5b622318ea2a6e5bea96a72c803a0.
No aggregate or CI-coverage claim. Next: root review and commit exact list.
