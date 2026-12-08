# w41-targeted-gameplay

STATUS: DONE / TERMINAL — scoped active-target acquisition, additional kill and saved XP66 established. All three authorized bounded runs consumed; no further boot. No general combat acceptance or fresh-session XP66 reload claimed. Root alone commits.

## Result

Run3 `build/w41-targeted-gameplay/run-3-h8x8pmez`: ordinary hover(548,352) selected actual Zombie/Undead type1/id21. Active selection and same unit7d494a00/path7e51f200/statlist7cd53e80 confirmed at presents2341/2344 before explicit attack button-down. Same target health32768 ->0, mode12 at2437; live XP33 ->66. Independent save checksum/bitstream and GCC/Clang each12/12 full parses/roundtrips confirm XP66, HP14080 unchanged, all other character stats unchanged. Save985, checksum1196849267. Target-before HUD and attack-end corpse captures visually inspected.

Run1 stalled level1(4955,4239), selection inactive; also lacked a later-present interval, corrected for subsequent scripts. Run2 reached level2(5039,4247) but had no class5 candidate. Both explicit attacks suppressed, saved HP14080/XP33 unchanged. Preserve these honest failures. Run3 permitted observed class5/class63, one bounded projected hover, no endless search.

All runs rc0, ExitProcess0, unresolved0, no timeout;180-second bound, nice10 serial compilers and boots, stable complete provenance, registry9 unchanged, post-save player cleared. Strict false solely guest-exit remains unresolved. Seals659/660/662;81 actual pixel-exact captures. Canonical7fcfcedf/seven overlays/w22 runtime unchanged; only private boot observer/input additions. Prior w33/w36/w38 seals reverified after work. Shared live closure differs at25/389 paths; four changed during work: dispatch.h,video_driver.h,dispatch.c,build_game.py. None adopted. No tracked boot/core edits, guest-memory injection, installs, agents, schedules, git writes or shared aggregate.

## READY TO COMMIT (root only)

- docs/fleet/GAMEPLAY_TARGET_W41.md
- docs/fleet/status/w41-targeted-gameplay.md
- docs/fleet/outbox/w41-targeted-gameplay.md

All scripts, copied private sources/state and sealed gameplay artifacts are ignored under build/w41-targeted-gameplay. Inherited dirty edits preserved.

## VERIFY — exact read-only commands run

`python3 build/w41-targeted-gameplay/verify.py` (full output verify-final.log):
```
PASS run-3-h8x8pmez ordinary attack admitted after active same-unit target at2341/2344; id21 Zombie health32768 ->0 mode12; live/saved XP33 ->66; HP14080 unchanged
RESULT run-3-h8x8pmez saved HP 14080 -> 14080 XP 33 -> 66
PASS bounded run count 3 ; actual captures and independent saves verified; no general gameplay acceptance
```

`python3 build/w33-combat-observation/verify.py` (prior-w33-final.log):
```
PASS both bounded runs sealed; validated observation prerequisite and one deliberate combat kill; no further boot
```
`python3 build/w36-combat-reload/verify.py` (prior-w36-final.log):
```
PASS scoped reload/resave XP33 established; no further combat or general persistence claim
```
`python3 build/w38-gameplay-loop/verify.py` (prior-w38-final.log):
```
PASS exactly three bounded runs; no further boot; intended outgoing combat remains unproved
```
The last statement is w38's preserved historical result, not w41's outcome.

`python3 tools/repo_guard.py tree` (repo-guard-final.log):
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Historical prepare/patch/run/parse/seal commands are in GAMEPLAY_TARGET_W41.md and each immutable run. Do not rerun them against sealed evidence; root should use only the read-only verifiers above. Shared aggregate deliberately not run under this worker's scope.

PROPOSALS: no cross-owner source changes needed. A separately scoped fresh-session XP66 reload remains useful; exact hit/death ticks and intermediate damage are unobserved.
NEXT: root independently review/reverify the three sealed runs and commit only the three owned docs.
