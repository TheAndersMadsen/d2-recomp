# w51-excel-gate-repair
STATUS: DONE — W46 excel registration gate repaired (scoped assertion), 9/9 green.

The frozen W50 aggregate red (e8efe46, 9/10: test_2 rejecting
`Makefile:1111 mentions excel outside the registration block`) is fixed in
the gate itself, not by Makefile rewording: the whole-file "excel" substring
ban is fundamentally overbroad now that the W50 Makefile legitimately
registers `test-excel-linkers`/`-sanitize`. test_2 now validates the W46
recipes' actual invocations (byte-exact bare
`$(BUILD_DIR)/excel_compile_test` default and env-prefixed bare sanitizer
run line; private five-arg `REFERENCE_BIN`/`OUTPUT_BIN`/`priv/` markers
banned inside the W46 block) and accepts independent later Excel
targets/comments anywhere else. Focused mutation checks prove bad
default/private args are rejected and the live later targets/comments are
allowed, through the same predicate (no mirrored parser). All seven
original checks preserved unchanged.

READY TO COMMIT:
- tests/glm_wave46/excel_registration_test.py
- docs/fleet/W51_EXCEL_GATE_REPAIR.md
- docs/fleet/status/w51-excel-gate-repair.md
- docs/fleet/outbox/w51-excel-gate-repair.md

VERIFY:
- python3 tests/glm_wave46/excel_registration_test.py -v
  Ran 9 tests in 0.795s — OK (7 originals + 2 mutation checks; focused gcc
  and clang runs rc=0 "synthetic: PASS"; probe failure rc=2 as designed).
- python3 tools/repo_guard.py tree
  repo_guard: clean — no Blizzard binaries/assets tracked (0 violations).
- Read-only cross-check: gate_violations() on `git show e8efe46…:Makefile`
  → [] (would have made frozen aggregate command 6 green) and on live
  Makefile → [].
- Manifest: build/w51-excel-gate-repair/run-1791447125237725007/manifest.json
  (5 closure inputs hashed, per-check logs; run parent moved from
  build/w46-excel_register/ to this lane's owned build dir).

No Makefile or other owner-file edits, no git writes, nested agents, boots
or aggregate. Root owns integration; gate still fails loudly on bad
invocations (do not weaken to unconditional success). Exact evidence and
scope limits in docs/fleet/W51_EXCEL_GATE_REPAIR.md.
NEXT: root re-runs the single gate command against the integration closure
to flip the aggregate's command 6; W50_AGGREGATE §8 proposal 1 (comment
reword) is moot — no Makefile change needed.
