# w20-world-state2 — terminal bounded handoff

STATUS: DONE for bounded input_state_2 recovery, private validation, promotion,
and boot to the next observed blocker. World entry remains BLOCKED. Stopped.

Read FLEET.md, fleet/README, WAVE20, full w19-world-target, w17-world,
w15-indirect status/outbox and terminal w19-async-preflight evidence. No git
writes, installations, delegation, schedules, peer source edits, broad relift,
loader changes, unsupported-transfer bypass or generated success. One compiler
at a time, nice10. No pcodelift, Winshim, Makefile or probe/runner edits.

## Accepted bounded recovery

Private root: `build/w20-world-state2/run-qzq79jpa/`.
359 files frozen with source-before/copy/source-after SHA256 equality.
Baseline canonical archive verified:
`eb3e8c0a239a049b124a72521b68d6b9790815c6783505781a8c91931aef4181`.

Immutable PE hash and historical known46 census/decode/seed hashes match.
Reviewed input_state_2 table at00464fb8 has five four-byte slots yielding exactly
00464e49,00464e58,00464e67; owner00464d00, branch00464e42. Only these three
historical decoded bodies and this table enter the new supplement. No Ghidra run.

Loaded canonical gaps AND accepted w19-input-state-0/decoded.jsonl before the
new supplement. Relifted existing owner00464d00 only; shared-entry closure adds
00464e8d owned by00464e49. All four emitted bodies have zero unsupported-op traps.
New bodies contain109 P-code ops total; owner146. The00464e67 body falls through
to the recovered shared00464e8d entry. No broader target recovery.

GCC and Clang compile all three changed translation units with C11/O1,
Wall/Wextra/Werror and the existing generated unused-parameter suppression.
Other bodies in game_010.c unchanged;70 of72 prior archive members byte-identical,
including world_input_state_0.o. Only owner shard and dispatch replaced; added
world_input_state_2.o. All prior recovery files, generated state0 source and
pcodelift.py remain byte-identical to the frozen baseline. FISTTP preserved.

Promoted canonical SHA256:
`bc1230774d0a5b9555d1dd0b9109275b46b736a4206ed7728ca8cf428dcbe785`.
Canonical archive/sources exactly equal the privately compiled, booted candidate.
Known46 dispatch and defined-symbol coverage6/46;40 absent; complete=false.
Historical known46/targets/reviewed/full seeds are unchanged. Facts-only world
seed packet retains input_state_0 and appends only input_state_2.

Canonical private delta:
- build/game/libgame114b.a
- build/game/src/{game_010.c,game_protos.h,targets.c,world_input_state_2.c}
- build/game/build_report.json
- build/game/recovery/w20-input-state-2/{base_build_report.json,recovery.json,decoded.jsonl,private_boot_evidence.json}

The report remains a bounded overlay, not a renewed whole-image proof. It binds
an immutable copy of the prior overlay report, whose prior immutable base and
recovery files remain intact. Future full regeneration must explicitly include
canonical gaps, recovery/w19-input-state-0/decoded.jsonl AND
recovery/w20-input-state-2/decoded.jsonl. Default build_game inputs omit overlays.

## Current frozen runtime and measured boot

Both frozen Winshim files exactly match w19-async-preflight published hashes:
- winshim.c:5f57ddbac048b609c81f00949f34e2874c50d5dfc1ff681564cffebbd4f4e4ba
- winshim.h:45cc86c455529bbffff56565e3d0cf997418c03ee03f58891d5928c61879695f

Fresh GCC/Clang focused fixtures each pass legacy520, access313 and async320
checks. The historical three-chain oracle matches all191 stdout lines with each
compiler,6 shim calls/0 unresolved. This is replay against a recorded oracle,
not a newly executed oracle or exhaustive equivalence proof of recovered bodies.
Predecessor sanitizer results remain predecessor evidence; not rerun here.

Authoritative boot: `frozen/build/create-world/report.json` under private root.
The private candidate was booted before promotion; post-promotion exact equality
is verified. No separate post-promotion boot or determinism claim.

- Probe build:0 warnings; guest rc3; runner without strict returns0, not success.
- First cpu-trap00464dd7 ->00464de9, reviewed input_state_1 under owner00464d00.
  Nearest-symbol f_00464db2 annotation is not reviewed function ownership.
- Input35/39;134624883 imports;134624881 shim calls; unresolved1.
-628 StretchBlt calls/presentation path; four original800x600 PPM captures at
  presents300,506,592,622. Final framebuffer0 bytes; no new world frame.
- D2.LNG LoadLibraryExA flag2 ->50000001; LNG failure message absent.
- FleetHero initial save335 bytes, version96/class4/level1; stored/recomputed
  checksum4952c5a0. No full-save/reload acceptance.
- Runner provenance complete, tree stable, no unfrozen compiler dependencies.
  Measured boot live dependency drift:none at verification.

