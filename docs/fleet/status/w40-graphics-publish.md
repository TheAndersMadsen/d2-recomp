# w40-graphics-publish — READY TO COMMIT

Status: done for assigned isolated allocation/lock-publication slice. No gameplay,
Glide compatibility, FFmpeg, IAT routing or production playback claim.

READY TO COMMIT (owned new files only):
- platform/host/cine_graphics_lock.c
- platform/host/cine_graphics_lock.h
- tests/astra_wave40/cine_graphics_lock_test.c
- docs/fleet/CINE_GRAPHICS_LOCK.md
- docs/fleet/status/w40-graphics-publish.md
- docs/fleet/outbox/w40-graphics-publish.md

Verification command: `python3 build/w40-graphics-publish/verify.py`
Final output frozen directory: `build/w40-graphics-publish/verify-0aeqn934`.
GCC, Clang, Clang ASan/UBSan each returned exit 0 and:

```
graphics lock: PASS publication/whole-record-RW/overlap/rollback/context/thread/stale/release/resize/close-retry/arena-teardown
provider composition: PASS real provider/binding/session/copy/bridge/owner; authored file and decoder boundaries; no live playback claim
input drift: []
```

Exact command arrays, SHA256 input manifest and logs reside in that directory.
Reproduction without the ignored helper is documented in CINE_GRAPHICS_LOCK.md.
One compiler at a time, nice 10; no shared aggregate or canonical rebuild.

`python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Existing dirty files preserved; dependencies are frozen worktree inputs, not
claimed committed HEAD. No applicable AGENTS.md in owned paths. No requests to
this worker were present at the inbox check. Requests to root are in own outbox:
focused test registration and separate future live integration prerequisites.

Handoff recheck after documentation: `handoff input drift: ['runtime/include/d2r/crt_native.h']`.
The compile/run-time drift check was empty. This subsequently changed CRT header
was captured by the broad runtime-header census but is not included by this
test/source closure. Frozen results remain valid; no claim of a fully unchanged
live header tree is made. See `handoff-drift.json` beside the frozen manifest.
