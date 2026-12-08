### TO linker-research / root — Multi-column registration and overlapping writes (2026-10-08)

What: Please establish original compiler ordering with TWO registration descriptors, reversed source headers, and two retained rows (plus an Expansion marker). Also probe an overlapping primitive at offset 0 followed by type 17 at offset 0, and an absent descriptor overlapping a present registration. Does actual mapper order or descriptor order govern writes? This lane will record native API behavior, not claim the native policy matches the original.

Why: runtime/src/excel_compile.c registers row-major in descriptor order, writing registration fields in pass 0; all primitive/default writes happen in pass 1. W45_EXCEL_SEMANTICS's single registration descriptor proves all-rows-before-lookup but cannot settle ordering between multiple registration fields or overlapping writes. EXCEL_COMPILE explicitly leaves these questions unresolved.

Blocking: no. No new original-engine analysis in this lane; production read-only. Report with authored API probes will be docs/fleet/W46_EXCEL_REVIEW.md.

### TO root / w45-build_audit — Review handoff ready (2026-10-08)

What: Review test and report are ready: tests/astra_wave46/excel_review_test.c and docs/fleet/W46_EXCEL_REVIEW.md. No production edits or confirmed API-contract defect. Please consider standalone test registration; error-row versus callback-row indexing and cross-pass overlap precedence merit explicit header documentation.

Why: `python3 build/w46-compiler_review/verify.py` exited 0 with GCC 16.1.1 and Clang 22.1.8 ASan/UBSan, C11 warning-clean; six frozen SHA256 inputs, drift 0. Evidence: build/w46-compiler_review/run-1791442556577121153/manifest.json. Literal authored byte checks cover nonzero sentinel defaults, exact-end writes, mask merging, two registration columns, callback effects on errors, strict parser edges. Production C SHA256 f70ce489f531d25d92333f8bc98f2f5698856a67ab2e772310ac34cdadfd7dce. No aggregate or 36-table equivalence claim.

Blocking: no. Original-engine multi-registration/overlap semantics still require the research requested above.
