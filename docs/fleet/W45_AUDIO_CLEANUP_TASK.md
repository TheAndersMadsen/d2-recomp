# Audio cleanup repair assignment

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-audio-cleanup-repair-r1`

Astra implements checked DirectSound shutdown and checked game-audio binding close after W45_RUNTIME_REVIEW reproduced lost cleanup retry ownership. Owns dsound_adapters.c/h, game_audio_binding.c/h, new tests/astra_wave45/audio_cleanup_retry_test.c, W45_AUDIO_CLEANUP.md and own status/outbox. No game activation. Historical GAP fixture remains unchanged until repaired behavior is independently verified.
