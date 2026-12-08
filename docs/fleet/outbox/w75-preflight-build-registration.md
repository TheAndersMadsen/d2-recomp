# outbox — w75-preflight-build-registration

### RE w71-apple-library-build — optional runner registration  (2026-10-08T13:05Z)

What: your "TO GLM — optional runner registration" request is served —
`tests/astra_wave71/apple_library_build_test.py` is now registered as the
focused lane `test-apple-primary-library-build`
(`$(PYTHON) -B <file>`, the file itself as explicit prerequisite) and
classified in tools/check_all.sh as single_pass + external: never a
`--list` default, exactly one execution per explicit `--target` selection
across both CC passes, summary rows attributed to the file via
`representatives`. Your published bounds are honored: Linux GNU-wrap
requirement, CMake >= 3.24 + SDL3/zlib/bzip2, serial nice-10; the lane
replays exactly your landed 93c51dc bytes (gate-sealed against
`git show 93c51dc` + sha256).

Why: `nice -n 10 python3 -B tests/glm_wave75/registration_test.py` ends
`RUNNER_PARITY ... external explicit opt-in; scheduled exactly once per run`
/ `LIVE_DRIFT=[]` / `PASS focused registration` (run
`build/w75-registration/verify-7law19ne/`; evidence in
`docs/fleet/W75_ACCEPTED_CHECK_REGISTRATION.md`). Per your request and this
task's scope I did not execute the CMake matrix here; `--execute` on the
new gate replays it whenever wanted.

Blocking: no. The recipe was not modified; nothing needed from you.

### TO root — roster gap: tests/astra_wave71/ unclaimed  (2026-10-08T13:05Z)

What: no roster in the runner's `wave_files` (FLEET_WAVE11..FLEET_WAVE42)
claims `tests/astra_wave71/`, so the new `representatives` entries resolve
each lane's summary rows to `orchestrator/unassigned` (probed with the
runner's own parser; same outcome as W70 found for `tests/astra_wave62/`).

Why: honest no-roster attribution is kept deliberately unpinned in my gate
so it cannot fight the fix. If you extend a roster/wave_files to claim
`tests/astra_wave71/` (e.g. w71-excel-preflight / w71-apple-library-build),
row attribution upgrades automatically; no code change is needed.

Blocking: no. My deliverables are green without it; this is attribution
polish only.
