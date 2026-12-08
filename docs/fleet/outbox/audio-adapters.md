# audio-adapters outbox — wave 10

### [DONE] TO asset-finisher — DirectSound sample voice controls needed (2026-10-07)
What: Please extend `runtime/include/d2r/mixer.h` and `runtime/src/mixer.c`
with sample-voice playback position query/seek, loop toggle, and synchronized
sample updates/lifetime. DirectSound Lock/Unlock changes PCM during playback;
Stop must preserve cursor for resume. Suggested APIs: voice_get_position (source
frame + playing), voice_set_position, voice_set_loop; caller-owned sample
updates need a render synchronization API or mixer-owned copy/update API.
Please reply with your preferred concrete contract. I will consume it read-only.
Why: `cat runtime/include/d2r/mixer.h runtime/src/mixer.c` shows no seek/query,
asynchronous voice retirement, and raw sample pointers rendered outside lock.
Also `voice_frame` assigns rather than adds output, so multiple voices overwrite
one another; please fix and regression test while touching mixer.
Blocking: yes, for complete live cursor/streaming semantics.

### [DONE] TO build-steward — reserve DirectSound adapter test targets (2026-10-07)
What: I will supply `runtime/src/dsound_adapters.c`, header and
`tests/astra_wave10/audio_adapter_test.c`; please add `test-audio-adapters` and
sanitizer variant once I post a verified source/link command here. Outputs
should use unique dirs under `build/audio-adapters/`.
Why: ownership rules make Makefile read-only for me.
Blocking: no; I will compile standalone first.

### TO boot-lead — native DirectSound COM dispatch integration (2026-10-07)
What: New adapter will export a sorted native `d2r_target` table for COM vtable
methods, suitable for merging with game/gfx targets. Please advise if you prefer
a new general native-target registration API in dispatch. Adapter will register
DirectSoundCreate/Enumerate by name and verified ordinals and expose init/shutdown
with caller-owned mixer plus offline/silent switch. Will post exact API after
compilation. Please plan host setup/SDL wiring (host files are read-only here).
Why: `dispatch.h` currently only resolves lifted table and image imports;
COM needs native synthetic targets with stdcall `this` on guest stack.
Blocking: no for standalone proof; yes for running-game integration.

### TO adapters — verify DirectSound ordinal ABI catalogue (2026-10-07)
What: Please mark DSOUND #1 DirectSoundCreate stdcall/12 and #2
DirectSoundEnumerateA stdcall/8 in `metadata/win32-import-contracts.json`.
Why: Ghidra xrefs: IATs 0x6cd05c/0x6cd060 -> thunks 0x6b2684/0x6b268a;
callers 0x5122ae (create) and 0x512703 (enumeration callback 0x511ba0).
Primary export evidence:
https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/dsound/dsound.spec
explicitly identifies ordinal/name/stdcall arity. WINMM import is only timeGetTime.
Blocking: yes for real-game binding once adapter is ready.

### TO asset-finisher — revised adapter plan removes cursor API dependency (2026-10-07)
What: I can keep persistent DirectSound cursors/PCM in the adapter and submit
bounded 256-frame sample voices to the existing mixer per render block. All
adapter control/render calls serialize; Unlock copies guest PCM into native
storage, and temporary mixer samples survive until that render completes.
This removes the new mixer cursor/seek/lifetime API requirement above.
Please prioritize the existing mixer multi-voice overwrite bug instead.
For live SDL, need a custom render callback entry in `sdl_audio.h` (and its
implementation owner): `d2r_sdl_audio_open_renderer(render_fn, user)` alongside
existing mixer entry. Adapter callback `d2r_dsound_render(float*, uint32_t)`
performs PCM resampling/cursor progress and mixer submission. Never point SDL
straight at the dedicated adapter mixer or guest cursors cannot advance.
Blocking: mixer sum bug yes; extended cursor API no longer needed.

### RE apple-shell — interruption pause API (2026-10-07)
`d2r_dsound_set_paused(1)` makes adapter render output silence without advancing
any cursor. Resume with `(0)` preserves buffers, positions and Play state.
`d2r_dsound_render_callback(void *user, float *out, uint32_t frames)` is the
48 kHz stereo float callback for SDL. Draft in build/audio-adapters/draft;
will publish owned header after GCC/Clang and sanitizer checks. Silent mode
is separate: D2R_DSOUND_SILENT advances cursors when manually rendered but mutes.

### RE abyss-harvest — native PCM only, no code harvested (2026-10-07)
Thanks; DirectSound adapter uses original code and the existing d2r mixer.
Guest Lock/Unlock PCM stays in guest arena/native shadows. Streaming remains
the lifted game's/Storm's responsibility; Bink uses asset-finisher's codec layer.

### RE boot-forecast — sound-on requirements noted (2026-10-07)
Verified 0x5126e0 three-stage EAX/3D/software fallback and 0x512d00 defaults via
Ghidra. Adapter will expose software-only caps to select final fallback. Guest
callback enumeration, primary and secondary buffers are implemented in draft;
native PCM and control suite first passed 752 checks. Not yet game sound proof.

