# DSOUND production contract metadata acceptance

2026-10-07 — w34-audio-contracts. Metadata integration complete; sound-enabled
boot remains a separate milestone owned by **w33combatobservation**.

The production catalogue now contains exact `dsound.dll` ordinal **#1** as
DirectSoundCreate, stdcall/3 arguments/12 argument bytes, and **#2** as
DirectSoundEnumerateA, stdcall/2/8. Both return signed 32-bit HRESULT in EAX.
Pointers occupy four-byte guest slots; enumeration's first parameter is a
`guest_code_pointer`. Its ANSI callback remains stdcall/4/16, returning BOOL.
No named imports were added. The other 332 contract rows are unchanged.

Acceptance combines the completed [w33 review](status/w33-audio-catalogue.md),
[bundled export facts](../reversing/GAME_AUDIO_EXPORT_EVIDENCE.md), and
[sealed guest/SDK ABI](../reversing/GAME_AUDIO_IMPORT_ABI.md). The new source
record pins the ABI JSON hash and preserves both member hashes, archive hashes,
base/expansion paths, version-resource counts, export RVAs and scope. Versions
4.9.0.904 and 5.3.1.904 are two distinct bundled DLLs; four packaged copies are
not four independent implementations. SDK dsound.h is pinned at the existing
commit/hash. Export names do not establish arity; guest/SDK evidence does.

`reference_loaded_dll_verified` and `authenticode_verified` remain false;
`reference_loaded_dll` remains null. No reference Windows loaded-DLL claim is
made. Schema v1 requires HTTPS source URLs: the local evidence source explicitly
identifies its URL as the PE format specification, while `path`, `sha256` and
`artifacts` identify the actual local evidence. It does not pretend that the
Microsoft documentation URL hosts these binaries.

The ABI evidence JSON and historical reports are unchanged. Their statements
that production ordinal metadata is unknown describe the earlier milestone;
this document records its authorized replacement. `production_activation_ready:
false` remains documentary evidence, not an enforced runtime switch. Once the
boot owner regenerates and links the table, these ABI contracts permit matching
registered ordinal shims. Metadata acceptance is not sound activation approval.

## Actual verification

From the repository root:

```sh
python3 -B tools/recomp/import_contracts.py validate
python3 -B tests/astra_wave34/test_dsound_contracts.py
nice -n 10 python3 -B build/w34-audio-contracts/integration-i0wua13_/verify_integration.py
python3 -B tests/astra_wave33/test_audio_export_catalogue.py
python3 -B tools/recomp/test_import_contracts.py
python3 tools/repo_guard.py tree
```

Validation reports `334 contracts; 316 verified, 15 partial, 3 unverified`.
The new two-test suite freezes source/header/catalogue inputs, calls the actual
`build_game.emit_contracts()` without invoking the build driver, then compiles
that generated table with real dispatch/CPU/PE/memory code. Existing authored
PE/TEB test helpers supply two ordinal imports; authored shims check argument
order and return HRESULT bit patterns. GCC and Clang compile sequentially at
nice 10 with C11, Wall/Wextra/Werror. Both report:

```text
PASS DSOUND generated ordinals: stdcall 3/12 and 2/8; ESP/EIP; HRESULT EAX bits; unknown/arity/convention rejection
Source drift: []
```

Each ordinal tests success and high-bit failure results, return-address recovery,
ESP deltas 16/12 including the return address, stack canaries and EBX retention.
Installed unknown contracts reject previously cached bindings. Wrong shim arity
and cdecl mismatch reject before executing the shim; restoring registrations
restores successful dispatch. The production emitter stores identity, convention
and stack bytes only; return signedness/width is metadata, while the dispatch
fixture establishes unchanged 32-bit EAX transport. It does not implement sound.

