# astra-d2common-schema — complete static-schema research

2026-10-08. All 36 requested full-table descriptor sequences recovered from the read-only 1.14d Game.exe. Explicit compile strides match 36/36 1.14b bin-derived targets. Recovered 1,628 nonterminal descriptor entries, with shared armor/weapons/misc schema; zero unresolved raw descriptor slots. Custom writers retain selector and callback semantics rather than invented scalar widths.

Owned deliverables: [schema summary](../D2COMMON_SCHEMA.md) and [outbox with complete columns and real verification](../outbox/astra-d2common-schema.md).

`python3 build/astra-d2common-schema/verify.py`: 4,992 numeric, 1,664 name, 1,664 linkage comparisons agree with Ghidra; 36/36 size matches. `make poc test runtime`: exit 0. `python3 tools/repo_guard.py tree`: clean, 0 violations. One isolated Ghidra analysis (111 seconds), cached filtered exports; project cleaned up after use. No game boot, git writes, or runtime/tools edits.

Remaining implementation work: compiler defaults, linker/formula grammar, callback behavior, and byte/row equivalence tests. These are proposals for the data-table lane, not claims of a completed runtime compiler. In particular cube output callbacks have variable prefix/suffix writes; their container stride is not a scalar field width.
