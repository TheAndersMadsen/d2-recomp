# Wave 41 targeted gameplay

Completed scoped acquisition/kill/save evidence; terminal after three runs. Owned worker: w41-targeted-gameplay, sole bounded boot owner. No production/core changes. Root alone commits.

The accepted source is the complete eight-file w36 reload state (XP33), canonical SHA256 `7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`, seven overlays and frozen w22 runtime closure. w33 established one kill and XP33; w36 established reload/resave; w38 proved incoming damage and persistence but no second outgoing hit. Prior seals were reverified before this work.

Run1 `build/w41-targeted-gameplay/run-1-pwcm5p1n` reproduced the w38 route2 movement and hovered (370,395), measured from w38's real image. It instead stalled at town tile(4955,4239); selection inactive, attack gate denied, HP14080 and XP33 unchanged in live samples and independently parsed save. Both frozen parser compilers pass12/12 full parses/byte-exact roundtrips. There are27 actual pixel-exact captures and659 sealed artifacts. It exited normally through guest ExitProcess(0), unresolved0; strict status remains guest-exit. Historical labels attack-start/mid/end are capture names, not evidence that an attack occurred.

The private copied observer stores validated target identity on target-before and rechecks active/type/id, living health, unit/path/stat ownership, class and identity immediately before explicit button-down. Gate admission additionally requires level2 and a later present. It suppresses ordinary input on failure; it never calls a guest function or writes guest memory. Run1 lacked an intervening wait, so its same-present attempt would also have been denied. This is preserved honestly; the second script adds three presents. Run2 also restricts admission to class5 Zombie and performs one bounded position-based hover, not a search loop. Projected coordinates alone never count as activation.

Only scripts and private copied boot sources under ignored build/w41-targeted-gameplay change. Shared mutable closure comparison found25 of389 files different from accepted frozen state; no changes adopted. Full drift record is live-drift-initial.json. No shared aggregate run, git writes, installs, agents, schedules, retranslation, media activation or predecessor seal regeneration.

Run2 `build/w41-targeted-gameplay/run-2-msd54e21` reached level2 Blood Moor, tile(5039,4247), at route-final present2338. Exactly one monster is observed there: type1/id14/class63 at(5048,4241), full normalized health32768. No class5 candidate was available. The projected-hover helper reported unit0 and a neutral fallback cursor; the attack gate denied at present2344 after target-before2341. No outgoing hit is claimed. HP14080/XP33 persist unchanged;27 actual captures,660 sealed artifacts. The real image visibly places the class63 monster near(640,307); this measured class/position informs the final attempt, without assuming cross-run identity.

Reproduction commands actually used (mutating preparation commands are historical, not safe reverify commands):

```
python3 build/w41-targeted-gameplay/prepare.py build/w36-combat-reload/reload-sh4st9x9/frozen/build/state build/w41-targeted-gameplay/route1.txt
python3 build/w41-targeted-gameplay/patch_gate.py
python3 build/w41-targeted-gameplay/run.py
```

Run2 substitutes route2.txt and adds `python3 build/w41-targeted-gameplay/patch_aim.py` after patch_gate. Run3 substitutes route3.txt and adds `python3 build/w41-targeted-gameplay/patch_aim3.py`. Each run uses a unique frozen directory, two sequential nice10 GCC/Clang C11/O1/Wall/Wextra/Werror probe checks and the accepted frozen run_boot with `--timeout 180`; exact absolute argv is retained in each command.txt and compiler logs. Compiler output: `PASS GCC/Clang full private probe -Wall -Wextra -Werror`.

Per-run postprocessing, before sealing:

```
python3 build/w41-targeted-gameplay/inspect.py
python3 build/w41-targeted-gameplay/screenshots.py observe
python3 build/w41-targeted-gameplay/check_save.py
```

These record original observations, convert actual screenshots and compare pixels, compile the frozen accepted full-save parser serially with GCC/Clang, and independently decode save bits/checksum for HP(stat6), maxHP(stat7), XP(stat13) and all other character stats. No fixture is counted as gameplay. Do not rerun preparation/postprocessing/sealing on immutable evidence.

