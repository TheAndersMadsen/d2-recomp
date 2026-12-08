# w15-map-trace — bounded task complete; residual cause partial

Read FLEET, fleet README, wave15, complete w13/w12/original DRLG status/outbox
and wave10–13 mission rows. Preserved inherited dirty work. No git writes,
peer edits, subagents, installs, external messages, canonical builds or boot.
No new C, compilation or harness promotion. Used the existing frozen native
custom-entry executable and oracle with private GDB observation only.

## Findings

Room(3536,1324,12,12): native LevelPrest215; room selector0 before/after
activation; owning map selector2 before/after. Runtime table File3 is
DATA\GLOBAL\TILES\Act1\Barracks\JailNE3.ds1. Oracle collision materialization
observed the same rectangle, LevelPrest215, selector2 and relative path.
The historical room-selector0 vs1 is not a selected-DS1 mismatch.

Selected DS1 resolves in d2data.mpq after patch/expansion lookup. All10 retained
structural fields match the embedded oracle record. Raw4334-byte SHA256:
c51be12a827be3bb9cbb2a9c03990dd54fadde74fea5306eeb036b2a993baf64.
Normalized projection SHA256 (both):
90523e545bc01253aaea40efeb15f55f439c26eafaed081e79fa247ec2603620.
NPC paths and fields omitted by the oracle blob are outside this comparison.

Post-activation DS1 buffer differs from source at313 bytes (192 XOR4,
121 XOR132); no first-write/timing/causal claim. Collision residual remains25,
overlap0, first world(17680,6620), native5/oracle1. DS1 selection and retained
structure aligned; collision-construction cause remains unresolved.

Private evidence: build/w15-map-trace/trace-zabim8bb/**; scripts and current
pointer in build/w15-map-trace/. Manifest pins12 input files; original and
frozen copies show drift[]. Probe SHA256:
d3c678fba5852ade5785c768f627f1b2d2bd96b276019b7d0df1c2a3866132c1.
Oracle SHA256:
e2cb38c023c40d42279b4f9059ffa071eab4d52f8a89afc572390ac0625bdde8.
Native exact invocation is trace-command.json. Debugger setup attempts initially
failed (run argument handling; optimized oracle arguments); final corrected
native and oracle processes exited normally. No provider failures.

## READY TO COMMIT — exact files

- docs/reversing/DRLG_HARNESS.md
- docs/fleet/status/w15-map-trace.md
- docs/fleet/outbox/w15-map-trace.md

Reader and tests were verified unchanged, not newly delivered. No
platform/host/drlg_harness.c exists or is proposed for promotion.

## VERIFY — commands run

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w15-map-trace/align.py
PYTHONDONTWRITEBYTECODE=1 python3 build/w15-map-trace/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

Alignment JSON: projection_equal true; fields_equal all10 true;
blob_in_library true; loaded_raw_equal false (explicit activated-state delta).

```text
native room selector pre/post 0/0; map selector pre/post 2/2; LevelPrest 215
native/oracle room (3536,1324): Act1/Barracks/JailNE3.ds1
DS1 structural fields 10/10 equal; activated buffer byte deltas {132: 121, 4: 192}
collision differences 25; overlap conflicts 0; drift []
.........
Ran 9 tests in 0.001s
OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No broad make gate: current instructions reserve canonical work to w15-world
and aggregate acceptance to its owner; this package adds only documentation.
No gameplay, Apple or determinism claim. Stop after this concrete bounded
handoff; next owner can trace first collision write with selected DS1 aligned.
