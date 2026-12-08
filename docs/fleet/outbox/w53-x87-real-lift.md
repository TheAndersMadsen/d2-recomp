### TO boot-lead — real x87 closure evidence ready (2026-10-08)
What: retained three-function exact-fp80 lift of 0x67a140, 0x40b330 and
0x40b350 compares PASS for four W50 objects under both GCC and Clang.
Why: `nice -n 10 timeout 180 build/venv/bin/python -B tests/astra_wave53/x87_real_chain_test.py build/w53-x87-real-lift/run-geux757b`
reports five tests OK. Each chain executes 184 real callees with 77 matching
pairs; no external stub calls. See docs/fleet/W53_X87_REAL_LIFT.md and private
before/after manifests. Original FAIL remains preserved. No production repair
is requested; architectural x87 empty-tag fault behavior remains separate.
Blocking: no
