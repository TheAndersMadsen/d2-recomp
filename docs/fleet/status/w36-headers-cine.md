# w36-headers-cine status

STATUS: done — the fleet's public-header checker now covers ten published
modules (my owned `tests/astra_wave21/public_header_verify.py`, successor to
w31-headers-next). The three now-stable cine public headers `cine.h`,
`cine_frame_session.h` and `cine_decoder_bridge.h` are new REQUIRED modules,
each with standalone C11 probes (gcc + clang), contract-stated `extern "C"`
C++ probes (g++ + clang++), and real C++→C link+run checks on documented
no-input paths only — exact implementation closures, no stubs, authored
bytes, binaries executed. All three headers already state `extern "C"`; no
header edits were needed, none made. The ACTIVE routing headers
`cine_binding.h` and `audio_stub_adapters.h` are deliberately NOT modules
(w36-cine-runtime-routing owns both; avoids churn against w36 routing
edits). FFmpeg is an EXPLICIT optional dependency of the two
decoder-touching closures (`cine_ffmpeg.c`; pkg-config `libavformat
libavcodec libswscale libswresample libavutil` + `-lm`, resolved and logged
per run, libavformat 63.1.102); missing FFmpeg fails the link truthfully —
never a SKIP — and the required-impl-source rule is independent of it
(control H). w25 fail-closed semantics preserved unchanged. Nine private
negative controls (5 inherited one-for-one + 4 pinned on the new modules):
guard-removal on d2s_initial and on cine.h, starved closures on
game_audio_binding and cine_frame_session (exact undefined refs, both
compilers), missing required sources on d2s_initial / game_audio_binding /
cine_decoder_bridge, impl compile failures on cine_frame_copy and cine.
Positive checker green on gcc 16.1.1 + clang 22.1.8, all ten modules PASS,
C++ link PASS(run) on both compilers, drift none, exit 0. NO cine real media
was rerun — the only decoder invocation is the documented open-failure path
on 64 authored zero bytes. Inherited dirty worktree preserved; no
runtime/header/Makefile/CI edits, no git writes, no installs, no delegation.

## Current task

Serve the w36-headers-cine brief (docs/FLEET_WAVE36.md): successor public
checker after the completed seven-module w31 wave; extend to the three
stable cine headers using real implementation exact closures, explicit
optional FFmpeg dependency, minimal new meaningful compile/link
verification, following the existing negative-control pattern.

## Contracts read before authoring (intended C++ contracts)

- `platform/host/cine.h` — native Bink/Smacker player; `extern "C"`
  stated; no FFmpeg type leaks; open failure returns -1 with a message in
  err; `get_bink_metadata` resets every non-NULL out (valid/count/rate 0,
  mode UINT32_MAX); memsrc read/seek/`AVSEEK_SIZE` rules documented,
  `avio_read` reports EOF negative (0 would hang avio); `fit`/`blit` pure
  letterbox rules (min scale floored at >=1x, centered, never exceeds
  destination; blit touches only the fitted rectangle).
- `platform/host/cine_frame_session.h` — opt-in backend-neutral
  orchestration; `extern "C"` stated; create validates known bits (all
  three, no unknown bits), mode zero, positive facts, 64 MiB policy;
  create selects frame 1 without decoding; DoFrame never advances,
  repeat preserves; Wait is a pure injected-clock query (0/1/-1);
  Next at total returns END and retains; source failures sticky; copy
  delegates, detailed rejections unchanged.
- `platform/host/cine_decoder_bridge.h` — opt-in adapter owning one real
  decoder; `extern "C"` stated; open failures clear *out and release
  ownership; one zero rate term INVALID; 64 MiB input limit UNSUPPORTED;
  out cleared on failure; source translates non-OK to session
  SOURCE_ERROR; `terminal()`/`error()` retain the precise cause.

## Last verified results (2026-10-07)

All under `nice -n 10`, `-Wall -Wextra -Werror`; private runs under
`build/w36-headers-cine/` (output dir moved from w31's; grep confirms
nothing in Makefile/CMake/CI references either dir).

1. Positive checker (run `run-1791405120-626131-twopqd0e`, exit 0, all
   TEN modules PASS, C++ link PASS(run) on both compilers, drift none;
   re-confirmed after the controls with a second full run, exit 0,
   drift none). Real link+run evidence for the new modules, g++ AND
   clang++:
```text
cine:                open(NULL bytes)=-1 err='cine: bad arguments'
                     open(NULL out)=-1
                     open(garbage)=-1 out-cleared=1 err-set=1
                     bink_metadata(NULL)=-1 valid=0 mode=4294967295
                     errstr(NULL)='cine: null'   memsrc read=8
                     avio_read at EOF=-541478725 (negative, per contract)
                     fit(200x100 <- 50x50) = 50,0 100x100
                     fit(320x240 <- 640x240) = 0,60 320x120
cine_frame_session:  session no-input contract paths ok
                     (create rejections, NULL rejections, 1x1 happy path,
                     sticky source error, copy-before-decode)
cine_decoder_bridge: open(garbage)=5 out-cleared=1
                     err='cine: not a video stream (Invalid data found
                     when processing input)'
                     error(NULL)='bridge: invalid argument'
                     (plus open arg rejections incl. one zero rate term,
                     close(NULL), metadata/decode/source/terminal NULL
                     rejections with out cleared)
```
   Closures (hashed in `results.json`): cine ← `cine_ffmpeg.c` only (CLI
   half `#ifdef D2R_CINE_CLI` stays out; no SDL); cine_frame_session ←
   `cine_frame_session.c` + `cine_frame_copy.c` + `address_space.c`
   (CINE_FRAME_SESSION.md portable recipe); cine_decoder_bridge ←
   `cine_decoder_bridge.c` + `cine_frame_session.c` + `cine_frame_copy.c`
   + `cine_ffmpeg.c` + `address_space.c` + pkg-config FFmpeg libs +
   `-lm` (CINE_DECODER_BRIDGE.md real-lane link set). FFmpeg pkg-config
   logged: cflags empty, `--libs → -lavformat -lavcodec -lswscale
   -lswresample -lavutil`; no `cine_binding.c`, no audio adapters, no
   winshim, no canonical archive anywhere.
