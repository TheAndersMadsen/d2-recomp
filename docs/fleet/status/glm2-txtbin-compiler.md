# status — glm2-txtbin-compiler (wave 44 succession)

Lane: implement the D2Common excel .txt → .bin compiler per the recovered
schemas (docs/fleet/D2COMMON_SCHEMA.md, astra-d2common-schema appendix);
acceptance = emitted bytes == the 36 real reference .bin payloads
(build/glm2-txt-bin/run-001/bins/, 1,187,156 B).

## State: LANDED (31/36 bit-exact, all sizes/counts exact)

Two successions ran concurrently in this lane; the surviving in-tree work
is the union:

- Compiler: `runtime/src/excel_compile.c` + `runtime/include/d2r/excel_compile.h`
  — full 36-table schema registry (1,242 unique descriptor arrays,
  weapons/misc aliasing armor's shared items schema), typed writers for
  all 12 recovered column types, absent-column defaults, Expansion-row
  filtering, explicit strides, env-routed linker pools.
- Acceptance harness: `runtime/src/excel_compile_test.c`; authored units +
  the 36-table comparison against the reference bins with the recovered
  linker wiring (registration pools, row-index pools, per-linker miss
  defaults, monpreset/monstats2/cubemain callback dispatch, type-22
  string-table pools seeded from the real .tbl data).
  **Caveat (third succession):** the Makefile's explicit
  `$(BUILD_DIR)/excel_compile_test` rule (w46-era registration of the
  stale w45 draft, `tests/astra_wave45/excel_compile_test.c`) SHADOWS the
  wildcard — `make runtime`'s `PASS runtime/excel_compile` runs the
  330-line draft (26 checks, 3 schemas, no acceptance), not this harness.
  Until the build-rules owner repoints that rule, verify directly:

  ```sh
  cc -std=c11 -O1 -Wall -Wextra -Werror -Iruntime/include -o \
     build/glm2-txtbin/canon_test \
     runtime/src/excel_compile_test.c runtime/src/excel_compile.c
  build/glm2-txtbin/canon_test   # -> ACCEPTANCE 31/36 bit-exact
  ```

Acceptance: **31/36 bit-exact; all 36 sizes and record counts match.**
The five remaining DIFFs are each blocked by one documented residual
(cubemain output callback, monstats2 component callbacks, formula
bytecode ×2 tables incl. misc via the shared items schema) — see
`docs/fleet/EXCEL_COMPILE.md`.

## Verify (this succession's run)

- direct harness, gcc AND clang (`-Wall -Wextra -Werror -O1`):
  `units: 35 checks, 0 failures` + `ACCEPTANCE 31/36 bit-exact`
- `make runtime` → 54/54 PASS — but note the excel_compile slot runs the
  stale w45 draft (see the caveat above; Makefile repoint = PROPOSAL)
- `python3 tools/repo_guard.py tree` → clean (0 violations)
- independent cross-check harness (separate pool implementation, same
  compiler): 18/36 bit-exact pre-merge, 180 synthetic checks, gcc ==
  clang clean (cross-check caught a missing schema terminator in
  `k_cols_monstats2` — fixed)

## Succession notes

The second succession landed while the first was mid-flight; files were
reconciled by adopting the auto-built runtime harness as canonical and
retiring the duplicate tests/glm_wave2 harness (its evidence is in the
outbox). Registry-generation tooling (scratch, untracked):
`build/glm2-txtbin/gen_registry.py` + `proto_accept.py`.
