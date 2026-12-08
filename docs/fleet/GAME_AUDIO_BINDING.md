# Optional game audio binding

2026-10-07 — w26-audio-wiring. The new host module combines explicit adapter
initialization, approved import registration, output attachment and ordered
close. It is not activated in boot or the Apple app. Existing runtime output
hooks and Apple session ownership were reused as contracts; no equivalent
combined host binding was found. No real-game or acoustic audio claim.

## Contract and integration proposal

`platform/host/game_audio_binding.h` is the public contract. Initialization
accepts MIX/SILENT/DISABLED, reserves the adapter through its existing runtime
API and leaves imports, dispatch and output untouched. Registration requires
`D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED`; undecided registration does nothing.
This is an explicit host policy decision, not automatic conflict detection:
the registry has no introspection or transaction API. The four real entries
replace DirectSoundCreate/DirectSoundEnumerateA and ordinals 1/2, including
cached bindings. Partial registration failure poisons further registration
attempts on the binding; abort startup and retire dispatch. Close intentionally
does not reset the shared registry. Later competing registrations can override
these entries; the host must freeze lane order before guest execution.

`d2r_game_audio_merge_targets` allocates a sorted union without installing it,
rejects collisions and malformed base ordering, and leaves outputs unchanged
on failure. The caller owns the result independently of the binding lifetime.

Proposed changes for **w24-world-play only**, pending precedence agreement with
**w23-bink-lifecycle** and lifecycle coordination with **w25-session-check**:

1. In `platform/host/boot_probe.c`, immediately before the current
   `d2r_dispatch_init(mem, g_d2r_targets, g_d2r_target_count)`, opt-in init the
   binding and merge game/audio targets. Initialize dispatch using the union.
2. In the adjacent `g_d2gfx_native` block, pass that SAME union/count to
   `d2r_d2gfx_install`. Its implementation installs game+gfx targets; passing
   the original game table would discard audio COM methods. Preserve the union
   through gfx uninstall (which restores its borrowed base) and dispatch
   shutdown, then free it. The focused test checks a synthetic base union;
   it does not execute the gfx module or prove the production composition.
3. After the frozen `g_d2r_boot_lanes` registration loop and before guest entry,
   explicitly approve real DirectSound registration only after agreeing stub
   precedence. Do not remove the whole audio_stub lane: it also owns Bink and
   other imports. Ordinals 1/2 remain deferred/unverified in the stub catalogue;
   this helper does not verify their production ABI or bypass contracts.
4. For a host owning output directly, attach SDL after registration and before
   guest execution. For Apple, retain the existing single session output owner:
   use `d2r_apple_session_open_audio` with Apple SDL hooks instead of binding
   attach, initialize/quit SDL at the host layer, and keep pumping its pause
   policy. No app startup gate or session implementation is changed here.
5. Stop/join guest workers, let session join close output if it owns output,
   then close the binding while arena memory is alive. The direct binding path
   closes/joins SDL callbacks before adapter shutdown. Retire gfx, dispatch,
   TEB/CPU/image references and arena using their existing owner contracts.
   Never free the arena in the worker before main finishes output join.

All lifecycle APIs require external serialization; no concurrent process
owners or reentrant lifecycle hooks. SDL attach owns exactly one subsystem
reference using SDL_InitSubSystem (the existing convenience init skips a
reference when already initialized). Failure and detach balance that reference.
Detach permits route reopening without discarding COM buffers. SILENT and
DISABLED reject output attachment. Do not manually render while attached.
Runtime shutdown returns void and discards unmap results; the binding cannot
report/retry those failures or establish memory-recovery safety. Arena teardown
remains the memory/session owner's responsibility.

## Focused verification

Authored PE and PCM only; actual dsound, mixer, dispatch, PE, Winshim, CPU,
address-space and SDL modules linked. Existing peer sources were read-only.
The test proves sorted target retention/collision rejection; unapproved
registration leaves previously cached name/ordinal shims intact; approved
registration replaces both cached imports with actual DirectSoundCreate;
guest COM buffer creation/Lock/Unlock/Play reaches exact distinct stereo PCM
at real SDL_PutAudioStreamData, then forwards to SDL's actual dummy stream.

