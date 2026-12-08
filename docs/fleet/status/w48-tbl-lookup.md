# w48-tbl-lookup

Task complete: recovered production TBL lookup, preserved legacy #N API,
frozen-six-table actual C verification. No gameplay claim.

READY TO COMMIT (only these owned files):
- runtime/src/tbl.c
- runtime/include/d2r/tbl.h
- runtime/src/tbl_test.c
- tests/glm_wave45/tbl_real_test.py (inherited untracked file, updated)
- tests/glm_wave2/tbl_real_verify_test.py
- docs/fleet/W48_TBL_LOOKUP.md
- docs/fleet/status/w48-tbl-lookup.md
- docs/fleet/outbox/w48-tbl-lookup.md

Re-run: `nice -n 10 python3 build/w48-tbl-lookup/verify.py`.
Private driver compiles C11 -Wall -Wextra -Werror -pedantic with GCC/Clang,
normal, ASan+UBSan and unsigned-char configurations, serial nice 10 with
unique outputs; then runs tracked W45 normal/sanitized, wave2 and guard.

Last verified: build/w48-tbl-lookup/verify-qmm3g50p/manifest.json.
All 12 compile/unit steps PASS; runtime tbl PASS (620 checks) each.
W45 normal and sanitized: 25 tests OK each, actual C named lookup
24238/24238 per GCC/Clang build, all five patch stored-hash exceptions.
Wave2: 9 tests OK. Five source/test hashes unchanged; six real-table hashes
unchanged. Repo guard clean (0 violations).

Direct tracked entrypoints and exact output in W48_TBL_LOOKUP.md.
No aggregate/boot/git writes. Portable owner notified; root should run
aggregate integration checks and update current format/roadmap claims.
