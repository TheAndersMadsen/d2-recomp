# glm2-advapi-registry — wave 44

State: **DONE** (2026-10-08). ADVAPI32 registry surface: real enumeration,
info-key, deletes, flush and W parity as a tier-2 extension of the
committed adapter module; tier-1 pinned behavior unchanged.

## Context found on arrival

`runtime/src/advapi_adapters.c` / `.h` were not new paths: a committed
tier-1 module (19 catalogue rows) already binds 14 of the 16 census-missing
ADVAPI32 names with deliberately degenerate delete/enum bodies, pinned by
`tests/claude_wave4/advapi_test.c` (not owned; delete → ACCESS_DENIED,
`RegEnumValueA` → always NO_MORE_ITEMS). Mission surface therefore landed
as a **second registration tier in the same owned files**:
`d2r_advapi_ext_register()` re-registers the registry family with real
semantics (last-wins per `d2r_register_shim`), plus the names tier 1 does
not carry. Base-only callers keep the pinned behavior; base+ext callers
get the real surface.

## Delivered

- `runtime/src/advapi_adapters.c` / `runtime/include/d2r/advapi_adapters.h`
  — tier-2 surface: `RegEnumKeyExA/W` (index semantics + NO_MORE_ITEMS),
  `RegEnumValueA/W` (real, MORE_DATA name/type/data rules),
  `RegQueryInfoKeyA/W` (counts, max subkey/value-name/value-data lengths
  incl. the value-name-includes-NUL Win32 quirk), `RegDeleteKeyA/W` +
  `RegDeleteValueA/W` (real deletes, KEY_HAS_CHILDREN 1010, tombstoned
  recreate-is-fresh), `RegFlushKey` (routed persistence notifications),
  `RegOpenKeyExW`, `AllocateAndInitializeSid` + `CheckTokenMembership`
  (deterministic standard-user answers). Backed by a shadow index of the
  winshim tree (handle-keyed nodes, generation-tagged, tombstone ring) fed
  by guest ops, tracked imports (`d2r_advapi_import`) and optional routed
  persistence (`d2r_advapi_set_persist`). winshim.c/.h untouched.
- `tests/glm_wave2/advapi_adapters_test.c` — synthetic-PE guest-ABI test
  (claude_wave4 harness pattern): phase A re-checks the tier-1 pins
  base-only, phase B verifies the real surface; enumeration order +
  exhaustion + W/A parity on ASCII, delete cascades, info-key counts
  against authored trees, flush = exactly one notification for a
  one-value key, tracked-vs-raw import fidelity, LastError discipline.
- `docs/fleet/ADVAPI_ADAPTERS.md` — contracts, fidelity rules, coverage.
- Artifacts: `build/glm2-advapi-registry/` (test binaries, objects;
  gitignored).

## Census acceptance

All 16 previously-missing ADVAPI32 names now bind — 14 were already in the
committed tier-1 table; this wave adds `AllocateAndInitializeSid` +
`CheckTokenMembership` and makes both registration tables literal-string
rows so the census tool sees them:

```
ADVAPI32.dll   imported  21  bound  21  stub  0  missing  0
```

## Verify (real output)

- gcc + clang `-std=c11 -Wall -Wextra -Werror`, both
  `advapi tier2: PASS (133 shim calls, 19+20 imports bound)`; ASan/UBSan/
  LSan clean.
- `make test-advapi` → `advapi adapters: PASS (149 shim calls, 19 imports
  bound)` (tier-1 regression gate).
- `make poc test runtime` → exit 0 (runtime tail `PASS runtime/winshim`).
- `python3 tools/repo_guard.py tree` → clean (0 violations).

No git writes, no boot/gameplay runs, no Blizzard bytes in tracked files.

## Proposals / next

See `docs/fleet/outbox/glm2-advapi-registry.md` (Makefile lane for the new
test; ADVAPI.md tier-2 notes; a path to flip the default registrations to
the real bodies; shell persistence routing).
