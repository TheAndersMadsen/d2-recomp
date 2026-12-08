# w47-difftest-x87

STATUS: done, bounded contract deliverable. READY TO COMMIT (preserve inherited
edits in these shared files). No canonical FAIL promotion.

Exact files:
- tools/recomp/difftest/emu.py
- tools/recomp/difftest/harness.c
- tools/recomp/difftest/run.py
- tests/astra_wave47/difftest_x87_test.py
- docs/fleet/W47_DIFFTEST_X87.md
- docs/fleet/status/w47-difftest-x87.md
- docs/fleet/outbox/w47-difftest-x87.md

Verification: `nice -n 10 build/venv/bin/python -B build/w47-difftest-x87/verify.py`
passed all 53 inherited + 5 new tests; GCC and Clang -Werror compile clean.
Frozen logs and hashes retained. `python3 -B build/w47-difftest-x87/drift.py`
confirms owned sources and actual verification dependencies unchanged;
unrelated Excel/TBL source/header drift is recorded. Comparator unchanged.
Repo guard clean; owned source diff whitespace clean.

Bounded target: cleanup-only FAIL (0/1/3 limit); explicit modeled x87 constant
1 + cleanup PASS (0/1/3 returned; 2 matching fault). Inputs stable in both
reports. Original uncontracted FAIL preserved and hashed. No real callee
computation claim. See W47_DIFFTEST_X87 for exact commands, limits, private
reports, setup failures and next owner proposals.

For live-source recheck:
`nice -n 10 build/venv/bin/python -B tests/astra_wave47/difftest_x87_test.py -v`
Use a fresh private frozen tree for target reproduction; do not overwrite the
retained target reports. Full lifted tag tracking remains unverified.
