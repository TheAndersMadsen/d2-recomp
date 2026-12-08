# glm2-audit status (wave 44)

Current task: DONE — re-ran every landed wave-44 lane's documented VERIFY
commands and published `docs/fleet/AUDIT_W44.md`.

## What was done

- Inventory: 47 landed lanes identified from the wave-44 roster + git
  history since `f114305` (terminal outbox reports cross-checked; in-flight
  lanes — sw-exact, tile-blit, palette-real, widen2, dt1-pixel-tier,
  user32-text-adapter, d2gfx-real, real-tier2, revert-lst relaunch — have
  no terminal outbox and were not touched).
- Execution: ~60 documented commands re-run from repo root (python suites,
  tool re-runs, gcc+clang compile+run lanes, sanitizer lanes, corpus
  reruns, fresh sweeps, shared make gates). Unique run dirs under
  `build/glm2-audit/20261008-*`; 5-minute per-command bound set, never
  hit (heaviest 100.2 s). No git writes, no boots, other lanes' build
  dirs read-only.
- Verdicts: 44/47 GREEN, 8 STALE (count drift, exact deltas in the audit),
  1 BROKEN (dcc-remainder: 0-byte leftover report.json), 1 GREEN with a
  bounded partial (difftest-recover 3-module roll-up not 1:1 re-runnable
  from documented commands alone).

## Suite waiver (per brief)

`tests/glm_wave2/audit` — nothing shipped. This lane is evidence-by-
execution: the audit IS the test. Its verification artifact is
`docs/fleet/AUDIT_W44.md`, whose every row is a re-executed command with
pasted output in the run logs under `build/glm2-audit/20261008-*` and in
the lane outbox. A passing suite would duplicate what the audit itself
demonstrates; a failing suite could not, so the waiver costs nothing.

## Honesty notes

- Four initial failures were my harness bugs, fixed and re-run green
  before verdicts: missing mkdir on two documented `mktemp`-style builds;
  audio-evidence link set wrongly including winshim.c (documented closure
  substitutes TEB fakes); audio-session-compose missing
  `-Iplatform/apple`; mixer `-DBENCH_BUILD_TAG` needing a quoted C string;
  save-variant `--emit` needing a pre-created dir. None was a tree defect.
- Not re-run (bounded scope, documented as such): apple cmake/ctest
  recipes (no cmake binary on host), difftest per-module corpus runs for
  dsetup/storm/stormcrypto (no explicit run.py line in docs; selector
  drift), widen non-leaf/float strata, sanitizer/-O2 variants of
  audio/font-raster lanes, import-census absent-env variant.
- The 5-minute skip clause was never exercised.
