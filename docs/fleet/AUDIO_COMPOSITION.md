# Authored audio, Bink and gfx composition

2026-10-07 — w29-audio-composition. The current game audio binding, existing
cine binding and native gfx target installer coexist in one authored arena
through **real dispatch**. Clang ASan/UBSan passed 374 checks. Passing gfx the
original game table instead of the audio/game union is a demonstrated failure:
the negative run loses audio targets at the fixture's retention assertion.
No production code, import catalogue, boot wiring or decoder interface changed.

## What the fixture establishes

[The test](../../tests/astra_wave29/audio_composition_test.c) links the actual
PE loader, dispatcher, CPU, Winshim, arena, DirectSound adapters/mixer, audio
stubs, cine binding, game audio binding and gfx driver/raster/palette. It uses
five tiny authored PE images for named import thunks; registration and dispatch
are not intercepted. The authored game target performs an actual return through
CPU registers. Every invoked import/COM/gfx target checks ESP and EIP recovery.

The test registers broad audio stubs and a separate authored sentinel import,
then caches Bink setup, DirectDrawCreate, the sentinel and an intentionally
competing named DirectSoundCreate shim. It installs explicit cine callbacks and
opens an authored file before audio initialization. Undecided audio registration
leaves the cached competitor intact; explicit replacement routes that same
cached import to the real DirectSound adapter. Cached unrelated imports and the
authored game target remain callable after replacement, gfx install, gfx
uninstall and audio close. DirectDrawCreate still returns its documented failure
and clears its output pointer. The Bink setup stub still returns zero; this is
retention evidence, not successful sound setup.

A synthetic cine backend supplies width 320, height 200, exact count 19 and
verified-mode value zero as **authored contract values**. Its bytes spell
`authored`; they are not a Bink file. Backend open verifies the binding's initial
unknown metadata values. Guest BinkOpen/BinkClose traverse real import thunks,
audio stubs and the existing cine binding; object prefix fields and retained
source bytes are checked. The original object survives audio/gfx setup, closes
once, and the next open obtains a fresh monotonic slot. Its close still reaches
the backend after game audio has closed. The caller's file remains valid after
Bink close. Callback removal and binding destruction precede arena destruction.

The full audio target table is compared by address **and function pointer**
before gfx installation, after installation, after a rejected gfx collision and
after uninstall. Real gfx Detect executes via the installed guest table and its
call counter advances. Real COM AddRef/Release executes with gfx installed and
after uninstall; a live buffer holds the device's second reference. Uninstall
removes gfx dispatch entries, restores all original mode-table words and retains
the audio/game base. That base is freed only after dispatch shutdown.

Two concrete collision checks exercise rejection without replacing the active
dispatch table: an audio union whose base is already the audio table, and a gfx
install whose base contains `D2R_D2GFX_CODE_VA`. The latter runs with gfx already
installed; it makes no claim about first-install failure mapping rollback.

A live COM buffer is filled through Lock/Unlock and played with authored stereo
PCM. An explicit synchronous output backend receives the actual runtime renderer
and checks exact samples `(0.125, -0.25)` both at start and inside close. Close
also observes the still-mapped adapter and an arena sentinel. It clears its
renderer before returning; adapter shutdown then unmaps the adapter. Both output
and decoder close counts are checked before arena destruction. This tests
ordering and live-resource availability, **not** asynchronous callback joining.
SDL support is linked because the binding references it, but this test opens no
SDL device and does not repeat wave-26 SDL verification.

## Exact verification and frozen inputs

Executed from the repository root:

```sh
nice -n 10 python3 build/w29-audio-composition/verify.py
python3 tools/repo_guard.py tree
```

Final output:

