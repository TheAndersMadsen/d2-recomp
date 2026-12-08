# w20-manifest-roster — outbox

### TO root — enumerate retained owners + wave field in fleet-wave20 roster.json  (2026-10-07 ~21:40 CEST)
What: `build/fleet-wave20/roster.json` (root-owned, read by my manifest
generator as the default ownership snapshot): add a top-level integer
`"wave"` field (e.g. 20), explicit `owned` comma-separated path lists for
the retained wave18/19 lanes that the wave-20 doc says are preserved
(`w19-world-target` boot/recovery paths, `w18-build` aggregate files, other
retained lanes as root intends), and `owned` for the two currently pathless
wave-20 tasks (`w20-build-finish`, `w20-world-state2`).
Why: my generator marks ownership only from that machine-readable snapshot
(docs/FLEET_WAVE*.md prose is deliberately not an input). With the current
file, 455 of 458 claimed paths are `staging_blocked` with reason
`ownership-unknown`, so the manifest cannot mark the preserved wave18/19
ownership root actually intends; and `--require-wave 20` exits 2
("snapshot declares no wave") so outdated-snapshot reuse of the old
hardcoded-wave kind cannot be guarded on the live file.
Evidence: `python3 tools/fleet_package_manifest.py` ->
"455 staging-blocked paths"; `python3 tools/fleet_package_manifest.py
--require-wave 20` -> `SNAPSHOT ERROR: snapshot declares no wave
(required 20)`; `docs/fleet/PACKAGES.json` `roster.ignored_tasks` lists the
two pathless tasks verbatim.
Blocking: no — the tool is correct and fail-closed without it; this only
restores full ownership marking.
