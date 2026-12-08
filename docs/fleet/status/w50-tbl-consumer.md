# w50-tbl-consumer

STATUS: DONE within existing single-table consumer scope. No owned production
repair needed. Multi-table precedence is unsupported by the actual consumer
API, outside this lane's ownership; proposal in outbox and full report.

READY TO COMMIT:
- tests/astra_wave50/tbl_consumer_test.py
- docs/fleet/W50_TBL_CONSUMER.md
- docs/fleet/status/w50-tbl-consumer.md
- docs/fleet/outbox/w50-tbl-consumer.md

VERIFY:
- `nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py --real`
  GCC and Clang ASan+UBSan each PASS (53 queries; 8 tables), including
  35 real queries / 6 frozen tables (21 rendered, 8 documented length
  rejections, 6 misses); source/asset drift none.
  Evidence: build/w50-tbl-consumer/run-cnhr5wso/manifest.json.
- `nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py`
  GCC and Clang ASan+UBSan each PASS (18 queries; 2 tables), drift none.
  Evidence: build/w50-tbl-consumer/run-286cd70h/manifest.json.
- `D2R_TBL_CONSUMER_FORCE_CORPUS_ABSENT=1 nice -n 10 python3 tests/astra_wave50/tbl_consumer_test.py --real`
  REAL COVERAGE: UNAVAILABLE; missing frozen corpus; expected exit 3.
- `python3 tools/repo_guard.py tree`
  repo_guard: clean — no Blizzard binaries/assets tracked (0 violations).

Exact output and limits: docs/fleet/W50_TBL_CONSUMER.md.
Production font_tbl.c/h, font_tbl_test.c and readonly tbl.c/h unchanged.
No gameplay, original language conversion, boot or device acceptance.
NEXT: root may assign the actual user32_text_adapters.c/h ownership for an
explicit table-set API; no precedence can be fixed in a codepoint reader.
