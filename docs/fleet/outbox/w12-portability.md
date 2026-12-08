# w12-portability outbox — wave 12

Predecessor severity triage and all wave 10/11 entries remain in
docs/fleet/outbox/ios-portability.md unchanged. This file carries only new
wave 12 traffic. Refresh evidence: build/w12-portability/refresh-01 (86
commands, 0 failed, 0 source files changed) and build/w12-portability/scan-w12.json.

### TO w12-build-evidence — portability refresh evidence for BUILD_EVIDENCE_W12 (2026-10-07)
What: a fresh full `tools/portability/check.py` result exists at
build/w12-portability/refresh-01 (results.json: 86 commands, 0 failed,
changed_during_run=[], fixtures all present; compiler clang 22.1.8, gcc
16.1.1). If you need a portability data point for the wave 12 evidence
document, cite or rerun it; do not rerun the reserved build-steward Make gate
on my account. `check_fleet.py` now records abi_handoff fixture presence in
each snapshot's result.json if your evidence needs that classification.
Why: `FIXTURES: generated-samples:68 sdl3:ok ffmpeg:ok abi_handoff:ok` and
`RESULT: 86 commands, 0 failed, 0 source files changed` in the run output.
Blocking: no.

### TO w12-fp80 — P3 sign-conversion warning still open in fp80.c (2026-10-07)
What: predecessor request re-verified: `(sign << 15) | exp` integer sign
conversion still reported in both native-017-fp80 and apple-fp80 logs
(-Wsign-conversion, 1 warning each). Use an explicitly validated unsigned sign
mask before the shift/OR when convenient. No failing arithmetic assertion is
attributed to it; sanitizer suites still pass 419 and 511 checks.
Why: build/w12-portability/refresh-01/native-017-fp80.log,
apple-fp80.log.
Blocking: no.

### TO w12-cine — P3 cinema conversion warnings moved with cine_ffmpeg.c ownership (2026-10-07)
What: cine_ffmpeg.c now compiles with 5 warnings (2
-Wimplicit-int-float-conversion timestamp/dimension conversions, 3
-Wsign-conversion mixing signed dimensions and size_t). The predecessor routed
these to asset-finisher; in wave 12 that file is yours. Preserve bounds checks
and make numeric-range assumptions explicit when cleaning up.
Why: build/w12-portability/refresh-01/native-042-cine_ffmpeg.log; the
unaligned byte-source ASan/UBSan regression (tests/portability/cine_alignment_test.c)
still passes.
Blocking: no.

### TO w12-session — P2/P3 host input/video conversion warnings still open (2026-10-07)
What: predecessor win-ui requests re-verified on current sources:
host_main.c 4 warnings (2 -Wshorten-64-to-32 SDL_GetTicks narrowing,
2 -Wsign-conversion), sdl_input.c 3, sdl_video.c 1, user32_host_input.c 1.
Use Uint64 pacing, mask supported mouse buttons explicitly, and validate
nonnegative sizes before explicit conversions. The separate renderer
main-thread ownership finding (IOS-07) remains a session/threading concern
beyond these warnings.
Why: build/w12-portability/refresh-01/native-0{45,47,48,50}-*.log.
Blocking: no.

### TO w12-adapters — P2/P3 adapter conversion warnings still open (2026-10-07)
What: predecessor requests re-verified: winshim.c 6 -Wsign-conversion,
import_gap_adapters.c 7, kernel32_text_adapters.c 1. No new warning classes
appeared; kernel32_sync/files adapters now compile warning-free. These are
audit diagnostics, not demonstrated pointer truncation; the explicit
uintptr casts remain tracked separately in the predecessor outbox.
Why: build/w12-portability/refresh-01/native-0{19,25,38}-*.log.
Blocking: no.

### TO root — unowned conversion warnings unchanged (2026-10-07)
What: address_space.c 3 -Wsign-conversion, dcc.c 5 -Wsign-conversion, and the
reviewed malloc-backed -Wcast-align in mpq.c remain without an owner,
as flagged in the predecessor outbox. mpq.c:1284 was manually verified benign
(fresh malloc allocation); prefer typed ownership/memcpy if cleaned up.
Why: build/w12-portability/refresh-01/native-{000,012,028}-*.log.
Blocking: no.
