# w24-map-original — terminal; scoped original-x86 ordering verified

STATUS: partial — requested bounded original-reference investigation delivered;
collision equivalence remains unresolved. No implementation defect established,
no placeholder or forced-parity fix. Read FLEET, fleet README, WAVE24 and full
w17-write/w18-selection/w19-phase status/outbox and private evidence.

Original x86 replay at00671420 for tile(3536,1324), activation(3524,1324):
1942 exact-PE instructions,23 frozen pages, no stubs, normal return. Eight GPRs,
seven modeled flags and334 distinct x86-written bytes equal native return.
Independent offline replay reproduces instruction/write sequence; one-bit
expected-byte negative control detected. Original clear25 at0064d87b,
restamp25 zeros at0064d7b8, then flags6008/6009/6049; no0064d960 entry.
Same native run immediate25diff/final50diff/overlap0, final grid=historical held.
Target final native0/libd2 1; second final patch0/5 retained, not traced.

This is exact-original-instruction replay from a translated entry state, NOT an
independently initialized original-game run. No upstream RNG/state, native-only
write completeness, permission model, full architectural-state, whole-map or
libd2-correctness proof. Previous rarity/DS1/omitted-data/preset limits remain.
No original-ordering translation defect observed; no production fix justified.

Private final evidence build/w24-map-original/original-mo_5wny5/; preliminary
successful run original-vypxifn9/ retained.15 frozen source/copy pairs drift[].
Game PE0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178;
probe d3c678fba5852ade5785c768f627f1b2d2bd96b276019b7d0df1c2a3866132c1;
libd2 e2cb38c023c40d42279b4f9059ffa071eab4d52f8a89afc572390ac0625bdde8.
Used existing build/venv Unicorn2.1.4 after default Python lacked it. No install.
GDB timeout120/nice10; x86 bound200000 instructions/512 pages. Raw code/state
only in ignored own build dir. Inherited dirt preserved; no git writes, agents,
schedules, shared outputs, canonical/boot edits, C/compiler or aggregate builds.
GCC/Clang checks inapplicable: no C drafted/promoted. Aggregate make gate not run
under explicit no-shared-output scope; it remains aggregate-owner responsibility.

## READY TO COMMIT — exact documentation-only files

- docs/reversing/DRLG_HARNESS.md
- docs/fleet/status/w24-map-original.md
- docs/fleet/outbox/w24-map-original.md

platform/host/drlg_harness.c remains absent. tools/recomp/run_drlg.py and
 tests/drlg_harness_test.py unchanged. Private scripts/evidence are not promoted.

## VERIFY — exact commands and real output

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 build/venv/bin/python build/w24-map-original/verify.py build/w24-map-original/original-mo_5wny5
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

```text
original x86: 1942 exact-PE instructions; 23 frozen pages; returned without stubs
matched entry replay: 8 GPRs, 7 modeled flags, 334 x86-written bytes equal native return; one-bit negative control detected
original ordering: clear 25 cells -> restamp 25 zeros -> flags 6008/6009/6049; no 0064d960 entry
immediate sequential: 25 differences; final after 15 releases: 50 differences; overlap conflicts 0
final complete grid equals historical held-active; original target final native 0 / libd2 1
input drift []; evidence hashes verified; 15 frozen source/copy pairs
.........
----------------------------------------------------------------------
Ran 9 tests in 0.001s

OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

PROPOSALS: no out-of-ownership code changes justified. NEXT: second-patch
provenance or independently initialized original-game state comparison.
Supplied boot scope remains actual menu/hero/save,15/46 reviewed targets at last
check, unit-creation recovery active; not independently rerun here. No world
frame/Apple launch/multiplayer/guest-resume proof claimed.
