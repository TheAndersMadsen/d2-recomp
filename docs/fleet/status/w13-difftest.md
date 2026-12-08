# w13-difftest — bounded handoff (2026-10-07)

STATUS: bounded implementation complete; broader integration acceptance remains
partial. Inherited dirty files preserved. No git writes, extra agents, installs,
watchers, schedules, external messages, game boot or canonical build. Only owned
sources/docs and private build/w13-difftest outputs written. No C source edits.

Read fleet rules/README/wave13, full w12 status/outbox, predecessor status,
DIFFTEST/SEEDED_ACCEPTANCE, inherited cache regression, harness/comparator/state/
run/lifted/oracle/known code and lifter status/outbox. The old difftest outbox is
absent. Prior HL-003/004/005 findings and historical reports are preserved.

## Implementation and review result

Fixed prefix acceptance: N claimed completed instructions need N+1 pre-states,
including the successor that witnesses the last instruction's result. Previously
four negative cases returned pass-prefix despite a wrong EAX, defined flag, or
successor PC. Two new methods fail four assertions before the change and pass
afterward, including undefined-ZF/defined-CF and successor-write controls.
Equal write/call log lengths and the missing-reference guards are unchanged.

The reviewed cache fix remains intact and its three methods pass. The full
harness suite now has 23 methods, passing with both compilers at C11,
-Wall -Wextra -Werror. Compilers ran sequentially under nice10; private frozen
sources used throughout. Source edits were published only after both runs.

Valid interior state: build/w13-difftest/interior.py supplies EBP/ESP for an
existing frame, initialized frame pages/strings, a zeroed heap allocation,
list sentinel and explicit callee return triples for alternate 0x40be97.
Both engines return to 0xfefe0000, final ESP=0x0fff0010; 77 instruction addresses
and 12 stub calls, full normal-stop comparator passes. Changed returned EAX
fails. One authored state, not captured game state or real callee execution.
Unknown external cleanup defaults to zero; no real ABI, x87, determinism,
hero-session, gameplay or Apple-device claim.

Targeted limitation check: three extracted bodies, two seeds, 1,000 instruction /
100 prefix budgets, cache off. Both compilers report `fail=2 pass=1`:

- 0x584cd0: seed0 fails EAX/control (HL-005); seed1 only matches faults.
- 0x688ec1: both seeds report intermediate flag differences after 0x688ecd.
  Generated code omits those writes with local flag liveness. This is an open
  trace-vs-optimization integration question, not an established semantic bug.
- 0x67d050: seed0 returns, seed1 matches faults in this reduced model. The
  missing x87 return double is unchanged. Extracted context lacks full-module
  callee-cleanup facts, so this does not close HL-004 or replace its historical
  failure. No masking/reclassification was added to conceal any of these.

## Verification — executed commands and actual output

Run from the repository root, one command/compiler at a time. Existing
build/venv only. Private cc-gcc/cc-clang wrappers simply invoke the named
compiler with -Werror; the harness supplies -std=c11 -Wall -Wextra.

