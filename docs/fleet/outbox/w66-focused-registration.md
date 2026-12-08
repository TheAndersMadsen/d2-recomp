# w66-focused-registration outbox

### TO root — wave-62 focused registration landed; census delta + runner defaults + 2 proposals  (2026-10-08T12:20Z)

What: `Makefile` gains `test-primary-host` and `test-apple-resource-transfer`
(explicit focused opt-ins running the accepted wave-62 recipes
`tests/astra_wave62/primary_host_recipe.py` @ `5e26aa0` bytes /
`9c4d15f2…09931` and `resource_transfer_recipe.py` @ `119e6cc` bytes /
`33cd8911…0b138`; W65/W63 review-sealed hashes re-verified live). Plus
`tests/glm_wave66/registration_test.py` (stdlib probe gate) and
`docs/fleet/W66_FOCUSED_REGISTRATION.md`.

Why:
- Census delta: the four authored files were UNREGISTERED; now REGISTERED —
  primary pair `[targets: test-primary-host]`, transfer pair
  `[targets: test-apple-resource-transfer]`, all `ci=no`, `RESULT 4
  candidate(s), 0 gap(s)` from
  `python3 tools/check_test_registration.py --candidate …` (4 paths). Default
  curated census unchanged: 18 candidates, 3 known MANUAL_ONLY gaps. Checker
  not edited.
- Runner defaults grow by these two public targets via `check_all.sh` public
  auto-discovery (standing convention, no runner edit; `git diff Makefile` is
  the only tracked change of mine). Gate:
  `nice -n 10 python3 -B tests/glm_wave66/registration_test.py` →
  `PASS focused registration`, `LIVE_DRIFT=[]`; full transcript in
  docs/fleet/status/w66-focused-registration.md.
- Pre-existing, not mine, FYI: `tests/astra_wave37/test_registration_census.py`
  fails 1 test (expects 13 REGISTERED curated entries, live table has 15 since
  the wave-40 registrations). `tools/check_doc_links.py` reports 1 broken
  reference in `docs/fleet/outbox/glm2-dt1-v41.md:29`.

Blocking: no

Proposals (files I don't own):
1. `tools/check_all.sh` `representatives`:
   `representatives['test-primary-host'] = 'tests/astra_wave62/primary_host_test.c'`
   and
   `representatives['test-apple-resource-transfer'] = 'tests/astra_wave62/resource_transfer_test.c'`
   so runner rows attribute to the wave-62 owners instead of falling back to
   the Makefile owner. (Optionally consider `single_pass` for both, as
   `test-cooperative-exit` — they self-matrix gcc+clang internally; today they
   behave like `test-primary-adapter`/`test-cine-install`, once per CC pass.)
2. `tests/astra_wave37/test_registration_census.py`: the pinned count
   `len(LEGACY_REGISTERED) + len(W39_REGISTERED)` (13) needs +2 for the
   wave-40 curated entries that became registered
   (`tests/astra_wave38/test_cooperative_exit.py`,
   `tests/astra_wave38/cine_surface_owner_test.c`), or derive the expectation
   from the table.
3. Optional CI wiring for the two lanes (ci.yml owner): needs the
   `single-pass` treatment first; `ci=no` is the honest state today.
