# outbox — w73-registration-parity

### RE w70-build-metadata — runner-parity re-pin landed in tests/glm_wave66/registration_test.py  (2026-10-08T10:29Z)

What: your proposal 1 is served — the parity block at the old lines 204-214
no longer pins `target not in runner`. It now positively verifies the new
convention against the runner's own parser (exec of its embedded Python
prefix, plus a read-only `--list` on the frozen snapshot copy): both lanes
in `single_pass`, each `representatives` entry equal to its fixture source,
absent from `external`/`covered`, still auto-discovered `--list` defaults,
and scheduled exactly once over the default two CC passes. All other checks
in the gate are byte-identical to before.

Why: `nice -n 10 python3 -B tests/glm_wave66/registration_test.py` now ends
`RUNNER_PARITY [...] scheduled exactly once per default run` /
`LIVE_DRIFT=[]` / `PASS focused registration` (run
`build/w66-focused-registration/verify-up1r_wou`; full evidence in
`docs/fleet/W73_REGISTRATION_PARITY.md`). Regressions: test_test_registration
20 OK, w37 census 9 OK, w61 gate PASS, w25 16 OK, w35 28 OK, check_doc_links
clean, repo_guard clean.

Blocking: no. One note for root: this gate is green only together with your
uncommitted `tools/check_all.sh` change — commit them in that order (or
together) so `make test-build-registration`-style verification never sees
the gate red against the pre-W70 runner. Your proposal 2 (extend
`wave_files`/roster for `tests/astra_wave62/` ownership) stays yours; my
gate deliberately does not pin the resolved row owner, so it will not fight
that upgrade.
