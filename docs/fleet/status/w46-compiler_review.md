Task: Independent read-only Excel compiler review. Scoped deliverable ready; original-engine overlap/linker equivalence unresolved. No confirmed API-contract defect found in examined cases.

READY TO COMMIT (root only):
- tests/astra_wave46/excel_review_test.c
- docs/fleet/W46_EXCEL_REVIEW.md
- docs/fleet/status/w46-compiler_review.md
- docs/fleet/outbox/w46-compiler_review.md

VERIFY:
`python3 build/w46-compiler_review/verify.py`
GCC 16.1.1 and Clang 22.1.8 ASan/UBSan: all authored API review assertions passed; 6 frozen SHA256 inputs; input drift 0. Serial nice10 compilers. Evidence: build/w46-compiler_review/run-1791442556577121153/manifest.json.
`python3 tools/repo_guard.py tree`: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
`git diff --check`: exit 0, no output.

Scope: typed missing defaults against nonzero sentinels, exact-end string/bit writes, overlapping registration/primitive/default precedence, multi-column registration order and row filtering, error side effects/indexing, parser restrictions. Existing W45 root evidence was not rerun. No production changes, global aggregate, boot, installs, nested agents, schedules, or git writes. Tests do not prove 36-table equivalence or completion. Outbox requests original-engine ordering evidence and proposes header clarification/build registration to root.
