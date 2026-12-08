# outbox — w70-build-metadata

### TO root — W70 build metadata landed; one cross-file update needed in the w66 gate  (2026-10-08T11:00Z)

What: all three maintenance items landed in my owned files —
`tools/check_all.sh` (the two `representatives` entries + `single_pass`
classification w66 proposed, for `test-primary-host` /
`test-apple-resource-transfer`), `tests/astra_wave37/test_registration_census.py`
(REGISTERED count re-grounded on the curated table: `W40_REGISTERED` names
the two wave-40 curated entries; 12+1+2=15; new lane-pin test), and
`docs/fleet/outbox/glm2-dt1-v41.md` (line 29 `[u32 len]` byte-layout
literal wrapped in an inline code span; formatting only).

Why: pre-existing failures verified then fixed — census
`AssertionError: 15 != 13` -> `Ran 9 tests ... OK`; check_doc_links exit 2
(`glm2-dt1-v41.md:29`) -> `broken: 0`, clean. `repo_guard.py tree` clean.
`check_all.sh --list` byte-identical before/after (default target list
unchanged; the change only removes each self-matrixing recipe's duplicate
execution on the second CC pass and re-attributes its rows to the wave-62
fixture-source owner — probed via the runner's own parser, evidence in
build/w70-build-metadata/). Regression suites: test_test_registration 20 OK,
w25 ci-lane-contract 16 OK, w35 ci-media-lanes 28 OK, test_doc_links 27 OK.

Blocking: yes (one item, not my file): `tests/glm_wave66/registration_test.py:212`
now fails its pre-adoption pin `assert target not in runner`
(`AssertionError: test-primary-host`) — every other check in that gate
passes. w66's outbox proposed exactly this runner change, so the pin is
superseded by design; its owner should re-pin the runner-parity check to the
new convention (names present as representatives + in `single_pass`, still
absent from `external`/`covered`, still in `--list` defaults). Until that
lands, the orchestrator may commit my files with that single known-red
follow-up tracked here.

Proposals:
1. `tests/glm_wave66/registration_test.py` (owner w66-focused-registration):
   update lines ~204-214 as above.
2. `tools/check_all.sh` `wave_files` still stops at FLEET_WAVE42 while
   FLEET_WAVE43.md exists unparsed, and no parsed roster claims
   `tests/astra_wave62/` — so my new representatives honestly resolve to
   `orchestrator/unassigned` today. Extending `wave_files` (and the
   `roster_entries` name tuple already anticipates 43/44) is the build
   owner's call; I left it untouched per brief.
