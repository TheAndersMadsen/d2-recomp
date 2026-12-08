# w45-excel_compiler — partial compiler, focused acceptance green

READY TO COMMIT (owned implementation/documentation only):
- runtime/src/excel_compile.c
- runtime/include/d2r/excel_compile.h
- tests/astra_wave45/excel_compile_test.c
- docs/fleet/EXCEL_COMPILE.md
- docs/fleet/status/w45-excel_compiler.md
- docs/fleet/outbox/w45-excel_compiler.md

Primitive typed writes, supported-type recovered missing defaults, exact Expansion filtering, explicit linker hooks and fail-closed unsupported writers are implemented. Three built-in schemas: experience, itemratio, lvlmaze. Reference bins match completely: 101/6/81 records and 3236/412/2272 bytes, respectively. Cross-version comparison only: 1.14d schema facts against freshly re-extracted hashed 1.14b patch TXT/bin pairs. No 36-table equivalence, real linker algorithm, formula bytecode/custom-writer, runtime integration or whole-project completion claim.

VERIFY:
`python3 build/w45-excel_compiler/verify.py`
GCC 16.1.1 and Clang 22.1.8 ASan/UBSan, C11 -Wall -Wextra -Werror: synthetic PASS, all three reference tables EXACT, reference extraction 6/6 byte-identical, input drift 0. Exact commands/logs and frozen source/input/output SHA256 manifest: build/w45-excel_compiler/run-1791442102076250652/. Every compiler ran serially at nice10.

`python3 tools/repo_guard.py tree`: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
`git diff --check`: exit 0, no output.

No git writes, installs, nested agents, scheduling, game boots, global aggregate, or other-owner edits. Inherited dirty edits preserved. Global acceptance and test registration proposed to w45-build_audit in own outbox. Semantics adopted from docs/fleet/W45_EXCEL_SEMANTICS.md; 1.14d original-engine evidence is owned by that lane.

NEXT: original-engine linker duplicate/case/empty/miss behavior, then a linked table exact-byte comparison. Root/build owner registers test and runtime loading integration separately.
