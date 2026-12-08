# w53-x87-real-lift

Task complete: bounded real three-body exact-fp80 closure, retained exports
only. GCC and Clang each PASS all four grounded W50 objects with unchanged
comparator; 184 real callee entries and 77 matching coordinate pairs each.
Historical original FAIL preserved. No production repair or promotion.

READY TO COMMIT (authored files only):
- docs/fleet/W53_X87_REAL_LIFT.md
- docs/fleet/status/w53-x87-real-lift.md
- docs/fleet/outbox/w53-x87-real-lift.md
- tests/astra_wave53/x87_real_chain_test.py

Verify:
```
nice -n 10 timeout 180 build/venv/bin/python -B tests/astra_wave53/x87_real_chain_test.py build/w53-x87-real-lift/run-geux757b
# Ran 5 tests in 0.331s; OK
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Private before/after and artifact manifests are under build/w53-x87-real-lift.
Final successful run: run-geux757b. Private artifacts about 58 MiB.
Unicorn empty-tag fault limitation remains independent; lifted tag equivalence
is not certified by this comparator. No changes outside lane ownership.
