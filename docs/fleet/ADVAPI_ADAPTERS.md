# ADVAPI32 adapters — tier-1 + tier-2 registry surface

`runtime/src/advapi_adapters.c` + `runtime/include/d2r/advapi_adapters.h`
(glm2-advapi-registry, wave 44). Companion to
`docs/reversing/adapters/ADVAPI.md` (tier-1 contract, unchanged).

## Two registration tiers, one module

| tier | registration | rows | semantics |
|---|---|---|---|
| 1 | `d2r_register_advapi()` / `d2r_advapi_entries()` | 19 (the catalogue rows) | **pinned legacy**: delete refuses `ERROR_ACCESS_DENIED`, `RegEnumValueA` reports end-of-list for every index, `RegFlushKey` is a validated no-op |
| 2 | `d2r_advapi_ext_register()` / `d2r_advapi_ext_entries()` | 20 | **real**: enumeration, info-key, real deletes, flush notifications, W parity, SID pair |

Tier-1 behavior is pinned by `tests/claude_wave4/advapi_test.c` and did not
change. `d2r_register_shim` is last-wins per (dll, name): a host opts into
the real surface by calling `d2r_register_advapi()` **then**
`d2r_advapi_ext_register()`. The base table must be registered too — the
extension relies on it for `RegCloseKey`, `GetUserNameA` and `FreeSid`.
Names only the extension carries: `RegEnumKeyExA/W`, `RegQueryInfoKeyA/W`,
`RegEnumValueW`, `RegOpenKeyExW`, `RegDeleteKeyW`, `RegDeleteValueW`,
`AllocateAndInitializeSid`, `CheckTokenMembership`.

Tests: `tests/glm_wave2/advapi_adapters_test.c` (phase A re-checks the
tier-1 pins base-only, phase B verifies the real surface after the
upgrade, through the full guest ABI: IAT → contract → shim → winshim →
guest memory).

## How real enumeration works on a core with no enumeration

The winshim registry (see `docs/reversing/SHIMS.md` §9) has open/create/
query/set/close only. The adapter therefore keeps a **shadow index**: name
nodes keyed by winshim handle (indices that never expire), value entries
with type + byte copies, and a tombstone ring for deletes. It is fed by
every mutation that flows through this module:

* guest opens/creates/sets (both tiers — invisible bookkeeping in tier 1),
* tracked imports (`d2r_advapi_import`),
* the persistence save hook **when routed through**
  `d2r_advapi_set_persist()` (wrapper updates the index, then forwards to
  the host save; mutually exclusive with `d2r_registry_set_persist`, one
  hook slot, last call wins).

Fidelity rules (all tested):

* **Raw host writes are invisible to enumeration but stay queryable.**
  Values seeded by plain `d2r_registry_import()` / `d2r_RegSetValueExA()`
  host calls are not in the index; queries still resolve through the
  winshim core, `RegEnum*`/`RegQueryInfoKey*` under-report until the same
  path is touched through the adapter. Hosts should seed boot state with
  `d2r_advapi_import()` (tracked).
* **Delete tombstones hide a name until it is explicitly re-set** — so a
  deleted key's values stay dead when the key path is re-created
  (Win32: recreate yields a fresh, empty key).
* Enumeration order is index order = creation order (winshim never frees
  key slots; the index reuses its own). Deterministic, unspecified vs
  Win32 (as on Windows).
