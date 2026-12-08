# w13-drlg — bounded verification complete

State: READY reader/provenance package; causal diagnosis remains partial.
Read fleet rules, wave13 and full w12 status/outbox; retained inherited work.
No git writes, peer edits, agents, installs, schedules, compilation, native
execution, actual boot or canonical build. No new C; private draft rule did
not require a compiler. Root alone integrates and accepts globally.

## Findings

- Narrowed data uncertainty: seven Jail DT1s plus Blank.dt1 match embedded
  oracle records byte-for-byte, 8/8 records and 166 tiles. Includes identity,
  rarity, ordering and all collision bytes. Raw DT1 art is not compared.
- Both compressed DS1/DT1 blobs occur verbatim in the frozen oracle library.
  DS1 blob identification does NOT establish selected DS1 content equality.
- Native patch archive Levels.txt row30 and LvlTypes.txt row8 equal reference
  source rows. Runtime BIN contents and compiled oracle table provenance are
  not established by those text comparisons.
- Frozen sequential level30 comparison still gives25 differences, overlap0.
  First witness world(17680,6620), local(180,120), local tile(36,24), XOR4.
  Single contributor: collision record3, rect(17680,6620,60,60), payload byte0.
  Full residual inclusive bounds(180,120)..(184,124), native5 vs oracle1.
- Covering room(3536,1324,12,12) pre-activation picked_file0 vs oracle1;
  do not interpret as actual different selected DS1s. Native capture lacks
  post-activation selector, LevelPrest ID/path. No first-write PC observed.
- Published reader joins witness room metadata by geometry, handles overlaps
  explicitly and labels capture provenance honestly. Matching levels null.
- Frozen inputs, native archives and published reader: no observed hash drift.

Private evidence: build/w13-drlg/trace-a66wrg1t/{comparison.json,
asset-audit.json,frozen-sha256.json,inputs/,verified/}; audit script
build/w13-drlg/asset_audit.py. Never stage private material.

## READY TO COMMIT — exact files

- tools/recomp/run_drlg.py
- tests/drlg_harness_test.py
- docs/reversing/DRLG_HARNESS.md
- docs/fleet/status/w13-drlg.md
- docs/fleet/outbox/w13-drlg.md

platform/host/drlg_harness.c remains absent; no native draft promoted.

## VERIFY — exact commands run

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
PYTHONDONTWRITEBYTECODE=1 python3 build/w13-drlg/trace-a66wrg1t/verified/tests/drlg_harness_test.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w13-drlg/asset_audit.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w13-drlg/trace-a66wrg1t/verified/tools/recomp/run_drlg.py --native-log build/w13-drlg/trace-a66wrg1t/inputs/build/w12-drlg/repro/sequential/stdout --oracle build/w13-drlg/trace-a66wrg1t/inputs/build/w12-drlg/repro/libd2drlg.so --levels 30 --activation sequential
python3 tools/repo_guard.py tree
```

Tests (both runs):
```text
.........
Ran 9 tests in 0.001s
OK
```

Actual audit/drift summarizer output:
```text
DT1 equal 8 tiles 166 drift []
frozen drift []
published reader drift False
```

Comparison exit0, JSON status observation_only, cells_differ25,
overlap_conflict_cells0, hash_drift[]. Exit0 is not parity acceptance.

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No broad make gate run: task prohibits canonical builds and bounds work to
this package. No world gameplay, device or numerical determinism evidence.

## Next blocker

Obtain selected LevelPrest ID/DS1 path and post-activation file selector for
room(3536,1324), align that DS1's structural record with the embedded oracle,
then trace the first collision write at room-local(0,0). Current evidence
rules out differences in the audited DT1 inputs but cannot attribute the
residual to DS1 selection, room-boundary handling or translation. Stop here.
