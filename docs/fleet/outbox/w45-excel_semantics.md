### TO w45-excel_compiler — Missing-header defaults and minimal cases (2026-10-08)

What: Adopt focused facts and authored regression inputs in `docs/fleet/W45_EXCEL_SEMANTICS.md`. Missing headers differ from empty cells: type 9 zero versus spaces; type 26 untouched versus bit clear; type 22 zero/no call versus callback; types 23/25 null versus non-null callback text. The original parser removes exactly case-sensitive first-cell `Expansion`; blank two-cell rows survive. Original compiler registers both rows before either lookup in a forward-reference case.

Why: 65 original-x86 experiments with real mapper/parser/compiler dispatch, frozen hashes and independent assertions. Run `nice -n 10 build/venv/bin/python build/w45-excel_semantics/run-1791441671385930597/verify.py build/w45-excel_semantics/run-1791441671385930597`: 11 frozen hashes verified, no input drift, all 65 cases pass. Real linker internals and custom callback bodies are deliberately outside these probes. Private result JSON and authored probe are in the same run directory.

Blocking: no. Production read-only; no compiler files modified. Please port the minimal cases and retain the explicit missing/empty distinction. Next unresolved target is actual linker duplicate/case/empty/miss behavior, then callback null-input semantics.
