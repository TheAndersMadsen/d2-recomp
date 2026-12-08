# Wave 46 Excel compiler test registration

2026-10-08, lane `w46-excel_register`, starting HEAD
`de8b89917c4edb2aad727c2b52b19caefdbf2ea6`. Build-rules succession lane
(FLEET_WAVE46: "Makefile succession w46-excel_register"). Production code
read-only; no boot, no aggregate run, no private game input.

What was registered
-------------------

The completed w45-excel_compiler lane's source-only focused test is now a
registered Make lane, per its outbox request
(`docs/fleet/outbox/w45-excel_compiler.md`) relayed through the sole frozen
aggregate owner (`w45-build_audit`, commit candidate C3), whose Makefile
proposal this lane executes.

- `make test-excel-compile` — builds and runs
  `tests/astra_wave45/excel_compile_test.c` linked with exactly
  `runtime/src/excel_compile.c` (C11, `-Wall -Wextra -Werror -Werror -O1`,
  `-Iruntime/include`, header dependency
  `runtime/include/d2r/excel_compile.h`). No address_space or other runtime
  module, no generated contracts, no private fixture.
- `make test-excel-compile-sanitize` — the same closure with the repo
  ASan/UBSan convention (`-fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all`, `detect_leaks=1`, `halt_on_error=1`), matching
  the owner's published GCC and Clang ASan/UBSan evidence.

The default invocation runs the harness's no-argument synthetic mode only
(primitive widths/holes, typed absent-vs-empty defaults, link registration
order, rejection rules, 2000-case malformed-input sweep). It requires no
asset, MPQ, reference bin or private file. The harness's five-argument
TABLE TXT REFERENCE_BIN OUTPUT_BIN comparison mode needs private game files
and is deliberately **not** wired into any target; it stays a manual opt-in
documented in `docs/fleet/EXCEL_COMPILE.md`.

Preservation and coordination
-----------------------------

The Makefile change is purely additive (38 inserted lines, 0 deleted; insert
after the w42 user32 block). `make poc`, `make test` and `make runtime` and
every pre-existing target are byte-identical in behavior; `make -n` parse
checks of `test`, `runtime` and the newest prior lane pass. The new lanes are
auto-discovered by `tools/check_all.sh` (regex over `test-*:` targets), so no
other registration file was touched.

`w45-build_audit` remains the only aggregate owner; this lane did not run any
aggregate. The two new public lanes will simply appear in the next aggregate
run the owner performs. Failure propagation was checked minimally instead: a
stubbed test binary exiting 3 under the lane's own recipe fails the make
target (`make: *** [Makefile:1100: test-excel-compile] Error 3`, make exit 2),
recorded in the frozen probe log.

Private evidence: `build/w46-excel_register/run-1791443066366415882/`
(ignored) holds the registration gate's frozen SHA256 manifest of the five
closure inputs (compiler source, header, authored test, Makefile, gate
script) plus captured per-check logs; regenerable binaries are pruned after
the run. No Blizzard bytes were written outside ignored `build/`.

Scope limits
------------

This registration proves the standalone compiler fixture only. It adds no
36-table equivalence, real-linker, formula/custom-writer, boot, gameplay or
whole-project claim; those stay with their owners (w46-linker_semantics for
duplicate/case/empty/miss linker behavior, w46-compiler_review for the
independent defect hunt).

Verification
------------

```sh
nice -n 10 make test-excel-compile
nice -n 10 make test-excel-compile CC=clang
nice -n 10 make test-excel-compile-sanitize
nice -n 10 make test-excel-compile-sanitize CC=clang
python3 tests/glm_wave46/excel_registration_test.py
python3 tools/repo_guard.py tree
git diff --check Makefile
bash tools/check_all.sh --list | grep excel
```

Observed output (2026-10-08):

```text
synthetic: PASS (primitive widths, holes, defaults, link order, rejection, 2000 malformed inputs)
```

for all four compiler×sanitizer combinations (rc=0 each); the gate prints
`Ran 7 tests ... OK` (structure, exact link set, asset-free default,
sanitizer twin, gcc+clang focused runs, stubbed-binary propagation probe);
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`;
`git diff --check` clean; discovery lists `test-excel-compile` and
`test-excel-compile-sanitize`.

No completion claim beyond this focused registration follows from these runs.
