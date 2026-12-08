# glm2-contracts-graduate — wave 44

State: **DONE** (2026-10-08) for the catalogue graduation itself. The three
ijl11.dll rows moved `unverified → verified` in
`metadata/win32-import-contracts.json` on the combined evidence of the two
landed lanes: identity from `docs/fleet/SIDECAR_ABI.md` (suite
`tests/glm_wave2/sidecar_abi_test.py`), ABI from `docs/fleet/IJL11_ABI.md`
(suite `tests/glm_wave2/ijl11_abi_test.py`). Read-only over binaries; no boot
runs, no git writes.

## Graduated rows (exactly the ABI lane's proposed fields)

| ord | identity (pe-export-table) | conv | args | stack_bytes | return |
|---|---|---|---|---|---|
| 2 | ijlInit (RVA 0x187d0, no fwd) | stdcall | 1 | 4 | IJLERR int32 |
| 3 | ijlFree (RVA 0x18ba0, no fwd) | stdcall | 1 | 4 | IJLERR int32 |
| 5 | ijlWrite (RVA 0x19870, no fwd) | stdcall | 2 | 8 | IJLERR int32 |

Per row: evidence = `pe-export-table` (ordinal->name binding, cross-version
map EXACT 1.14b↔1.14d, Game.exe imports by ordinal only) + `ghidra-headless`
(convention/args/return via IJL11_ABI.md; epilogues byte-verified
`C2 imm16 00` by the ABI suite). Notes carry the identity, cleanup-vs-return-
address, IJLERR semantics and the static-evidence honesty limits. Parameters
use the ijl.h shapes the binary facts agree with (`JPEG_PROPERTIES *`,
`ijlJPGWriteStage stage`). Catalogue went 316/15/3 → **319 verified,
15 partial, 0 unverified** (334 rows unchanged); two new pinned `sources`
entries (`ghidra-headless`, `pe-export-table`) back the new evidence keys.
Ordinal rows stay ordinal-keyed — the validator forbids a `symbol` on an
ordinal row, so identity lives in evidence + notes.

## Verified (real output)

- `python3 -c json.load(...)` → `json.load: OK, 334 contracts, 65 sources`
- `python3 tools/recomp/import_contracts.py validate` →
  `import_contracts: valid — 334 contracts; 319 verified, 15 partial, 0 unverified`
- `python3 tools/recomp/test_import_contracts.py` → `Ran 33 tests ... OK`
- `python3 tests/glm_wave2/ijl11_abi_test.py` → `Ran 8 tests ... OK`
- `python3 tests/glm_wave2/sidecar_abi_test.py` → `Ran 9 tests ... OK`
- `make poc` → rc=0
- `make test` → all lanes pass EXCEPT the known stale snapshot in
  `tests/glm_wave1/abi_contract_test.py` (2 failures, see outbox proposal)
- `make runtime` → 47 PASS, 1 FAIL (`d2pal`) = a concurrent lane's uncommitted
  in-flight edits to `runtime/src/d2pal{,_test}.c` (no catalogue reference;
  fails identically standalone)
- `python3 tools/repo_guard.py tree` → `clean (0 violations)`

## Honesty limits

ABI/identity facts only — no shim-implementation or JPEG-semantics claim; the
stub return policy stays the audio-stub lane's. Static evidence from the
1.14d image (twin name-map asserted; re-run the epilogue check before citing
pop bytes against another image). The G5 bind-refusal gate is now open for
these three ordinals — opening it is the dispatcher's job, not a bypass.
