# w46-linker_semantics — scoped evidence ready

Actual original-1.14d string/code linker probes recover duplicate/case/empty/miss behavior, exact entry ABI, field widths, and row-major/source-header registration order. Production read-only; no boot, builds, installs, git writes, or aggregate. Broader compiler equivalence remains partial.

READY TO COMMIT (root only):
- docs/fleet/W46_LINKER_SEMANTICS.md
- docs/fleet/status/w46-linker_semantics.md
- docs/fleet/outbox/w46-linker_semantics.md

Verify:
`nice -n 10 build/venv/bin/python build/w46-linker_semantics/run-1791442414908450899/verify.py build/w46-linker_semantics/run-1791442414908450899`

Output: FROZEN: 18 hashes verified; INPUT DRIFT: none; PASS: 58 direct string calls; PASS: 20 direct code calls; PASS: 18 original-compiler cases / 90 full sentinel records; PASS: two registration columns use row-major source-header order.

`python3 tools/repo_guard.py tree`
Output: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

Next: compiler-owner adoption and shared-slot multi-table lifetime verification. Non-ASCII, allocation/reallocation failures, wraparound, and 1.14b remain unverified.
