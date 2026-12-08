# W56 Excel parsed input — READY TO COMMIT

STATUS: done for bounded bridge only; no runtime activation.

Owned complete files:
- runtime/include/d2r/excel_parsed_input.h
- runtime/src/excel_parsed_input.c
- tests/astra_wave56/excel_parsed_input_test.c
- tests/astra_wave56/recipe.py
- docs/fleet/W56_EXCEL_PARSED_INPUT.md
- docs/fleet/status/w56-excel-parsed-input.md
- docs/fleet/outbox/w56-excel-parsed-input.md

Private outputs: build/w56-excel-parsed-input/ (ignored only).
Recovery evidence: run-nzr9r_ek. Frozen retained replay: run-vmj4_tu9.

Verify:
```sh
nice -n 10 python3 tests/astra_wave56/recipe.py --parsed-run build/w56-excel-parsed-input/run-nzr9r_ek
python3 tools/repo_guard.py tree
```
If captures are unavailable, omit --parsed-run to recover only the real pair
and one authored Expansion fixture using the retained bounded parser harness.
Recipe requires the sealed W50 inputs and existing build/venv Python for recovery.

Latest results (all exit 0): GCC, GCC ASan+UBSan, Clang, Clang ASan+UBSan;
authored positive/negative bounds, unterminated, overflow, order, missing/empty,
filtering and clean-failure cases passed. Real parsed monmode 16 rows/68 bytes,
monseq 1010 rows/6064 bytes: zero differing bytes. Host linker counts 16/60.
Original-parser authored Expansion case: two removed, two survivors preserved.
18 frozen inputs; drift 0. repo_guard clean, 0 violations.

See W56_EXCEL_PARSED_INPUT.md for exact output, limits and SHA256 closure.
Compiler/runtime/lifter/build/Apple sources unchanged. No aggregate, git writes,
nested agents, broad exports, rebuild, boot or scheduler. No guest callback ABI,
index equivalence, loader cleanup or runtime activation claim.
