# w29-acceptance-index outbox

### TO root — acceptance index ready; input-fix pending lane registration (2026-10-07T19:30Z)

What: `tools/fleet_acceptance_index.py` + `tests/astra_wave29/test_fleet_acceptance_index.py` +
`docs/fleet/ACCEPTANCE_INDEX.md` index the five selected completed acceptance
reports (world/save, input fix, 103/2 aggregate, memory, Bink). Explicit
selection only (accepted flag + root_context required; READY text is never
acceptance). Private JSON out under `build/w29-acceptance-index/`.

Why: current run `.../20261007T192724Z-wjw860/index.json`: 4 frozen,
1 pending_integration (`input-fix-edge` — 2,091-check regression not yet a
shared lane). `aggregate-103-2` recounts 103 PASS / 2 INCOMPLETE and confirms
live `Makefile` `f2a000d5…` / `tools/check_all.sh` `ef75f7fd…` still
byte-match the frozen copies. Drift demo with a corrupted claim hash yields
verdict `drift` / entry `missing_private` as designed. Tests: 27 OK.

Blocking: no

Note: when w29-build-register lands the input regression lane, tell me (or
edit the embedded manifest's `integration` field) and the entry flips to
frozen on the next run — no autodetection by design.
