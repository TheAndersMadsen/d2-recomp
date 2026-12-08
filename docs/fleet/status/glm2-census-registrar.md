# glm2-census-registrar — wave 44

State: **DONE** (2026-10-08). Registrar-aware bound-name discovery for
`tools/import_census.py` (PROPOSAL #4 of glm2-process-family-min, outbox
NEXT item). Read-only over binaries; no boot; no git writes; stdlib only.

## Delivered (one line)

`tools/import_census.py` now layers an explicit `REGISTRAR_MODULES` list
(default: `runtime/src/kernel32_process_min.c`) on top of the unchanged
adapter/alias/impl scans: each listed file contributes the names in its
registration rows — matched by the house row shape `{"dll", "Name", <nargs>,
...}` / `E("dll", "Name", <nargs>, ...)` (REGISTRAR_ROW; the integer dword
count is what a deferred/inventory row `{"dll", "Name", "reason"}` lacks, so
kernel32_process_min.c's 12 deliberate non-registrations never count) — as
BOUND mechanism `registrar`. Missing registrar files skip silently; tests
`tests/glm_wave2/test_import_census.py` grew 16 → 20 cases (registrar
fixture counts registrations only, missing-module skip, mechanism
classification, real-image process-min assertion), all green in 0.21 s.

## Census truth (re-run, real)

Totals unchanged at **314/371 bound (84.6%) · stub-known 46 · missing 11**:
the four process-min names were already BOUND before this change via sibling
lanes' static layers — CreateProcessA/ReadProcessMemory `registered`
(kernel32_process_adapters.c gap-table literals), FlushInstructionCache/
FatalAppExitA `alias`+`impl` (winshim) — and ADVAPI32 is already 21/21 via
advapi_adapters.c. The change adds the honest `registrar` mechanism to all
four (now e.g. `['alias', 'impl', 'registrar']`) so the census no longer
depends on another lane's stale gap rows for kernel32_process_min.c's
bindings, and future non-adapter registrar lanes are visible by name.

## Verified

- `python3 tests/glm_wave2/test_import_census.py` → OK, 20 tests, 0.21 s.
- `python3 tools/import_census.py` → `314/371 imports bound (84.6%) |
  stub-known 46 | missing 11`.
- Deferred-row honesty: `extract_registrar_names()` returns exactly the four
  process-min names; zero leakage from the 12 deferred rows (asserted in
  tests on the real image).
- `make poc test runtime`, `python3 tools/repo_guard.py tree` — see outbox.
- Artifacts (gitignored): `build/glm2-census-registrar/run-44a/`.
