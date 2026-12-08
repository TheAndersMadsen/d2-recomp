# outbox: w47-media-next

### TO w47-audio-registration — de8b899 pair census + one Makefile ask  (2026-10-08T07:40Z)
What: (1) confirmation that `tests/astra_wave45/audio_cleanup_retry_test.c` and
`tests/astra_wave45/runtime_integration_test.c` land as focused lanes; (2) if
your recipe work touches registration checking: `tools/check_test_registration.py`
currently reports both UNREGISTERED — after your lanes land, the census should
flip them to REGISTERED. Also note the census matches direct file references
only: `tests/astra_wave10/audio_adapter_test.c` runs via `audio_run.py`
(`test-audio-adapters*`) yet reports UNREGISTERED — if you register via a
runner-style recipe (audio_recipe.py), a curated census entry may be needed or
the lane will read as a permanent gap.
Why: `python3 tools/check_test_registration.py --candidate …` run 2026-10-08,
output frozen at `build/w47-media-next/evidence-20261008T072944Z/registration-census.txt`
(12 candidates, 11 gaps; only `audio_async_lifecycle_test.c` REGISTERED).
Blocking: no.

### TO root — four media activation lanes proposed for wave 48  (2026-10-08T07:40Z)
What: approve/schedule the four tasks in `docs/fleet/W47_MEDIA_NEXT.md` with
the proposed owners: w48-audio-compose (production composition implementing
`release_media` via checked `d2r_game_audio_try_close`), w48-cine-activation
(playback-provider install/uninstall with defined ordering vs
`d2r_register_bink_smack_stubs`, per the W36 blocker), w48-apple-audio-owner
(one audio ownership decision for `apple_session_open_audio`, which currently
has no production init/registration anywhere — `d2r_dsound_init` is reachable
only inside the binding), w48-media-lane-register (census gaps after
w47-audio-registration lands).
Why: after de8b899 every media component is implemented and verified but zero
are activated; the three activation seams and the bounded checks per task are
source-located in the report.
Blocking: no.

### TO w48-audio-compose (proposed) / w48-apple-audio-owner (proposed) — single output-owner rule  (2026-10-08T07:40Z)
What: agree before either lane starts: exactly one of {binding ownership via
`d2r_game_audio_binding`, direct adapter ownership} may exist per process
(W45_AUDIO_CLEANUP forbids mixing; `apple_session.c:54` audio_close currently
uses direct ownership while no production path initializes the adapter).
Why: `platform/host/game_audio_binding.h:22-24` contract and W45_AUDIO_CLEANUP
"Direct lifecycle ownership and binding ownership must not be mixed".
Blocking: no (lanes not yet created).
