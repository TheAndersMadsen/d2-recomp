# audio-adapters — wave 10

State: **owned software audio implementation complete; integration blocked on
other owners**. Native guest COM → mixer → exact WAV and SDL3 dummy callback
proofs pass. No real-game sound / physical CoreAudio / iPhone audio claim.

## READY TO COMMIT

- runtime/include/d2r/dsound_adapters.h
- runtime/src/dsound_adapters.c
- tests/astra_wave10/audio_adapter_test.c
- tests/astra_wave10/audio_run.py
- tests/astra_wave10/audio_inventory.py
- docs/reversing/adapters/AUDIO.md
- docs/reversing/adapters/AUDIO_STUBS.md
- docs/fleet/status/audio-adapters.md
- docs/fleet/outbox/audio-adapters.md

Dependency: asset-finisher's additive `runtime/src/mixer.c` fix must accompany
this adapter (multi-voice test proves it is needed). Build-steward already added
test-audio-adapters and test-audio-adapters-sanitize. No git writes performed.

## Verified commands and exact results

`nice -n 10 make CC=gcc test-audio-adapters`

```
OUTPUT: build/audio-adapters/verify-kpg_a98i
audio adapters: PASS (12916 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

`nice -n 10 python3 tests/astra_wave10/audio_run.py --cc clang`

```
OUTPUT: build/audio-adapters/verify-ossrbrq4
audio adapters: PASS (12916 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

`nice -n 10 python3 tests/astra_wave10/audio_run.py --cc gcc --sanitize --sdl --sdl-source build/asset-finisher/draft/sdl_audio.c`

```
OUTPUT: build/audio-adapters/verify-e_zkcys3
SDL3 callback: 10240 frames, 20480 nonzero samples
audio adapters: PASS (12946 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

The final SDL run uses ASan+UBSan, leak detection, -Wall -Wextra -Werror and O1.
Clang ASan/UBSan before the additional ordinal-IAT fixture also passed 12898
checks (`build/audio-adapters/verify-gnqtdi2v`). Latest nonsanitized Clang and
sanitized GCC above include the IAT fixture. Both compilers also compile the
native adapter at O1 with -Wall -Wextra -Werror; a GCC nonsanitized O1 warning
in the separately owned mixer is reported below. Runner normal default matches
Makefile O0; `--opt 1`/`--opt 2` explicitly requests optimized coverage.

Proof WAV: `build/audio-adapters/verify-e_zkcys3/guest-pcm.wav` (48 kHz stereo
signed 16-bit; 100 ms, 1 kHz square wave). Exact compile command in that run's
`compile.txt`, results in `test.log`. SDL dummy output demonstrates callback
routing, not a physical playback device.

`nice -n 10 python3 tests/astra_wave10/audio_inventory.py > build/audio-adapters/inventory-facts.json`

- DSOUND imports ordinals 1,2; WINMM only timeGetTime; Bink has 9 imports.
- Public 3DBuffer and IKsPropertySet GUID immediate references found; no
  immediate IDirectSoundNotify references in the canonical P-code export.
- Current naming metadata read: BINK_PlayVideoFile, boot_sound_init alias,
  D2SOUND_10032; all metadata confidence medium.
- Full instruction addresses/method candidate offsets and name facts are
  in the JSON; interpreted call-site inventory is in AUDIO.md. Ghidra raw
  analysis remains only under build/audio-adapters/inventory-*.json.

`python3 tools/repo_guard.py tree`

```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Required aggregate: failed outside audio ownership

`nice -n 10 python3 build/audio-adapters/check_shared.py` creates a complete
private source/fixture snapshot, then runs:

```
nice -n 10 make -j3 CC=gcc 'CFLAGS=-std=c11 -O0 -g -Wall -Wextra -Werror' \
  PYTHON=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/venv/bin/python \
  poc test runtime
make poc test runtime: 2
```

Log: `build/audio-adapters/shared-rvmrm4bg/make.log`. POC and test complete;
runtime fails kernel32_sync_test.c:362–368 (registration count/name/arity
expectations, then segmentation fault) and files_adapter_test.c:278 (count).
Audio failure-stub and mixer tests pass. These same owner source/test files
were checked unchanged since the snapshot; no unjustified rerun performed.
Requests are in the outbox. The aggregate is **not claimed green**.

## Remaining owner actions

1. **boot-lead / host / Apple:** initialize/register adapter; merge its sorted
   native COM targets with game+gfx targets; wire the SDL callback; close/join
   SDL before adapter shutdown; exercise the sound-on game path. Pause API is
   published and routed to apple-shell.
2. **adapters:** verify DSOUND #1/#2 catalogue ABI using provided primary export
   evidence. Production catalogue still says unknown; dispatcher correctly
   refuses real-game binding until fixed. Synthetic fixture uses explicit
   verified-shaped contracts and tests both ordinals.
3. **asset-finisher / orchestrator:** publish the already-tested SDL backend
   currently in build/asset-finisher/draft/sdl_audio.c (path has no owner in
   roster); fix GCC O1 `float s[2], t[2]` maybe-uninitialized warning in mixer.
   This is recorded, not suppressed. Extended mixer cursor API was unnecessary.
4. **adapters / build-steward:** repair shared aggregate contract-test failures.

Unsupported features are explicit: 3D/EAX/hardware, notifications, DS8 effects,
primary writes/WRITEPRIMARY, Bink import decoding. The binary's software stereo
fallback is verified; music/client stream routes are mapped, but specific
speech asset playback and cinematic audio remain unverified in the native game.

NEXT: merge the dispatcher/host/catalogue changes and run a real sound-on
Game.exe menu/music sequence with the native SDL backend.
