# w18-cine-check status

Current task: DONE — terminal w12-cine lifecycle package independently
re-verified in the current tree with an authored bounded runner; private
sample exercised; game playback explicitly NOT wired/claimed. Full record:
docs/fleet/CINE_INTEGRATION_VERIFICATION.md.

## Verified (re-runnable)

    nice -n 10 python3 tests/astra_wave18/cine_verify.py
    -> verdict PASS, run build/w18-cine-check/20261007T175338Z-336615-e7fffb

Key outputs (all in the run's manifest/logs):
- w12 cine_test suite pinned `cine_test: 6743 checks, 0 failures` —
  gcc/clang × normal/ASan+UBSan (detect_leaks=1), all four clean.
- Authored lifecycle probe (public cine.h API, private run dir only):
  316 checks PASS on a per-run synthetic NUT clip; 6001 checks PASS on
  the existing private sample build/dbg_bliz.bik (BIKi, 1,121,060 bytes:
  binkvideo 640x240, 184 frames, 353 audio events, 677,760 audio frames,
  2 close/reopen cycles with byte-identical first frame).
- `-Wconversion -Wsign-conversion -Werror -pedantic` compile gate over
  cine_ffmpeg.c + probe: clean under gcc 16.1.1 and clang 22.1.8.
- d2r_cine CLI (STANDALONE SAMPLE ONLY — not game playback): 90 frames
  New_Bliz640x240.bik from priv/game/1.14d, last pts 7.42 s, WAV RMS
  0.0965 non-silent, 640x480 screenshot non-blank; identical gcc/clang.
- Frozen inputs unchanged after the run; cine package hashes byte-equal
  to docs/fleet/status/w12-cine.md (drift: none).
- Binary distinctness gcc≠clang, normal≠sanitize enforced and PASS.

## Not claimed

- No in-game cinematic playback (not wired; boot stops at D2.LNG before
  any cinematic seam — w17-world owns boot). All sample numbers above
  are standalone decoder evidence.
- No Smacker (.smk) private sample in tree; Smacker reopen untested.
- No Apple/device execution; Linux-only.
- No FFmpeg installation, no cine runtime edits, no canonical builds.

## READY TO COMMIT

Files (all new):
- tests/astra_wave18/cine_verify.py
- docs/fleet/CINE_INTEGRATION_VERIFICATION.md
- docs/fleet/status/w18-cine-check.md
- docs/fleet/outbox/w18-cine-check.md

Verify commands for the orchestrator:
- nice -n 10 python3 tests/astra_wave18/cine_verify.py   (reruns full PASS)
- nice -n 10 python3 tools/repo_guard.py tree            (stays clean)
