# w24-world-play — bounded movement, NPC, save/reload milestone

STATUS: DONE for bounded actual movement, Warriv interaction and file-based
save-exit/reload, followed by observed ExitProcess(0). Full registry-state replay
is PARTIAL/BLOCKED by a frozen tooling serialization defect. No whole-game claim.

Sole successor boot/canonical owner to w22-world-unit. Read FLEET, fleet README,
WAVE24, original WAVE11 exact boot-owner paths, w22/w21 handoff and lineage.
Preserved inherited dirty work. No git writes, installs, agents, schedules,
shared runtime/save-parser/adapter edits, relifts or archive promotions.
One nice10 compiler at a time; only own docs and build/w24-world-play changed.

## Frozen acceptance and provenance

Canonical SHA256 remains:
`7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`.
All seven accepted decoded supplements, complete canonical source/archive/report
snapshot, immutable baseline chains, historical metadata and base gaps remain
unchanged. Read-only predecessor_lineage.py and both w22 lineage.py checks passed.
Independently checked prior frozen manifest and measured boot dependency hashes.

Unique private run: `build/w24-world-play/run-3fneosm3/` (B below).
389-file initial snapshot; accepted w22 runtime/tools retained exactly. Only
private frozen platform/host/boot_probe.c adds read-only observation at shots.
Active Bink/Winshim/address_space/CPU/header/lifter changes are NOT boot-accepted.
All measured runs have complete/stable compiler provenance, no unfrozen deps.
No missing guest target observed; no recovery group or candidate promotion needed.

Observer reads player global0x79eaf8, unit kind/class/id/mode/path and 16.16 path
coordinates; logs backpointer matching player. Local versioned layout sources,
canonical getter corroboration and hashes in B/observer-provenance.json. It
performs no guest calls or writes. Each screenshot remains paired to present
number and state row; no movement inference from rain pixels. GCC and Clang
compile the complete private probe C11/O1/Wall/Wextra/Werror without warnings.
Authored negative controls against accepted address_space reject null, unmapped,
overflow, write-only and cross-page reads while preserving read-only data.

## Exact observed runs and failures preserved

- attempt1: output confinement rejected before build/run; failure log retained.
- attempt2: fresh PlayHero,60/60 inputs; player tile(5813,4443)->(5820,4443),
  same unit/backpointer. Actual Warriv greeting and subsequent Talk/Cancel menu
  visually observed. unresolved0;2102 presents; rc4 at95-second timeout.
  Save remained335-byte initial; no persistence claim from this run.
- attempt3:78/78 inputs, unresolved0, rc4 timeout. Actual pause menu located
  Save and Exit at y260; y300 clicked Return to Game. Failed save attempt retained.
- attempt4: fresh SaveHero/state4,51/51 inputs, unresolved0, rc4 timeout while
  idle after successful Save and Exit. Screenshot1055 shows main menu; player
  pointer cleared. SaveHero980 bytes/version96/class4/level1; independent stored
  and recomputed checksum6723dfa5. State4 and original sandbox retained.
- attempt5: exact full private state4 copy, guest rc2 setup-failed before guest
  input/imports. Battle.net gateway registry export `bin:... # non-binary type`
  is rejected by seed parser. No gameplay failure or save corruption inference.
- attempt6: exact state4 saved files copied into new state6, fresh registry.
  Saved-character screen visibly lists SaveHero level1 Barbarian; actual file
  read/open logged. World reload at(4873,4228), matching attempt4 spawn; movement
  to(4881,4228), second Save and Exit back to main menu, player pointer cleared.
  Second save980 bytes/checksum62df9d80. Exit Diablo II calls
  `EXIT process-exit in=KERNEL32!ExitProcess args=00000000`, guest rc0,
  imports144675857, unresolved0,1030 presents.44/47 input steps executed because
  guest exits during final click; final release/wait/shot never execute.
  Runner status guest-exit, strict=false reason `status guest-exit`: this is
  an observed exit through the adapter, not a returned entry or strict pass.

No user saves accessed. All file state and sandboxes are under B/frozen/build/.
Before-reload bytes are bound by B/reload-files-only-input.json and retained in
state4; both original and second-save checksums are independently recomputed.
No strict save-parser semantic proof, all-item/quest equivalence, persisted world
position policy, deterministic replay, combat, multiplayer, Apple or performance
acceptance. Registry/settings persistence is explicitly excluded from reload.

## Screenshots and immutable evidence

Actual raw PPMs: B/frozen/build/attempt{2,3,4,6}/entry.shots and entry.frame.ppm.
Pixel-exact PNGs and hashes: B/attempt{2,3,4,6}-png/manifest.json.
Manual visual findings: B/visual-review.json.
Final213-artifact/tooling hash seal: B/artifact-seal.json; replay verifies it.
Most useful images:
- B/attempt2-png/07-after-move.png
- B/attempt2-png/08-npc-attempt.png
- B/attempt2-png/09-escape-menu.png
- B/attempt4-png/07-after-save-exit.png
- B/attempt6-png/01-saved-character-list.png
- B/attempt6-png/02-reloaded-world.png
- B/attempt6-png/03-reloaded-movement.png
- B/attempt6-png/05-second-save-exit.png

Exact runner commands: B/attemptN-command.txt. Complete per-unit compiler
commands, frozen inputs, logs and result protocol: each attempt/report.json.
Failures remain intact, including verifier development handling of null stats
for setup failure. Do not regenerate into these accepted output directories.

## Verification actually run / READY TO COMMIT

Tracked READY list (root alone stages/commits):
- docs/fleet/status/w24-world-play.md
- docs/fleet/outbox/w24-world-play.md

Ignored deliverables: build/w24-world-play/{freeze,prepare,run,screenshots,
observer_test,verify}.py; unique snapshot, all runs/saves/frames/manifests/logs.
No shared boot tooling change is proposed for immediate promotion.

Safe replay:
`python3 build/w24-world-play/verify.py`
Actual final output includes:
```
PASS canonical archive, sources, seven supplements, immutable reports and base gaps unchanged
PASS frozen closure unchanged except private read-only boot probe; no live runtime upgrades
PASS private probe compiles GCC/Clang C11/O1/Wall/Wextra/Werror without warnings
PASS actual movement same player: (5813,4443) -> (5820,4443); independent of rain pixels
PASS observer negative controls under GCC/Clang against accepted address_space
PASS SaveHero980 checksum6723dfa5 retained exactly as reload input; actual read/open and world load observed
PASS reload position(4873,4228), movement to(4881,4228), second save980 checksum62df9d80
PASS second Save and Exit clears player; guest ExitProcess(0), rc0, unresolved0; final3 input steps unexecuted after exit
LIMIT full registry replay failed before guest execution; reload uses saved files with fresh registry
LIMIT runner strict remains false: status guest-exit (not a returned entry); no aggregate/general-gameplay claim
```
Full output: B/verify-final.log. `python3 tools/repo_guard.py tree` reports
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
`git diff --check -- docs/fleet/status/w24-world-play.md docs/fleet/outbox/w24-world-play.md`
returns rc0, no output. Aggregate make poc/test/runtime remains root/w21-aggregate
controlled; not rerun or claimed by this frozen, private-only validation.

PROPOSALS / NEXT: repair and regression-test type-preserving registry export/
seed round-trip in separately frozen boot tooling, then retry full state replay.
Preserve this accepted runtime closure and all seven overlays; do not silently
upgrade active runtime dependencies or broaden recovery from this result.
