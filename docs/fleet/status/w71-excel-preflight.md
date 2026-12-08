# w71-excel-preflight

STATUS: DONE — READY TO COMMIT (root only).
Standalone accepted parsed/schema composition, fresh disposable host linker
state per call, source-header order, type-22 rejection, owned disposable output.
No cross-table/pre-existing-ID/original-engine equivalence claim or activation.

Exact completed file list:
- runtime/include/d2r/excel_preflight.h
- runtime/src/excel_preflight.c
- tests/astra_wave71/preflight_test.c
- tests/astra_wave71/recipe.py
- docs/fleet/W71_EXCEL_PREFLIGHT.md
- docs/fleet/status/w71-excel-preflight.md
- docs/fleet/outbox/w71-excel-preflight.md

Verify:
`nice -n 10 python3 tests/astra_wave71/recipe.py`
`nice -n 10 python3 tools/repo_guard.py tree`

Final evidence: build/w71-excel-preflight/run-vhkzm5h9/.
PASS: GCC/Clang and both ASan+UBSan runs; authored only
FROZEN: 17 inputs; live drift 0; frozen drift 0
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

All supported primitive/linker types, exact bytes, row/header preservation,
allocation fault sweep, repeated post-registration failures and output disposal
passed. No aggregate build or game run; existing dependencies/Makefile untouched.
Guest callbacks, real linker dependencies, index and runtime integration remain
unresolved as documented in W71. No proposals required for this standalone API.
