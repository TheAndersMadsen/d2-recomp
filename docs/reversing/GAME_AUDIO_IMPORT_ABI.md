# 1.14b game audio import ABI

The exact PC Game.exe imports **DSOUND.dll ordinal 1 and ordinal 2, and no
DirectSound names**. Both intended guest mappings are supported by inspected
callsites: #1 is DirectSoundCreate (stdcall, 12 argument bytes), #2 is
DirectSoundEnumerateA (stdcall, 8 argument bytes). **Both ordinal identities are now verified against the two exact bundled
x86 DSOUND.dll export tables (4.9.0.904 and 5.3.1.904). Production activation
remains gated.** The earlier no-DLL finding missed compressed members in
DirectX.cab and dxnt.cab. These bundled artifacts do not prove which DLL a
reference Windows run loaded; headers and adapter registrations alone still
cannot supply export proof.

Machine-readable facts and all input hashes:
[game_audio_imports_verified.json](../../metadata/abi/game_audio_imports_verified.json).
Its `guest_mapping_verified` and `dll_export_mapping_verified` fields deliberately
record different claims. `source_sha256` retains the original guest/SDK review
inputs; `dll_export_evidence` separately records the new archive/member provenance. This is bounded static ABI evidence, not real-game
sound, full reachability, hardware behavior, or permission to bypass dispatch.

## Bundled export catalogue review (2026-10-07)

[Export evidence](GAME_AUDIO_EXPORT_EVIDENCE.md) was independently rechecked
with the existing private PE verifier in a task-private copy. All 12 CAB
hashes and four extracted members passed; the four copies represent two
unique i386/PE32 DLLs. The JSON records exact archive paths relative to the
local package root, archive/member hashes, size, timestamp, export RVA and
version provenance:

- DirectX.cab SHA-256 `0e8c0ea0a9bc50012fd9286d8941736f8a99d43af10413f9062db7773199efc2`;
  member `dsound.dll` SHA-256 `5e45294c85e5787c77418c72153aa32171e5a6a8ecf68c36231c44473ffcc224`,
  509440 bytes; version 4.9.0.904 in all 17 RT_VERSION language entries.
  DirectSoundCreate #1 RVA `0x2c7df`, DirectSoundEnumerateA #2 RVA `0x2d554`.
- dxnt.cab SHA-256 `1cd52d218757a6108108ed7daa1f96aff4ebcc738888979f74126b983834d579`;
  member `dsound.dll` SHA-256 `11fdb7fae1b407a081003308bdaaac6bbb5f50ba9b0f852de8322a1b1c7ce8a5`,
  381952 bytes; version 5.3.1.904 in all 16 RT_VERSION language entries.
  DirectSoundCreate #1 RVA `0x224cc`, DirectSoundEnumerateA #2 RVA `0x22fd9`.

Both exports are nonzero and non-forwarded. File and product versions come
from VS_FIXEDFILEINFO reached through RT_VERSION, not filename inference.
Base/expansion copies match; they are not independent implementations.
No Authenticode or distribution-chain authentication is claimed.
`dll_export_mapping_verified: true` is explicitly scoped to these exact
bundled hashes. `reference_loaded_dll_verified: false` and a null loaded-DLL
record preserve the separate unproven claim. An import DLL name/ordinal does
not pin a system DLL version. If policy requires a reference-run match, obtain
that run's loaded x86 DLL, hash/version and module-load provenance tied to the
sealed Game.exe before accepting that stronger claim.

The prior sealed guest/SDK evidence continues to supply stdcall/3/12 and
stdcall/2/8, plus callback stdcall/4/16. No arity is inferred from export names.
`production_activation_ready` remains false; production ordinal contracts
remain unknown. This evidence catalogue review changes no production imports,
generated contracts or boot behavior.

## Evidence and exact import contracts

The private image is `priv/game/1.14b/PC/Game.exe`, image base `0x00400000`;
its SHA-256 is recorded in the JSON. Ghidra's existing `/Game.exe-11e940`
program had analysis, code indexing and string indexing complete. Its recorded
executable SHA-256 matches the frozen PE. Only
read-only disassembly requests were made. Existing wave-10 inventory and
wave-26 binding/Bink review were inspected; inventory offset candidates were
not treated as interface identification.

Private evidence and frozen source inputs are retained under
`build/w28-audio-abi/evidence-6CDq6vKv/`. No game bytes, instruction listings or
vendor decompilation are included in these tracked deliverables. The SDK
snapshot was already present in `build/codex-import-contracts/`; its commit
identifier is `75ec935a4f1ac56345daa9f7f0bc21db3e68ac68` and file hashes are
recorded. `dsound.h` lines 468–472 establish callback/named function prototypes;
lines 593–610 and 696–726 establish the COM method orders. `winnt.h` and
`combaseapi.h` establish x86 STDMETHODCALLTYPE; `minwindef.h` establishes
WINAPI/CALLBACK. These sources establish signatures, not ordinal exports.

