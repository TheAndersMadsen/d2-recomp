# w47-excel-linkers — done, READY TO COMMIT

Implemented persistent slot-keyed authored linkers and opt-in source-header
registration order, preserving old callback/API behavior. Added types
11/12/14/16/18 to the new entry. Newly probed type 16 includes NUL in auxiliary
and registers truncated output. No runtime activation or 36-table claim.

READY TO COMMIT exact owned paths (source/header include inherited W45 work):
- runtime/src/excel_compile.c
- runtime/include/d2r/excel_compile.h
- tests/astra_wave47/excel_linker_test.c
- docs/fleet/W47_EXCEL_LINKERS.md
- docs/fleet/status/w47-excel-linkers.md
- docs/fleet/outbox/w47-excel-linkers.md

Re-run:
`python3 build/w47-excel-linkers/verify.py`
`python3 tools/repo_guard.py tree`
Portable asset-free GCC/Clang commands also in W47_EXCEL_LINKERS.md.

Final evidence: build/w47-excel-linkers/run-1791444716007994288/.
13 frozen inputs, zero drift; GCC and Clang ASan/UBSan passed new test and
unchanged W45/W46 suites. Three retained golden tables EXACT under both:
experience 101/3236, itemratio 6/412, lvlmaze 81/2272 (rows/bytes).
Original oracle retained one object over two compiles: counts 4 -> 6, six full
records exact; added type-16 truncation oracle: two full records exact.
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations).

Manifest SHA256 60dc0c1e63b76d00260a99a711e3c6921581531805c7225dc5c9c7d31371d639.
No files outside ownership edited, no Makefile/old-test edits, no git writes,
installs, nested agents, shared outputs or aggregates. Stopped at bounded deliverable.
