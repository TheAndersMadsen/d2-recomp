# w29-world-gameplay — bounded town-exit successor

CURRENT STATUS: PARTIAL. Explicit T3-owned successor to terminal w30-gameplay-next; published in inherited w29 paths. Two bounded boots completed: layout capture and one eight-leg exit route. Actual player advance (4873,4228) -> (4961,4234), still level1. No town exit or combat achieved. Earlier panel milestone below remains valid.

New immutable evidence: `build/w29-world-gameplay/exit-layout-s4x0npdb` and `build/w29-world-gameplay/exit-route-i23f2vv6`. Each uses a fresh byte-exact full-state copy of accepted w26 final state. Only private frozen boot_probe observer changed. Canonical SHA7fcfcedf..., all seven overlays, accepted w22 runtime, registry codec and runner remain unchanged. No production files, runtime/CPU/lifter changes, live SDL/memory/cine/audio upgrades, recovery, parser work, user saves, git writes, installs, agents or schedules.

Read FLEET, README, WAVE11/27/28/29/30/31, exact w29 and w26 status/outbox. Validated 1.14b accessors: player Unit+0x2c -> Path; Path+0x1c -> active room (0x649e20); active room+0x10 -> generated room (0x619ef0); generated room+0x58 -> level, level+0x1d0 -> ID (0x66e790). Ghidra disassembly retained privately, no guest functions invoked by observer. Every observed active-room backlink matches and every player position lies within the generated-room rectangle. Bounded generated-room enumeration identifies level2 adjoining town at world x5000. Initial automap visually places bridge toward positive X/southeast, used to choose route before launch.

Route positions: 4873,4228 -> 4892,4228 -> 4912,4229 -> 4932,4230 -> 4952,4228 -> 4960,4229 -> 4961,4234. Last two legs remain4961,4234. Same unit/path/owner throughout; room changes verified, level stays1. Final image shows player beside northern bridge railing, with deck southwest of player and continuing southeast. Path alignment is the next route hypothesis; no collision-cell diagnosis or recompilation defect established. Screenshot `exit-route-i23f2vv6/exit-png/12-route-final.png`; automap `09-east-leg-6.png`. Preserve this unsuccessful exit result; do not rerun into either directory.

Both runs rc0, ExitProcess(0), unresolved0, strict false solely guest-exit. All9 registry records unchanged and input/resaved SaveHero980 independently checksum-valid. Seven layout and sixteen route pixel-exact screenshots retained. Full commands, inputs, runner/report/provenance, room/state logs and private saves retained. Full private probe GCC/Clang C11/O1/Wall/Wextra/Werror clean, sequential nice10 compilers. Health-memory layout was not verified; no health or combat claim. Root's accepted full parser was not repeated. Aggregate remains root/build-owner controlled, not rerun or claimed.

Verification: `python3 build/w29-world-gameplay/verify_exit.py` passes all five predecessor seals, accepted closure plus sole private observer delta, full-state input identity, stable complete provenance, successful exits, registry/checksums, room backlinks/position containment,23 screenshots and new seals. Final line: `RESULT independently observed level IDs: ['1']`. `python3 tools/repo_guard.py tree`: clean,0 violations.

READY TO COMMIT: only `docs/fleet/status/w29-world-gameplay.md` and `docs/fleet/outbox/w29-world-gameplay.md`. Private tools: exit-layout.py, exit-route.py, exit-observer.c, exit-layout-evidence.json, exit-screenshots.py, exit-route-screenshots.py, exit-route-plan.txt, verify_exit.py, seal_exit.py. Original predecessor docs copied into route evidence; prior tooling/runs/seals untouched.

NEXT: a new authorized bounded route should approach the bridge deck southwest from the captured railing position before proceeding southeast toward x5000, with fresh screenshots and the validated level observer. Consider capturing active collision cells to locate the walkable aperture. Require actual level change before combat; independently validate health layout before health/kill assertions. No third boot in this task.

## Preserved predecessor milestone

STATUS: DONE for new panel open/close milestone and NPC/movement replay; PARTIAL for area exit/combat. explicit T3-owned sole boot/canonical successor to terminal w26-registry-reload. No nested agents, git writes, installs or schedules. Own inherited boot-owner scope only if necessary; no production source changes made.

Read docs/FLEET.md, fleet README, WAVE11 exact ownership, WAVE27/28/29 and predecessor w24/w26 status/outbox. Active w29-gameplay-scripts plans not yet published when first and second bounded input plans were prepared; no waiting dependency.

