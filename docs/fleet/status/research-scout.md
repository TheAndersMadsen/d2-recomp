# research-scout — wave 10

Status: active; 13 findings written, aggregate failed; owner handoffs sent (2026-10-07T16:24Z).
Current task: validate SCOUT.md/scout.toml, inspect pinned standalone decoder modules, follow owner replies.
Owned deliverables: docs/research/SCOUT.md, metadata/prior-art/scout.toml.
Coordination: docs/fleet/status/research-scout.md, docs/fleet/outbox/research-scout.md.

Last verified:
- `python3 tools/repo_guard.py tree`: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
- Python stdlib metadata check: `scout metadata: 13 findings, 10 unique ranked leads, required provenance fields and local links OK`.
- CRT owner independently confirmed VS2005-family fingerprints and acknowledged installed FID lead; service pack remains unknown.
- Perf acknowledged native D2 ARM port; idle-power measurement awaits an interactive frame.
- Private snapshot `nice -n 10 make --no-print-directory -j3 poc test runtime` exited 2 under `build/research-scout/verify-20261007T161718Z-lsujnnrn/`; no shared build/game writes.

READY TO COMMIT: pending final documentation review; required aggregate currently fails sync/files expected registration counts in unowned adapter tests. Logs routed to adapters/build-steward. POC and Python test suites passed; no skipped test summary found.
No external code executed, no git writes, no game package downloads.
