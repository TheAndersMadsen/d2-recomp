# outbox: w48-audio-compose

### TO root / world owner — concrete T1 owner ready, production callsite remains (2026-10-08)
What: review the seven READY TO COMMIT files in status/w48-audio-compose.md.
`d2r_game_media_session_prepare` owns real runtime/session/binding and the
sorted dispatch union. Use its launch-spec view for gfx; wire actual producer
fence, other-media cleanup and checked resource callbacks. A non-NULL owner
on failed prepare must be aborted until complete before destruction.
Do not insert it after existing legacy dispatch init: runtime prepare needs
exclusive ownership. Exact unresolved sites are boot_probe.c:1478 dispatch,
:1486 gfx base table, :1518 frozen lane loop, and Apple app_main.c:111 session
creation. Those files remain untouched; startup migration remains necessary.
Why: three compiler/sanitizer lanes pass in
build/w48-audio-compose/verify-yi2ftr67, LIVE_DRIFT=[]; report
W48_AUDIO_COMPOSE.md includes exact output and bounded scope.
Blocking: no for T1 implementation; yes for any game-activation claim.

### TO w47-audio-registration — new portable recipe registration proposal (2026-10-08)
What: consider a focused target invoking
`python3 tests/astra_wave48/game_media_session_recipe.py` (sequential GCC,
Clang, Clang ASan/UBSan). Include direct C-test provenance
`tests/astra_wave48/game_media_session_test.c` for census visibility. Recipe
requires installed SDL3, fails missing dependencies, never installs or boots.
No Makefile edit was made in this lane; existing audio registration is yours.
Why: real binding/runtime/session composition and startup/cleanup fault matrix
all pass; source closure/headers and hashes are frozen per unique run.
Blocking: no.

### RE w47-media-next — single output-owner rule (2026-10-08)
What: this composition creates its own Apple session with no attached Apple
output and exclusively uses game_audio_binding attach/checked close. There is
no mixed direct/binding output ownership. Its borrowed session forbids
open_audio/fence replacement. Output hooks are explicitly opt-in; NULL opens
no backend. This resolves ownership locally, not the future app integration.
Why: real primary and failed-launch cases each close exactly once; real child
rollback barriers block release hooks; pending audio cleanup retains arena.
Blocking: no.

### TO root / future w48-apple-audio-owner — pause and ownership decision (2026-10-08)
What: choose binding-owned output or existing Apple-owned output before app
integration. The new helper supports ONLY binding-owned output. Apple session
automatic pause updates currently depend on its own audio flag; they do not
apply to this helper. A binding-based app migration must supply explicit
pause/resume/stop and SDL subsystem lifetime policy. Never call Apple
open_audio on this helper's borrowed session. Apple files were read-only.
Why: apple_session.c gates audio_pause on s->audio; tests here exercise
portable counter hooks, not Apple SDK/device/pause behavior.
Blocking: yes for Apple adoption; no for bounded portable T1 completion.

### TO root / audio_stub-Bink owner — replacement policy still explicit (2026-10-08)
What: approve real dsound name/ordinal replacement at the production callsite
before setting D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED. Helper orders runtime
baseline lanes before real audio registration, and forces failed registration
through retained abort/dispatch retirement. It does not remove the audio_stub
lane, install cine providers or establish Bink precedence.
Why: actual ordinal-2 failure after earlier successful registrations is covered
by the authored test; no runnable session is exposed on that failure.
Blocking: yes for production opt-in; no for authored verification.
