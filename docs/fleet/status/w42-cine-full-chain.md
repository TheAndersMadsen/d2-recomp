# w42-cine-full-chain — READY TO COMMIT

STATUS: done for authored source-only full-chain scope. Optional real-clip lane
not implemented/run; no FFmpeg codec, live game, Glide, Apple or movie parity
claim. Root owns integration. Inherited dirty sources were preserved and frozen
read-only, including dispatch.c/h owned by wave42 worker-dispatch.

FILES (complete and green):
- `tests/astra_wave42/cine_full_chain_test.c`
- `docs/fleet/CINE_FULL_CHAIN.md`
- `docs/fleet/status/w42-cine-full-chain.md`
- `outbox/w42-cine-full-chain.md`

VERIFY:

```sh
python3 build/w42-cine-full-chain/verify.py > build/w42-cine-full-chain/verify.log 2>&1
```

The complete runner is embedded in `docs/fleet/CINE_FULL_CHAIN.md` for a clean
checkout. SDL3 version: `3.4.16`. GCC and Clang use C11, Wall/Wextra/Werror;
Clang sanitizer uses address+undefined, no recovery, and leak detection.
One nice-10 compiler at a time, 120s/30s compilation/execution bounds.
All three final compilers/tests exited 0, compiler logs empty, sanitizer log
contains only the SDL backend and PASS lines. SHA-256 input manifest and exact
command argv are in the frozen run's `manifest.json` and `commands.json`.
Test SHA-256: `aecc9d9d401ddf2236a4dd6cd7a9286616f78ed89697139e521c95467cea4608`.

Exact captured output (compiler cwd is the frozen run's `src/`; executable
commands additionally receive SDL_VIDEODRIVER=dummy, SDL_RENDER_DRIVER=software,
ASAN_OPTIONS=detect_leaks=1):

```text
FROZEN /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd
+ timeout 120s nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -DD2R_CINE_BINDING_PLAYBACK -Iruntime/include -Iplatform/host -ffunction-sections -fdata-sections tests/astra_wave42/cine_full_chain_test.c platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c platform/host/cine_playback_provider.c platform/host/cine_binding.c platform/host/cine_decoder_bridge.c platform/host/cine_frame_session.c platform/host/cine_frame_copy.c platform/host/sdl_video.c platform/host/sdl_input.c runtime/src/audio_stub_adapters.c runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c runtime/src/winshim.c -Wl,--gc-sections -pthread -lm -lSDL3 -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/gcc
+ timeout 30s nice -n 10 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/gcc /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/gcc-data
d2r_host: render backend 'software' (video driver 'dummy')
PASS authored full chain: IAT/binding/provider/decoder-bridge/session/copy/graphics/owner/packed/SDL
PASS exact 3x2 RGB: 2 frames x 2 orders; opaque upload; 4096-byte guards; rational wait; decode cache
PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/presents; decoder/surface/arena cleanup
+ timeout 120s nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -DD2R_CINE_BINDING_PLAYBACK -Iruntime/include -Iplatform/host -ffunction-sections -fdata-sections tests/astra_wave42/cine_full_chain_test.c platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c platform/host/cine_playback_provider.c platform/host/cine_binding.c platform/host/cine_decoder_bridge.c platform/host/cine_frame_session.c platform/host/cine_frame_copy.c platform/host/sdl_video.c platform/host/sdl_input.c runtime/src/audio_stub_adapters.c runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c runtime/src/winshim.c -Wl,--gc-sections -pthread -lm -lSDL3 -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/clang
+ timeout 30s nice -n 10 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/clang /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/clang-data
d2r_host: render backend 'software' (video driver 'dummy')
PASS authored full chain: IAT/binding/provider/decoder-bridge/session/copy/graphics/owner/packed/SDL
PASS exact 3x2 RGB: 2 frames x 2 orders; opaque upload; 4096-byte guards; rational wait; decode cache
PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/presents; decoder/surface/arena cleanup
+ timeout 120s nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -DD2R_CINE_BINDING_PLAYBACK -Iruntime/include -Iplatform/host -ffunction-sections -fdata-sections -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer tests/astra_wave42/cine_full_chain_test.c platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c platform/host/cine_playback_provider.c platform/host/cine_binding.c platform/host/cine_decoder_bridge.c platform/host/cine_frame_session.c platform/host/cine_frame_copy.c platform/host/sdl_video.c platform/host/sdl_input.c runtime/src/audio_stub_adapters.c runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c runtime/src/winshim.c -Wl,--gc-sections -pthread -lm -lSDL3 -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/san
+ timeout 30s nice -n 10 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/san /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-cine-full-chain/run-ecs7egqd/san-data
d2r_host: render backend 'software' (video driver 'dummy')
PASS authored full chain: IAT/binding/provider/decoder-bridge/session/copy/graphics/owner/packed/SDL
PASS exact 3x2 RGB: 2 frames x 2 orders; opaque upload; 4096-byte guards; rational wait; decode cache
PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/presents; decoder/surface/arena cleanup
DRIFT []
```

Additional verification:

```text
python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- tests/astra_wave42/cine_full_chain_test.c docs/fleet/CINE_FULL_CHAIN.md docs/fleet/status/w42-cine-full-chain.md outbox/w42-cine-full-chain.md
(no output; exit 0)
Final manifest comparison: FINAL INPUT DRIFT []
Documented recipe comparison: DOCUMENTED RECIPE matches executed runner
```

PROPOSALS: w40-focused-registration/root can register an opt-in SDL source-only
focused target using the documented frozen closure. No Makefile, CI or
production edit made here; no global aggregate build or real boot was run.

NEXT: root reviews and integrates the four owned files. Keep the authored
low-level decoder seam explicit when accepting results; any future real Bink
full-chain lane needs separately labeled private clip/reference evidence.
