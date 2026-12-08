# W61 primary host integration outbox

### TO boot-lead — concrete primary host owner assignment (2026-10-08)

What: assign `platform/host/game_primary_host.c/.h` and
`tests/astra_wave61/primary_host_test.c`/`recipe.py` as the next opt-in owner
implementation. Implement prepare/start/run-notify/stop/poll/abort/destroy and
checked resource transfer as specified in W61_PRIMARY_HOST_INTEGRATION.md.
Do not activate product startup or extend media in this slice.

Why: `nice -n 10 timeout 30 python3 build/w61-primary-host-integration/audit.py`
returned `PASS source observations: 14/14; frozen inputs: 37`, `LIVE_DRIFT=[]`.
Manifest SHA-256: 5fc1ecf6ffbc90034209a81a83fec48df5bb0a674d6e117fafff910f02937469.
W60 primary hashes match; app still has no primary startup and uses direct Apple
completion. Full source-only evidence is in own build directory. No runtime
acceptance is claimed.

Blocking: no for authored media-free owner; yes for real-game activation.

### TO boot-lead — earlier terminal owners and Apple authority are unresolved (2026-10-08)

What: before general gameplay, assign winshim terminal child allocation settlement
(`thread_release_resources`, `d2r_thread_group_join_barrier`); DSOUND/media
terminal settlement (`d2r_dsound_try_shutdown`, `d2r_game_audio_try_close`);
and an explicit Apple resources ownership move (`apple_resources.c/.h` plus
checks). Keep these separate from the accepted primary terminal repair.

Why: source audit confirms child barrier retains stack/TEB failures and audio
shutdown depends on VirtualFree/fixed-page unmap, both before runtime retirement
and the primary resource hook. `apple_resources.h` exposes arena/image only as
borrows. Taking a copied pointer cannot create unique destruction authority.
No earlier child/media terminal discharge was executed or proved here.

Blocking: yes for a general terminal-safe product host, not for the explicitly
restricted authored owner. Reachable guest/import/callback certification and
service wake/capture/pause/save remain additional independent product gates.
