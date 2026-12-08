# w51-tbl-precedence
STATUS: DONE — explicit borrowed table-set API in actual consumer; compatibility preserved.
Ownership checked before edits: prior adapter/W50 owners terminal, no active collision.

READY TO COMMIT:
- runtime/src/user32_text_adapters.c
- runtime/include/d2r/user32_text_adapters.h
- tests/astra_wave51/tbl_precedence_test.py
- docs/fleet/W51_TBL_PRECEDENCE.md
- docs/fleet/status/w51-tbl-precedence.md
- docs/fleet/outbox/w51-tbl-precedence.md

VERIFY:
- nice -n 10 python3 tests/astra_wave51/tbl_precedence_test.py
  gcc/clang ASan+UBSan: PASS (144 queries; 8 table-presence combinations).
  Source closure drift none; build/w51-tbl-precedence/run-0_uvpjaf/manifest.json.
- nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py --real
  gcc/clang ASan+UBSan: PASS (53 queries; 8 tables); 35 real / 6 frozen tables.
  Drift none; build/w50-tbl-consumer/run-7j3irhs_/manifest.json.
- python3 tools/repo_guard.py tree
  repo_guard: clean — no Blizzard binaries/assets tracked (0 violations).

W50 driver unchanged. tbl/font_tbl unchanged. No git writes, nested agents,
schedules, game boots or aggregate builds. Exact evidence/limits in report.
PROPOSAL/NEXT: caller owner may adopt explicit APIs with already-opened
borrowed tables; no existing caller changes required and no boot activation.
