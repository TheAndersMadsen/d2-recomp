# asset-finisher status (wave 10)

Current task: 2. real-data smokes (DS1/DT1 render, COF+DCC composite,
mixer->WAV, data tables); then 3. format docs.

## Done (2026-10-07)
- `make runtime` green again. `runtime/src/d2s.c` had 7 injected debug
  `fprintf`s, 5 of them between an unbraced `if` and its `return`.
- **d2s rewritten** against krisives/d2s-format + dschu012/d2s (v96).
  Fixed: version @0x04 and size @0x08 were swapped; waypoint trailer and
  NPC block were read at 0x349/0x34C (past the 765-byte header); merc
  `jf` list never consumed its `JM`; extended-item tail order (timestamp
  bit, max-dur then cur-dur only if max>0, socket count, set mask only for
  set items); ear layout; property param bits and chained damage stats.
  Field widths now come from ItemStatCost (`d2r_d2s_schema_from_isc`).
  Unknown bits and alignment padding are preserved, so round trips are
  byte-exact.
- **mixer**: voices overwrote instead of summing (audio-adapters P0);
  stream ring underflow when step > 1 at end of stream. Both regressions
  fail on the old code (mutation-checked).
- **cine**: unaligned uint32 loads in `d2r_cine_blit`/`blit_fit`
  (ios-portability P1, their regression test passes now); frame PTS from
  the decoder; explicit decoder drain on AVERROR_EOF; merged-line fix.
- `platform/host/sdl_audio.h`: `d2r_sdl_audio_open_renderer` for the
  DirectSound adapter. Implementation drafted in
  build/asset-finisher/draft/sdl_audio.c (needs file assignment, see
  outbox).

## READY TO COMMIT

Files:
- runtime/include/d2r/d2s.h, runtime/src/d2s.c, runtime/src/d2s_test.c
- runtime/include/d2r/mixer.h, runtime/src/mixer.c, runtime/src/mixer_test.c
- runtime/src/unitcomp_test.c (restored; Makefile DEPS_unitcomp by build-steward)
- platform/host/cine.h, platform/host/cine_ffmpeg.c, platform/host/cine_test.c
- platform/host/sdl_audio.h
- docs/fleet/outbox/asset-finisher.md, docs/fleet/status/asset-finisher.md

Verify (re-run):

    make build/d2s_test build/mixer_test build/unitcomp_test && \
      ./build/d2s_test && ./build/mixer_test && ./build/unitcomp_test
    # -> d2s_test: 87 checks, 0 failures / mixer_test: 7295 checks,
    #    0 failures / runtime unitcomp: PASS
    make CC=clang -B build/d2s_test build/mixer_test && ./build/d2s_test && ./build/mixer_test
    make BUILD_DIR=build/orch-cine test-cine          # cine_test: 6330 checks, 0 failures
    make CC=clang BUILD_DIR=build/orch-cine-san test-cine-real-sanitize
    # -> 90 frames New_Bliz640x240.bik, audio non-silent, no ASan/UBSan report
    nice make -j3 runtime                              # exit 0

Real-data smokes (outputs under build/asset-finisher/, gitignored):
- d2s: `build/d2s_test --smoke build/asset-finisher/smoke-d2s build/asset-finisher/data/ItemStatCost.txt`
  (ItemStatCost.txt extracted from priv/game/1.14d/patch_d2.mpq) ->
  `synthetic.d2s 1256 bytes ... round trip identical`, 0 failures.
- cine: New_Bliz640x480.bik full decode: 367 frames, last pts 15.25 s,
  15.33 s non-silent audio; frame 220 screenshot shows the logo.

Note: priv/game/1.14b has no MPQs; all real-data runs use the 1.14d MPQ
set in priv/game/1.14d (data archives are shared across 1.14b/1.14d).
