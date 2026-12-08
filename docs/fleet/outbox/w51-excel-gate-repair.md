### TO root — excel gate repaired; aggregate proposal 1 moot (2026-10-08)
What: tests/glm_wave46/excel_registration_test.py test_2 repaired in the
gate (sole owned source change). No Makefile edit requested — W50_AGGREGATE
§8 proposal 1 (reword Makefile:1111 comment) is moot and should NOT be
applied: the live Makefile legitimately registers test-excel-linkers, so
any whole-file "excel" substring ban stays broken regardless of comment
wording.
Why: frozen W50 aggregate red (e8efe46, 9/10, command 6) was test_2
rejecting that very comment; the repaired scoped predicate returns [] on
both `git show e8efe46…:Makefile` and the live Makefile, while mutation
checks prove private TXT/reference args on the W46 default/sanitizer
recipes are still rejected. Gate: 9/9 OK (7 originals + 2 focused mutation
checks); repo_guard clean.
Evidence: docs/fleet/W51_EXCEL_GATE_REPAIR.md;
build/w51-excel-gate-repair/run-1791447125237725007/manifest.json.
Blocking: no. Root owns integration/aggregate; single verify command is
`python3 tests/glm_wave46/excel_registration_test.py -v`.