- **#1:** IAT `0x006cd05c`, import thunk `0x006b2684`, call
  `0x005122ae` in `0x00512250`. Three 32-bit arguments are supplied:
  null device GUID, output pointer `0x008798a8`, null aggregation object.
  The signed HRESULT failure path identifies DirectSoundCreate; success uses
  that output as the receiver of IDirectSound methods. The caller expects
  callee cleanup. Proposed named signature: HRESULT WINAPI
  DirectSoundCreate(LPCGUID, LPDIRECTSOUND*, LPUNKNOWN), stack bytes 12.
- **#2:** IAT `0x006cd060`, import thunk `0x006b268a`, call
  `0x00512703` in `0x005126e0`. Arguments are callback `0x00511ba0` and
  null context; caller expects callee cleanup. Callback inspection establishes
  narrow character description/module comparisons and four-word stdcall
  cleanup at `0x00511c47` and `0x00511c4f`. This distinguishes the intended
  ANSI enumeration interface. Proposed named signature: HRESULT WINAPI
  DirectSoundEnumerateA(LPDSENUMCALLBACKA, LPVOID), stack bytes 8. The caller
  ignores the HRESULT; its return type is supplied by the SDK, not inferred
  from this callsite.
- **Callback:** BOOL CALLBACK (LPGUID, LPCSTR description, LPCSTR module,
  LPVOID context), stack bytes 16. The adapter supplies one default device
  with null GUID. The inspected callback accepts that null-GUID case and
  returns true; this does not establish physical-device enumeration fidelity.

The private 1.14b binkw32.dll import list has no DSOUND descriptor and supplies
no ordinal-export corroboration. BinkOpenDirectSound is a separate Bink API;
its name does not verify either DSOUND export. The two named registrations in
`d2r_register_dsound_adapters` are compatibility aliases; do not add fictitious
named imports to the exact game inventory.

## COM contract and bounded guest coverage

On this x86 ABI, `this` is the first **stack** argument, not an ECX thiscall
receiver. All argument slots and return values are 32 bits. HRESULT is signed;
AddRef/Release return ULONG. A COM entry consumes the return address plus
`4 * argument_count_including_this`, puts the result in EAX and restores EIP.
The adapter's `frame` does this. All 11 IDirectSound and 21 IDirectSoundBuffer
SDK arities match its METHODS list; JSON records every slot, method, return
kind, argument count and cleanup byte count. SDK-only entries have
`guest_callsite_verified: false`; they are not claims of game use.

Seventeen interface-qualified guest sites were checked. Counts below include
`this`; each multiplies by four for callee cleanup:

- IDirectSound: Release offset `0x08`, 1 word, site `0x00512225`;
  CreateSoundBuffer `0x0c`, 4, `0x005135e9`; GetCaps `0x10`, 2,
  `0x005123a8`; SetCooperativeLevel `0x18`, 3, `0x005122f0`.
- IDirectSoundBuffer: QueryInterface `0x00`, 3, `0x00513607`;
  Release `0x08`, 1, `0x0051220e`; GetCurrentPosition `0x10`, 3,
  `0x00514580`; GetStatus `0x24`, 2, `0x00513905`; Lock `0x2c`, 8,
  `0x00513376`; Play `0x30`, 4, `0x0051387f`; SetCurrentPosition
  `0x34`, 2, `0x00514360`; SetFormat `0x38`, 2, `0x0051244d`;
  SetVolume `0x3c`, 2, `0x005139d1`; SetPan `0x40`, 2, `0x00513a9d`;
  Stop `0x48`, 1, `0x0051400c`; Unlock `0x4c`, 5, `0x0051343b`;
  Restore `0x50`, 1, `0x005141dc`.

Receiver provenance matters: the `0x0051437a` call at vtable offset `0x40`
is on the separate 3D-buffer object, not SetPan. Likewise `0x00513cc9` at
`0x10` is on IKsPropertySet, not GetCurrentPosition. QueryInterface requests
for these optional interfaces do not imply adapter support. The software
adapter rejects CTRL3D/NOTIFY/HARDWARE buffers and unsupported interface IDs;
real guest fallback behavior still requires the boot owner's validation.
This review does not claim 3D/EAX support or enumerate every reached COM call.

## Activation contract for w32bridgeexit (w32-bridge-exit)

The sole boot/canonical owner retains activation and production verification;
w32buildfinish retains build rules. No boot or aggregate run is requested
as part of this evidence task. Preserve the accepted closure until deliberately
preparing a new audio-enabled run.

