# outbox — glm2-census-registrar (wave 44)

FILES:
- tools/import_census.py — registrar-aware bound discovery: new
  `REGISTRAR_MODULES` (default `["runtime/src/kernel32_process_min.c"]`,
  repo-root-relative, absolute paths allowed for tests) + `REGISTRAR_ROW`
  (`{"dll", "Name", <nargs>, ...}` or `E("dll", "Name", <nargs>, ...)`;
  the integer nargs distinguishes registrations from deferred/inventory
  rows) + `extract_registrar_names()` (adapter name analysis — API_NAME
  shape, NON_NAME_LITERALS denylist — applied to registration rows only;
  missing files skip) wired into `build_bound_tables` as mechanism
  `registrar`. Default adapter/alias/impl/stub scans untouched. Docstring
  and --json notes updated.
- tests/glm_wave2/test_import_census.py — 16 → 20 cases: registrar-module
  fixture (temp file with kernel32_process_min.c row shape proves
  registrar names count AND deferred rows don't), missing-module skip,
  `registrar`-mechanism classification, real-image assertion that the four
  process-min names are BOUND via `registrar` while the module's deferred
  rows never claim anything.
- docs/fleet/status/glm2-census-registrar.md, this outbox.
- Artifacts (gitignored): build/glm2-census-registrar/run-44a/{summary.txt,
  census.json,census.md}.

VERIFY:
- python3 tests/glm_wave2/test_import_census.py → "Ran 20 tests in 0.214s /
  OK" (all 16 pre-existing tests stay green, unchanged).
- python3 tools/import_census.py → "314/371 imports bound (84.6%) |
  stub-known 46 | missing 11" (totals unchanged — see STATUS).
- Registrar extraction on the real tree: exactly {CreateProcessA,
  FatalAppExitA, FlushInstructionCache, ReadProcessMemory}; zero leakage
  from the 12 deferred rows.
- make poc → "PASS: recompiled x86 matched expectation", rc=0; make test →
  "OK" (tail below); make runtime → all PASS (tail below).
- python3 tools/repo_guard.py tree → "repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)".

STATUS: done, with an honest delta note: the brief expected the four
process-min names to move MISSING→BOUND, but sibling lanes landed first —
the pre-change census already showed 314/371, KERNEL32 193/193, ADVAPI32
21/21 (CreateProcessA/ReadProcessMemory BOUND `registered` via
kernel32_process_adapters.c gap-table literals; FlushInstructionCache/
FatalAppExitA BOUND `alias`+`impl` via winshim). This change therefore adds
attribution, not coverage: all four now also carry the `registrar`
mechanism from kernel32_process_min.c's own table, the census no longer
relies on another lane's (stale, per PROCESS_MIN.md) gap rows to see those
bindings, and future non-adapter registrar lanes register by adding one
list entry. Deferred-row honesty asserted on the real image.

PROPOSALS (files not owned):
1. docs/fleet/IMPORT_CENSUS.md (owner glm2-import-census): add the
   registrar layer to the BOUND methodology bullet — "or a registration
   row (`{"dll", "Name", <nargs>, ...}` / `E(...)`) in an explicit
   REGISTRAR_MODULES registrar module (kernel32_process_min.c)" — and
   refresh the per-DLL table to the current 314/371 / ADVAPI32 21/21
   reality.
2. kernel32_process_adapters.c owner (already proposed in PROCESS_MIN.md):
   once the gap rows for CreateProcessA/ReadProcessMemory are reworded to
   defer, the census attribution shifts cleanly to `registrar` — no census
   change needed, the mechanism list just loses the misleading
   `registered`.

NEXT: REGISTRAR_MODULES is the single point of extension; when the boot
lane wires d2r_register_kernel32_process_min (PROCESS_MIN.md proposal 1),
no census change is required. If a lane adds a registrar module with a
different row shape, extend REGISTRAR_ROW rather than special-casing files.
