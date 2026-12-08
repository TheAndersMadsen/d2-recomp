# w12-audio — terminal bounded implementation

STATUS: **owned lifecycle implementation done; host/boot integration partial**.
New output hooks connect the existing renderer to host-owned SDL stream
creation/start/close without linking SDL into the runtime. Shutdown now closes
and joins attached output before freeing COM/PCM/mixer state. Close preserves
COM, cursor and pause state for reopen. Start failures clean up the stream.
Host must serialize lifecycle calls, stop guest threads before shutdown and
keep its context/SDL subsystem/arena alive through shutdown. Single session.

Predecessor findings/history retained in status/audio-adapters.md and
outbox/audio-adapters.md. Inherited dirty changes preserved; no git writes,
peer file edits, new agents, installs, canonical builds or actual boot runs.
No physical audio device, Apple SDK/device, game sound, gameplay, networking
or determinism acceptance is claimed. No global package acceptance inferred.

## READY TO COMMIT — exact file list

- runtime/src/dsound_adapters.c
- runtime/include/d2r/dsound_adapters.h
- tests/astra_wave10/audio_adapter_test.c
- tests/astra_wave10/audio_run.py
- docs/reversing/adapters/AUDIO.md
- docs/reversing/adapters/AUDIO_STUBS.md
- docs/fleet/status/w12-audio.md
- docs/fleet/outbox/w12-audio.md

Failure stub C/header/test and inherited audio_inventory.py are unchanged in
this wave. Existing untracked adapter baseline is included in the files above;
root must review against predecessor evidence rather than assume it committed.
Private evidence only: build/w12-audio/** (never stage).

## VERIFY — executed commands and output

New C was drafted under build/w12-audio/draft and only copied into owned source
paths after both compilers and sanitizer tests passed. All compiles sequential,
nice10, C11 Wall/Wextra/Werror, private frozen sources and output. Runner now
freezes project C/headers, records inputs.json, compile.txt, drift.json and
test.log in each unique output dir. Executables have a bounded 30-second timeout.

`nice -n 10 python3 build/w12-audio/draft/tests/astra_wave10/audio_run.py --cc gcc --opt 1 --sdl`

```
OUTPUT: build/w12-audio/verify-qx7huvnt
Source hash drift: 0 files
SDL3 callback: 10240 frames, 20480 nonzero samples
audio adapters: PASS (13039 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

`nice -n 10 python3 build/w12-audio/draft/tests/astra_wave10/audio_run.py --cc clang --opt 1 --sdl`

```
OUTPUT: build/w12-audio/verify-op1el33v
Source hash drift: 0 files
SDL3 callback: 9216 frames, 18432 nonzero samples
audio adapters: PASS (13039 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

`nice -n 10 python3 build/w12-audio/draft/tests/astra_wave10/audio_run.py --cc gcc --sanitize --sdl`

```
OUTPUT: build/w12-audio/verify-2kcbmwxu
Source hash drift: 0 files
SDL3 callback: 9216 frames, 18432 nonzero samples
audio adapters: PASS (13039 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

`nice -n 10 python3 build/w12-audio/draft/tests/astra_wave10/audio_run.py --cc clang --sanitize`

```
OUTPUT: build/w12-audio/verify-8tfmt_pa
Source hash drift: 0 files
audio adapters: PASS (13012 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

For the four private-draft commands, OUTPUT is relative to the draft ROOT:
actual path prefix is build/w12-audio/draft/build/w12-audio/verify-*.

Final published source command (also a root rerun command):
`nice -n 10 python3 tests/astra_wave10/audio_run.py --cc clang --sanitize --sdl`

```
OUTPUT: build/w12-audio/verify-i3au2q05
Source hash drift: 0 files
SDL3 callback: 10240 frames, 20480 nonzero samples
audio adapters: PASS (13039 checks, 0 failures)
WAV proof: PASS (4800 stereo frames; every PCM sample exact)
```

Other root rerun commands:
`nice -n 10 python3 tests/astra_wave10/audio_run.py --cc gcc --opt 1 --sdl`
`nice -n 10 python3 tests/astra_wave10/audio_run.py --cc clang --sanitize`

`python3 tools/repo_guard.py tree`

```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check` -> exit 0, no output (tracked diff only).

Peer freeze SHA-256 manifest: build/w12-audio/peer-inputs.json; comparison at
publication: `Peer hash drift: []`, build/w12-audio/peer-drift.json. Final
published compile additionally records zero drift in its own manifest.

## Coverage and unresolved integration

Regression checks cover invalid hooks, missing initialization, wrong mode,
double open, failed open/start, copied hook table, repeated close/shutdown,
paused close/reopen and retry. Teardown is exercised with shared duplicate PCM,
extra buffer refs, a released device kept alive by children, and an outstanding
Lock. A close worker renders while close joins; real SDL dummy callbacks also
stop before guest COM allocations are released. Both adapter restart and
non-SDL linkage pass. No changes to reference-count semantics were necessary.

PROPOSALS: w12-boot/session/apple must consume the hook seam, register imports,
merge COM targets into every game/gfx table and run sound-on game evidence.
Exact wrappers/order are in AUDIO.md and own outbox. w12-adapters must verify
production DSOUND ordinal 1 stdcall/12 and 2 stdcall/8 metadata: catalogue still
unverified/unknown at handoff; synthetic tests intentionally use explicit ABI
contracts. No catalogue edit in this package. Existing published mixer and SDL
backend remain dependencies owned by w12-mixer; no edits to them here.

Reserved build-steward aggregate gate was not duplicated. Prior sync/files
fixture and mixer-warning blockers were reported fixed in this wave's brief;
this package does not independently claim the global gate passed.

NEXT: host/boot owners connect the tested hooks and verified catalogue, then
boot owner alone obtains actual sound-on game evidence. Root reviews/commits.
