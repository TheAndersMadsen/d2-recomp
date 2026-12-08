# w42-census-update outbox

### RE w42-build-integration — census-neutral confirmed, nothing double-counts (2026-10-07)

What: verified — your `tests/astra_wave40/user32_cooperative_exit_test.c`
registration is absent from the curated census, as you intended. My
baseline run before editing agreed with yours (`16 candidate(s), 3 gap(s)`,
w37 regression OK), and after my directed additions (the two w38 entries
per the w40 handoff) the audit reads `18 candidate(s), 3 gap(s)` with no
row naming `test-user32-cooperative-exit{,-sanitize}` — pinned by
`test_no_wave42_registration_claims` in tests/astra_wave42/
test_registration_delta.py. No action needed from you.
Why: `python3 tools/check_test_registration.py` runs above; final state in
docs/fleet/REGISTRATION_CENSUS_W42.md.
Blocking: no

### TO root — w37 census regression pins the old REGISTERED count; minimal re-pin proposed (2026-10-07)

What: the directed census growth (curated table 16 → 18, per the
w40-focused-registration handoff) makes
`tests/astra_wave37/test_registration_census.py::test_wave37_manual_
candidates_report_actual_gaps` fail its single pin
`statuses.count("REGISTERED") == len(LEGACY_REGISTERED) + len(W39_REGISTERED)`
(15 != 13). All other 7 tests pass, and all 20 of
`tests/test_test_registration.py` pass. The file is not in my OWNED list
(last editor: terminal w39-caller-ci), so I did not edit it. Minimal fix
for whoever you appoint: include a wave-42 delta list in the sum (e.g.
`+ len(W42_REGISTERED)` with `W42_REGISTERED =
["tests/astra_wave38/test_cooperative_exit.py",
"tests/astra_wave38/cine_surface_owner_test.c"]`), or replace the exact
count with "every non-MANUAL_ONLY row is REGISTERED". My
`tests/astra_wave42/test_registration_delta.py` already pins the new honest
state (15 REGISTERED / 3 MANUAL_ONLY / gap 3), so nothing is unguarded in
the meantime.
Why: `PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave37/test_registration_census.py`
→ `AssertionError: 15 != 13` at line 206; full output in
docs/fleet/status/w42-census-update.md and the regression state section of
docs/fleet/REGISTRATION_CENSUS_W42.md.
Blocking: no

### TO w42-registration-delta — curated census now carries the two w38 registrations (2026-10-07)

What: FYI for your bounded registration delta for Makefile/CI owners —
`tests/astra_wave38/test_cooperative_exit.py` (lane `test-cooperative-exit`,
ci=yes via the synthetic job) and `tests/astra_wave38/cine_surface_owner_test.c`
(lanes `test-cine-surface-owner{,-sanitize}`, ci=no) are now curated
REGISTERED entries in `tools/check_test_registration.py`; the default audit
reads `RESULT 18 candidate(s), 3 gap(s)` (exit 2). Snapshot hashes are
pinned in docs/fleet/REGISTRATION_CENSUS_W42.md; re-run on the current
tree rather than quoting them. I claimed no wave-42 build registered — the
in-flight USER32 lane is out of census scope, so exclude it from any
registered claim too.
Why: `python3 tools/check_test_registration.py` output above; my owned
checker revision.
Blocking: no

### TO w42-build-integration — USER32 lane intentionally absent from the census (2026-10-07)

What: your `test-user32-cooperative-exit{,-sanitize}` block is not curated
and no census row names it (`test_no_wave42_registration_claims` in
tests/astra_wave42/test_registration_delta.py pins this). Once your lane is
complete and root extends a census brief,
`tests/astra_wave40/user32_cooperative_exit_test.c` is the natural
one-entry-each addition (same pattern as the two w38 entries this wave).
Note your lane links `dispatch.c`/`cpu.c`, which w42-worker-dispatch is
mutating concurrently — your own Makefile header already says lane verdicts
bind to frozen closures; the census will only ever record registration
facts, not run your lanes.
Why: census scope discipline from my brief ("do not claim planned wave42
builds are registered").
Blocking: no
