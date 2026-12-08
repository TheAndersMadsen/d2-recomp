# w19-map-phase — terminal; final sampling does not remove collision residual

Read FLEET.md, fleet README, FLEET_WAVE19.md, full w17-map-write and
w18-map-selection status/outboxes, private scripts/evidence and DRLG_HARNESS.
Preserved inherited dirt. Wrote only owned documentation/status/outbox and
ignored build/w19-map-phase/. No git writes, delegation, installation, schedule,
compiler, canonical build, boot or decoder/lifter/native-data changes.

## Result

Original immediate sequential capture remains EXACTLY25 collision differences,
overlap0, first world(17680,6620) native5/oracle1. Continued first-cell watch:
0->5 at guest0x0064d7b8 during target activation; 5->0 at0x0064d87b during later
(3524,1324). Target active/collision/cell pointers retained at every observed
boundary from sample through all15 releases. Full patch becomes25 zeros.

Scoped replacement trace: 0x00671420 -> 0x0064dad0 -> clear0x0064d7e0 ->
stamp0x0064d720 -> flags0x006707d0. Store-entry observer records25 clear5->0
at0x0064d87b plus25 SAME-VALUE0->0 at0x0064d7b8. Tile flags0x6008 throughout
clear/stamp, then0x6049; no0x0064d960 entry inside this scoped update. Fresh
oracle still stamps zero block plus flag1. Native final0 != oracle1.

Final resample after all15 sequential releases: EXACTLY50 differences, overlap0,
25 native0/oracle5 at local(240,60)..(244,64), original25 now0/1 at
(180,120)..(184,124). Full million-cell final composite equals historical held
composite. First final witness world(17740,6560); original target unchanged in
location. Sampling phase explains differing observations but phase-only remedy
fails. No proven owned implementation defect: no C/reader/test promoted.

Two fresh native debugger runs and fresh oracle run exit normally. First setup
attempt failed BEFORE execution because act was inlined; excluded. Final trace
bounds120sec/nice10, hardware watch64changes. Observed only2 value changes;
scoped store entries additionally expose25 same-value writes. Not a global
complete store log or all-width monitor. No actual destroy/reactivation,
original-x86 differential, gameplay/device/determinism evidence. Pointer
retention at boundaries is not exhaustive allocation-lifetime proof. Prior
rarity1/11, DS1 mutations, omitted fields/version and preset objections remain.

Evidence: build/w19-map-phase/phase-sppucaxr/; 15 frozen source/copy input pairs,
drift[]. Probe SHA256 d3c678fba5852ade5785c768f627f1b2d2bd96b276019b7d0df1c2a3866132c1;
oracle e2cb38c023c40d42279b4f9059ffa071eab4d52f8a89afc572390ac0625bdde8.
Scripts frozen in scripts/, script hashes and trace commands retained.
phase-comparison.json explicitly labels final resample separately from immediate
sequential sampling. Raw code/assets/memory/collision outputs stay ignored.

## READY TO COMMIT — exact files

- docs/reversing/DRLG_HARNESS.md
- docs/fleet/status/w19-map-phase.md
- docs/fleet/outbox/w19-map-phase.md

platform/host/drlg_harness.c remains absent. tools/recomp/run_drlg.py and
 tests/drlg_harness_test.py remain unchanged. No GCC/Clang required: no C edit
or compilation. No make gate under explicit no-canonical-build scope; aggregate
is owned by w18-build.

## VERIFY — exact commands and output

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w19-map-phase/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

```text
sequential: 25 differences; overlap conflicts 0; target (17680,6620) native 5 / oracle 1
final resample: 50 differences; overlap conflicts 0; target native 0 / oracle 1
final full collision grid equals historical held-active grid
target pointers retained through 15 releases; patch 5 -> 0 at later (3524,1324) activation
observed stores: 25 clear 5->0 at 0x0064d87b; 25 same-value 0->0 at 0x0064d7b8
flags 0x6008 -> 0x6049 after clear/restamp; no 0x0064d960 entry in scoped update
two native traces and oracle normal; input drift []
.........
----------------------------------------------------------------------
Ran 9 tests in 0.001s

OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

STATUS: partial — bounded phase/collision investigation complete; equivalence
still blocked, no mismatch fixed. PROPOSALS: no production code changes
justified. NEXT: independent original-x86 replacement/flag-order comparison and
second final patch provenance before attributing mismatch to translation/oracle.
