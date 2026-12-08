# lifter — wave11 terminal status (2026-10-07)

STATUS: done — bounded inherited-work recovery, demonstrated correctness fix,
authored regression and static indirect-target handoff. No children or compiler
jobs remain. Root alone stages/commits and integrates.

## Delivered

- Preserved all inherited pcodelift edits (private backup:
  build/lifter-wave11/inherited.patch). Those include recovered jump-table
  unions, local flag liveness, and optional whole-module flag summaries.
- Fixed summary worklist dependencies for implicit cross-body fallthrough and
  same-owner alternate entries. The inherited implementation produces a real
  native mismatch: callee observes CF=0 when CF=1 is required. Optimization
  disabled passes; enabled failed before the fix and passes afterward.
- Added seven authored regressions, including public supplement loading and
  BRANCHIND target union, native byte expectations with optimization off/on,
  conservative unknown calls, flag exits, and memory effects.
- Documented actual optimization defaults and limits. Qualified cpu.h's x87
  precision claim without changing runtime arithmetic.
- Independently checked private confirmed46-gap dispatch/provenance facts and
  handed them to boot-lead through outbox. No canonical build touched.

## Verification and evidence

All compiler jobs were sequential and inherited `nice -n 10`; all builds used
ignored build/lifter-wave11 snapshots. No broad live-tree test run.

`nice -n 10 python3 build/lifter-wave11/verify.py` executed the four existing
suites with committed pcodelift at HEAD 80c922e556af47c3f89ddbc313fd67c1938c060f
(GCC) and the candidate (GCC and Clang). An interruption stopped the first
runner during candidate shift testing; completed logs were retained and the
unfinished runs resumed. Final command exit 0; verification.json records 12
completed suite/compiler results. This runner retains successful logs when
repeated; use the direct commands below for fresh reruns.

Actual output, identical pass counts for baseline GCC and candidate GCC/Clang:

```text
test_pcodelift: PASS (178 semantic cases + 6 trap binaries + JSONL load + fib end-to-end)
regressions: 32 fixture/mode results, 1496 native samples; exit=0
normal: samples=17280 failures=0
sanitized: samples=17280 failures=0
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
```

The x87 summary appears in both O0 and O1/UBSan modes. Eight gaps remain gaps.

`nice -n 10 env CC=gcc python3 build/lifter-wave11/snapshot/tools/recomp/test_pcodelift_flags.py`
and the same command with `CC=clang`:

```text
Ran 7 tests
OK
```

Native fixture compiles as C11 with `-O1 -Wall -Wextra -Werror` and UBSan.
Before-fix proof: inherited-repro.log has three failures, including
`MISMATCH ... reg[0x300] byte=0 expected=01 actual=00`.

For each compiler gcc/clang, executed:

```sh
nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -Ibuild/lifter-wave11/snapshot/runtime/include build/lifter-wave11/snapshot/runtime/src/cpu_test.c build/lifter-wave11/snapshot/runtime/src/cpu.c build/lifter-wave11/snapshot/runtime/src/address_space.c -lm -o build/lifter-wave11/cpu-gcc
nice -n 10 build/lifter-wave11/cpu-gcc
```

Clang uses `clang` and output `cpu-clang`. Both print `runtime cpu: PASS`.

`nice -n 10 python3 build/lifter-wave11/review_indirect.py`:

```text
confirmed gaps=46 private dispatch coverage=46 after missing=0
seed/decode hashes match private build provenance; callbacks=5/5; drift=0
functions=13478 alt_entries=131 trapped_ops=35
```

`python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

## Provenance and limits

Final lifter SHA256:
`a89260a928f6d15216873445b60ce48c6e4c7e7f22e1f1cf24f72b5bfb36f03b`.
Final tested dependencies match live files: final-hashes.json reports
`live_dependency_drift: []`. input-hashes.json captured the original 80-file
snapshot; live-drift.json records expected own lifter/header changes plus
peer changes to user32shim.h, run_boot.py and port_names.py. The peer files
were not dependencies of these targeted tests. The cpu.h comment-only change
was synchronized after retained suites, before final flag/CPU checks.

- No new game boot, whole-game re-lift or private recovery compilation was run.
  Indirect-target review validates existing artifacts and input provenance;
  their recorded lifter hash predates this candidate. `complete=false` is
  retained; zero confirmed gaps is not exhaustive indirect-call coverage.
- Whole-module summaries remain opt-in (default loader disabled). Local flag
  elimination is inherited/default-on. No performance improvement claimed.
- x87 still uses binary64 bridging; integer fp80 integration, exact extended
  exponent/significand behavior, SEH landing pads and CRT override proposals
  remain open. No broad x87/SEH rewrite was attempted.
- test_integer_flags.py was not run: required Ghidra instruction fixtures
  remain absent. Predecessor's 18/18 difftest repro result is historical, not
  rerun here; no difftest files edited.
- No Apple SDK/device evidence, gameplay or determinism claim. No full fleet
  gate claimed; root owns acceptance after peer changes settle.

NEXT: root reviews this six-file package, then boot-lead decides whether to
promote the private indirect supplements and executes Single Player input
proof. Prioritize any concrete emitted-path failure from that probe; keep
whole-module flag summaries opt-in.

## READY TO COMMIT

Exact files (no other files in this package):

- tools/recomp/pcodelift.py
- tools/recomp/test_pcodelift_flags.py
- runtime/include/d2r/cpu.h
- docs/reversing/LIFTER.md
- docs/fleet/status/lifter.md
- docs/fleet/outbox/lifter.md

Fresh verification commands using the frozen private snapshot (one compiler
at a time; replace `gcc` by `clang` and rerun the five commands):

```sh
cd build/lifter-wave11/snapshot
CC=gcc nice -n 10 python3 tools/recomp/test_pcodelift_flags.py
CC=gcc nice -n 10 python3 tools/recomp/test_pcodelift.py
CC=gcc nice -n 10 python3 tools/recomp/test_pcodelift_regressions.py --ubsan on
CC=gcc nice -n 10 python3 tools/recomp/test_shift_flags.py
CC=gcc nice -n 10 python3 tools/recomp/test_x87_regressions.py --ubsan on
```

From the worktree root:

```sh
nice -n 10 python3 build/lifter-wave11/review_indirect.py
python3 tools/repo_guard.py tree
git diff --check -- tools/recomp/pcodelift.py runtime/include/d2r/cpu.h docs/reversing/LIFTER.md
```
