# w22-world-unit — bounded recovery complete; actual world frames

STATUS: DONE. Unit creation and one additional actually observed reviewed group
were independently validated and promoted. Stopped after two total groups;
no new missing transfer was observed, so no third group or blanket recovery.
Final runner status remains blocked by its65-second timeout (guest rc4).
Actual rendered world-entry frames are proven; general gameplay is not.

Read FLEET.md, fleet/README, WAVE22, full w21-world-inputs status/outbox/lineage
and w20/w19/w17/w15 indirect history. Baseline canonical and predecessor lineage
verified before edits, including original71 non-replaced members. No git writes,
installations, delegation, schedules, peer CPU/Winshim/Makefile changes or bypass.
One compiler at a time at nice10; all derived game code stays ignored/private.

## Separate recovery rounds

1. unit_type_creation: observed0055340f ->00553416; owner005532e0;
   table00553598, six slots/six targets. Loaded canonical gaps AND all five
   inherited supplements; relifted only owner plus six historical decoded
   bodies, with shared005534f5. Zero unsupported-op traps.74 immediate predecessor
   archive members unchanged; other game_033 bodies unchanged.
   Frozen379 inputs: build/w22-world-unit/run-2y9msfm_.
   Promoted3ca5d9cac035d2fbc0aec8db723838a0fa279fb000aa3ed46778111f9c87d62f.
   Boot35/39,135288567 imports, unresolved1,629 StretchBlt calls,
   valid335-byte save, final frame0 bytes. Next actual004d854e ->004d855a.
2. gfx_unit_type_switch: that observed transfer, owner004d84e0;
   table004d888c, seven slots/five unique destinations. Existing004d884e retained.
   Recovered three decoded bodies004d855a/004d881b/004d8838 and shared004d85b9
   within the existing owner. Six predecessor supplements loaded; zero
   unsupported-op traps;75 immediate predecessor archive members unchanged.
   Other game_021 bodies unchanged. Frozen384 inputs:
   build/w22-world-unit/gfx/run-8y84fweh/.
   Promoted7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495.

Both groups independently verified exact PE identity, reviewed table slots,
known46 decode/report/seed hashes and selected decoded bodies. No Ghidra run.
Each changed translation unit compiles with GCC/Clang C11/O1/Wall/Wextra/Werror
and the existing generated-code unused-parameter suppression. Each compiler's
own candidate archive separately passes recorded191-line historical oracle
replay, plus legacy520/access313/async320 fixtures. This is not a fresh oracle
or exhaustive recovered-body equivalence proof. Unknown targets still dispatch.

## Measured world evidence and limits

Final boot executed39/39 input steps;148658466 imports; unresolved0;
1372 StretchBlt presentations; six original800x600 PPM captures and a1440015-byte
final PPM. The after-create capture (present688), later capture (present888),
and final frame were converted pixel-exact to PNG and visually inspected:
player character in camp, NPCs including Warriv, rain and the game HUD.
These are actual probe captures, with original and PNG hashes in screenshots.json.
No synthetic/generated screenshot, game-code rendering substitute, or world
claim based only on stage frame_loop. No movement/combat/save-reload, Apple,
multiplayer, performance, determinism or whole-game acceptance.

Actual final frame:
`build/w22-world-unit/gfx/run-8y84fweh/final-frame.png`.
Other inspected captures: after-create.png and last-scripted-shot.png there.
Raw images and report: frozen/build/create-world/ under that exact run.
D2.LNG handle50000001, LNG failure absent; FleetHero save335/version96/class4/
level1, stored/recomputed checksum8952c6c5. This remains initial-save evidence.
Runner rc0 without strict is not success; guest rc4 timeout remains unchanged.
The private candidate was booted before promotion; canonical equality then
verified. No separate post-promotion boot or deterministic rerun claim.

## Preservation and accepted dependencies

Final canonical archive SHA256:
`7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`.
Known46 dispatch/defined-symbol coverage25/46;21 absent; complete=false.
All five original supplement trees and immutable base reports are unchanged.
All prior state sources and game_010 remain unchanged. Against w21's original
starting archive,69 non-replaced members remain byte-identical: the prior71
count decreases only because this task deliberately replaces game_033 and
then game_021. Each replacement preserves unrelated bodies in that shard.

Accepted CPU/header/lifter and Winshim/header are explicitly frozen from
w20 run-qzq79jpa. Accepted lifter:
eea5e06e366608facfaefdfb8bb1030ad7022bb206d02c879411a68ee06ad629.
First freeze's other runtime/tool inputs matched the preceding accepted state4
snapshot. Second freeze retained that whole closure and refreshed canonical
archive/sources/metadata/recovery only. No silent dependency upgrade.
Live CPU header, Winshim/header and lifter drift are recorded in lineage.log;
latest measured boot dependency drift additionally includes
runtime/include/d2r/audio_stub_adapters.h, runtime/src/audio_stub_adapters.c
and runtime/include/d2r/video_driver.h, alongside CPU header and Winshim/header.
The lifter is a generation dependency. All these live changes remain excluded. Frozen runner provenance complete, tree stable,
no unfrozen compiler dependencies. No acceptance of active SEH/async edits.

