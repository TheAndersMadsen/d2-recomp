# DirectSound output integration: bounded wave25 evidence

2026-10-07, w25-audio-check. The authored-PCM regression passes on the frozen
closure with GCC, Clang and Clang ASan/UBSan. Three deliberately broken private
implementations are rejected. No runtime defect was reproduced in the tested
semantics; no runtime files were changed. This is not audible-game, hardware,
Apple-device, Bink audio or full DirectSound conformance evidence.

Read before work: `docs/FLEET.md`, `docs/fleet/README.md`, wave24/25 rosters,
w15-app-audio status/outbox, w12-mixer status/outbox and the existing
`docs/reversing/adapters/AUDIO.md` contract. No applicable AGENTS.md was found.
Inherited dirty work, active Bink/Winshim and address-space ownership were
preserved. No canonical builds, game assets, installs, git writes or aggregates.

## Traced path and test boundary

`tests/astra_wave25/audio_integration_test.c` creates a real guest arena and
native dispatcher. DirectSoundCreate uses its published synthetic dispatch
identity. Buffer creation, Lock/Unlock, Play, GetStatus/GetCurrentPosition,
Stop, DuplicateSoundBuffer and Release use guest vtable slots and guest stack
arguments; every call checks stdcall stack cleanup and return EIP. Registration
is called, but this test does not bind a PE import/IAT or test name/ordinal
resolution (the existing wave10 adapter test covers that separately).

In `runtime/src/dsound_adapters.c`, Unlock publishes the guest spans to shared
native PCM under the adapter mutex. `prepare` reads that shadow, advances the
source cursor and makes up to 256 frames of scratch samples. Render submits
transient voices to `runtime/src/mixer.c`, which produces stereo float output.
The host must pull `d2r_dsound_render_callback`, not independently advance the
internal mixer. A deterministic capture backend receives that callback through
`d2r_dsound_output_open`; there are no simultaneous manual render calls.

The second phase uses the actual `platform/apple/apple_audio.c` hook table,
`platform/host/sdl_audio.c` open/start/close and the real SDL3 dummy backend.
GNU-style linker wrapping inspects `SDL_PutAudioStreamData` arguments, then
forwards them to the real SDL function and checks success. Thus its oracle
checks PCM at backend submission, beyond the renderer entry. It does not inspect
SDL conversion/device consumption or acoustic output. The build recipe is a
Linux linker lane, not an Apple linker or SDK compatibility test.

## Assertions and negative controls

The deterministic phase checks distinct left/right authored signed 16-bit PCM
at 48 kHz, with an independent integer-to-float oracle:

- A 513-frame pull spans three adapter chunks and many four-frame loop wraps;
  both channel samples, loop status and byte cursor are checked.
- A live Lock spanning frame 3 then frame 0 changes neither output nor shadow
  before Unlock. An invalid oversized Unlock is rejected without publication;
  the original lock remains usable. Valid Unlock publishes both wrapped spans.
- Stop emits silence without advancing the cursor; Play resumes from it.
  Host pause also preserves the cursor. One-shot completion resets the cursor,
  clears playing status and subsequent pulls are silent.
- DuplicateSoundBuffer observes storage updated through the original after
  duplication. Releasing the original leaves the duplicate functional;
  releasing the actively looping duplicate leaves subsequent pulls silent.
- Output close is idempotent. The final real SDL phase loops constant but
  distinct stereo samples, requires at least two submissions within three
  seconds, and closes/joins the backend before freeing buffer/arena state.

SDL assertions use atomics on the callback thread; CHECK and guest COM remain
on the main thread. Constant PCM avoids an assumed callback schedule. The
three-second callback deadline is a bounded liveness condition, not a claim
about latency or real-time scheduling. Submission count may vary with load.

Private mutations, each compiled with GCC against the same frozen closure:

1. Suppress the second wrapped-span Unlock copy: rejected at the output sample
   oracle, exit 1 (`FAIL line 102`).
2. Make Stop a no-op: rejected by stopped cursor/status, exit 1 (`FAIL line 147`).
3. Zero samples in the SDL backend after rendering: deterministic checks pass,
   but the real submission oracle rejects them, exit 1 (`FAIL line 179`).

These are sensitivity controls, not defects claimed in the live implementation.
They alter private copies only. No broad adapter/mixer/session suite was rerun.

## Executed commands and results

Private snapshot: `build/w25-audio-check/run-l7zyusio/source/`.
The snapshot contains the seven runtime C files named below, the two platform
C files, runtime headers and platform headers. `inputs.json` records SHA-256;
`audit-sha256.json` separately records read-only boot/app audit files. Project
compilation inputs stayed frozen throughout all six sequential compilations.
System compiler/SDL libraries were not vendored or frozen.