```text
compile exit 0
audio composition: PASS real dispatch, cached import retention, Bink lifecycle, gfx union/collision/uninstall, PCM and output-before-arena (374 checks)
wrong-base exit 1 FAIL line 171: found && found->fn==audio[i].fn
Source drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Evidence directory: `build/w29-audio-composition/run-o32xfy9p/`. Its 62 frozen
project inputs are hashed in `inputs.json`; exact compiler argv is in
`command.json`, compiler identity in `compiler.txt`, and outputs in
`compile.log`, `positive.log`, `wrong-base.log`, `drift.json`. Compiler:
Clang 22.1.8; C11, O1, Wall/Wextra/Werror, ASan+UBSan, no sanitizer recovery,
frame pointers, no strict aliasing, pthread and libm, existing SDL3 via
pkg-config. One compiler at a time, `nice -n 10`, unique output directories;
each executable had a 15-second timeout. No compiler/system library was vendored.

Frozen Bink interface SHA-256:

- `platform/host/cine_binding.h`: `343dc8040cf7ff8ebd03794c00aa9c0186d6d7c4d4f86083be63639d86122310`
- `platform/host/cine_binding.c`: `50789a999c533b6567a194b4ac45d045b322cd01fdeb513d76ac8f32cce5920b`
- `runtime/include/d2r/audio_stub_adapters.h`: `f19799c2462b7e194e55afb454413d5e54230956140b74ab786a8a245caa2286`

The test does not include `cine.h` or link `cine_ffmpeg.c`; the active metadata
owner's work is outside this frozen closure. An initial frozen run,
`run-rrqckoso`, compiled cleanly but failed the fixture's mistaken device
reference-count expectation (it omitted the live buffer's parent reference).
The final fixture corrects 2/1 to 3/2. No failing run is acceptance evidence.
The negative mode intentionally exits at its first assertion and does not
exercise cleanup; only the positive run establishes teardown behavior.

Portable fresh-checkout reproduction (existing Clang and SDL3 development files
required; no installation):

```bash
set -euo pipefail
mkdir -p build/w29-audio-composition
out=$(mktemp -d "$PWD/build/w29-audio-composition/check-XXXXXXXX")
mkdir -p "$out/source/runtime" "$out/source/platform/host" "$out/source/tests/astra_wave29"
cp -R runtime/include "$out/source/runtime/"
cp platform/host/{game_audio_binding,cine_binding,sdl_audio}.h "$out/source/platform/host/"
sources=(tests/astra_wave29/audio_composition_test.c platform/host/game_audio_binding.c platform/host/cine_binding.c platform/host/sdl_audio.c)
for name in dsound_adapters audio_stub_adapters d2gfx_driver raster palette mixer winshim dispatch cpu pe_image address_space; do
  sources+=("runtime/src/$name.c")
done
mkdir -p "$out/source/runtime/src"
for source in "${sources[@]}"; do cp "$source" "$out/source/$source"; done
cd "$out/source"
nice -n 10 clang -std=c11 -O1 -g -Wall -Wextra -Werror \
  -fno-strict-aliasing -fsanitize=address,undefined \
  -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Iruntime/include -Iplatform/host "${sources[@]}" \
  $(pkg-config --cflags --libs sdl3) -pthread -lm -o "$out/test"
export TMPDIR="$out" ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
timeout 15s "$out/test"
rc=0
timeout 15s "$out/test" --wrong-gfx-base >"$out/negative.log" 2>&1 || rc=$?
test "$rc" = 1
rg -F 'found && found->fn==audio[i].fn' "$out/negative.log"
```

## Integration limits and handoff

This validates the table/lifecycle invariant proposed in
[GAME_AUDIO_BINDING](GAME_AUDIO_BINDING.md),
[BINK_BINDING_REVIEW](BINK_BINDING_REVIEW.md) and the
[exact audio ABI activation contract](../reversing/GAME_AUDIO_IMPORT_ABI.md).
The host must pass the same complete audio/game union to dispatch and gfx,
retain it through gfx uninstall and dispatch retirement, freeze competing import
registration order, preserve broad Bink stubs/callbacks, and close its single
output owner while arena memory remains alive. Closing the binding does not
reset the shared registry. Collision failures must abort the attempted install.

The authored fixture installs no production contract catalogue. Its named
DirectSound imports are synthetic adapter tests, **not** additions to the exact
1.14b import inventory. The actual game uses DSOUND ordinals 1/2; guest-side
identity evidence exists, DLL export verification remains absent, and the
production catalogue still gates dispatch. This result supplies no new ordinal
or name acceptance. It does not validate 3D/EAX, production initialization,
real sound, Bink decoding/frame/copy/timing/movie audio, physical output, Apple
SDK/device operation, worker races, or allocation/unmap failure recovery.

No boot, canonical archive, aggregate suite, installs, git writes, nested agents
or schedules were used. Runtime and other owners' dirty files were read-only.
Wave-26 registry/reload remains sole boot/canonical owner; wave-28 identity and
metadata owners retain Apple CMake and decoder files. Build registration is a
proposal for the build owner; this task changes no Makefile or CI lane.
