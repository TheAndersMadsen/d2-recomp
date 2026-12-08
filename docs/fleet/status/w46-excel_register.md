# w46-excel_register status

Task: register the completed w45-excel_compiler focused test as a Make lane;
verify gcc+clang; check failure propagation minimally; no aggregate run.

State: COMPLETE — READY TO COMMIT.

Verified (all commands run 2026-10-08, `nice -n 10`):

- `nice -n 10 make test-excel-compile` → rc=0,
  `synthetic: PASS (primitive widths, holes, defaults, link order, rejection, 2000 malformed inputs)`
- `nice -n 10 make test-excel-compile CC=clang` → rc=0, same PASS line
- `nice -n 10 make test-excel-compile-sanitize` (gcc) → rc=0, same PASS line
- `nice -n 10 make test-excel-compile-sanitize CC=clang` → rc=0, same PASS line
- `python3 tests/glm_wave46/excel_registration_test.py` → `Ran 7 tests ... OK`
  (structure, exact 2-file link set, asset-free default recipe, sanitizer
  twin flags, gcc+clang focused runs, stubbed-binary propagation probe:
  `make: *** [Makefile:1100: test-excel-compile] Error 3`)
- `python3 tools/repo_guard.py tree` → clean, 0 violations
- `git diff --check Makefile` → clean; `git diff --numstat Makefile` → 38 insertions, 0 deletions
- `make -n test / runtime / test-user32-cooperative-exit` parse OK (no existing target touched)
- `bash tools/check_all.sh --list | grep excel` → test-excel-compile, test-excel-compile-sanitize

READY TO COMMIT file list:

- Makefile (additive w46 block: `test-excel-compile` + `test-excel-compile-sanitize`)
- tests/glm_wave46/excel_registration_test.py (registration gate, stdlib only)
- docs/fleet/W46_EXCEL_REGISTRATION.md (lane report)

Orchestrator re-run commands: the four make lanes and the gate above.
Private frozen manifest: build/w46-excel_register/run-1791443066366415882/
(ignored; sha256 of the five closure inputs + probe logs).

Not done / out of scope: no aggregate run (w45-build_audit is the sole
aggregate owner); no asset-requiring target registered (5-arg private
TXT/reference mode stays manual per docs/fleet/EXCEL_COMPILE.md); no
production source edits.