Exact executed drivers (their compiler commands are logged verbatim):

```sh
python3 build/w25-audio-check/run-l7zyusio/verify.py > build/w25-audio-check/run-l7zyusio/verify.log 2>&1
python3 build/w25-audio-check/run-l7zyusio/negative.py > build/w25-audio-check/run-l7zyusio/negative.log 2>&1
```

Linux aarch64; GCC 16.1.1, Clang 22.1.8, SDL3 3.4.16. Each compiler used
`nice -n 10`, C11, `-O1 -g -Wall -Wextra -Werror -fno-strict-aliasing`,
`-pthread -lm`, pkg-config SDL3 flags and
`-Wl,--wrap=SDL_PutAudioStreamData`. Sanitizers added
`-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`.
Each run used `timeout 15s`; sanitizer environment was
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`.

GCC, Clang and Clang sanitizer each exited 0 and printed:

```text
audio integration: PASS guest refill/Unlock isolation, wrap/chunks, stop/resume, pause, one-shot, duplicate/release
audio integration: PASS SDL dummy exact stereo submissions (2 blocks), 4376 checks
```

No sanitizer diagnostics. Logs/commands are under `verify-5jg3dhs4/`.
Negative logs and commands are under `negative-sz46clil/`; the driver printed:

```text
negative controls: PASS (3/3 deliberately broken implementations rejected)
```

Freeze/live comparison reported only `platform/host/cine_binding.h` drift in
the broad header snapshot; it is not included by this audio translation-unit
closure. Frozen input verification is not acceptance of other agents' later
changes. The published test is byte-identical to the tested frozen copy.
Private scripts/snapshots are local evidence, not shipped dependencies.

For a fresh checkout rerun, this standalone recipe freezes the required
project files and runs only this regression, sequentially with fresh outputs:

```bash
set -euo pipefail
mkdir -p build/w25-audio-check
out=$(mktemp -d "$PWD/build/w25-audio-check/verify-XXXXXXXX")
mkdir -p "$out/source/runtime" "$out/source/platform/host" "$out/source/platform/apple" "$out/source/tests/astra_wave25"
cp -R runtime/include "$out/source/runtime/"
mkdir -p "$out/source/runtime/src"
sources=(tests/astra_wave25/audio_integration_test.c)
for name in dsound_adapters mixer winshim dispatch cpu pe_image address_space; do
    sources+=("runtime/src/$name.c")
done
sources+=(platform/host/sdl_audio.c platform/apple/apple_audio.c)
for source in "${sources[@]}"; do cp "$source" "$out/source/$source"; done
cp platform/host/sdl_audio.h "$out/source/platform/host/"
cp platform/apple/apple_audio.h "$out/source/platform/apple/"
cd "$out/source"
sha256sum "${sources[@]}" > "$out/sources.sha256"
for lane in gcc clang clang-san; do
    compiler=$lane
    extra=()
    if [ "$lane" = clang-san ]; then
        compiler=clang
        extra=(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    fi
    nice -n 10 "$compiler" -std=c11 -O1 -g -Wall -Wextra -Werror \
        -fno-strict-aliasing -Iruntime/include -Iplatform/host -Iplatform/apple \
        $(pkg-config --cflags sdl3) "${extra[@]}" "${sources[@]}" \
        -Wl,--wrap=SDL_PutAudioStreamData -pthread -lm $(pkg-config --libs sdl3) \
        -o "$out/$lane"
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
        timeout 15s "$out/$lane"
done
```

## Remaining integration gaps and proposals

The bounded invariants above need no runtime correction. The test is a manual
Linux/SDL regression, not a registered Makefile/CI lane; registration belongs
to the build owner. Proposed link set is exactly the recipe above, with no
`audio_stub_adapters.c` or Bink dependency.

Read-only audit snapshots of `platform/host/boot_probe.c` and
`platform/apple/app_main.c` contain no direct `d2r_dsound_init`,
`d2r_register_dsound_adapters` or output-attachment calls. The optional
`apple_session_open_audio` facility exists and w15 documents its ownership,
but these observations do not prove which dynamically assembled boot adapter
lane runs. No guest audio execution or boot import selection was tested here.
The world owner must establish actual MIX initialization, real adapter
registration, preservation of COM targets in merged game/gfx dispatch tables,
and host output attachment before making a game-audio claim. Audit the active
stub/real registration order with the Bink owner before enabling it; do not
replace their audio_stub/Winshim work based on this test.

Next valuable evidence: a world-owner-controlled startup trace through actual
guest buffer creation/refill to host PCM submission, with callback shutdown
joined before guest arena release. Codec decoding, arbitrary-rate resampling,
concurrent COM/VM mutation, registration precedence, device replacement and
physical playback remain outside this focused regression.