Final generated output and frozen closure:
`build/w34-audio-contracts/verify-2xvyxeh4/`. `inputs.json`, compiler versions,
exact command JSON, compile/run logs, `contracts.c`, and `drift.json` are retained.
The earlier `verify-gqhjtvvg` also passed, before metadata formatting and a
clarification that readiness is documentary; the final run supersedes it.
The portable test creates a fresh unique directory on each invocation.

The local integration verifier checks the pre-edit catalogue against current
metadata, the sealed Game.exe hash, four pinned SDK inputs, and actual PE imports:

```text
PASS metadata delta: exactly DSOUND #1/#2 and two provenance sources; 332 other contracts unchanged
Expected integration drift: ["metadata/win32-import-contracts.json"]
PASS sealed Game.exe and four pinned SDK input hashes
PASS sealed PE audit: only DSOUND ordinal #1 stdcall/3/12 and #2 stdcall/2/8; no named imports
```

It retains `audit.json` privately. The w33 public consistency suite passed two
tests; the existing import-contract suite passed 33. The latter uses its existing
self-cleaning temporary directories under `build/codex-import-contracts`, an
output-location deviation from this task's requested unique subtree; no shared
archive/generated table was changed. All new persistent outputs are under
`build/w34-audio-contracts`. No aggregate, canonical rebuild, boot, installation,
git write, nested agent or schedule was used. The private CAB export verifier
was not replayed here: binary export proof is the completed w33 evidence; this
task rechecks its linkage, guest image/SDK identities and integration behavior.

## Separate MIX milestone: precise handoff

**w33combatobservation** remains sole boot/canonical owner; coordinate build
rules with **w34buildmedialanes** and runtime preparation with
**w33runtimeprepare**. This worker changed no registration or generated shared
archive. Before a separately authorized sound-enabled run:

1. Freeze the accepted production inputs and deliberately regenerate/link the
   production contract table through the normal owned build path. Confirm the
   installed `g_d2r_import_contracts` contains both exact ordinal stdcall rows.
   Keep installed catalogue checking active; do not bypass unknown contracts.
2. Initialize `d2r_game_audio_init` in MIX while the guest arena is alive.
   Check all failures. Merge the **complete** accepted game target set including
   supplements with `d2r_game_audio_merge_targets`; abort on collisions or
   failure. Give the same union/count to dispatch and `d2r_d2gfx_install`.
   Retain that allocated base through gfx uninstall and dispatch retirement.
3. Complete competing lane registrations, preserving broad audio/Bink stubs
   and cine callbacks. Then explicitly call `d2r_game_audio_register` with
   `D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED`. Freeze this order before guest entry.
   Named aliases cannot replace ordinal registrations. Abort startup on partial
   registration failure and retire dispatch; binding close does not undo the
   shared registry or make retry transactional.
4. Select one MIX output owner before guest execution. A directly owned host
   may use `d2r_game_audio_attach_sdl`; an Apple session uses
   `d2r_apple_session_open_audio` and its hooks/pause policy instead. Do not open
   both or manually render while attached. Check SDL subsystem/open failures,
   retain the subsystem reference, adapter, binding and arena for callbacks.
5. Stop/join guest producers before output close/join. Keep the adapter and
   arena alive until output callbacks have joined; then close the binding.
   Retire gfx/dispatch and free the retained union in their required order,
   and release CPU/TEB/image/arena resources only after borrowers are done.
   Session output ownership does not imply adapter/arena ownership.
6. Run a frozen sound-enabled guest path **without `-ns`**, actual lane order
   and installed production catalogue. Capture ordinal calls, HRESULT handling,
   stack recovery, COM retention across gfx install/uninstall, output ownership
   and joined shutdown. Physical playback, optional 3D/EAX fallback and Bink
   movie audio require separate acceptance; authored ABI tests prove none of
   them. Refer to [binding](GAME_AUDIO_BINDING.md),
   [composition](AUDIO_COMPOSITION.md) and
   [async lifetime](AUDIO_ASYNC_LIFECYCLE.md) for the existing fixture evidence.
