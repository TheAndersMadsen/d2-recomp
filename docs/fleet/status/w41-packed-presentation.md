# w41-packed-presentation

STATUS: done — isolated opt-in implementation and authored-pixel verification.
READY TO COMMIT (root only):
- platform/host/cine_packed_present.c
- platform/host/cine_packed_present.h
- tests/astra_wave41/cine_packed_present_test.c
- docs/fleet/CINE_PACKED_PRESENT.md
- docs/fleet/status/w41-packed-presentation.md
- docs/fleet/outbox/w41-packed-presentation.md

VERIFY: `python3 build/w41-packed-presentation/verify.py` (ignored convenience
runner; full actual standalone compiler commands and outputs also preserved in
CINE_PACKED_PRESENT.md). Original invocation:
`python3 build/w41-packed-presentation/verify.py > build/w41-packed-presentation/verify.log 2>&1`

Frozen run: build/w41-packed-presentation/run-0u5x5cwa/ (manifest.txt).
GCC and Clang -std=c11 -Wall -Wextra -Werror: each output
`PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown`
Clang ASan+UBSan: same PASS, no diagnostics.
SDL3 3.4.16 dummy/software backend:
`PASS SDL dummy: exact 3x2 RGB readback plus adapter lifecycle checks`
`DRIFT []` at completion of frozen matrix.
`python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`
Scoped `git diff --check` exit 0 with no output.

PROPOSALS: root optional focused registration/integration; header comment owner
notified in own outbox. Shared aggregate not run (explicit task restriction).
NEXT: root review and rerun focused matrix before any opt-in host wiring.
No live playback/Glide activation/gameplay, Metal parity, asynchronous handoff,
or backend display-error propagation claim. No inherited edits overwritten.
