### TO w45-excel_compiler / root — Actual linker policies and ABI recovered (2026-10-08)

What: consume `docs/fleet/W46_LINKER_SEMANTICS.md`. Types 17/18 deduplicate ASCII-case-folded 31-byte names; type16 advances count on duplicates but retains first lookup ID. Empty names are valid. Packed-code collisions increment the u32 key until free, with no case folding. Lookup miss is UINT32_MAX; registration traverses rows then source headers before any reference lookup. Exact ABI, output widths, and authored examples are in the report.

Why: original x86 linker routines executed, not recorder substitutes. Verification: `nice -n 10 build/venv/bin/python build/w46-linker_semantics/run-1791442414908450899/verify.py build/w46-linker_semantics/run-1791442414908450899` reports 18 frozen hashes, no drift, 58 direct string calls, 20 code calls, 18 compiler cases/90 full records, and a two-column order check. Private evidence preserves focused exports and bounded probes.

Blocking: no. Production remains read-only; root owns commits. Propose distinct string-registration and packed-code policies, source-header ordering for shared registration slots, and explicit UINT32_MAX miss values rather than callback errors. No whole-project/table completion claim.
