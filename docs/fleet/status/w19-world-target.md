# w19-world-target — bounded target recovery promoted

STATUS: DONE for input_state_0 recovery and rerun to the next actual blocker.
World entry remains BLOCKED. This bounded task is stopped; complete=false.

Read FLEET.md, fleet/README, FLEET_WAVE19, full w17-world/w15-indirect/w12-boot
status and outbox, and w17-file-preflight/w18-file-fixture handoffs. Preserved
inherited dirt. No git writes, delegation, installations, schedules, peer source
edits, broad relift, loader edits, unsupported-transfer bypass or synthetic success.
All compilers sequential at nice10. No pcodelift, winshim or Makefile edits.

## Accepted delta and provenance

Private root: `build/w19-world-target/run-nyqxalch/`.
351 files frozen with source-before/copy/source-after SHA256 equality. Verified
original canonical archive SHA256:
`aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`.
Verified image identity, historical census/decode/seed hashes against known46,
and the reviewed input_state_0 table's five PE slots yielding exactly the three
unique destinations 00464d6c,00464d89,00464d94. No new Ghidra run needed.

Only that table and its three historical decoded bodies enter the supplement.
Existing owner00464d00 is relifted; shared-entry closure adds00464d75,00464d79,
00464db2. Merge rejects overlapping instruction ownership. All four lifted
bodies have zero unsupported-op traps. Other bodies in game_010.c are conserved
byte-for-byte, and69/71 original archive members are byte-identical. Replaced
only the owner shard and dispatch member; added one supplemental object.
All three changed translation units compile GCC/Clang C11/O1/Wall/Wextra/Werror
(with existing generated-code unused-parameter suppression). Unrecognized
indirect destinations still dispatch and trap; the next actual trap proves this.

Accepted file adapter frozen SHA256:
`f3d72aaa9fcec168fd7497859d7c270e251ad23d5778c40f0b152fb9f50c4203`.
Integrated legacy520 and access313 checks pass with both compilers. Candidate
also reproduces all191 stdout lines of the historical three-chain oracle using
both compilers, with6 shim calls/0 unresolved. This is a recorded-oracle
regression, not a fresh oracle run or direct exhaustive equivalence proof of the
new bodies. Original proof scope/limitations remain in focused/proof_report.json.

Promoted canonical archive SHA256:
`eb3e8c0a239a049b124a72521b68d6b9790815c6783505781a8c91931aef4181`.
Post-promotion archive and generated sources exactly equal the tested candidate.
Known46 dispatch and defined-symbol coverage now3/46;43 remain absent;
complete=false retained. Historical known46/targets/reviewed/full seed files
unchanged. New facts-only world-target-seeds.jsonl selects only input_state_0.

Canonical private delta:
- build/game/libgame114b.a
- build/game/src/game_010.c
- build/game/src/game_protos.h
- build/game/src/targets.c
- build/game/src/world_input_state_0.c
- build/game/build_report.json
- build/game/recovery/w19-input-state-0/{base_build_report.json,recovery.json,decoded.jsonl,private_boot_evidence.json}

The new build_report is explicitly a bounded overlay report, with conserved
base report and replacement provenance; it does not carry forward old whole-build
"proved" status. Default build_game inputs do NOT automatically include this
supplement. A future authorized full regeneration must explicitly include BOTH
canonical gaps and build/game/recovery/w19-input-state-0/decoded.jsonl. Do not
silently discard the overlay or integrate the other43 targets. Prior library
and all prior generated sources remain frozen under this task's private root.

## Measured boot

Authoritative run: `frozen/build/create-world/report.json` under the private root.
Private candidate was run before promotion, then exact archive equality checked.

- D2.LNG LoadLibraryExA flag2 returns50000001; LNG failure message absent.
- Original00464d65 ->00464d6c trap cleared.
- Next FIRST cpu-trap:00464e42 ->00464e58, reviewed input_state_2 under owner00464d00.
  Probe nearest-symbol wording f_00464db2+offset is an address annotation, not
  proof that the original reviewed table belongs to a different function.
- rc3,134669854 imports,134669852 shim calls, unresolved1,35/39 inputs,628 presents.
- Initial335-byte FleetHero save, version96/class4/level1, checksumc952c4dc
  matches recomputation. No full-save/reload claim.
- Four800x600 original PPM shots at presents300,506,592,622. Exact PNG conversions:
  `menu.png`, `creation-form.png` under private root. Visually inspected Barbarian
  FleetHero name form. Final framebuffer0 bytes; post-create shots not reached.
  No world image, playable-world, Apple/device or determinism claim.
- Runner provenance complete, inputs stable, no unfrozen compiler dependencies.
  Runner rc0 without --strict is NOT guest success; report remains blocked.

Latest measured boot-input LIVE drift: runtime/src/winshim.c and
runtime/include/d2r/winshim.h (peer changes after freeze). File adapter unchanged.
Evidence validates the frozen runtime, not these later async changes. No broad
make poc/test/runtime gate duplicated; w18-build/root own aggregate acceptance.

