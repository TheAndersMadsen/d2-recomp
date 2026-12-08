# w48-audio-compose — DONE / READY TO COMMIT

2026-10-08. Implemented bounded T1: host-serialized audio/runtime owner with
real runtime-session checked media release, binding-only output ownership,
owned target union, retained startup rollback and arena-safe cleanup retries.
No existing production, Apple, Makefile, boot or foreign lane files edited.
No game/device activation claim. No git writes, nested agents or aggregate runs.

READY TO COMMIT (exact files):
- platform/host/game_media_session.c
- platform/host/game_media_session.h
- tests/astra_wave48/game_media_session_test.c
- tests/astra_wave48/game_media_session_recipe.py
- docs/fleet/W48_AUDIO_COMPOSE.md
- docs/fleet/status/w48-audio-compose.md
- docs/fleet/outbox/w48-audio-compose.md

Verify:
```sh
python3 tests/astra_wave48/game_media_session_recipe.py
python3 tools/repo_guard.py tree
git diff --check
```

Last final run: `build/w48-audio-compose/verify-yi2ftr67/`.
GCC, Clang, Clang ASan/UBSan (leaks enabled), sequential nice-10: all exit 0.
Every lane ended:
`game media session: PASS (authored portable composition; no game/device activation)`
`LIVE_DRIFT=[]`
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`
`git diff --check`: no output, exit 0. Owned whitespace check: PASS.

Input manifest SHA256:
`101911fc9232b21b6e1dd64ddb39a2f6f0e435cffed94f2037b7b4148b56b210`
Output manifest SHA256:
`57f2138709e682ddfdf8f62f44524bd8e694d96f14c89a92d7975ffb359e3d89`

Verified: injected close -1→FAILED, real unmap failure→PENDING, eventual
READY, exactly one backend close/producer fence, retained union/arena, refused
reinit, child cleanup barrier, actual inert primary session, failed worker
launch, partial registration, output open/start failure, failed runtime prepare,
union collision, undecided approval, default no-output behavior.

Remaining proposals (not blockers for this bounded deliverable): world owner
must replace/combine legacy startup at boot_probe.c:1478/1486/1518 with real
validated runtime/session callsites; explicit stub/Bink replacement agreement;
future Apple ownership/pause/subsystem decision at app_main.c:111; Makefile
registration by its owner. Full contracts, limits and exact output are in
W48_AUDIO_COMPOSE.md. This new helper is not called by boot or Apple app.
