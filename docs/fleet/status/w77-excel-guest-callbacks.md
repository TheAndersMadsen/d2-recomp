# W77 Excel guest callbacks

DONE for standalone authored scope; UNINSTALLED, awaiting root review.

Implemented explicit-config three-operation d2r_excel_callbacks bridge through
actual d2r_call_guest_ex. Per-call live slot reads, bounded borrowed scratch,
complete register restoration, shared cooperative stop, sticky non-replay errors,
reentry poison. No guest object ownership or hardcoded image defaults.
Read final W76 static binding report; its facts appear only in documentation.

READY TO COMMIT (exact owned files):
- runtime/include/d2r/excel_guest_callbacks.h
- runtime/src/excel_guest_callbacks.c
- tests/astra_wave77/excel_guest_callbacks_test.c
- tests/astra_wave77/excel_guest_callbacks_recipe.py
- docs/fleet/W77_EXCEL_GUEST_CALLBACKS.md
- docs/fleet/status/w77-excel-guest-callbacks.md
- docs/fleet/outbox/w77-excel-guest-callbacks.md

Verify from repository root:
```sh
nice -n 10 python3 tests/astra_wave77/excel_guest_callbacks_recipe.py
nice -n 10 python3 tools/repo_guard.py tree
```
Both exit 0. GCC, GCC ASan+UBSan, Clang, Clang ASan+UBSan each report:
`PASS: W77 authored guest callback bridge (UNINSTALLED)`.
`FROZEN: 17 inputs; live drift 0; frozen drift 0`.
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Final evidence: build/w77-excel-guest-callbacks/run-g2evoomu
Input manifest SHA256:
b7f954f577606005c60dd656a6fda1ddfbf9f160f67eec9d69f2b1b0e8111721
Evidence manifest SHA256:
2869b665891c7f9d7d6caa744bd873e8f6de76f8db2b0a9fea4365b533086eeb

Integration limits: validated image/ABIs/slots and certified closure required;
ordinary-return/cooperative-stop only; no returning/nonlocal trap recovery,
cancellation or pthread_exit. Dispatcher restores ESP before exposing outcome,
so callee cleanup remains an upstream ABI audit. Full schema/origin/preflight,
exclusive scratch, guest object liveness/backing stores and teardown remain
upstream obligations. No original game execution, dynamic equivalence, image
activation, worker/join/terminal-arena settlement or aggregate build claim.
