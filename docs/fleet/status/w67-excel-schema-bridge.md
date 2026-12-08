Task: standalone checked five-u32 guest schema bridge. STATUS: done.
READY TO COMMIT:
- runtime/include/d2r/excel_schema_input.h
- runtime/src/excel_schema_input.c
- tests/astra_wave67/schema_input_test.c
- tests/astra_wave67/recipe.py
- docs/fleet/W67_EXCEL_SCHEMA_BRIDGE.md
- docs/fleet/status/w67-excel-schema-bridge.md
- docs/fleet/outbox/w67-excel-schema-bridge.md

Verify commands:
  nice -n 10 python3 tests/astra_wave67/recipe.py
  python3 tools/repo_guard.py tree
Last result:
  PASS: GCC/Clang and both ASan+UBSan runs; authored only
  FROZEN: 12 inputs; live drift 0; frozen drift 0
  repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
Evidence: build/w67-excel-schema-bridge/run-mznwn6_s/
Manifest SHA256: 5769b5bdf0707b45faa160a7d7cafd7f25e7dd8bdcf32ee7dd0980ae292e221f

Owned host copies, bounded names/descriptors/bytes, checked span arithmetic,
strict documented terminator, allocation-failure cleanup, opaque fifth operand.
Existing compiler retains supported-type and field-width policy; positive
numeric schema compiled to authored expected bytes. No runtime/Makefile edits,
activation, callback bridge or original-engine/general-loader acceptance claim.
No aggregate builds, game boots, binary/export inspection, git writes or agents.
