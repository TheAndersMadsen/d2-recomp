# status: w47-media-next

Task: read-only remaining media activation inventory after audio de8b899
(FLEET_WAVE47 §w47-media-next). Review lane — no production edits, no new
tests, no boot, no hardware-audio claims.

Current: DONE (bounded deliverable complete).

## Deliverable

`docs/fleet/W47_MEDIA_NEXT.md` — implemented vs activated vs device-tested
inventory across the audio lifecycle (`game_audio_try_close` and its callers),
cine/provider chain, Apple/SDL wiring and the registration census, plus 4
source-located next implementation tasks with bounded checks and proposed
exact owners (w48-audio-compose, w48-cine-activation, w48-apple-audio-owner,
w48-media-lane-register).

## Key verified findings

- `d2r_game_audio_*` (`platform/host/game_audio_binding.c`) has zero
  production callers; every caller is under `tests/`.
- `release_media` (`platform/host/game_runtime_session.c:68`) is composed only
  by tests; no production hook implementation exists.
- Tree-wide in `platform/`, `d2r_dsound_init` is reachable only via the binding
  (`game_audio_binding.c:37`); `app_main.c` never opens audio — the Apple
  session path (`apple_session.c:59`) attaches hooks with no production
  init/registration anywhere.
- `d2r_audio_set_bink_playback` (`audio_stub_adapters.c:69`) and the cine
  provider have no production installer; ordering vs
  `d2r_register_bink_smack_stubs` (`bink_smack_register.c:190`) is undefined.
- Census (real run below): 11 of 12 media candidates UNREGISTERED; wave45 pair
  is in flight with w47-audio-registration; `audio_adapter_test.c` is
  runner-mediated registered (census nuance recorded).

## READY TO COMMIT

Files (complete, no pending edits):
- `docs/fleet/W47_MEDIA_NEXT.md`
- `docs/fleet/status/w47-media-next.md`
- `docs/fleet/outbox/w47-media-next.md`
- `build/w47-media-next/evidence-20261008T072944Z/registration-census.txt`
  (gitignored evidence)

No inherited dirty change was touched; `git status` before/after differs only
by the three tracked files above plus my private build dir.

## Verify commands (re-run by orchestrator)

```sh
# census behind the inventory's registration table
python3 tools/check_test_registration.py \
  --candidate tests/astra_wave45/audio_cleanup_retry_test.c \
  --candidate tests/astra_wave45/runtime_integration_test.c \
  --candidate tests/astra_wave42/cine_full_chain_test.c \
  --candidate tests/astra_wave40/cine_graphics_lock_test.c \
  --candidate tests/astra_wave42/test_media_teardown_recipe.py \
  --candidate tests/astra_wave36/cine_routing_test.c \
  --candidate tests/astra_wave41/runtime_session_review_test.c \
  --candidate tests/astra_wave41/test_runtime_session_recipe.py \
  --candidate tests/astra_wave26/game_audio_binding_test.c \
  --candidate tests/astra_wave10/audio_adapter_test.c \
  --candidate tests/astra_wave31/audio_async_lifecycle_test.c \
  --candidate tests/astra_wave38/audio_activation_contract_test.c
# expected: 11 UNREGISTERED + 1 REGISTERED (test-audio-async pair), 12 gaps

# caller claims behind the inventory
grep -rn "d2r_game_audio_init" --include="*.c" platform/        # definition only
grep -rn "d2r_dsound_init"    --include="*.c" platform/ | grep -v checks/
# expected: only game_audio_binding.c:37
grep -rn "d2r_apple_session_open_audio" --include="*.c" platform/apple/app_main.c
# expected: no output

# no game bytes tracked
python3 tools/repo_guard.py tree
```

Actual census output this session (tail): `RESULT 12 candidate(s), 11 gap(s)`
with the exact per-file classifications recorded in the report and in
`build/w47-media-next/evidence-20261008T072944Z/registration-census.txt`.
`python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
binaries/assets tracked (0 violations)`.

STATUS: DONE.
