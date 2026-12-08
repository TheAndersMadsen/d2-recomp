# w12-session — terminal bounded delivery (2026-10-07)

STATUS: frame/session component done; full real-game session integration partial.
Preserved inherited dirty changes. Read fleet wave10/11/12 and full win-ui and
apple-shell status/outbox before implementation. No git writes, agents, installs,
watchers, external messages, canonical builds/boot or reserved background gate.

Published CPU capture backend with owned pixels+palette, mutex-protected latest
frame, main-thread destination drain, failed surface-create retry, bounded surface
allocation, optional one-shot worker, cooperative stop/nonblocking join polling,
and creator-thread enforcement. Existing input/GDI/SDL behavior unchanged. SDL
header now documents main-thread use for new session hosts and legacy demo limit.
New C drafted privately and passed both compilers before publication.

Verification snapshot: build/w12-session/work (authored synthetic inputs only).
Exact command run from repository root:
```sh
sh build/w12-session/verify.sh > build/w12-session/verify.log 2>&1
cat build/w12-session/verify.log
python3 tools/repo_guard.py tree
git diff --check -- platform/host/host_video.h docs/platform/HOST.md
```
Both GCC and Clang, C11 -O0 -g -Wall -Wextra -Werror -pedantic, serial nice -n 10:
```text
session: ownership, copy, coalescing, retry, pitch, resize, invalid upload, stop PASS
session: 2000 threaded frames coherent, main-thread callbacks, cooperative join PASS
session: SDL main-thread software presentation, 256 red readback pixels PASS
session: guest-thread padded bottom-up GDI capture survives guest teardown PASS
```
Core suite also passed Clang ASan+UBSan+leak detection (-O1, no recover), with
first two output lines above. SDL used dummy video + software renderer. Exact
frozen commands and complete repeated outputs in verify.sh/verify.log. The GDI
test used the real bridge + palette + memory implementation with an authored
present-info source, not an actual game or live Win32 StretchBlt hook.
```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
Owned tracked whitespace check produced no output. Full build gate intentionally
not duplicated; root/build-steward owns aggregate acceptance.

Manifest: build/w12-session/inherited-sha256.json. Comparison drift.json reports
only my intentional host_video.h comment update after snapshot, no peer dependency
drift at publication. game_session C/header/test match tested snapshot (header
received comment clarification only before publication); published-sha256.json
records final five implementation/doc hashes. No blanket live-tree validation.

## READY TO COMMIT

Exact newly completed file list (does not claim predecessor input package):
- platform/host/game_session.c
- platform/host/game_session.h
- platform/host/game_session_test.c
- platform/host/host_video.h
- docs/platform/HOST.md
- docs/fleet/status/w12-session.md
- docs/fleet/outbox/w12-session.md

Re-run commands: frozen verify.sh + repo_guard + owned diff check above. For a
fresh accepted dependency snapshot use full GCC/Clang commands in HOST.md;
minimal core test links game_session.c + game_session_test.c with -pthread and
-Iruntime/include -Iplatform/host. No Makefile/host.mk changes requested from an
active reserved lane; optional target proposed to owner in outbox.

Remaining blockers/limits:
- Boot owner must supply runtime PE/MPQ/adapter initialization, input host pointer,
  safe guest-thread GDI pump/native backend install, guest child thread shutdown.
- Frame capture requires serialized guest writers during upstream conversion and
  upload. This handoff does not make arbitrary guest framebuffer writes safe.
- Apple main services borrowed input and lifecycle; request_stop must also wake
  the caller-owned pause gate. No coordinated all-guest-thread pause/save API.
- Native D2Gfx create failure check currently accepts zero; outbox proposes owner
  change from h < 0 to h <= 0 (read-only observation, not fixed in this package).
- Destination vtable void hooks cannot acknowledge actual GPU upload failure;
  successful pump means submission. No real game launch/Apple SDK/device/network/
  gameplay/determinism proof. Confirmed milestone remains hero-class selection.

NEXT: root reviews package; Apple consumes ready frame seam while boot owner
extracts reusable runtime startup and safe capture/stop boundaries. Keep actual
Apple game-launch gate closed until these and guest-wide lifecycle are exercised.
