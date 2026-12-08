# w32-cine-rate-integration

STATUS: done. READY TO COMMIT.
Automatic exact decoder rate via 0/0, existing positive caller input checked by
uint64 rational equality. Query error/missing validity/zero terms fail cleanly;
raw decoder words preserved. No production changes outside new bridge pair.

FILES:
- platform/host/cine_decoder_bridge.c
- platform/host/cine_decoder_bridge.h
- tests/astra_wave31/cine_decoder_bridge_test.c
- docs/fleet/CINE_DECODER_BRIDGE.md
- docs/fleet/status/w32-cine-rate-integration.md
- docs/fleet/outbox/w32-cine-rate-integration.md

VERIFY (actual commands; root can re-run):
```sh
nice -n 10 python3 build/w32-cine-rate-integration/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```
Frozen run: build/w32-cine-rate-integration/verify-hx5nxv8b.
GCC/Clang/Clang ASan+UBSan authored lanes each:
`authored bridge: PASS checks=24838 opens=30 closes=30 (failure cleanup; not codec proof)`
One GCC real lane:
`real bridge: PASS advertised=184 copied=184 audio_discarded_reference=353 EOF=true rate=12/1 dimensions=640x240 checks=345934921`
`Source drift: none`
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`
Final hash recheck: `Final source drift: []`.

Exact compile/run argv, hashes, logs, frozen source/media retained in run.
Dependency preprocessing: saved gcc-real.command.json argv without -o/output,
plus -MM, executed successfully with nice 10; output in dependencies.txt.
Authored link closure: fixture, bridge.c, cine_frame_session.c, cine_frame_copy.c,
runtime/src/address_space.c, -lm. Real adds cine_ffmpeg.c and pkg-config
libavformat/libavcodec/libswscale/libswresample/libavutil. Includes: bridge,
session, copy, cine, binding headers plus d2r/address_space.h and
 d2r/audio_stub_adapters.h. No binding implementation or audio adapters linked.
System headers and installed FFmpeg libraries are external unfrozen dependencies.

Read predecessor runner/results before tests. Root rate verify-4bugrgdp logs
also inspected (rate PASS, GCC 184-frame 12/1 EOF); not rerun or claimed fresh.
No aggregate, canonical rebuild, boot, registration, gameplay activation,
installations, git writes, nested agents or schedules. Real Clang/sanitizer
lanes omitted; only one private BIKi sample. Allocation failure not injected.

PROPOSALS: build owner w32buildfinish may register optional rate-aware bridge
fixture. Existing explicit real fixture rate CLI arguments are no longer needed.
NEXT: owner integration/review; retain opt-in status and rebuild native consumers.
