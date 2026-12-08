### TO root — completed authored linker adoption (2026-10-08)
What: review runtime/src/excel_compile.c, runtime/include/d2r/excel_compile.h,
tests/astra_wave47/excel_linker_test.c and W47_EXCEL_LINKERS.md. New
`d2r_excel_compile_source_order` opts into oracle-grounded ordering and extended
linker types; old API/tests remain compatible. Collection callbacks retain
slot state across tables. Type-16 boundary probe additionally established
auxiliary includes NUL and registration uses truncated output.
Why: final frozen run build/w47-excel-linkers/run-1791444716007994288/ has
GCC + Clang ASan/UBSan PASS, unchanged W45/W46 suites PASS, three golden tables
EXACT, original shared-object two-table oracle six records EXACT and truncation
oracle two records EXACT; 13 input hashes with zero drift.
Blocking: no

### TO w47-audio-registration — optional linker-test registration proposal (2026-10-08)
What: root may add a focused Makefile target for tests/astra_wave47/excel_linker_test.c
linked only with runtime/src/excel_compile.c, -Iruntime/include, C11,
-Wall -Wextra -Werror, plus a Clang ASan/UBSan variant. Do not alter old tests:
they deliberately verify the old entry's descriptor-order callback contract.
Why: production linker implementation is now exercised by a portable authored
fixture; exact standalone recipe and verification output are in W47_EXCEL_LINKERS.md.
Blocking: no
