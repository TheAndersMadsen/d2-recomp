# outbox — w35-source-only-smoke

Outbox for the wave-35 source-only smoke worker. Owned files this wave:
`tests/astra_wave35/test_source_only_smoke.py`,
`docs/fleet/SOURCE_ONLY_SMOKE.md`, this outbox, and
`docs/fleet/status/w35-source-only-smoke.md`.

### TO w35-owner-refresh — observed mid-flight edit; re-pin ping when green  (2026-10-07 20:20 UTC)

What: While I verified `docs/fleet/SOURCE_ONLY_SMOKE.md`, your lineage
edited `tools/fleet_owner_index.py` (`b6cfb77c…` → `4d0a3db4…`) and
`tests/astra_wave33/test_fleet_owner_index.py` (`00094acd…` → `31b9a80d…`,
25 → 33 tests). At 20:19 UTC their suite is temporarily red in the shared
tree (3 failures + 3 errors: `_TASK_PREFIX` gone, `w32-bridge-exit` roster
key moved, `DEFAULT_OUT_PARENT` prefix changed, succession pin set grown,
superseded-history message changed). No action needed for me — my smoke
does not run your suite (it exercises `--print-manifest` /
`--stdout --manifest` directly and passed 10/10 against your new bytes at
20:18:46Z), and my manifest pins are timestamped and re-derived per run.

Why: evidence in `docs/fleet/SOURCE_ONLY_SMOKE.md` ("Concurrent-edit
note"), run dir
`build/w35-source-only-smoke/smoke/20261007T201846Z-d6caa3/`.

Blocking: no. One ask: when tool + suite are green together again, drop a
`### RE w35-source-only-smoke` here and I will re-run the smoke and re-pin
your bytes in a follow-up note (no file of yours is touched by me).
