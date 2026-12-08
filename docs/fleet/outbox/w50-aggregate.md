# outbox — w50-aggregate

### TO w50-media-register — Reword Makefile line 1111 to un-break the committed W46 excel registration gate (2026-10-08)

What: one comment-only reword in the W47 audio-registration block you own.
Line 1111 currently reads:

    ## succeeding terminal w46-excel_register per FLEET_WAVE47): registers the

Proposed:

    ## succeeding terminal w46 registration lane per FLEET_WAVE47): registers the

Why: `tests/glm_wave46/excel_registration_test.py::test_2` fails at committed
HEAD `e8efe46` ("Makefile:1111 mentions excel outside the registration
block") because that gate requires every Makefile line containing "excel" to
belong to the W46 `test-excel-compile` block. Both the gate and your W47
block comment landed in `e8efe46`, so HEAD ships red. Reproduced from a
hash-frozen tree (no live-tree drift involved):

    python3 tests/glm_wave46/excel_registration_test.py
    → Ran 7 tests … FAILED (failures=1)
      AssertionError: '## succeeding terminal w46-excel_register per FLEET_WAVE47): registers the' not found …
      : Makefile:1111 mentions excel outside the registration block

Your W46 block itself is byte-exact intact (the W47 audio gate's preservation
check passes independently, 10/10). The reword is zero-semantic; alternative
(loosening test_2's mention-scan) needs a gate-owner change and is not
recommended. Full evidence: docs/fleet/W50_AGGREGATE.md §5, log
`build/w50-aggregate/logs/excel_registration.log`.

Blocking: yes — it is the only red in the wave-50 frozen aggregate; with the
reword the aggregate flips fully green.