Future full regeneration must include canonical gaps AND every supplement:
- build/game/recovery/w19-input-state-0/decoded.jsonl
- build/game/recovery/w20-input-state-2/decoded.jsonl
- build/game/recovery/w21-input-state-1/decoded.jsonl
- build/game/recovery/w21-input-state-3/decoded.jsonl
- build/game/recovery/w21-input-state-4/decoded.jsonl
- build/game/recovery/w22-unit-type-creation/decoded.jsonl
- build/game/recovery/w22-gfx-unit-type-switch/decoded.jsonl
Default build_game inputs omit these overlays. New build reports bind immutable
prior reports; they remain bounded overlays, not renewed whole-image proofs.

## Verification actually run

Per-round freeze.py, prepare.py, compile.py, focused.py, boot.py, verify.py,
promote.py and verify.py --promoted were run in that order after validation.
Do not regenerate into existing outputs. Exact compiler/runner commands and
logs live in each private run; separate GCC/Clang archives used by the oracle.
Safe replay commands (only refresh own ignored evidence):

```sh
python3 build/w22-world-unit/predecessor_lineage.py
python3 build/w22-world-unit/lineage.py
python3 build/w22-world-unit/gfx/lineage.py
python3 build/w22-world-unit/verify.py
python3 build/w22-world-unit/gfx/verify.py --promoted
```
The predecessor verifier audits w21's original71 against this task's frozen
baseline, not the deliberately changed final archive. Own lineage verifiers
check all overlays, source conservation and each compiler's archive linkage.
Final command actual output:

```text
PASS 75 prior archive members and entire w19/w20 recovery preserved; accepted lifter frozen
PASS frozen inputs384; candidate source/library hashes; boot dependencies complete and stable
PASS known46 defined symbols25/46; complete=false; no unresolved transfers in measured boot; unknown destinations retain dispatch fallback
PASS file suites GCC/Clang: legacy520/access313/async320; historical three-chain oracle191 lines equal
PASS D2.LNG handle50000001; LNG failure absent; save335/version96/checksum8952c6c5
PASS input39/39; imports148658466; unresolved0; StretchBlt calls1372; screenshots6; final world frame1440015 bytes
BLOCKER kind=timeout seconds=65; actual rendered world frame observed; no general gameplay claim
Measured boot live drift: runtime/include/d2r/audio_stub_adapters.h, runtime/include/d2r/cpu.h, runtime/include/d2r/video_driver.h, runtime/include/d2r/winshim.h, runtime/src/audio_stub_adapters.c, runtime/src/winshim.c
Canonical library: 7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495
PASS canonical archive/sources equal tested candidate; known_coverage API known46 covered25 missing21 complete=false
```

Each round's focused output (last round shown):

```text
gcc legacy 520 checks, 0 failures
gcc access 313 checks, 0 failures
gcc historical three-chain proof equals recorded oracle (191 lines; bounded scope)
clang legacy 520 checks, 0 failures
clang access 313 checks, 0 failures
clang historical three-chain proof equals recorded oracle (191 lines; bounded scope)
gcc async 320 checks, 0 failures
clang async 320 checks, 0 failures
```

```sh
nice -n 10 python3 -B build/w22-world-unit/run-2y9msfm_/frozen/tools/recomp/test_indirect_targets.py
# Ran 32 tests in 0.051s; OK
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- metadata/indirect/current_coverage.toml metadata/indirect/world-target-seeds.jsonl docs/fleet/status/w22-world-unit.md docs/fleet/outbox/w22-world-unit.md
# rc0, no output
```
Broad make poc/test/runtime remains w21-aggregate/root controlled; no duplicate
aggregate sweep or claim that active live-tree changes passed these frozen gates.

## READY TO COMMIT — exact list

- metadata/indirect/current_coverage.toml
- metadata/indirect/world-target-seeds.jsonl
- docs/fleet/status/w22-world-unit.md
- docs/fleet/outbox/w22-world-unit.md

Root alone stages/commits. Ignored private changes: build/game archive/report,
src/game_033.c, src/game_021.c, src/game_protos.h, src/targets.c,
src/world_unit_type_creation.c, src/world_gfx_unit_type_switch.c;
recovery/w22-unit-type-creation and recovery/w22-gfx-unit-type-switch;
build/w22-world-unit scripts, frozen trees, candidates, logs, saves and captures.
No probe/runner edits were needed.

PROPOSALS: retain all seven supplements and frozen accepted runtime/lifter closure;
root/build owner separately validates active CPU/Winshim integration.
NEXT: a new bounded in-world movement/interaction and save/reload task using
actual captures and explicit acceptance criteria. No new observed missing group
justifies further recovery here; stopped with the optional second extra unused.