* Index maintenance is best-effort: on table exhaustion (128 keys /
  512 values / 256 tombstones, winshim's own capacities) the registry
  keeps working and enumeration under-reports.

## Per-function contract (tier 2)

Reg* bodies return the LSTATUS directly and never touch LastError;
BOOL/handle bodies return 0 and publish through `d2r_SetLastError`.
Guest pointers are guarded: unmapped input → `ERROR_NOACCESS` (998),
never a host fault.

* **RegEnumKeyExA/W(hKey, i, lpName, lpcchName, lpReserved=0, lpClass,
  lpcchClass, lpftLastWriteTime)** — index over the key's indexed
  children; `ERROR_NO_MORE_ITEMS` (259) past the end. `*lpcchName` in
  characters (A) / UTF-16 code units (W) *including* NUL; success writes
  the length *excluding* NUL; too small → `ERROR_MORE_DATA` (234) with
  the required capacity *including* NUL, buffer untouched. Keys have no
  class: `*lpcchClass = 0` (class without cchClass is
  `ERROR_INVALID_PARAMETER`). Write time is not tracked: zeros.
* **RegEnumValueA/W(hKey, i, lpValueName, lpcchValueName, lpReserved=0,
  lpType, lpData, lpcbData)** — same name-size discipline; data output in
  bytes with the Win32 contract: too-small data buffer →
  `ERROR_MORE_DATA` with `*lpcbData` = needed while name + type are still
  delivered. `lpData` non-NULL without `lpcbData` →
  `ERROR_INVALID_PARAMETER`.
* **RegQueryInfoKeyA/W(hKey, lpClass, lpcchClass, lpReserved=0,
  lpcSubKeys, lpcbMaxSubKeyLen, lpcbMaxClassLen, lpcValues,
  lpcbMaxValueNameLen, lpcbMaxValueLen, lpcbSecurityDescriptor,
  lpftLastWriteTime)** — counts + maxima from the index; Win32 quirk
  preserved: longest *subkey* name excludes the NUL, longest *value*
  name **includes** it. Max value data is bytes. Class 0, security
  descriptor 0, write time zeros (documented fakes). All output pointers
  optional and validated before any write.
* **RegDeleteValueA/W** — real delete: `ERROR_FILE_NOT_FOUND` when
  missing/tombstoned; success hides the value from query/enum/info until
  re-set (tombstone). Works for unindexed values too (they fall back to a
  winshim existence probe before tombstoning).
* **RegDeleteKeyA/W** — legacy semantics: NULL/"" subkey →
  `ERROR_INVALID_PARAMETER`; missing → `ERROR_FILE_NOT_FOUND`;
  index-known subkeys → `ERROR_KEY_HAS_CHILDREN` (1010); success deletes
  the key's values and hides the whole subtree (a deleted middle
  component hides deeper paths). Delete cascades are therefore
  bottom-up, like legacy Win32.
* **RegOpenKeyExW** / re-registered **RegOpenKey*/RegCreateKey*** — open
  refuses a deleted (sub)tree with `ERROR_FILE_NOT_FOUND`; create
  resurrects fresh (`*lpdwDisposition` = CREATED_NEW/OPENED_EXISTING).
* **RegFlushKey(hKey)** — persistence-hook trigger: re-issues the routed
  save notification for every value in the flushed subtree (key's own
  values first, then child subtrees in index order). Needs
  `d2r_advapi_set_persist`; without routing it is a validated no-op
  (every mutation already notified). Bad handle →
  `ERROR_INVALID_HANDLE`.
* **AllocateAndInitializeSid** — succeeds with the fixed non-address
  token `D2R_ADVAPI_FAKE_SID` (0x53494421); `nSubAuthorityCount > 8` →
  NULL + `ERROR_INVALID_PARAMETER`. **CheckTokenMembership** — writes
  `*IsMember = FALSE`, returns TRUE (the unprivileged path; FreeSid is a
  tier-1 no-op). Deterministic standard-user emulation.

## Coverage (census acceptance)

`python3 tools/import_census.py` → `ADVAPI32.dll imported 21 bound 21
stub 0 missing 0` — all 16 previously-missing names bind (14 were already
in the committed tier-1 table; this wave adds
`AllocateAndInitializeSid` + `CheckTokenMembership` and makes the
registration tables literal-string so the census sees them). The tier-2
rows beyond Game.exe's 21 imports are W-variant parity demanded by the
mission (not 1.14d imports; stack bytes from the Win32 prototypes).

## Verification (real runs)

* `build/glm2-advapi-registry/advapi_adapters_test_{gcc,clang}` →
  `advapi tier2: PASS (133 shim calls, 19+20 imports bound)`;
  gcc and clang `-std=c11 -Wall -Wextra -Werror` clean; ASan/UBSan/LSan
  clean.
* `make test-advapi` → `advapi adapters: PASS (149 shim calls, 19 imports
  bound)` (tier-1 unchanged).
* `make poc test runtime` → exit 0 (runtime tail: `PASS runtime/winshim`).
* `python3 tools/repo_guard.py tree` → clean.