It checks failed SDL start cleanup/retry, duplicate attach refusal, detach and
reopen, live-buffer shutdown, two complete arena cycles, caller-owned SDL
reference preservation, invalid mode and occupied-region init failure, and
non-MIX attachment rejection. The real SDL destroy contract joins callbacks;
ASan/UBSan exercises teardown with live PCM. A short post-close observation is
an extra check, not a scheduling proof or thread-race detector. SDL liveness
uses a three-second deadline; each executable has a fifteen-second timeout.

Executed drivers from repository root:

```sh
python3 build/w26-audio-wiring/verify.py
python3 build/w26-audio-wiring/negative.py
```

Final frozen closure: `build/w26-audio-wiring/run-m88nam8_/source/`.
`inputs.json` hashes every copied project input; `*-command.txt` records exact
compiler invocations; `*-compile.log`, `*-run.log`, `drift.json` hold results.
System compilers/SDL are not vendored. GCC, Clang and Clang ASan/UBSan with leak
detection each exited 0, no diagnostics:

```text
game audio binding: PASS merge, explicit cached import precedence, SDL failure/retry, PCM, close/reopen, two arena cycles (196 checks)
drift: []
```

Private negative controls based on `run-6ahvsw22` (same functional test, before
correcting its PE fixture comment) compiled with GCC and each exited 1:

```text
implicit-registration exit 1 FAIL line 162: d2r_game_audio_register(b,D2R_GAME_AUDIO_REGISTRATION_UNDECIDED)==-1
sdl-zero exit 1 FAIL line 186: atomic_load(&bad_samples)==0
negative controls: PASS (2/2 rejected)
```

Logs: `build/w26-audio-wiring/negative-8i16ahmo/`. Mutations only in private
copies: bypass approval; zero backend PCM after rendering. An initial GCC
attempt failed for an unused image variable; adding the actual thunk-count
assertion resolved it. No failing result is treated as acceptance.

Portable fresh-checkout Linux recipe (one compiler at a time, frozen inputs):

```bash
set -euo pipefail
mkdir -p build/w26-audio-wiring
out=$(mktemp -d "$PWD/build/w26-audio-wiring/check-XXXXXXXX")
mkdir -p "$out/source/runtime/src" "$out/source/platform/host" "$out/source/tests/astra_wave26"
cp -R runtime/include "$out/source/runtime/"
cp platform/host/{sdl_audio,game_audio_binding}.h "$out/source/platform/host/"
sources=(tests/astra_wave26/game_audio_binding_test.c platform/host/game_audio_binding.c platform/host/sdl_audio.c)
for name in dsound_adapters mixer winshim dispatch cpu pe_image address_space; do
    sources+=("runtime/src/$name.c")
done
for source in "${sources[@]}"; do cp "$source" "$out/source/$source"; done
cd "$out/source"
for lane in gcc clang clang-san; do
    compiler=$lane
    extra=()
    if [ "$lane" = clang-san ]; then
        compiler=clang
        extra=(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    fi
    nice -n 10 "$compiler" -std=c11 -O1 -g -Wall -Wextra -Werror \
        -fno-strict-aliasing -Iruntime/include -Iplatform/host \
        "${extra[@]}" "${sources[@]}" $(pkg-config --cflags --libs sdl3) \
        -Wl,--wrap=SDL_PutAudioStreamData -Wl,--wrap=SDL_ResumeAudioStreamDevice \
        -pthread -lm -o "$out/$lane"
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
        timeout 15s "$out/$lane"
done
```

Not a registered Makefile/CI lane; build owner may adopt this exact closure.
No canonical or boot builds, aggregate tests, installations, git writes,
Bink changes, Apple SDK/device tests, physical playback, production contract
catalogue or real guest startup trace. The product wiring gap remains open
until the sole world owner applies and validates the coordinated call sites.