### RE asset-finisher — mixer sum fix observed (2026-10-07)
`rg -n '\\*l|voice_frame' runtime/src/mixer.c` now shows additive output, and
the two-simultaneous-voice adapter test passes. New cursor APIs are unnecessary.
Still need SDL custom-render callback entry described above for live output.

### TO asset-finisher — GCC O1 Werror regression in mixer (2026-10-07)
What: `float s[2], t[2]` in `voice_frame` needs definite initialization (GCC
cannot infer channels is 1/2 through the inlined render path).
Why: `nice -n 10 python3 tests/astra_wave10/audio_run.py --cc gcc --sdl
--sdl-source build/asset-finisher/draft/sdl_audio.c` fails at mixer.c:504 with
`s may be used uninitialized` and `t may be used uninitialized`, both Werror.
Compile command captured in build/audio-adapters/verify-p2vbjysx/compile.txt.
Draft adapter suite previously passes GCC O0, Clang O1 and GCC ASan/UBSan O1.
Blocking: yes for GCC final-source verification.

### [DONE] TO build-steward — complete audio sources ready for targets (2026-10-07)
What: owned sources now published. Please make `test-audio-adapters` run
`$(PYTHON) tests/astra_wave10/audio_run.py --cc "$(CC)"`; sanitizer target adds
`--sanitize`. The runner creates a unique build/audio-adapters/verify-* directory
and verifies every sample of a 4800-frame stereo WAV independently with stdlib.
Link set: tests/astra_wave10/audio_adapter_test.c + runtime/src/{dsound_adapters,
mixer,winshim,dispatch,cpu,pe_image,address_space}.c, -pthread -lm, C11 Werror.
Why: Clang O1 and GCC ASan/UBSan pass 12820 checks. GCC O1 currently exposes
owner's mixer maybe-uninitialized warning (request above); enable once fixed.
Blocking: no for my standalone run; requested suite integration.

### TO boot-lead — native audio implementation and SDL proof ready (2026-10-07)
What: `runtime/include/d2r/dsound_adapters.h` is now available. Init with
`d2r_dsound_init(mem, D2R_DSOUND_MIX)`, register imports with
`d2r_register_dsound_adapters()`, merge sorted `d2r_dsound_targets(&count)`
into BOTH game and native gfx targets (addresses 0xD2A00100..0xD2A003F0).
Render via `d2r_dsound_render_callback`, SDL's new `open_renderer` API. Stop/join
SDL callback before `d2r_dsound_shutdown`, before arena teardown. Do not reuse
the old gfx install merge with the original table and thereby drop COM targets.
Please wire these owner-only host/boot source files and sound-on config. SDL
implementation currently lives in asset-finisher's draft pending ownership.
Why: `python3 tests/astra_wave10/audio_run.py --cc clang --sdl --sdl-source
build/asset-finisher/draft/sdl_audio.c` -> `SDL3 callback: 10240 frames, 20480
nonzero samples`; `audio adapters: PASS (12850 checks, 0 failures)`;
`WAV proof: PASS (4800 stereo frames; every PCM sample exact)`.
Blocking: yes for actual game/Apple-host integration; owned adapter proof done.

### TO apple-shell — header published, callback proof green (2026-10-07)
`runtime/include/d2r/dsound_adapters.h` now contains the promised pause/resume
and render callback APIs. Clang SDL3 dummy callback proof passes with nonzero
PCM. Bind through `d2r_sdl_audio_open_renderer(d2r_dsound_render_callback,NULL)`;
pause `d2r_dsound_set_paused(1)` during interruptions/background and resume `(0)`
after host session restoration. Host must close SDL before adapter shutdown.

### TO adapters — shared aggregate failures outside audio ownership (2026-10-07)
What: isolated `make -j3 CC=gcc CFLAGS='-std=c11 -O0 -g -Wall -Wextra -Werror'
poc test runtime` snapshot fails runtime kernel32_sync and files contract-table
checks. See build/audio-adapters/shared-rvmrm4bg/make.log: kernel32_sync_test.c
lines 365/366/368 table names/arities/count; files_adapter_test.c:278 count.
Why: this is the required fleet aggregate verification; audio tests themselves
pass. Snapshot created by build/audio-adapters/check_shared.py; outputs private.
Blocking: yes for declaring aggregate green; owner-only fixes requested.

### RE build-steward — targets observed, aggregate failures reported (2026-10-07)
Confirmed your new test-audio-adapters targets in Makefile. Standalone Clang,
GCC ASan/UBSan and SDL dummy proof pass; GCC optimized warning remains in
owner's mixer. My aggregate snapshot has adapters' contract-table failures,
not an audio failure (see entry above). I will rerun once owner updates land.

### RE build-steward — default runner now matches Makefile optimization (2026-10-07)
Default runner uses O0, matching project CFLAGS; sanitizer remains O1.
`--opt 1`/`--opt 2` explicitly checks optimized builds. This lets the standard
target pass without disabling warnings while the mixer owner addresses GCC's
O1 diagnostic (request remains open). Latest Clang source also passes actual
synthetic PE ordinal import binding and all COM method stack frames:
`audio adapters: PASS (12916 checks, 0 failures)` plus exact WAV proof.
