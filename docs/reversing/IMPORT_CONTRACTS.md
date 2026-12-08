# x86 import ABI contracts

Status: catalogue and stdlib audit CLI implemented, 2026-10-07. All 334 static
imports of the locally supplied **1.14b PC Game.exe** have identity records;
314 have fully verified ABI signatures. This is not a 1.14d or Apple execution
result. No shim implementation is established by this catalogue.

Owned files: `tools/recomp/import_contracts.py`,
`tools/recomp/test_import_contracts.py`,
`metadata/win32-import-contracts.json`, and this document.
See [LOADER.md](LOADER.md) for thunk/stack addresses and [SHIMS.md](SHIMS.md)
for native marshaling boundaries.

## Evidence and scope

The identity set was read with `pe.py` from
`priv/game/1.14b/PC/Game.exe`, SHA-256
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
Only names, ordinals, hashes, and independently structured API facts are
recorded. No game bytes, disassembly, lifted C, or assets are in these files.

Signature evidence is Microsoft's
[SDK header snapshot](https://github.com/microsoft/win32metadata/tree/75ec935a4f1ac56345daa9f7f0bc21db3e68ac68/generation/WinSDK/RecompiledIdlHeaders)
at commit `75ec935a4f1ac56345daa9f7f0bc21db3e68ac68` and official Microsoft
API documentation. The `sources` map contains pinned header URLs and SHA-256
digests; individual contracts identify declarations and source lines.
The relevant SDK macros establish `WINAPI`, `APIENTRY`, `CALLBACK`, `NTAPI`,
and `STDAPICALLTYPE` as x86 stdcall and `WINAPIV` as cdecl. Header downloads
and curation scratch remain under `build/codex-import-contracts/`.

The legacy x86 Interlocked export conventions and WS2_32 ordinal mappings
also use Wine and ReactOS export tables, mingw-w64's decorated export list,
and the pinned Microsoft WinSock2 declarations. Saved evidence is checked
against the catalogue's SHA-256 values. Caller cleanup observations from the
user-owned images corroborate the export convention; no matching Windows
system DLL was available for direct inspection. See
[ABI_CONTRACT_FIXES.md](glm/ABI_CONTRACT_FIXES.md) for the evidence and limits.

`validate` checks the recorded schema, source references, consistency, and
conflicts. It does not fetch evidence or independently certify an authored
signature. Evidence must be reviewed when editing or extending the catalogue.
The CLI has no network or third-party Python dependency.

## JSON schema, version 1

The top-level fields identify `architecture: "x86"`, `pointer_bits: 32`,
evidence `sources`, and the `contracts` array. Each contract has:

- `dll`: lowercase ASCII DLL basename including `.dll`. Input DLL names are
  matched case-insensitively; paths and omitted extensions are rejected.
- Exactly one `symbol` string or `ordinal` integer. Symbol spelling and case
  remain exact; an ordinal is not a symbolic alias and is scoped to its DLL.
- `status`: `verified`, `partial`, or `unverified`. An absent identity is
  reported as `unknown` by the auditor.
- `calling_convention`: `stdcall`, `cdecl`, or `unknown`.
- `argument_count`: an integer, `"variable"`, or `null`. Variadic signatures
  additionally record `fixed_argument_count`, counting the leading arguments.
- `parameters`: ordered records of `name`, nominal SDK `type`, `kind`, and
  x86 `stack_bytes`; `null` means the parameter list has not been verified.
- `return`: SDK `type`, `kind`, and x86 `bits`; `null` means unknown. `void`
  has zero bits. Type strings omit cv qualifiers and legacy adornments.
- `stack_bytes`: total bytes occupied by fixed arguments, excluding the
  return address; `null` for variadic or unknown argument storage.
- `evidence`: source IDs, precise locators, and the facts each source supports.
  `notes` preserve limitations and important parameter interpretations.

Kinds distinguish `integer`, opaque `handle`, `guest_pointer`,
`guest_code_pointer`, `guest_pointer_or_integer`, and `value_struct`.
`void` is a return kind; `unknown` is allowed only outside verified signatures.
A handle is not automatically a dereferenceable host pointer. Pointers and
callbacks are 32-bit **guest** addresses even on a 64-bit host. Pointer kinds
do not supply pointee layouts, buffer extents, direction, or callback ABIs.
Nested structures and message-specific payloads require explicit marshaling.

The validator rejects repeated identities, conflicting contracts, duplicate
JSON fields, invalid ordinals, incomplete verified records, unsupported
conventions, variadic stdcall, and disagreement between argument counts and
recorded stack widths. Boolean JSON values are not accepted as integers.

## Dispatcher integration

`build_game.emit_contracts()` loads the catalogue through `load_catalogue()`
before emitting any contract rows, applying the same schema and consistency
checks as the audit CLI. Runtime binding accepts only the STDCALL and CDECL
contract enum values. UNKNOWN retains its unverified-convention diagnostic;
other values are rejected as invalid before calling the adapter.

Library entry points are `load_catalogue()`, `Catalogue.lookup(dll, identity)`,
`image_imports(image)`, `audit_imports(imports, catalogue)`, and
`callee_pop_bytes(contract)`. The last returns argument cleanup only:

- stdcall: the verified fixed argument byte count;
- cdecl, including variadic cdecl: **0** callee-owned argument bytes;
- unknown convention/identity: `None`, requiring a trap or explicit review.

The return-address slot is separate. If a dispatcher models x86 `ret` at
shim entry, that slot is `[ESP]`, arguments begin at `[ESP+4]`, and normal
stdcall return advances ESP by `4 + callee_pop_bytes`. If the caller already
handles the return-address slot, do not remove it a second time. This tool
does not prescribe or modify the dispatcher's call-entry convention.
Non-returning/exception-unwinding APIs also need their own control-flow policy.

Important verified cases:

- [wsprintfA](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-wsprintfa)
  is variadic cdecl with two leading pointer arguments. The caller removes
  the argument storage; the dispatcher must not assume stdcall for USER32.
- [PtInRect](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-ptinrect)
  has two arguments: a 4-byte rectangle pointer and an **8-byte by-value
  POINT**, totaling 12 bytes. Argument count times four is incorrect here.
- `CreateFileA` has 7 original arguments (28 bytes), `ReadFile`/`WriteFile`
  have 5 (20 bytes), `HeapCreate` has 3 (12 bytes), and `GetProcessHeap`
  has none. Extra host `d2r_memory *` parameters and dropped native-shim
  parameters do not change the original guest ABI.
- `wvsprintfA` is fixed 3-argument stdcall (12 bytes); `FormatMessageA`
  is fixed 7-argument stdcall (28 bytes). Their guest `va_list` addresses
  must not be passed to native C varargs machinery unchanged.
- Resource identifiers, class atoms, and `GetProcAddress` ordinals can occupy
  nominal pointer slots. Marshal strings only after deciding which form was
  supplied. GetProcAddress may return a function or data address.
- `DirectDrawCreate` accepts integer flags `DDCREATE_HARDWAREONLY=1` and
  `DDCREATE_EMULATIONONLY=2` in its nominal GUID pointer slot. Its contract
  records this as `guest_pointer_or_integer` with SDK and API evidence.

Never bind a shim using only a header/name match. A verified ABI still needs
a concrete implementation, guest-pointer validation, return handling,
callback handling where applicable, and behavior tests. The optional JSON
registration plan has `target: null` and `implemented: false` for every row;
it deliberately performs no registration and selects no `d2r_` target.
Registration plans are restricted to `build/`; audit reports may also use
`priv/`. Both destination checks resolve symlinks before any artifact is written.

## Coverage and unresolved evidence

The 1.14b audit records **334 imports / 15 DLLs**, no delay-import directory,
314 verified (94.0%), 15 partial, 5 unverified, and no absent identities.
Argument cleanup is known for **329/334** imports (98.5%).

The 15 partial contracts are:

- All 9 Bink and 6 Smacker named imports. Their exact `_Name@N` decoration
  supplies stdcall argument **bytes**, according to Microsoft's
  [x86 decoration rule](https://learn.microsoft.com/en-us/cpp/cpp/stdcall?view=msvc-170).
  This is an inference from the observed identifiers under the MSVC-compatible
  ABI, not a verified vendor prototype. Return types, parameter widths/kinds,
  and argument counts stay `null`; `@28` does not prove seven arguments.

The four `KERNEL32!Interlocked*` imports are now verified stdcall exports,
with 4/4/8/12 callee-popped argument bytes for Increment, Decrement,
Exchange and CompareExchange. The modern SDK intrinsic declarations alone
do not prove the legacy import convention; the export-table evidence and
observed caller cleanup establish this catalogue decision.

All 24 `WS2_32` ordinal contracts are now verified. Ordinal identities stay
scoped to `ws2_32.dll`; the `wsock32.dll` table differs at ordinals 10–12.
The five remaining ordinal contracts are explicitly unverified: 2 in
`DSOUND` and 3 in `ijl11`. Their PE identities supply no signatures; resolve
them from matching export/import-library evidence and API/vendor declarations
before binding an adapter.

The auditor includes static imports and delay imports from **PE directory 13**,
including RVA and legacy VA descriptors. Directory 14 is the COM descriptor.
Root updated `shim_coverage.py` to use this shared parser, fixing its previous
directory-14 lookup and legacy-VA name conversion. Synthetic coverage tests
exercise both delay formats and ignore a distinct COM descriptor.
The audit does not infer dynamic LoadLibrary/GetProcAddress pairs from strings.
Audit 1.14d separately when available; the observed 1.14b inventory is not
evidence that a different image has the same imports.

## Verification commands

```sh
python3 tools/recomp/import_contracts.py validate
python3 tools/recomp/test_import_contracts.py
make test
python3 tools/recomp/import_contracts.py audit priv/game/1.14b/PC/Game.exe \
  --output build/codex-import-contracts/game-import-audit.json \
  --registration-plan build/codex-import-contracts/game-registration-plan.json
python3 tools/recomp/import_contracts.py audit priv/game/1.14b/PC/Game.exe \
  --strict --json > build/codex-import-contracts/game-import-strict.json
python3 tools/repo_guard.py tree
```

`audit` exits 0 for a successful report, even with incomplete coverage;
`--strict` exits 1 unless every imported ABI is verified. Invalid catalogue,
malformed/unsupported image, or file errors exit 2. Reports are sorted and have
no timestamps; identical inputs produce identical output. CLI file-output
options accept only destinations under ignored `build/` or `priv/`, resolving
symlinks before checking. Redirected stdout is the caller's responsibility.

Tests use an independently authored in-memory PE and synthetic contracts.
They cover DLL/name/ordinal identity, conflicting contracts, variadic cdecl,
by-value argument widths, unknown cleanup, partial decorations, static and
both delay-descriptor formats, output confinement, deterministic reports,
CLI exit codes, and selected independently checked catalogue regressions.
Verification on this fleet host is Linux-only.
