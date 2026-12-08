# w25-map-second-patch — terminal; second patch cause narrowed

STATUS: partial — bounded second-patch tracing complete; independent original
initialization and whole-map equivalence remain unresolved. No justified owned
harness fix. Read FLEET, fleet README, WAVE25, w17write/w18selection/w19phase/
w24map status/outboxes and DRLG_HARNESS. Preserved inherited untracked files.

Second patch world subtile(17740,6560), tile(3548,1312): immediate5, final0,
libd2 5. Native self blank at local(0,0) remains unchanged. Western owner
(3536,1312), local(12,0), initially has the same blank. Activation(3536,1300)
updates only western record with grid0x800200c6: blank -> floor(0,0,0), rarity11,
zero collision, flags6008->6049. First-cell watch0->5 at0064d7b8 during own
activation;5->0 at0064d87b during this seam update. All25 cells5 before/0 after.
Target collision pointers retained at all14 release-return boundaries after
its second-in-order activation. Not an exhaustive lifetime/store proof.

Oracle has TWO contributors: self blank5 and western replacement0+extra1,
final OR5. Native final retained tile fields match both oracle contributors,
including rarity11 for this second replacement. Original first-patch rarity1/11
objection remains. Live clear removes bits shared with retained self blank;
final OR composition restores them. Zero room-grid overlap conflicts does not
exclude overlapping tiles within a room. This identifies a temporal composition
assumption mismatch for observed state, not native initialization parity.

Second original replay:1842 exactPE instructions,22pages,no stubs,8GPR7flags
334writtenbytes match native.25 clears5->0 then25 zero restamps, then tile
flags6008/6009/6049; no0064d960. Offline replay and one-bit negative control pass.
Same-entry translated capture only, NOT independently initialized original.
No exhaustive native-only write check, all architectural state, whole-map or
oracle-correctness claim. Prior DS1/data/version/preset qualifications remain.

Three native runs agree: immediate25diff/final50diff/overlap0; complete final
grid=historicalheld. Both patches preserved. One oracle trace has two stamps.
All four debugger processes normal. First verifier guessed12 release boundaries;
corrected to observed14 without altering evidence. No discarded debugger run.

Evidence build/w25-map-second-patch/second-dtr_kl14/: frozen inputs/scripts,
initial trace,ownership/,replay/,pages,oracle-stamps,evidence hashes.23 frozen
source/copy pairs drift[]. Native/PE/oracle hashes identical to wave24. Current
reader/tests also frozen, unchanged. Current runtime not built or validated.
GDB timeout120/nice10; x86 cap200000instructions/512pages. No C/compiler,
Ghidra,boot,canonical/shared build,install,git writes,agents or schedules.
Aggregate make gate not run under exclusive boot/build ownership; aggregate
owner retains it. No gameplay/device/determinism claim.

## READY TO COMMIT — exact documentation-only files

- docs/reversing/DRLG_HARNESS.md (new wave25 section only; prior sections inherited)
- docs/fleet/status/w25-map-second-patch.md
- docs/fleet/outbox/w25-map-second-patch.md

platform/host/drlg_harness.c remains absent. tools/recomp/run_drlg.py and
 tests/drlg_harness_test.py remain unchanged. Private scripts are not promoted.

## VERIFY

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 build/venv/bin/python build/w25-map-second-patch/verify.py build/w25-map-second-patch/second-dtr_kl14
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

```text
second patch: world (17740,6560), 25 cells; native 5 -> 0 during activation (3536,1300)
native retained self blank (3548,1312) and west seam (3536,1312); only west tile replaced
oracle: self blank contributes 5; west replacement contributes 1; final OR is 5
original x86: 1842 exact-PE instructions; 22 frozen pages; no stubs
8 GPRs, 7 modeled flags, 334 x86-written bytes equal native; one-bit negative control detected
original ordering: clear 25 fives -> stamp 25 zeros -> flags 6008/6009/6049; no 0064d960
three native runs: immediate 25 differences; final 50; overlap conflicts 0; complete final grid = held
input drift []; 23 frozen pairs; evidence hashes verified
.........
----------------------------------------------------------------------
Ran 9 tests in 0.001s

OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

PROPOSALS: no production code change justified. Do not force flag or restamp
retained tiles to manufacture equivalence. Oracle final composition and native
historical updates have different semantics for this observed overlapping tile.
NEXT: independently initialized original seam-entry state, then validate an
oracle temporal-collision contract. This is a collision-equivalence blocker,
not a boot blocker; w24-world-play remains sole boot owner.