The first observed blocker changed; no per-destination execution trace proves
all recovered state2 bodies ran, and import-count differences are not performance
or determinism evidence. No world, playable-game, Apple/device or multiplayer claim.
No extra screenshot conversions: originals remain bound in evidence.json.

## Verification actually run

From repository root. Generation commands below document this unique run;
do not rerun freeze/prepare/compile/focused/promote over existing outputs. For a
new build, use a fresh directory and retain immutable evidence.

```sh
python3 build/w20-world-state2/freeze.py
# Frozen 359 files; all source/copy/source hashes match
nice -n 10 python3 -u build/w20-world-state2/prepare.py
# PASS image/table/known46 decoded provenance; accepted file adapter frozen
# new alternate entries {'0x464e8d': '0x464e49'} relift owners ['0x464d00']
# PASS bounded generation: existing owner1, new bodies3, no lifted traps; other shard bodies unchanged
nice -n 10 python3 -u build/w20-world-state2/compile.py
# gcc game_010 PASS; gcc targets PASS; gcc world_input_state_2 PASS
# clang game_010 PASS; clang targets PASS; clang world_input_state_2 PASS
# PASS archive conservation: 70 members byte-identical; replaced owner shard + dispatch; added one object
nice -n 10 python3 -u build/w20-world-state2/focused.py
# gcc legacy 520 checks, 0 failures
# gcc access 313 checks, 0 failures
# gcc historical three-chain proof equals recorded oracle (191 lines; bounded scope)
# clang legacy 520 checks, 0 failures
# clang access 313 checks, 0 failures
# clang historical three-chain proof equals recorded oracle (191 lines; bounded scope)
# gcc async 320 checks, 0 failures
# clang async 320 checks, 0 failures
python3 -u build/w20-world-state2/boot.py
# build: ok; 0 warnings (0 in probe/lanes)
# [entry] entry 0x006854f2: blocked (rc=3)
# INPUT-STATS steps=39 executed=35
# first blocker: kind=cpu-trap pc=00464dd7 ... unresolved control transfer to 0x00464de9
python3 build/w20-world-state2/verify.py
python3 build/w20-world-state2/promote.py
# PROMOTED canonical library bc1230774d0a5b9555d1dd0b9109275b46b736a4206ed7728ca8cf428dcbe785
# known46 covered6 missing40 complete=false; next blocker recorded in evidence
```

Safe acceptance replay (verifier only refreshes its own ignored evidence.json):

```sh
nice -n 10 python3 -B build/w20-world-state2/run-qzq79jpa/frozen/tools/recomp/test_indirect_targets.py
# Ran 32 tests in 0.050s; OK
python3 build/w20-world-state2/verify.py --promoted
# PASS 70 prior archive members and entire w19 recovery preserved; pcodelift unchanged
# PASS frozen inputs359; candidate source/library hashes; boot dependencies complete and stable
# PASS known46 defined symbols6/46; complete=false; unknown transfer still traps
# PASS file suites GCC/Clang: legacy520/access313/async320; historical three-chain oracle191 lines equal
# PASS D2.LNG handle50000001; LNG failure absent; save335/version96/checksum4952c5a0
# PASS input35/39; imports134624883; unresolved1; StretchBlt calls628; screenshots4; final frame0 bytes
# BLOCKER ... pc=00464dd7 ... unresolved control transfer to 0x00464de9 ...; no world claim
# Measured boot live drift: none
# Canonical library: bc1230774d0a5b9555d1dd0b9109275b46b736a4206ed7728ca8cf428dcbe785
# PASS canonical archive/sources equal tested candidate; known_coverage API known46 covered6 missing40 complete=false
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- metadata/indirect/current_coverage.toml metadata/indirect/world-target-seeds.jsonl docs/fleet/status/w20-world-state2.md docs/fleet/outbox/w20-world-state2.md
# rc0, no output
```

Exact compiler commands/logs are under private root; boot-command.txt preserves
the full runner invocation. compile.log, focused.log, boot.log, indirect-tests.log,
verify-private.log and verify-promoted.log live in build/w20-world-state2/.
Broad make poc/test/runtime acceptance remains root/w20-build-finish owned;
no duplicate aggregate sweep or false current-tree aggregate claim.

## READY TO COMMIT — exact list

- metadata/indirect/current_coverage.toml
- metadata/indirect/world-target-seeds.jsonl
- docs/fleet/status/w20-world-state2.md
- docs/fleet/outbox/w20-world-state2.md

Root alone stages/commits. All game-derived code, decoded data, archives,
screenshots and evidence scripts remain ignored under build/.

PROPOSALS: preserve both supplements on future regeneration; aggregate owner
retains final current-tree acceptance. No peer source change requested.
NEXT: separately validate reviewed input_state_1 destinations00464dde,00464de9,
00464df4 at executed site00464dd7. Do not recover the remaining40 automatically.