## Final result: active target acquired, killed, XP66 saved

Run3 `build/w41-targeted-gameplay/run-3-h8x8pmez` used complete w36 XP33 state again (not run2 output). It reached Blood Moor at(5040,4247). One ordinary projected mouse move to(548,352), at present2338, acquired an actual Zombie/Undead target; the HUD is visible in `observe-png/19-target-before.png`. No cross-run unit identity is assumed.

- target-before2341: active selection type1/id21; unit7d494a00, class5, path7e51f200, statlist7cd53e80. Both owner pointers equal unit. Health32768/32768; mode2; monster tile(5050,4247).
- attack-gate2344: active same identity, same path/statlist/owners, health32768. Gate allow1 in level2; ordinary button-down is delivered only now. The earlier three-present interval is present.
- attack-start2347 and attack-mid2362: same active target, still full health; player approaches from(5041,4247) to(5045,4247). These captures do not claim an intermediate damage amount or player attack animation.
- attack-end2437 and released2440: same target identity/path/statlist, health0/max32768, mode12; selection cleared. Absent zero-valued health key with valid max key is the already-established getter-defined zero (`found=2`), not an invalid read. Actual end image shows the corpse. Live player XP66, health14080/14080 (55/55); final player tile(5046,4247).

Independent saved bitstream parsing proves XP33 ->66, HP14080 ->14080, maxHP14080, all other character stats unchanged. Output SaveHero985 bytes, checksum1196849267, SHA256 `88f797a01fe35328ff37b7b6771ce1b375569df4cf62ab0201fe11809698db2a`. GCC and Clang each pass12/12 full parses and byte-exact roundtrips including reject-unknown. This corroborates an additional kill; no exact hit count, hit/death tick, intermediate damage magnitude, fresh-session XP66 reload, or general combat-system acceptance is claimed. All three authorized boots are consumed.

All runs: nice10, sequential, unique frozen outputs, timeout180, runner rc0, guest ExitProcess(0), unresolved0, stable complete provenance, no unfrozen dependencies, no invalid combat observations, registry9 unchanged, save-exit clears client/player. Strict pass remains false solely `status guest-exit`; this work does not repair or certify exit/session lifecycle. Each has27 actual pixel-exact captures (81 total), including the actual final frame; planned exit-result shot is absent after guest exit and is not claimed.

## Safe verification and review

```
python3 build/w41-targeted-gameplay/verify.py
python3 build/w33-combat-observation/verify.py
python3 build/w36-combat-reload/verify.py
python3 build/w38-gameplay-loop/verify.py
python3 tools/repo_guard.py tree
```

The w41 verifier checks immutable seals, accepted frozen manifests except explicit private observer/input additions, canonical/seven overlays, complete input state, report provenance/cleanup, raw observations/ownership, gate denial/admission, exact same-target death/XP evidence, independent save checksums/stats and full-parser logs, plus81 original PPM/PNG pixel comparisons. Do not regenerate any seal. Final logs and live drift report remain in ignored build/w41-targeted-gameplay.

Root alone reviews/commits the three owned documentation files. No cross-owner implementation change is required. A future separately scoped fresh-session reload could verify persisted XP66 live; this worker is terminal and does not run it.

Final immutable artifact counts are659/660/662 for runs1/2/3. Live drift comparison (`python3 build/w41-targeted-gameplay/drift.py`, recorded after gameplay) reports:

```
DRIFT 389 live paths; 25 differ from frozen; 4 changed since initial observation; none adopted
CHANGED runtime/include/d2r/dispatch.h
CHANGED runtime/include/d2r/video_driver.h
CHANGED runtime/src/dispatch.c
CHANGED tools/recomp/build_game.py
```

These shared edits belong to concurrent owners. The accepted frozen gameplay closure is unchanged except the explicitly documented private boot observer/input additions. Do not interpret this as testing current shared HEAD.
