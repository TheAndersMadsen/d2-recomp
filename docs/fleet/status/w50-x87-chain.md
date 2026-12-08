# w50-x87-chain

STATUS: partial — original chain validated for four concrete objects; full
real-callee lifted chain unavailable without a new lift, prohibited this lane.
Original 0x67a140 FAIL and liveness rows preserved.

Last verified: four original runs, each 184 real callee calls / 77 output
pairs / balanced stack and x87 tags. Retained constant-1 lift passes its model
but differs from the real chain in all 77 pairs (1052 versus 184 calls).
Three authored regression tests pass. Empty-tag stale-slot observation recorded,
not accepted as architectural behavior. No compilation, boots or broad gates.

READY TO COMMIT (research/test closure only):
- docs/fleet/W50_X87_CHAIN.md
- tests/astra_wave50/x87_chain_test.py
- docs/fleet/status/w50-x87-chain.md
- docs/fleet/outbox/w50-x87-chain.md

Verify:
```
nice -n 10 build/venv/bin/python -B tests/astra_wave50/x87_chain_test.py
# Ran 3 tests in 0.002s; OK; inputs_stable=True
python3 -B build/w50-x87-chain/verify.py
# PASS: 4 original chains, 184 real calls each, 77 pairs, balanced stack/tags
# PASS: retained model comparator pass; all 77 pairs differ from real chain
# PASS: frozen input hashes unchanged; original FAIL preserved
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Private evidence retained under build/w50-x87-chain; no game-derived code/data
in the commit closure. See report for producer commands and failed setup/budget
attempts. Proposals to root/fp80 owners are in this lane's outbox.
