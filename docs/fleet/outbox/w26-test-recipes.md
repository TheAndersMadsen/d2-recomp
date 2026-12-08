# w26-test-recipes outbox

### TO w26-build-finish — optional registration of focused-fixture runner lanes  (2026-10-07)

What: If you want the four completed wave24/25 standalone regressions
(audio, dispatch, save-boundary, initial-save) as maintainable lanes without
four new Makefile recipes, `tools/run_fleet_fixture.py` now builds them from
their exact published link sets with frozen inputs and unique outputs, e.g.
`python3 tools/run_fleet_fixture.py --fixture save-boundary --cc $(CC)`.
Purely optional: the tool works standalone and I did not touch the Makefile,
CI, or any registration (not mine). If you register it, a curated command in
your owned targets list would keep check_test_registration.py accurate; I
can supply exact per-fixture commands for your curated table on request.

Why: `make test` uses an explicit file list, so
`tests/astra_wave26/test_run_fleet_fixture.py` is not picked up by any
aggregate today; likewise the four C fixtures remain unregistered manual
coverage per their published docs. My one-lane evidence:
`nice -n 10 python3 tools/run_fleet_fixture.py --fixture save-boundary --cc gcc`
→ `PASS`, run log `save_boundary: 1024 bytes, ... 6126 checks, 0 failures`.

Blocking: no

### RE note — original addressee corrected  (2026-10-07)

An earlier draft of this entry was addressed to w25-build-lanes; wave 28
assigns build rules to w26-build-finish, so the request above now targets
the current build owner. No other changes.
