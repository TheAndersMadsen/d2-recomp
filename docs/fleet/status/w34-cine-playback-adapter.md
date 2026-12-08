# w34-cine-playback-adapter

FILES:
- platform/host/cine_binding.c
- platform/host/cine_binding.h
- tests/astra_wave34/cine_playback_binding_test.c
- docs/fleet/CINE_PLAYBACK_BINDING.md
- docs/fleet/status/w34-cine-playback-adapter.md
- outbox/w34-cine-playback-adapter.md

STATUS: PARTIAL overall; host integration DONE and READY TO COMMIT for the exact
six files above. Runtime playback import routing is blocked by the existing
open/close-only lifecycle API. No placeholder callbacks or production activation.
The first two owned files were already untracked at task entry; their existing
lifecycle implementation was preserved, with playback compiled only on opt-in.

VERIFY: Frozen run `build/w34-cine-playback-adapter/verify-fsatid2f`.
59 captured source/header inputs; no source drift. GCC/Clang strict C11 authored,
real and unchanged legacy tests passed. Clang ASan/UBSan authored and real tests
passed, including explicit `ASAN_OPTIONS=detect_leaks=1` executions.

Exact compile/run commands and pasted stdout (compiler success was silent):

```text
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host -DD2R_CINE_BINDING_PLAYBACK build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave34/cine_playback_binding_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_decoder_bridge.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_session.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_copy.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c -pthread -lm -o build/w34-cine-playback-adapter/verify-fsatid2f/authored-clang
nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/authored-clang build/w34-cine-playback-adapter/verify-fsatid2f
authored binding: PASS frames=2 rate=30000/1001 opens=closes=5 rollback/sticky-error/ownership
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host -DD2R_CINE_BINDING_PLAYBACK -DD2R_CINE_BINDING_REAL build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave34/cine_playback_binding_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_decoder_bridge.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_session.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_copy.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_ffmpeg.c -pthread -lm -lavformat -lavcodec -lswscale -lswresample -lavutil -o build/w34-cine-playback-adapter/verify-fsatid2f/real-gcc
nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/real-gcc build/w34-cine-playback-adapter/verify-fsatid2f/real
real binding: PASS frames=184 rate=12/1 dimensions=640x240 exact-copy/guards/order/ownership (no vendor parity)
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host -DD2R_CINE_BINDING_PLAYBACK -DD2R_CINE_BINDING_REAL build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave34/cine_playback_binding_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_decoder_bridge.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_session.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_copy.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_ffmpeg.c -pthread -lm -lavformat -lavcodec -lswscale -lswresample -lavutil -o build/w34-cine-playback-adapter/verify-fsatid2f/real-clang
nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/real-clang build/w34-cine-playback-adapter/verify-fsatid2f/real
real binding: PASS frames=184 rate=12/1 dimensions=640x240 exact-copy/guards/order/ownership (no vendor parity)
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host -DD2R_CINE_BINDING_PLAYBACK -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave34/cine_playback_binding_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_decoder_bridge.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_session.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_copy.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c -pthread -lm -o build/w34-cine-playback-adapter/verify-fsatid2f/asan-clang
nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/asan-clang build/w34-cine-playback-adapter/verify-fsatid2f
authored binding: PASS frames=2 rate=30000/1001 opens=closes=5 rollback/sticky-error/ownership
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave23/bink_lifecycle_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/audio_stub_adapters.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c -pthread -lm -o build/w34-cine-playback-adapter/verify-fsatid2f/legacy-gcc
nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/legacy-gcc
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave23/bink_lifecycle_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/audio_stub_adapters.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c -pthread -lm -o build/w34-cine-playback-adapter/verify-fsatid2f/legacy-clang
nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/legacy-clang
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host -DD2R_CINE_BINDING_PLAYBACK build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave34/cine_playback_binding_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_decoder_bridge.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_session.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_copy.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c -pthread -lm -o build/w34-cine-playback-adapter/verify-fsatid2f/authored-gcc
nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/authored-gcc build/w34-cine-playback-adapter/verify-fsatid2f
authored binding: PASS frames=2 rate=30000/1001 opens=closes=5 rollback/sticky-error/ownership
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/include -Ibuild/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host -DD2R_CINE_BINDING_PLAYBACK -DD2R_CINE_BINDING_REAL build/w34-cine-playback-adapter/verify-fsatid2f/src/tests/astra_wave34/cine_playback_binding_test.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_binding.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_decoder_bridge.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_session.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_frame_copy.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/winshim.c build/w34-cine-playback-adapter/verify-fsatid2f/src/runtime/src/address_space.c build/w34-cine-playback-adapter/verify-fsatid2f/src/platform/host/cine_ffmpeg.c -pthread -lm -lavformat -lavcodec -lswscale -lswresample -lavutil -o build/w34-cine-playback-adapter/verify-fsatid2f/real-asan
ASAN_OPTIONS=detect_leaks=1 nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/real-asan build/w34-cine-playback-adapter/verify-fsatid2f/real
real binding: PASS frames=184 rate=12/1 dimensions=640x240 exact-copy/guards/order/ownership (no vendor parity)
ASAN_OPTIONS=detect_leaks=1 nice -n 10 build/w34-cine-playback-adapter/verify-fsatid2f/asan-clang build/w34-cine-playback-adapter/verify-fsatid2f
authored binding: PASS frames=2 rate=30000/1001 opens=closes=5 rollback/sticky-error/ownership
```

Exact drift/asset check:

```sh
python3 - <<'PYVERIFY'
import hashlib,json
from pathlib import Path
out=Path('build/w34-cine-playback-adapter/verify-fsatid2f'); m=json.loads((out/'manifest.json').read_text())
drift=[p for p,h in m.items() if hashlib.sha256(Path(p).read_bytes()).hexdigest()!=h]
print('input drift:',drift); print('frozen inputs:',len(m)); assert not drift
print('real sample sha256:',hashlib.sha256((out/'real/movie.bik').read_bytes()).hexdigest())
PYVERIFY
python3 tools/repo_guard.py tree
```

```text
input drift: []
frozen inputs: 59
real sample sha256: 20e6ccae20b25776b121e028ced8ff99ec382218061e8d8280f781c16d3acc5e
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

For a fresh run, use the frozen-source recipe in CINE_PLAYBACK_BINDING.md; no
private verification script is needed. Existing run binaries can be rerun using
the commands above. Derived movie bytes were copied only into ignored build.

LIMITATIONS: Existing audio_stub has no frame hooks. The test calls host binding
operations directly and compares to an independent instance of the same FFmpeg
backend, not a vendor implementation. Final END holds a frame without EOF drain.
No guest import ABI execution, presentation, vendor color/alpha parity, audio,
synchronization, boot or canonical/aggregate build verification is claimed.
No git writes, installs, nested agents, schedules or non-owned source edits.

PROPOSALS: Runtime owner adds a separately named all-or-none playback callback
table/setter and routes four verified stdcall imports, with explicit error
trapping and vendor EAX mapping. Host owner supplies monotonic time and live
surface allocation/lock resolution. Full signatures and mapping are in
CINE_PLAYBACK_BINDING.md. Build owner may add a dedicated opt-in test closure;
existing lifecycle builds deliberately retain zero new dependencies.

NEXT: Review the runtime callback proposal and identify a concrete live-surface
provider; then implement/test routing in isolation before any guest activation.
