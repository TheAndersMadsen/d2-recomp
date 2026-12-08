# w12-drlg — terminal bounded verification

State: READY comparison package; map equivalence remains partial/blocked.
Predecessor status/outbox and wave10/11/12 ownership read in full; historical
files preserved. No git writes, compilation, canonical build/boot, peer edits,
new agents, installs or schedules. The build-steward gate was not duplicated.

## Findings

- Fresh native level-30-only seed1/Nightmare custom-entry runs reproduced
  held=50 collision differences and sequential activate/dump/release=25.
  Both exit zero. Remaining sequential cells: x180..184/y120..124, 5 versus 1.
- Retained captures recomputed for only levels26/28/30: held154+75+50=279;
  sequential154+75+25=254. Zero overlap conflicts; room geometry equal.
- Prior36/39 matches are collision-only, not preset/full-metadata acceptance.
- 99 non-harness frozen inputs identical across both executable builds;
  their archive hash equals canonical read-only libgame114b.a:
  aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d.
  No observed input hash drift; comparison source/test equal private snapshots.
- libd2 ABI5 is a 1.14d contract with embedded DS1 data, no version/MPQ selector.
  Native uses original1.14b MPQs. Preset export is filtered/DBM-coded, unlike
  activated native preset chains. Neither version nor preset normalization
  is resolved by the ordering experiment. No lifter defect demonstrated.
- Fixed comparison coverage bookkeeping: genuine FFFF no longer means unseen.
  Synthetic regression proves fix; measured cases have no overlap conflicts.

## READY TO COMMIT — exact list

- tools/recomp/run_drlg.py
- tests/drlg_harness_test.py
- docs/reversing/DRLG_HARNESS.md
- docs/fleet/status/w12-drlg.md
- docs/fleet/outbox/w12-drlg.md

No platform/host/drlg_harness.c is ready/published. Existing native draft and
executables stay private. This wave verified those frozen executables, not a
new current-runtime build. No new C was introduced, so GCC/Clang compilation
was unnecessary. Private evidence: build/w12-drlg/** (do not stage).

## VERIFY (commands run; rerun from repository root)

```sh
python3 tests/drlg_harness_test.py
PYTHONDONTWRITEBYTECODE=1 python3 build/w12-drlg/frozen/tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

Output for each synthetic run:

```text
......
Ran 6 tests in 0.001s
OK
```

Guard:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Exact native and comparison commands appear in DRLG_HARNESS.md and were run.
The comparisons were additionally run against the frozen reader with:

```sh
nice -n 10 python3 build/w12-drlg/frozen/tools/recomp/run_drlg.py --native-log build/w12-drlg/repro/sequential/stdout --oracle build/w12-drlg/repro/libd2drlg.so --levels 30 --activation sequential
nice -n 10 python3 build/w12-drlg/frozen/tools/recomp/run_drlg.py --native-log build/w12-drlg/repro/held/stdout --oracle build/w12-drlg/repro/libd2drlg.so --levels 30 --activation held
nice -n 10 python3 build/w12-drlg/frozen/tools/recomp/run_drlg.py --native-log build/w12-drlg/repro/sequential-act.stdout --oracle build/w12-drlg/repro/libd2drlg.so --levels 26 28 30 --activation sequential
nice -n 10 python3 build/w12-drlg/frozen/tools/recomp/run_drlg.py --native-log build/w12-drlg/repro/held-act.stdout --oracle build/w12-drlg/repro/libd2drlg.so --levels 26 28 30 --activation held
```

Actual summarizer output (full JSON saved as repro/*-verified.json):

```text
sequential observation_only [(30, 25)] drift []
held observation_only [(30, 50)] drift []
sequential-act observation_only [(26, 154), (28, 75), (30, 25)] drift []
held-act observation_only [(26, 154), (28, 75), (30, 50)] drift []
tools/recomp/run_drlg.py frozen drift: False
tests/drlg_harness_test.py frozen drift: False
```

Exit0 from the reader means observation generated, never parity accepted.

## Remaining blocker / next

Align oracle asset version and preset phase/identifier conventions; instrument
first collision write at the level30 residual during 0x619db0. Current evidence
isolates the exact residual but cannot choose version, reference algorithm or
translation as its cause. No actual world/network/device/determinism claim.
Root retains global acceptance. Work stopped after bounded verification.
