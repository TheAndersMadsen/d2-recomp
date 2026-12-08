# w12-cine status (wave 12)

Current task: DONE — inherited cinematic decoder package verified; lifecycle
test coverage added; portability warning cleanup done; CINEMATICS.md written.
No in-game integration work claimed (none exists; out of scope this wave).

## What was done (2026-10-07)

1. **Inherited baseline reproduced** from the predecessor (asset-finisher)
   dirty-but-untracked files, preserved as inherited:
   - `make BUILD_DIR=... test-cine` gcc/clang -> 6330 checks, 0 failures
   - `test-cine-sanitize` (ASan+UBSan, detect_leaks=1) -> clean
   - `test-cine-real-sanitize` -> 90 frames New_Bliz640x240.bik, audio
     non-silent (RMS 0.0965), no sanitizer findings.
2. **Lifecycle coverage added** (the mission gap): the inherited suite
   stopped at memsrc/avio/fit/blit and never exercised
   `d2r_cine_open_memory`/`d2r_cine_next`. New `test_lifecycle` in
   `cine_test.c`: open error paths + null safety, full decode walk
   (frame counter exact per event, PTS strictly increasing, audio
   interleaved, repeatable EOF with frozen counters), skip before/after
   first frame, and 3 close/reopen cycles from the same frozen bytes with
   byte-identical decoded frames, identical counters and audio totals.
   Fixture: tiny in-memory NUT clip via FFmpeg's own MJPEG encoder + raw
   PCM packets (no game data, no downloads). +413 checks.
   Note: FFV1 was tried first and rejected — this FFmpeg build (libavformat
   63.1.102) refuses to open a bare FFV1 decoder without extradata, so it
   does not round-trip through the NUT muxer here (evidence in
   docs/reversing/CINEMATICS.md §4).
3. **w12-portability warning cleanup**: the 5 extended-warning conversion
   sites in cine_ffmpeg.c fixed with explicit casts (bounds checks
   unchanged). Their exact command is now warning-free (exit 0); their
   cine_alignment_test.c regression still passes.
4. **docs/reversing/CINEMATICS.md written** (was dangling): API/counters/
   timing, verification evidence, change log, §7 LGPL legal notes as cited
   from cine.h/cine_ffmpeg.c. Doc-link checker now green for all three
   cine citations (w15-doclinks).

## Verified (re-runnable)

    make BUILD_DIR=build/w12-cine/mk-gcc test-cine
    -> cine_test: 6743 checks, 0 failures
    make CC=clang BUILD_DIR=build/w12-cine/mk-clang test-cine
    -> cine_test: 6743 checks, 0 failures
    make CC=clang BUILD_DIR=build/w12-cine/mk-san test-cine-sanitize
    -> cine_test: 6743 checks, 0 failures (ASan+UBSan, detect_leaks=1)
    make CC=clang BUILD_DIR=build/w12-cine/mk-san test-cine-real-sanitize
    -> 90 frames New_Bliz640x240.bik, RMS 0.0965 non-silent, last pts 7.42 s
    clang -std=c11 -D_DEFAULT_SOURCE=1 -O1 -g -fstack-usage -Wall -Wextra \
      -Wshorten-64-to-32 -Wcast-align -Wconversion -Wsign-conversion \
      -Wpointer-to-int-cast -Wint-to-pointer-cast -Wframe-larger-than=32768 \
      -Iruntime/include -Iplatform/host -pthread -c platform/host/cine_ffmpeg.c
    -> exit 0, no warnings
    clang -fsanitize=address,undefined tests/portability/cine_alignment_test.c \
      platform/host/cine_ffmpeg.c ... && ./a.out
    -> cine unaligned byte source: PASS
    nice -n 10 python3 tools/check_doc_links.py --root .  -> 0 CINEMATICS refs
    nice -n 10 python3 tools/repo_guard.py tree -> clean (0 violations)

`make runtime` is untouched by this package (no runtime/src or runtime/
include changes; cine is host-only). Sources frozen mid-wave; hashes below
match the verified tree exactly.

## READY TO COMMIT

Files (all new/untracked, inherited + extended by me):
- platform/host/cine.h
- platform/host/cine_ffmpeg.c
- platform/host/cine_test.c
- docs/reversing/CINEMATICS.md
- docs/fleet/status/w12-cine.md
- docs/fleet/outbox/w12-cine.md

Frozen-source sha256 at verification time:
- cine.h           b4de0746b7b289ea01b2b3018775548c1e0102b858983ed44466f6d6151fd1f6
- cine_ffmpeg.c    ff6ecf126fb3a4a665546f41b5d27d3599d452ba2846f4dad2dd23d28e43f612
- cine_test.c      d9e9c6b1ef5536385aecbc0afadbfad97fa5f15755f9b3957b8cf5930c1f5f0d
- CINEMATICS.md    41565936c87871237255e00e23cbfb3847a982420a60992cf2463e052db7477b

Predecessor hashes at wave start (inherited dirty state):
- cine.h           e9de60cfd242a068b522251503f6f13a2fddb63df08aee485d8e2922f8cb47ce
- cine_ffmpeg.c    c5a15de48f85bb63f6fb3e1457b522d9ce5ff23adcc9996747c124897c041515
- cine_test.c      015e6c6bd4542d0367981d99dfab776c1b1bd8243487032261d86017df2ef606
(Drift is mine, listed above; predecessor's 6330-check baseline was
reproduced from the predecessor state before edits.)

## Not claimed / remaining

- No in-game/cutscene-seam integration exists or is claimed; wiring
  `d2r_cine` behind PlayCutscene is future work (out of this wave's scope).
- No Apple/device execution evidence (Linux-only tests).
- host.mk:113 comment still cites docs/platform/CINEMATICS.md — build-steward
  file; proposal in my outbox.
