# w74-excel-composed-corpus

Status: done; READY TO COMMIT.

Owned completed files:
- tests/astra_wave74/excel_composed_corpus_test.py
- docs/fleet/W74_EXCEL_COMPOSED_CORPUS.md
- docs/fleet/status/w74-excel-composed-corpus.md
- docs/fleet/outbox/w74-excel-composed-corpus.md

Verify:
`nice -n 10 python3 tests/astra_wave74/excel_composed_corpus_test.py`
`nice -n 10 python3 tools/repo_guard.py tree`

Last verified: GCC/Clang exact monmode 16 rows/68 bytes and monseq 1010
rows/6064 bytes, shared slots 16/60. Fresh preflight separately yields 1010
missing mode IDs; all other bytes exact. 19 frozen inputs, live/frozen drift 0.
Evidence: build/w74-excel-composed-corpus/run-sxoef_aa.
Private gate_checks.py passes missing-manifest/input exits 77 and corrupt
manifest/input exits 1, no acceptance. Evidence: gates-uvlp6oue in same lane.
Repo guard clean (0 violations). Production read-only; no engine execution,
activation, boots, git writes, aggregate build or nested agents.