```sh
# Before-fix regression retained in prefix-before.log:
# Ran 2 tests in 0.002s; FAILED (failures=4)
nice -n 10 build/venv/bin/python -B build/w13-difftest/frozen/tools/recomp/difftest/test_difftest.py DifftestTests.test_prefix_checks_successor_of_last_claimed_instruction DifftestTests.test_prefix_successor_keeps_undefined_masks_and_ignores_unexecuted_ops
# Ran 2 tests in 0.001s; OK
CC="$PWD/build/w13-difftest/cc-gcc" nice -n 10 build/venv/bin/python -B build/w13-difftest/frozen/tools/recomp/difftest/test_difftest.py
# Ran 23 tests in 1.840s; OK
CC="$PWD/build/w13-difftest/cc-clang" nice -n 10 build/venv/bin/python -B build/w13-difftest/frozen/tools/recomp/difftest/test_difftest.py
# Ran 23 tests in 1.674s; OK
nice -n 10 python3 -B build/w13-difftest/frozen/tools/recomp/difftest/test_context.py
# Ran 3 tests in 0.002s; OK
CC=gcc nice -n 10 build/venv/bin/python -B build/w13-difftest/interior.py
CC=clang nice -n 10 build/venv/bin/python -B build/w13-difftest/interior.py
# Both: interior ('pass', '') lifted ok
# interior returned normally; changed EAX rejected
CC=gcc nice -n 10 build/venv/bin/python -B build/w13-difftest/frozen/tools/recomp/difftest/run.py --pcode build/corpus/limits.jsonl --meta build/corpus/meta.json --pe build/corpus/game.exe --funcs all --seeds 2 --jobs 1 --insn-limit 1000 --prefix 100 --cache-dir '' --workdir build/limits-gcc --keep --cflags=-Werror
CC=clang nice -n 10 build/venv/bin/python -B build/w13-difftest/frozen/tools/recomp/difftest/run.py --pcode build/corpus/limits.jsonl --meta build/corpus/meta.json --pe build/corpus/game.exe --funcs all --seeds 2 --jobs 1 --insn-limit 1000 --prefix 100 --cache-dir '' --workdir build/limits-clang --keep --cflags=-Werror
# Both: [3/3] fail=2 pass=1; these are deliberately non-green reports.
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- tools/recomp/difftest/compare.py tools/recomp/difftest/test_difftest.py docs/reversing/DIFFTEST.md docs/reversing/SEEDED_ACCEPTANCE.md
# no output
```

run.py changes cwd to its source root; relative corpus/output flags deliberately
refer to frozen/build. Existing private corpus suffices for reruns. Preparation
script prepare_limits.py sought three records from an existing identity-matching
canonical index, checked source identity before/after, and recorded subset
hashes; it did not reexport or modify canonical material. The interior body/PE
came from the preserved five-body predecessor corpus. Private game material,
inspection and generated translations remain ignored.

Logs: prefix-{before,after}.log, tests-{gcc,clang}.log, context.log,
interior-{gcc,clang}.log, limits-{gcc,clang}.log under build/w13-difftest.
Reports: frozen/build/{interior,limits}-{gcc,clang}/report.json.
Both limits reports have inputs_stable=true and live_drift=[] against frozen
sources. Lifter SHA256:
a89260a928f6d15216873445b60ce48c6e4c7e7f22e1f1cf24f72b5bfb36f03b.
Harness/lifter hash: 42e240d0bc05.
Interior reports (both compilers) SHA256:
7bac68848c1d7a7cb3759126afe3df916cd39627bd875bf6c1c3abf27a206a7d.
Limits GCC SHA256:
b5c9cd5278812427b686b73c9ac9f1742bf5e11c5e205af53cbff9af2403c7cc.
Limits Clang SHA256:
e354b5356ea9d5e4c6fdb0e4b6cb9cdf8e20da66b1d11846de31d1aa90ac43d4.

Initial/tested.json, corpus-hashes.json, report-hashes.json and live-drift.json
record provenance under build/w13-difftest. Shared-tree drift during work was
run_boot.py, run_drlg.py and d2gfx_driver/dt1/ds1/seh headers; none is linked by
these harness runs. Frozen tested sources were not refreshed from peer edits.
No full fleet gate was duplicated; root owns final acceptance of the combined
candidate, including inherited dirty files beyond this patch.

## READY TO COMMIT — exact file list

- tools/recomp/difftest/compare.py
- tools/recomp/difftest/test_difftest.py
- docs/reversing/DIFFTEST.md
- docs/reversing/SEEDED_ACCEPTANCE.md
- docs/fleet/status/w13-difftest.md
- docs/fleet/outbox/w13-difftest.md

Only this wave's delta in inherited dirty source files is newly reviewed here;
this is not blanket acceptance of run/emu/harness/index/image/lifted/boot/context.
All inherited changes in the six files remain present for root to integrate.

NEXT BLOCKER: define how instruction-prefix comparisons handle intentionally
elided intermediate flags; retain strict defined-flag checks and a negative
control. HL-004 additionally needs explicit x87-return contracts/doubles and
HL-005 a corrected export. Cross-owner proposals are in the outbox. Stop here;
no background work remains.
