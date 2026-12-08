# w28-cine-copy

STATUS: done for bounded opt-in helper. Production playback remains gated.

Owned deliverables:
- platform/host/cine_frame_copy.c
- platform/host/cine_frame_copy.h
- tests/astra_wave28/cine_frame_copy_test.c
- docs/fleet/CINE_FRAME_COPY.md
- docs/fleet/status/w28-cine-copy.md
- docs/fleet/outbox/w28-cine-copy.md

Explicit RGBA8 source contract sourced from cine.h/cine_ffmpeg.c. Positive
pitch, zero dimension mode, effective flags 2/0x10002 only; BGR0/RGB0 output.
Every unsupported bit/mode, gray, negative pitch fails explicitly. Independent
host destination width/height/pitch/full capacity, 64 MiB cap, widened extents,
full-allocation arena RW preflight, alias rejection and zero pixel padding.
No equivalent existing helper: cine_blit scales native RGBA host surfaces.

VERIFY actually executed:
```
nice -n 10 python3 build/w28-cine-copy/verify.py
RUN build/w28-cine-copy/verify-qywsj43k
gcc: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
clang: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
clang-san: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
Source drift: none
nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Unique frozen sources/hashes, exact command JSON and logs under the run path.
One nice-10 compiler at a time. Earlier 202-check run also passed; final run
adds WRITE-only rejection and inaccessible-source early-rejection coverage.
No installs, nested agents, schedules, git writes, aggregate/canonical builds,
gameplay, binary analysis, decoder, registration, binding, audio or boot edits.
No decoder colorimetry equivalence or production successful-open claim.

NEXT: independent helper review, then separate owner-approved isolated frame
integration after metadata query and frame sequencing are ready. Preserve all
production registration gates. Full build acceptance belongs to aggregate owner.