First run: build/w29-world-gameplay/run-myj1gums. Exact w26 final frozen manifest copied without source changes; fresh private full-state copy from final-1zx9tpki/frozen/build/state. Canonical7fcfcedf... and seven supplements/accepted w22 closure unchanged. All three predecessor artifact seals verified before runs and after first run. No active memory/cine/audio/SDL upgrades.

Actual new milestone: inventory opens with key73 and closes with key73; character panel opens with key67 and closes with key67. Five actual captures visually reviewed, including automap. Same player/backpointer and raw coordinates throughout, tile(4873,4228); no inference from rain or panel-induced screen shifts. Character screen visibly identifies SaveHero level1 Barbarian. Displayed health is not a direct health-memory observation.

First run rc0, guest ExitProcess(0), unresolved0,150674313 imports,1100 presents;65/68 steps executed, final3 unexecuted after exit. Save-exit clears player. All9 registry records unchanged; input and output SaveHero980 independently checksum valid. Strict false solely status guest-exit. Eleven raw/pixel-exact PNG captures; input, command, full runner/report/provenance and visual review retained.

Second run: build/w29-world-gameplay/explore-9uh_27x1. Fresh copy of same predecessor state; click(302,260) opens Warriv greeting, ESC exposes Talk/Cancel menu. Three clicks(620,410) move the same player/backpointer through tiles(4889,4229),(4890,4228),(4905,4229). Final screenshot still labels Rogue Encampment. This bounded route did not establish an exit; no code blocker or missing target occurred. No health-memory observation or attack/kill claim. No recovery, canonical promotion or production audio activation.

Second run rc0, guest ExitProcess(0), unresolved0,149913383 imports,1381 presents;81/84 input steps, final3 unexecuted after guest exit. All9 registry records byte-identical, input and output SaveHero980 checksums independently valid. Strict false solely status guest-exit. Eleven additional actual captures with pixel-exact conversion hashes. Complete commands/input steps, compiler provenance, runner/guest/path logs, screenshots and state preserved. Each run has a58-artifact evidence/tooling seal; frozen source manifests and report input hashes checked separately. No failed game run in this task; predecessor failed logs remain sealed unchanged.

## Verification actually run

`python3 build/w29-world-gameplay/verify.py`
```
PASS all three predecessor evidence seals unchanged
PASS exact accepted frozen closure, canonical and full private input state copied unchanged
PASS stable complete compiler provenance; ExitProcess(0), unresolved0; strict false: status guest-exit
PASS panel capture points keep same player/backpointer at (4873,4228); save-exit clears player
PASS all9 registry records unchanged; input and resaved SaveHero980 independently checksum valid
PASS 11 pixel-exact screenshots retained; visual panel acceptance recorded separately
PASS successor evidence seal unchanged
```
`python3 build/w29-world-gameplay/verify_explore.py` additionally:
```
STATE loaded-world tile(4873,4228) mode=5
STATE warriv-interact tile(4873,4228) mode=5
STATE after-dialogue tile(4873,4228) mode=5
STATE southeast-1 tile(4889,4229) mode=5
STATE southeast-2 tile(4890,4228) mode=5
STATE southeast-3 tile(4905,4229) mode=5
PASS actual same-unit movement and save-exit clears player; no area/combat inference
```
Full verification output retained at each run's verify-final.log.
`python3 tools/repo_guard.py tree`: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations).

No production source edits; exact accepted closure copied unchanged, so no new runtime/CPU/lifter test claim. Aggregate remains root/build-owner controlled. Active w29 gameplay plan generator/doc still absent on final bounded check.

## READY TO COMMIT (root alone stages)

- docs/fleet/status/w29-world-gameplay.md
- docs/fleet/outbox/w29-world-gameplay.md

Private deliverables: build/w29-world-gameplay/{run,explore,screenshots,screenshots_explore,verify,verify_explore,seal}.py, two immutable unique runs, and active-path pointers. Do not rerun seal.py or regenerate into these evidence directories. Verifiers are read-only.

Screenshots: run-myj1gums/panels-png/{03-inventory-open,04-inventory-closed,05-character-open,06-character-closed,07-automap}.png; explore-9uh_27x1/explore-png/{03-warriv-interact,04-after-dialogue,07-southeast-3}.png (all under build/w29-world-gameplay).

PROPOSALS: none outside owned scope. NEXT: use final automap and state to plan a bounded exit route; verify room/level and enemy health layouts before asserting area transition or combat. Adjacent-area/combat remains unproved, not diagnosed as a recompilation failure.
