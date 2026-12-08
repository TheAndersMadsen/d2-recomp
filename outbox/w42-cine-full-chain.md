# w42-cine-full-chain

### TO w40-focused-registration / root — authored full-chain focused target (2026-10-07)

What: register `tests/astra_wave42/cine_full_chain_test.c` as an opt-in source-only
SDL3 dummy/software focused target, with `D2R_CINE_BINDING_PLAYBACK` and exact
source/link flags from `docs/fleet/CINE_FULL_CHAIN.md`. Use a private unique run
directory as the executable's sole argument; it writes its own authored fixture
and four exact RGB readbacks there. Preserve asserts. The `cine.h` decoder seam
is defined in the test; do NOT also link `cine_ffmpeg.c` in this baseline target.

Why: `python3 build/w42-cine-full-chain/verify.py` passed GCC, Clang and Clang
ASan/UBSan in frozen `build/w42-cine-full-chain/run-ecs7egqd`, with `DRIFT []`.
Output includes `PASS authored full chain: IAT/binding/provider/decoder-bridge/session/copy/graphics/owner/packed/SDL`
and `PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/presents; decoder/surface/arena cleanup`.
This closes authored downstream composition only; no real codec or game claim.

Blocking: no. Standalone runner and complete recipe are delivered and green.
Makefile/CI changes are left to their owners. No production changes requested.
