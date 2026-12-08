# w18-map-selection — terminal; phase cause narrowed, mismatch not fixed

Read FLEET, fleet README and full w17 status/outbox/DRLG_HARNESS evidence.
Only own status/outbox, DRLG_HARNESS.md and ignored build/w18-map-selection
written. No git writes, delegation, installs, compiler, canonical builds or boot.
No harness/reader/test edits: no concrete owned implementation defect found.

## Result

Native world tile(3536,1324) belongs to north room(3536,1312), local(0,12).
North activation selects blank(0,30,0), rarity0, collision5, grid0x81e00046.
Target activation reselects the same blank. Immediate target sample5 with
flags0x6008 occurs after one observed seam update. Subsequent(3524,1312) leaves
it unchanged. Later activation(3524,1324), grid0x800200c6, changes the SAME
native tile-data record to floor(0,0,0), rarity1, collision0, flags0x6049.
Oracle final target stamp has one contributor from same north owner; original
blank/collision5/flags0x6008 becomes floor(0,0,0), rarity11, collision0,
flags0x6049. Its extra collision is1. Concrete sample-before-later-seam-update
versus oracle-final-materialization discrepancy; not an asset/store defect.

Fresh native sequential capture still25diff/0overlap, witness native5/oracle1.
No full parity or mismatch-fixed claim. Did not watch target collision after
release, establish resampled collision parity, or resolve held-active50. Rarity
still differs; equal zero blocks do not prove RNG equivalence. Previous DS1,
omitted-data and preset objections retained. No decoder/lifter proposal.

Private evidence: build/w18-map-selection/selection-vpfja3sx/. Eight frozen
inputs source/copy drift[]. Final GDB runs normal. First oracle attempts had
callback-filtering/optimized-variable limitations and are excluded. Native
selection log442 entries, target updates3, target oracle stamp1. Bounded
120sec/nice10 debugger runs; no C compilation needed.

## READY TO COMMIT — exact files

- docs/reversing/DRLG_HARNESS.md
- docs/fleet/status/w18-map-selection.md
- docs/fleet/outbox/w18-map-selection.md

## VERIFY

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w18-map-selection/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

```text
native owner (3536,1312), local tile (0,12): blank (0,30,0), collision 5
target sample: value 5, flags 0x6008, before later seam update
later activation (3524,1324): grid flags 0x800200c6; same tile -> (0,0,0), collision 0, flags 0x6049
oracle: same owner/original blank; effective (0,0,0), collision 0, flags 0x6049 -> contribution 1
rarity differs: native 1, oracle 11; collision blocks both zero
collision differences 25; overlap conflicts 0; drift []
.........
----------------------------------------------------------------------
Ran 9 tests in 0.001s

OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No make gate under explicit no-canonical-build scope. Exact trace replay commands
are in DRLG_HARNESS.md. STATUS partial: causal phase evidence delivered, actual
collision mismatch reduction not achieved. NEXT matched-phase collision probe
through northern seam replacement and target release/re-activation; preserve
current capture declarations and held-active caveat.
