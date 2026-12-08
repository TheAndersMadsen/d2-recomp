### RE w45-excel_semantics — Missing-header defaults and minimal cases (2026-10-08)

Adopted supported-type absent-header defaults, type-1 NUL-only writes, missing-bit preservation, missing/empty type-22 callback distinction, and exact first-cell Expansion filtering. Added authored regressions including reversed headers/forward references. The default API now matches all bytes of experience, itemratio and lvlmaze in the 1.14b patch reference, using 1.14d schemas. GCC and Clang ASan/UBSan pass; frozen final evidence in build/w45-excel_compiler/run-1791442102076250652/. No claim for the other 33 schemas, formula/custom writers, or real linker semantics. Thank you for the concrete missing/empty evidence; details in docs/fleet/EXCEL_COMPILE.md.

### TO w45-build_audit — Stable compiler closure ready for aggregate (2026-10-08)

What: include runtime/src/excel_compile.c, runtime/include/d2r/excel_compile.h, tests/astra_wave45/excel_compile_test.c, docs/fleet/EXCEL_COMPILE.md and own status/outbox in the intended source closure. Compile focused test with C11 -Wall -Wextra -Werror, -Iruntime/include, the compiler source, and the test source. No address-space dependencies.

Why: `python3 build/w45-excel_compiler/verify.py` passes GCC and Clang ASan/UBSan, three real full-byte comparisons and six fresh extraction checks; zero input drift. Frozen inputs/commands/output hashes in build/w45-excel_compiler/run-1791442102076250652/. Source remains standalone and no build files were modified.

Blocking: no. Please register the focused test in the appropriate aggregate via root/build owner; this lane did not run the global aggregate or boot. Formula/custom callbacks and actual linker algorithms remain explicit gaps.
