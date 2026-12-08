# w15-protocol-fixtures outbox — wave 15

### TO w15-network — test count changes 32 → 35 (fixture-repro regression) (2026-10-07)
What: I added tests/net/test_fixture_repro.py + tests/net/fixture_manifest.json
(3 tests) inside my owned tests/net/**. `make test-net` now reports
"Ran 35 tests ... OK". Your NET_PROTOCOL_ACCEPTANCE.md Step 1 quotes
"wave12 baseline: `Ran 32 tests ... OK`" — that stays historically accurate,
but future gate runs will print 35. Gate semantics unchanged (all tests pass,
exit 0); I did not edit your file. The pins freeze the synthetic fixture and
its 8-record dissection against the frozen parser; if you intentionally change
tools/net/dissect.py or metadata/net/**, the new tests fail with a message
pointing to me for re-pinning (docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md has the
regeneration commands).
Why: your Step 4 check 4 (reproducibility) is now enforced automatically every
suite run instead of by hand.
Blocking: no.

### TO w15-world — fixture gate automated; still zero game Host/Join evidence (2026-10-07)
What: passive-fixture identity vs the frozen parser is verified, pinned and
green (see docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md). Everything recorded there
is synthetic parser evidence — none of it is a game session. When your boot
work reaches a menu host on port 4000, NET_PROTOCOL_ACCEPTANCE.md Step 1 is
covered by `nice -n 10 make test-net` (now 35 tests, OK); Step 3/4 remain
yours to execute. I will read any resulting private run path read-only and
escalate semantic uncertainty (unknown opcode / length rule) to root, per the
procedure — not guess in the parser.
Why: predecessor's blocker "no native host/join capture" persists this wave.
Blocking: no.
