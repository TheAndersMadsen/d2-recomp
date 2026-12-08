# w38-gameplay-loop

STATUS: PARTIAL / TERMINAL — all three authorized bounded runs finished. Proved live player health loss in Blood Moor and fresh-session damaged-state persistence; did not establish a second outgoing hit/kill. No further boot planned. Root alone commits.

## Verified outcome

- run-1-b11iahxu: exact w33 input, complete XP33 w36 state. Stayed level1, stalled x4938; inactive intended target, no health/XP change. Seal655;26 actual captures.
- run-2-s2koarx1: same full input state, one input-only detour after approach-3. Crossed level1 ->2 at present2200, tile5017,4245. Live HP14080 ->13568 ->12800 (55 ->53 ->50); XP33. Six same-identity nearby monsters full normalized health; selection inactive throughout intended attack. Exact attacker not established. Independent save HP12921, max14080, XP33; all other character stats unchanged. Seal658;27 captures.
- run-3-jogq0ejb: all eight run2 output files copied byte-exact. Fresh live samples762/822/843 HP12800/14080, XP33. Independent input/output saves preserveHP12921 and all twelve stats. Seal618;7 captures. No further movement or attack.

Saved rawHP12921 and client rawHP12800 are explicitly different observations; no unverified mechanism asserted. All saves985 bytes/checksum-valid; GCC/Clang each12/12 full parses/exact roundtrips per run. All60 captures independently pixel-exact. Full w36 closure and private observer unchanged; canonical7fcfcedf, seven overlays, w22 runtime preserved. All runs180-second timeout, nice10 sequential compilers, rc0/ExitProcess0/unresolved0, stable complete provenance, registry9 unchanged. Strict false solely guest-exit remains unresolved. No shared production/boot changes, retranslation, seal regeneration, installs, git writes, agents, schedules or global aggregate.

## READY TO COMMIT (root only)

- docs/fleet/GAMEPLAY_LOOP_W38.md
- docs/fleet/status/w38-gameplay-loop.md
- docs/fleet/outbox/w38-gameplay-loop.md

Private scripts, state and immutable evidence only under ignored build/w38-gameplay-loop. Full detail and historical commands in GAMEPLAY_LOOP_W38.md. Do not rerun prepare/run/check_save/screenshots/seal on immutable evidence.

Read-only reverify commands:
```
python3 build/w38-gameplay-loop/verify.py
python3 build/w33-combat-observation/verify.py
python3 build/w36-combat-reload/verify.py
python3 tools/repo_guard.py tree
```

Key observed verifier output:
```
PASS run1 stayed level1, no active intended target; HP55/55 and XP33 unchanged
PASS run2 level1 ->2; live player HP14080 ->13568 ->12800; save HP12921/14080 XP33; inactive target, six observed monsters full health; no outgoing-hit/kill claim
PASS run3 loaded-world present762 live HP12800/14080 XP33
PASS run3 reload-stable present822 live HP12800/14080 XP33
PASS run3 pause present843 live HP12800/14080 XP33
PASS run3 independent resave HP 12921 -> 12921 XP 33 -> 33
PASS exactly three bounded runs; no further boot; intended outgoing combat remains unproved
```

Full output: build/w38-gameplay-loop/verify-final.log. Predecessor reverification logs: prior-w33-final.log and prior-w36-final.log. Guard output: repo-guard.log; observed `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`. Both predecessor reverifications passed after all three runs.

BLOCKER: fixed-coordinate replay did not reliably reach/select an active target. All three runs consumed; no second outgoing hit/kill or XP gain claimed. No fixture-based completion claim.
PROPOSALS: future separately scoped active-target acquisition using ordinary input; no production change required now. Outbox records exact blocker.
NEXT: Root independent verification/review of this partial damaged-state persistence result.
