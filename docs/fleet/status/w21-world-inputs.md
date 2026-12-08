# w21-world-inputs — terminal bounded handoff

STATUS: DONE for three sequential reviewed recovery groups, separate private
validation, deliberate promotion and boot to the next actual blocker. World
entry remains BLOCKED. Three-group limit reached; stopped.

Read docs/FLEET.md, fleet/README, WAVE21 and full w20/w19/w17-world plus
w15-indirect status/outbox. No git writes, installations, delegation, schedules,
CPU/lifter/Winshim/Makefile/probe/runner edits, bypass or blanket target recovery.
One compiler at a time at nice10. Generated game code stays private under build/.

## Separate isolated recoveries

Initial canonical: bc1230774d0a5b9555d1dd0b9109275b46b736a4206ed7728ca8cf428dcbe785.
All groups belong to reviewed owner00464d00. Each verifies immutable PE identity,
known46 historical census/decode/seed hashes and five PE table slots; loads
canonical gaps AND every previously accepted overlay before relifting only the
owner and three new decoded bodies. Shared entries are derived from those bodies.
Each private candidate passed GCC/Clang compilation, zero unsupported-op traps,
legacy520/access313/async320 checks and recorded three-chain191-line oracle
comparison with each compiler. Oracle replay is historical, not a fresh oracle
or exhaustive recovered-body equivalence proof. No Ghidra run.

- input_state_1: table00464fa4, site00464dd7; targets 00464dde,00464de9,00464df4.
  Shared entries 00464e1a; 71 prior archive members byte-identical.
  Frozen run `build/w21-world-inputs/run-0fo4ltv5`; 364 inputs.
  Promoted `15e6254df34780a33b912c7c73f2633661479f219af5bd87b810660eee125762`.
  Boot imports134405350, INPUT-STATS steps=39 executed=35; next `kind=cpu-trap pc=00464eb5 where=0x00464eb5 (f_00464e8d+0x28, not an entry) what=unresolved control transfer to 0x00464eda (f_00464e8d+0x4d, not an entry) from 0x00464eb5 (f_00464e8d+0x28, not an entry)`.
- input_state_3: table00464fcc, site00464eb5; targets 00464ebc,00464ecb,00464eda.
  Shared entries 00464f00; 72 prior archive members byte-identical.
  Frozen run `build/w21-world-inputs/state3/run-5wh8mb6n`; 369 inputs.
  Promoted `a88af04bd887991cc5ef502e24bcb1e6fa608672019cf651ac4663885fa763a2`.
  Boot imports134575200, INPUT-STATS steps=39 executed=35; next `kind=cpu-trap pc=00464f17 where=0x00464f17 (f_00464f00+0x17, not an entry) what=unresolved control transfer to 0x00464f3c (f_00464f00+0x3c, not an entry) from 0x00464f17 (f_00464f00+0x17, not an entry)`.
- input_state_4: table00464fe0, site00464f17; targets 00464f1e,00464f2d,00464f3c.
  Shared entries 00464f62; 73 prior archive members byte-identical.
  Frozen run `build/w21-world-inputs/state4/run-zh92h41n`; 374 inputs.
  Promoted `6bef247195514f5498b10dfd748f7b6fc162ad892afc2094828e1233dc7880ff`.
  Boot imports134189724, INPUT-STATS steps=39 executed=35; next `kind=cpu-trap pc=0055340f where=0x0055340f (f_005532e0+0x12f, not an entry) what=unresolved control transfer to 0x00553416 (f_005532e0+0x136, not an entry) from 0x0055340f (f_005532e0+0x12f, not an entry)`.

Final known46 dispatch/defined-symbol coverage15/46;31 absent; complete=false.
All71 non-replaced members of the starting archive remain byte-identical,
including accepted state0/state2 objects. Only owner shard/dispatch replaced;
three supplemental objects added. Other owner-shard bodies unchanged.
Both w19/w20 recovery directories and immutable reports, historical known46,
reviewed/targets/full seeds and canonical gaps remain unchanged. Facts-only world
seed packet appends only the three separately observed groups.

Final canonical archive SHA256: `6bef247195514f5498b10dfd748f7b6fc162ad892afc2094828e1233dc7880ff`.
Canonical archive/sources match the privately compiled and booted last candidate.
No separate post-promotion boot or determinism claim. Build reports are chained
bounded overlays, not renewed whole-image proofs. Future full regeneration must
include canonical gaps AND all five supplements:
- build/game/recovery/w19-input-state-0/decoded.jsonl
- build/game/recovery/w20-input-state-2/decoded.jsonl
- build/game/recovery/w21-input-state-1/decoded.jsonl
- build/game/recovery/w21-input-state-3/decoded.jsonl
- build/game/recovery/w21-input-state-4/decoded.jsonl
Default build_game inputs omit these overlays.

