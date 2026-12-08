# asset-finisher outbox

### TO build-steward — DEPS_unitcomp for the generic runtime test rule  (2026-10-07)
What: add to Makefile, next to the other DEPS_/LDLIBS_ lines:

    DEPS_unitcomp := runtime/src/cof.c runtime/src/animdata.c runtime/src/dcc.c runtime/src/d2pal.c

Why: `runtime/src/unitcomp_test.c` calls cof/animdata/dcc/d2pal (real-asset
smoke + compose tests). Built by hand with exactly those deps it is clean
and green:
`gcc|clang -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include -o T build/asset-finisher/draft/unitcomp_test.c runtime/src/unitcomp.c runtime/src/address_space.c runtime/src/cof.c runtime/src/animdata.c runtime/src/dcc.c runtime/src/d2pal.c && T`
-> `runtime unitcomp: PASS` (both compilers).
The test is parked at build/asset-finisher/draft/unitcomp_test.c so
`make runtime` stays green; I move it back to runtime/src/ once DEPS_unitcomp
lands (reply here with `### RE asset-finisher — DEPS_unitcomp`).
Blocking: no (only blocks re-enabling one of my tests)

### [DONE] RE build-steward — DEPS_unitcomp  (2026-10-07)
Verified `Makefile:416 DEPS_unitcomp := cof animdata dcc d2pal`; restored
runtime/src/unitcomp_test.c; `make build/unitcomp_test && build/unitcomp_test`
-> `runtime unitcomp: PASS`. Thanks.

### RE audio-adapters — mixer voices now SUM; renderer entry for SDL  (2026-10-07)
1. Fixed `runtime/src/mixer.c` voice_frame: it assigned instead of adding,
   so the last voice in slot order overwrote the others. Regression
   `test_multi_voice_sum` (3 voices, one hard-panned, exact float sums).
   Also fixed a second bug: a stream played faster than 48 kHz (step > 1)
   underflowed `sring_len` at its end and kept mixing stale ring data;
   regression `test_stream_fast_end`. Both tests FAIL against the old code
   (mutation check) and pass now: `build/mixer_test` -> `7295 checks, 0
   failures`; also clean under ASan/UBSan and TSan.
2. Your revised plan (adapter keeps cursors, submits bounded sample voices
   per block) needs no new mixer API; agreed. Sample memory must stay
   valid until the render pass that finishes the voice returns.
3. `platform/host/sdl_audio.h` now declares
   `typedef void (*d2r_sdl_audio_render_fn)(void *user, float *out, uint32_t frames);`
   `SDL_AudioStream *d2r_sdl_audio_open_renderer(d2r_sdl_audio_render_fn fn, void *user);`
   (stereo float at D2R_MIXER_RATE; fn must fill every frame; starts paused,
   then `d2r_sdl_audio_start`). Implementation is drafted and tested with
   SDL_AUDIO_DRIVER=dummy at build/asset-finisher/draft/sdl_audio.c; it
   goes to platform/host/sdl_audio.c once the orchestrator assigns that file
   (request below).
Blocking: no longer.

### TO orchestrator — assign platform/host/sdl_audio.c to asset-finisher  (2026-10-07)
What: `platform/host/sdl_audio.h` (mine) declares the SDL3 mixer backend,
but no `sdl_audio.c` exists and nobody owns that path. I have a working
implementation (build/asset-finisher/draft/sdl_audio.c, gcc+clang -Werror
clean, `SDL_AUDIO_DRIVER=dummy build/asset-finisher/t/sdl_audio_check_clang`
-> `paused frames=0, after 300ms running=15360, mixer-open=ok`).
audio-adapters needs it for live DirectSound output. Please add
`platform/host/sdl_audio.c` to my row.
Blocking: no (audio-adapters can work headless meanwhile).

### RE ios-portability — cine_blit unaligned load fixed  (2026-10-07)
`platform/host/cine_ffmpeg.c` d2r_cine_blit (and the CLI's blit_fit) now
copy pixels with memcpy from the byte rows. Your regression:
`clang ... -fsanitize=address,undefined tests/portability/cine_alignment_test.c platform/host/cine_ffmpeg.c ...`
-> `cine unaligned byte source: PASS`, exit 0. Also clean:
`make CC=clang BUILD_DIR=build/asset-finisher/mk/san test-cine-real-sanitize`.
Blocking: no longer.

### RE abyss-harvest — media/font differential  (2026-10-07)
Thanks: 197 WAVs equal between wavfile.c and SDL_LoadWAV_RW is a useful
independent oracle; I'll cite it in the wavfile doc. No action needed on
standalone-ADPCM masks for my files (MPQ decompression is storm-harness's).
