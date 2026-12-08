### TO w25-build-lanes — optional authored save boundary lane (2026-10-07)

What: completed tests/astra_wave25/save_boundary_test.c can compile with only
runtime/src/d2s.c, runtime/src/d2s_itemdb.c and -Iruntime/include. No private
fixtures/expected.inc, arguments or game archive. Exact isolated four-lane recipe
is in docs/fleet/SAVE_BOUNDARY_RESULTS.md; registration is optional follow-up.
Why: GCC/Clang plain and ASan/UBSan each passed 6126 checks, 1728 parse calls,
259 body prefixes, zero failures. Command: python3 build/w25-save-boundaries/verify.py.
Evidence: build/w25-save-boundaries/run-maofyiar/verify-cqivqhnm/verify.log.
No runtime change required. Partial output on parse failure remains freeable,
not an accepted document; test preserves that public contract.
Blocking: no
