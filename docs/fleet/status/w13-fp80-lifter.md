# w13-fp80-lifter — terminal bounded delivery (2026-10-07)

STATUS: done for opt-in emitted bridge; partial for complete x87 instructions.
Root alone reviews/stages/commits. Inherited dirty work preserved. No agents,
git writes, installs, schedules, watchers, external messages, boot or canonical
builds. fp80 implementation/header were read-only tested dependencies.

Read FLEET.md, fleet README, WAVE13, full w12-fp80 status/outbox and full
wave11 lifter status/outbox. Prior SEH/CRT/performance proposals remain open;
this package only addresses the bounded fp80 integration seam. W12's missing
x87 predecessor handoffs remain missing history, not newly verified work.

## READY TO COMMIT

Exact seven-file package, including preserved inherited edits where present:

- tools/recomp/pcodelift.py
- tools/recomp/test_x87_regressions.py
- tools/recomp/test_pcodelift_fp80.py
- runtime/include/d2r/cpu.h
- docs/reversing/LIFTER.md
- docs/fleet/status/w13-fp80-lifter.md
- docs/fleet/outbox/w13-fp80-lifter.md

No cpu.c/cpu_test.c or fp80 source/header changes. Ignored evidence only:
`build/w13-fp80-lifter/run01/**` and `run02/**` (frozen snapshots, unique outputs, runners,
input/final hashes, compile/run JSON, retained initial failed experiment and
negative controls). Draft generated C/header passed GCC and Clang C11
-Wall -Wextra -Werror before promotion. One compiler at a time under nice10.

## Implemented

- CLI --x87 fp80 and FuncLifter(..., x87="fp80"); default binary64 untouched.
  Chunked and ordinary emission both propagate the option. Only exact TUs
  include fp80.h; they require fp80.c at link time.
- Raw 80-bit arithmetic/conversions/rounding/FSCALE use integer primitives,
  without inherited host fast paths. Unsupported 10-byte operations trap.
- Image-backed, width-checked adjacent private ROUND/TRUNC FIST/FISTP folds
  to direct fist_x, avoiding new PE/C1 on invalid integer conversion.
  Observable/ambiguous FIST temporaries are rejected. Existing stack P-code
  is retained. No claim for arbitrary FIST layouts or FISTTP.
- Compare predicates use primitive signaling flags; opcode bytes distinguish
  FCOM/FICOM/FCOMI from FUCOM/FUCOMI. P-code composes C-bits/EFLAGS.
  Missing bytes mean quiet raw-P-code semantics, not instruction acceptance.
- Private sticky EXC survives computed SW rewrites. Exact SW reads consume
  EXC, C-bit bytes, TOP and derived ES; direct LOAD/constant SW restores them.
  Image-backed FNCLEX/FNINIT clears exception storage; remaining state changes
  stay in P-code. C1 replacement/preservation tested at operation boundaries.

## Verification

Exact commands from worktree root:

```sh
nice -n 10 python3 build/w13-fp80-lifter/run01/verify.py
nice -n 10 python3 build/w13-fp80-lifter/run01/negative_status.py
nice -n 10 python3 build/w13-fp80-lifter/run01/refresh.py
python3 tools/repo_guard.py tree
git diff --check -- tools/recomp/pcodelift.py tools/recomp/test_x87_regressions.py tools/recomp/test_pcodelift_fp80.py runtime/include/d2r/cpu.h docs/reversing/LIFTER.md docs/fleet/status/w13-fp80-lifter.md docs/fleet/outbox/w13-fp80-lifter.md
```

verify.py runs serial GCC then Clang: default, exact, instruction boundaries,
arithmetic mutation, seven inherited flag tests and runtime CPU test. X87
suites use -O0 and -O1/UBSan, C11 -Wall -Wextra -Werror. Full argv, cwd,
exit status and logs retained in verification.json and snapshot/build.
CPU uses -O1/UBSan with the same warnings. No ASan run claimed here.
Actual output for each compiler and each x87 optimization mode:

```text
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
SUMMARY supported=419 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
SUMMARY supported=62 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
static contracts: PASS (observable FIST temporary rejected; FSIN traps)
```

Before integration, frozen GCC also gave 411 passing supported samples,
eight observed gaps (before.log). All eight former gap vectors now execute
successfully through emitted functions. Total 419 includes retained direct
binary64 helper tests, not 419 independent emitted instructions. One of the
original 411 expectations changes intentionally in exact mode: widening a
signaling NaN quiets it and raises IE. Initial unadjusted run failed that
case (exact-gcc.log); corrected exact expectation includes IE. Default's
original expectation is retained.

Numerical mutation changes emitted SUB to ADD; both compilers/modes detect
2/2 failures, driver exits 0 for successful negative control. CPU output:
`runtime cpu: PASS`; inherited flag suite: `Ran 7 tests`, `OK`.
Main runner final output:
`PASS: default/exact/boundary/mutation/flags/CPU for gcc and clang`.

Missing-private-EXC status mutant (GCC, O0 and O1/UBSan) actual output:

```text
SUMMARY supported=62 failed=25 approximation_probes=0 observed_gaps=0 unexpected_traps=0
PASS: missing private EXC in emitted status rejected
```

Mutant suite expected exit=1; negative-control driver exits 0.
Repo guard: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Diff check exit 0, no output. Promotion checked original owned files against
input-hashes.json, preserving inherited edits without overwriting concurrent
changes. Drift was initially empty; final audit then detected peer changes to
runtime/src/address_space.c and runtime/include/d2r/address_space.h (additive
d2r_mem_can_access API and its tests). run01/final-hashes.json retains that
two-file drift. refresh.py froze a separate run02 snapshot with those inputs
and reran exact + boundary suites under both compilers/O0/O1-UBSan: 419/419
and 62/62 pass. run02/final-hashes.json records `live_dependency_drift: []`.
No peer source was changed. Other run01 evidence remains tied to its original
snapshot rather than being relabeled as refreshed.

## Limitations / next blocker

No original-x87 hardware, game boot, world gameplay, Apple SDK/device,
performance, network or numerical-determinism evidence. No broad fleet gate
or canonical build; root/build-steward retain acceptance. Primitive policies
retain predecessor hardware-verification caveats. Stack/tag faults,
unmasked exception delivery, complete environment save/restore, remainder,
transcendentals, original extended constant loads and unrecognized FIST
layouts are not closed. Some are explicit traps; constant-load accuracy and
raw-P-code instruction identity cannot be inferred from lost input evidence.

NEXT: root accepts bridge+emitter as an opt-in package, wires private build
configuration to pass x87="fp80", supplies original-byte code_reader and
links fp80.c. Then validate decoded instruction templates/private integration;
only boot owner may advance to an actual canonical build or boot. Keep default
binary64 until that evidence supports changing it.
