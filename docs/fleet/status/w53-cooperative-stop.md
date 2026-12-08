# w53-cooperative-stop

STATUS: done for the bounded authored cooperative-stop prerequisite. Native game
entry/playback remain gated; no real guest entry, boot or cross-owner edits.

READY TO COMMIT (orchestrator only; no git writes performed):

- platform/host/game_runtime.c
- platform/host/game_runtime.h
- platform/host/game_runtime_session.c
- platform/host/game_runtime_session.h
- tests/astra_wave53/cooperative_stop_test.c
- tests/astra_wave53/cooperative_stop_recipe.py
- docs/fleet/W53_COOPERATIVE_STOP.md
- docs/fleet/status/w53-cooperative-stop.md
- docs/fleet/outbox/w53-cooperative-stop.md

Verify:

```sh
nice -n 10 python3 tests/astra_wave53/cooperative_stop_recipe.py > build/w53-cooperative-stop/latest.log 2>&1
nice -n 10 python3 tools/repo_guard.py tree
git diff --check -- platform/host/game_runtime.c platform/host/game_runtime.h platform/host/game_runtime_session.c platform/host/game_runtime_session.h tests/astra_wave53/cooperative_stop_test.c tests/astra_wave53/cooperative_stop_recipe.py docs/fleet/W53_COOPERATIVE_STOP.md docs/fleet/status/w53-cooperative-stop.md docs/fleet/outbox/w53-cooperative-stop.md
```

Last verified: `build/w53-cooperative-stop/verify-ypg3pcfl/`; 129 frozen inputs;
manifest SHA256 `ffb777cf387ed105472ba3c0d50f34d762345f945b1fd70e84966261bc4f1f74`.
GCC, Clang, ASan/UBSan cooperative + unchanged W40 default: all six PASS.
`LIVE_DRIFT=[]`. Repo guard: clean (0 violations). Scoped diff check: exit 0.

Implements opt-in runtime-created/borrowed shared sessions, production child binding
before admission, existing-API stop publication and Apple polling bridge. Authored
primary/import/callback/child closure proves stop and checked lifetime with actual
joins, pending/failure retention, suspended resume/close and borrowed ownership.
Owned session persists through resource retries; default launch behavior preserved.

NEXT: independent review of this exact closure, then separately owned audited
production primary adapter including partial setup cleanup. See report/outbox;
no missing cross-owner primitive required for this slice. No aggregates run.