## Verification actually run

From repository root; private scripts preserve exact compiler commands/logs.
Do not rerun prepare/compile/promote into their existing outputs; those commands
created a unique generation and promotion. Use a fresh freeze for another build.

```sh
python3 build/w19-world-target/freeze.py
# Frozen 351 files; all source/copy/source hashes match
nice -n 10 python3 -u build/w19-world-target/prepare.py
# PASS image/table/known46 decoded provenance; accepted file adapter frozen
# PASS bounded generation: existing owner1, new bodies3, no lifted traps; other shard bodies unchanged
nice -n 10 python3 -u build/w19-world-target/compile.py
# gcc game_010 PASS; gcc targets PASS; gcc world_input_state_0 PASS
# clang game_010 PASS; clang targets PASS; clang world_input_state_0 PASS
# PASS archive conservation: 69 members byte-identical; replaced owner shard + dispatch; added one object
nice -n 10 python3 -B build/w19-world-target/run-nyqxalch/frozen/tools/recomp/run_boot.py --plan entry --timeout 65 --install-data /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/boot-lead/install-1.14b --input build/w19-world-target/run-nyqxalch/frozen/metadata/boot/single-player-create.txt --lib build/w19-world-target/run-nyqxalch/candidate/libgame114b.a --out build/w19-world-target/run-nyqxalch/frozen/build/create-world
# build: ok; 0 warnings (0 in probe/lanes)
# [entry] entry 0x006854f2: blocked (rc=3)
# input: INPUT-STATS steps=39 executed=35
# first blocker: kind=cpu-trap pc=00464e42 ... unresolved control transfer to 0x00464e58
nice -n 10 python3 -u build/w19-world-target/focused.py
# gcc legacy 520 checks, 0 failures
# gcc access 313 checks, 0 failures
# gcc historical three-chain proof equals recorded oracle (191 lines; bounded scope)
# clang legacy 520 checks, 0 failures
# clang access 313 checks, 0 failures
# clang historical three-chain proof equals recorded oracle (191 lines; bounded scope)
python3 build/w19-world-target/promote.py
# PROMOTED canonical library eb3e8c0a239a049b124a72521b68d6b9790815c6783505781a8c91931aef4181
# known46 covered3 missing43 complete=false; next blocker00464e42->00464e58
```

Safe read-only acceptance commands to rerun now:

```sh
nice -n 10 python3 -B build/w19-world-target/run-nyqxalch/frozen/tools/recomp/test_indirect_targets.py
# Ran 32 tests in 0.052s; OK
python3 build/w19-world-target/verify.py
# PASS frozen inputs351; candidate source/library hashes; boot dependencies complete and stable
# PASS known46 defined symbols3/46; complete=false; unknown transfer still traps
# PASS file suites GCC/Clang: legacy520/access313; historical three-chain oracle191 lines equal
# PASS D2.LNG handle50000001; LNG failure absent; save335/version96/checksumc952c4dc
# PASS input35/39; imports134669854; unresolved1; presents628; screenshots4; final frame0 bytes
# BLOCKER 00464e42 -> 00464e58 (reviewed input_state_2); no world claim
# Measured boot live drift: runtime/include/d2r/winshim.h, runtime/src/winshim.c
# Canonical library: eb3e8c0a239a049b124a72521b68d6b9790815c6783505781a8c91931aef4181
# PASS canonical archive/sources equal tested candidate; known_coverage API known46 covered3 missing43 complete=false
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- metadata/indirect/current_coverage.toml metadata/indirect/world-target-seeds.jsonl docs/fleet/status/w19-world-target.md docs/fleet/outbox/w19-world-target.md
# rc0, no output
```

The indirect_targets CLI refused this agent's output directory because its guard
allows only build/indirect-targets or build/w15-indirect. No guard modification
or peer-path write: verify.py invokes its read-only known_coverage API and checks
all published hashes/counts. Full logs under build/w19-world-target/ and private
root; evidence.json binds run, save, screenshot and candidate artifacts.

## READY TO COMMIT — exact list

- metadata/indirect/current_coverage.toml
- metadata/indirect/world-target-seeds.jsonl
- docs/fleet/status/w19-world-target.md
- docs/fleet/outbox/w19-world-target.md

Root alone stages/commits these four facts/docs files. All generated code,
archive, scripts, screenshots and game-derived artifacts remain ignored; exclude
build/ from READY. No other inherited dirty package is accepted by this report.

PROPOSALS: root/build owner preserves explicit supplemental input during future
full regeneration; root freezes/tests latest async Winshim before live integration.
NEXT: separately evaluate executed00464e42 ->00464e58 against input_state_2's
reviewed destinations00464e49,00464e58,00464e67, using a new bounded private
candidate. Do not preemptively promote the remaining known targets.
