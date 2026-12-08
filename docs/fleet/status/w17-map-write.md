# w17-map-write — bounded write provenance complete; cause partial

Read docs/FLEET.md, docs/fleet/README.md, wave17 roster and FULL successful
w15-map-trace status/outbox. Preserved dirty work. Only this status, own outbox,
DRLG_HARNESS.md and ignored build/w17-map-write/** were written. No git writes,
peer edits, agents, installs, schedules, external messages or provider retries.
No C, compilation, boot or canonical build. w17-world retains sole boot/build.

## Result

World subtile(17680,6620): first observed value-changing write 0->5 at guest
PC0x0064d7b8 in0x0064d720, during room_tiles(3536,1324), before its immediate
sequential sample. Installed watch before level room activations; runtime
collision pointer confirmed at sample. Three bounded instrumented runs completed
normally with one change each; source operand5/DI5, source tile byte offset60.
Runtime tile projection matches Blank.dt1 index1, orientation/main/sub(0,30,0),
rarity0, d2data.mpq and embedded oracle DT1 record. All25 collision bytes5.
Projection SHA256 b05b75e9889b173f992a1becc66df8b36fde0c5f53ea888183594889188d0ea2.
Fresh traced capture:25 differences, overlap0, first native5/oracle1 unchanged.

The sequential residual exists at own-room construction, before later room
sampling. Bit4 is already in source operand; this does not demonstrate an
OR/store translation fault. Earlier activation can still affect selection.
Why native stamps this tile while oracle ends with1 is unresolved. Watch reports
value changes, not same-value stores; only first subtile, through sample, was
watched. No oracle first-write trace or original-x86 differential run. Effective
runtime membership proven for this record only, not every tile or neighbor.

Carry-forward objections: held/sequential ordering effect; prior DS1 loaded
buffer mutations not causally traced; selected LevelPrest215/selector2/JailNE3
and10 retained DS1 fields aligned but omitted fields/full cross-version data
not established; raw presets still phase/identifier incompatible. No upstream
lifter, data, ordering or oracle fix justified. Latest supplied world blocker
D2.LNG flags2/error126 belongs to world owner, not independently rerun here.
Synthetic tests are not actual gameplay/device/determinism evidence.

Private evidence: build/w17-map-write/write-08zogzrm/** and scripts in its parent.
Nine input source/copy hashes: drift[]. Probe SHA256
 d3c678fba5852ade5785c768f627f1b2d2bd96b276019b7d0df1c2a3866132c1;
oracle e2cb38c023c40d42279b4f9059ffa071eab4d52f8a89afc572390ac0625bdde8.
Hardware value watch capped64 changes; each GDB process timeout120, nice10.
No initial debugger errors or provider failures in this wave.

## READY TO COMMIT — exact files

- docs/reversing/DRLG_HARNESS.md
- docs/fleet/status/w17-map-write.md
- docs/fleet/outbox/w17-map-write.md

platform/host/drlg_harness.c remains absent. tools/recomp/run_drlg.py and
 tests/drlg_harness_test.py were verified unchanged, not new deliverables.

## VERIFY — exact commands and output

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w17-map-write/tile_audit.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w17-map-write/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

Tile audit JSON: identity_and_rarity [0,30,0,0], one match
act1/outdoors/blank.dt1/index1/d2data.mpq/raw_projection_equal true,
blob_embedded true; projection hash above.

```text
first observed value-changing write: 0 -> 5; guest PC 0x0064d7b8
activation: room_tiles(3536,1324); source byte 5; tile byte offset 60
runtime tile: blank.dt1 index 1; identity (0,30,0); rarity 0; source/oracle projection equal
collision differences 25; overlap conflicts 0; drift []
.........
----------------------------------------------------------------------
Ran 9 tests in 0.001s

OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No make gate: wave17 reserves canonical build/boot to w17-world. No C changes
requiring GCC/Clang checks. Documentation-only package; no implementation fix
claimed. NEXT: correlate native blank-tile selection with oracle decision at
this room's top-left tile, including influence from earlier room activation.