2. Negative controls (`build/w36-headers-cine/negative_ctrl.py`, exit 0,
   `controls caught: 9/9`; in-memory mutations only, each control its own
   unique run dir):
   - A guard-removal (d2s_initial) → contract mismatch FAIL (inherited).
   - B starved closure (game_audio_binding) → undefined
     `d2r_game_audio_*` refs, both compilers (inherited).
   - C missing required source (d2s_initial) → prereq FAIL (inherited).
   - D impl compile failure (cine_frame_copy) → compile-impl FAIL
     (inherited).
   - E missing required source (game_audio_binding) → prereq FAIL
     (inherited).
   - F guard-removal (`cine.h`) → contract mismatch FAIL (w36).
   - G starved closure (cine_frame_session) → undefined
     `d2r_cine_frame_session_*` refs, both compilers (w36).
   - H missing required source (cine_decoder_bridge) → prereq FAIL
     despite the optional/logged FFmpeg dependency (w36).
   - I impl compile failure (cine) → compile-impl FAIL with exact gcc
     diagnostic (w36).
3. Frozen inputs byte-identical before/after every run: checker-reported
   drift `none` on all 10 runs today. New frozen sha256 prefixes:
   `cine.h 7ad850b7`, `cine_ffmpeg.c 520baf8b`,
   `cine_frame_session.h 1b072d7c`, `cine_frame_session.c 15c79844`,
   `cine_decoder_bridge.h 8476406f`, `cine_decoder_bridge.c 939a80bd`.
   All seven predecessor-frozen headers unchanged (`d2s_itemdb.h
   7c6e5a76`, `seh_activation.h 1ba92780`, `apple_session.h 334a3931`,
   `apple_resources.h 0854e2de`, `d2s_initial.h 35228e3f`,
   `cine_frame_copy.h ecd024ee`, `game_audio_binding.h 605ef933`).
4. `python3 tools/repo_guard.py tree` → clean, exit 0.
5. `make poc` green (exit 0). `make test` green (exit 0, 24 tests) —
   the wave-31-era third_party peer failure is resolved in the current
   tree. Neither make target references my files (grep); the extensive
   inherited `M`/`??` worktree state is peers' and untouched.

## READY TO COMMIT

- tests/astra_wave21/public_header_verify.py   (modified: three cine
  modules with probes + real link mains, PKG_FFMPEG explicit dependency,
  OUTBASE → build/w36-headers-cine, docstring)
- docs/fleet/PUBLIC_HEADER_VERIFICATION.md     (rewritten: ten-module
  scope, FFmpeg dependency semantics, wave-36 link-main evidence, 9
  negative controls, stale-driver note now covering w25+w31 drivers,
  history)
- docs/fleet/status/w36-headers-cine.md        (this file)
- docs/fleet/outbox/w36-headers-cine.md

(build/w36-headers-cine/ is gitignored; negative_ctrl.py + neg_inputs/
stay private. The w25 AND w31 private drivers are stale — their
latest_run() reads their old output dirs; use the w36 driver.)

## Verify commands for the orchestrator

```sh
python3 tests/astra_wave21/public_header_verify.py     # expect overall: PASS, exit 0; C++ link PASS(run) on all ten modules
python3 build/w36-headers-cine/negative_ctrl.py        # expect: controls caught: 9/9, driver exit 0
python3 tools/repo_guard.py tree                       # expect: clean, exit 0
```

## Limitations

- Behaviour scope unchanged and NOT a lifecycle test: the C++ link checks
  prove symbol linkage end to end plus documented no-input paths only.
  cine: demux/decode/skip/audio and playback paths not exercised (only
  the documented open-failure path plus pure fit/blit/memsrc contract).
  cine_frame_session: copy OK path, deadline arithmetic and the
  malformed-source family stay with the wave-29 owner's fixture (243
  checks). cine_decoder_bridge: frame routing, cache, drain and
  real-media behaviour stay with the wave-31/32 owner's fixture (24838
  authored checks + bounded real lane). No cine real media rerun.
- Impl objects compile with gcc only inside the link stage (existing
  design); C++ callers proven with both g++ and clang++.
- Optional-module semantics deliberately preserved: apple_resources absent
  header → module SKIP; absent/uncompilable impl of that optional module →
  SKIP with recorded reason. FFmpeg is NOT that kind of optional: it is an
  explicit external dependency of required modules and fails truthfully.
- `cine_binding.h` / `audio_stub_adapters.h` are NOT verified here —
  intentional, they are active w36-cine-runtime-routing surface; adding
  them now would freeze a moving contract.
- Runs are ordered by mtime inside each driver's own reader only; the w36
  driver reads only build/w36-headers-cine/run-* it just produced.