1. Bundled export identity is now established within the scope above. The
   authorized production catalogue owner must accept that scope under the
   catalogue policy, update the exact `dsound.dll` #1/#2 records in
   `metadata/win32-import-contracts.json` from unknown to stdcall/3/12 and
   stdcall/2/8 with the existing parameter/return evidence, then regenerate
   the production contract table. This task owns neither production file nor
   generated output and enables neither. If policy requires a reference-loaded
   DLL match, obtain the artifact/provenance described above first. Names
   cannot replace ordinal keys. Coordinate activation with sole boot/canonical
   owner w32bridgeexit; historical owner names in older handoffs are superseded.
2. `dispatch.c:contract_pop` checks the installed catalogue even when a real
   shim is registered. Unknown convention still refuses the call. Do not
   remove contracts or use a no-catalogue fixture as evidence of acceptance.
3. After loading the image, initialize the opt-in game audio binding while
   arena memory is alive. Merge the **complete accepted game table including
   its supplements** with `d2r_game_audio_merge_targets`. Check failure and
   collisions. Initialize dispatch with that union, and pass the same
   pointer/count to `d2r_d2gfx_install`. Gfx constructs and installs another
   union and borrows the supplied base. Retain the audio/game union through
   gfx uninstall (which restores that base) and dispatch retirement. Installing
   gfx with the original table would remove the COM dispatch entries.
4. Finish all competing boot lane registrations, then call
   `d2r_game_audio_register(binding, D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)`.
   Exact-key later registration wins: DLL comparison is case insensitive,
   name comparison case sensitive, and ordinal/name keys remain separate.
   `reg_add` invalidates cached bindings on replacement. No conflicting later
   registration is allowed before or during guest work. This enum is a host
   policy choice, not a request for new user approval.
5. Preserve the broad audio_stub/Bink lane. Contrary to an assumption that it
   always competes, current `d2r_register_audio_stubs` does **not** register
   DSOUND ordinals; its separate explicit ordinal registrar can compete.
   Replacing four DSOUND keys does not replace Bink callbacks. A partially
   failed real registrar poisons the binding: abort startup and retire the
   dispatcher; there is no registration rollback and close does not reset
   the registry. Serialize lifecycle changes with guest execution stopped.
6. Choose one output owner. Direct host ownership can attach SDL after
   registration; Apple session ownership retains its existing open/pause/join
   protocol and must not also attach the binding's output. MIX is required
   for output attachment; SILENT/DISABLED do not constitute playback. Retire
   guest workers, close/join output, and close the binding while the arena is
   alive. Retire gfx and dispatch before freeing the borrowed union/arena.
7. Validate the resulting frozen production composition with the contract
   table installed, actual lane order, gfx targets retained, and a deliberate
   sound-enabled guest path (`-ns` skips the sound initialization). The existing
   authored binding fixture proves its bounded PCM/SDL lifecycle contract;
   it does not establish these production conditions. Keep Bink movie audio
   and its metadata/pixel/frame gates separate.

Related handoffs: [game binding](../fleet/GAME_AUDIO_BINDING.md),
[Bink review](../fleet/BINK_BINDING_REVIEW.md),
[import contracts](IMPORT_CONTRACTS.md), and
[this task's outbox](../fleet/outbox/w28-audio-abi.md).

## Historical guest verification (before this catalogue update)

From the repository root:

```sh
nice -n 10 python3 build/w28-audio-abi/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

The private verifier checks 35 frozen hashes, independently parses the PE
import descriptor/IAT, compares all 32 SDK COM arities against the actual
adapter, locates the 17 reviewed callsites, checks callback cleanup and the
remaining unknown catalogue conventions, and checks live input drift. Manual
receiver/stack review supplies semantic provenance; the script's address checks
are not independent proof of those semantics. It requires the private snapshot.
No compiler, duplicate audio fixture, runtime edit, catalogue edit, boot,
canonical rebuild or aggregate run was performed.

## Catalogue verification

Before editing, both the prior guest verifier and a task-private copy of the
export verifier passed with empty live/task-input drift. The old verifiers
assert false export flags and are historical checks; running them directly
against the revised record will fail that obsolete assertion.

Current repeatable commands from repository root:

```sh
nice -n 10 python3 build/w33-audio-catalogue/review-wgr5pfv0/verify_review.py
python3 -B tests/astra_wave33/test_audio_export_catalogue.py
python3 tools/repo_guard.py tree
```

The private review retains the original parser and frozen before-inputs,
re-extracts the original CAB members in memory, compares full PE facts with
this catalogue, rechecks the prior sealed guest evidence, and detects drift
outside the two intentionally revised evidence files. The public test checks
catalogue consistency and rejects inconsistent export links, versions and
unsupported reference-loaded claims; it does not prove binary exports or
runtime audio. No compiler, aggregate, canonical rebuild or boot was run.