## Frozen dependencies and measured outcome

CPU/header/lifter are explicitly retained from accepted w20 run-qzq79jpa for
all three freezes. Live lifter drift is recorded by lineage.py; it was never
used for these relifts. CPU/header comparison and exact hashes are in lineage.log.
This is frozen acceptance, not acceptance of active SEH lifetime changes.
Last measured boot live dependency drift: none.
Snapshot drift also includes intentional canonical promotions and live lifter;
it is distinct from measured boot dependency drift.

Last guest rc3; runner rc0 without --strict is not success. Inputs35/39;
imports134189724; unresolved1; StretchBlt calls628.
D2.LNG LoadLibraryExA flag2 returns50000001, no LNG-manager failure message.
FleetHero save335 bytes, version96/class4/level1;
stored/recomputed checksum0xe952c5cc. No full-save/reload acceptance.
Four original menu/creation PPMs remain bound in private evidence. No extra
screenshot conversions or presentation: final frame0 bytes, no world frame.
Runner provenance complete, stable frozen tree, no unfrozen compiler dependencies.
No per-destination trace proves every recovered body executed. No gameplay,
Apple/device, multiplayer, performance or determinism claim.

## Verification actually run

Generation used freeze.py, prepare.py, compile.py, focused.py, boot.py,
verify.py then promote.py and verify.py --promoted under each round directory.
Generation/promotion scripts must not be rerun into existing outputs. Full exact
compiler and runner commands/logs are retained under each private run.
Safe acceptance replay (only refreshes ignored evidence.json):

```sh
python3 build/w21-world-inputs/verify.py
python3 build/w21-world-inputs/state3/verify.py
python3 build/w21-world-inputs/state4/verify.py --promoted
```
Last command actual output:
```text
PASS 73 prior archive members and entire w19/w20 recovery preserved; accepted lifter frozen
PASS frozen inputs374; candidate source/library hashes; boot dependencies complete and stable
PASS known46 defined symbols15/46; complete=false; unknown transfer still traps
PASS file suites GCC/Clang: legacy520/access313/async320; historical three-chain oracle191 lines equal
PASS D2.LNG handle50000001; LNG failure absent; save335/version96/checksume952c5cc
PASS input35/39; imports134189724; unresolved1; StretchBlt calls628; screenshots4; final frame0 bytes
BLOCKER kind=cpu-trap pc=0055340f where=0x0055340f (f_005532e0+0x12f, not an entry) what=unresolved control transfer to 0x00553416 (f_005532e0+0x136, not an entry) from 0x0055340f (f_005532e0+0x12f, not an entry); no world claim
Measured boot live drift: none
Canonical library: 6bef247195514f5498b10dfd748f7b6fc162ad892afc2094828e1233dc7880ff
PASS canonical archive/sources equal tested candidate; known_coverage API known46 covered15 missing31 complete=false
```

```sh
python3 build/w21-world-inputs/lineage.py
nice -n 10 python3 -B build/w21-world-inputs/run-0fo4ltv5/frozen/tools/recomp/test_indirect_targets.py
python3 tools/repo_guard.py tree
git diff --check -- metadata/indirect/current_coverage.toml metadata/indirect/world-target-seeds.jsonl docs/fleet/status/w21-world-inputs.md docs/fleet/outbox/w21-world-inputs.md
```
Results: lineage verifies all three overlay chains and original71 archive members;
32 indirect tests passed; repo_guard clean (0 violations); diff check rc0.
Broad make poc/test/runtime remains root/build-owner controlled; no duplicate
aggregate sweep or current live-tree aggregate acceptance claimed here.

## READY TO COMMIT — exact list

- metadata/indirect/current_coverage.toml
- metadata/indirect/world-target-seeds.jsonl
- docs/fleet/status/w21-world-inputs.md
- docs/fleet/outbox/w21-world-inputs.md

Root alone stages/commits. Ignored private changes: build/game archive/report,
src/game_010.c, game_protos.h, targets.c, world_input_state_{1,3,4}.c;
recovery/w21-input-state-{1,3,4} directories; build/w21-world-inputs scripts,
frozen trees, candidates, logs and evidence. No proprietary data in READY.

PROPOSALS: preserve all five supplement inputs on full rebuild; root controls
fresh integration of active SEH CPU/lifter changes and aggregate gate.
NEXT: investigate the final exact first blocker below under a new bounded task;
three groups are exhausted, and no additional target was recovered:
`kind=cpu-trap pc=0055340f where=0x0055340f (f_005532e0+0x12f, not an entry) what=unresolved control transfer to 0x00553416 (f_005532e0+0x136, not an entry) from 0x0055340f (f_005532e0+0x12f, not an entry)`.
