# w13-seh terminal status — 2026-10-07

STATUS: bounded implementation complete and READY for root review; overall
SEH integration partial. No compiler/task left running. Root alone stages and
commits. No git writes, peer modifications, actual boot or canonical build.

Read FLEET.md, fleet/README.md, FLEET_WAVE13.md and predecessor w12-seh
status/outbox in full, plus the lifter outbox. Preserved inherited scope-unwind
code and tests and all peer dirty work. Predecessor findings and unresolved
landing-pad objections remain in w12-seh documents and reversing/SEH.md.

## Concrete delivery

Added d2r_seh_dispatch: bounded guest registration-chain preflight and handler
search, ContinueSearch/ContinueExecution handling, noncontinuable resume
rejection, explicit unsupported nested/collided dispositions and bad-disposition
errors. Whole-chain mutation checks run before advancing or resuming. The
helper leaves the FS chain and scope levels untouched. An adapter owns the
exception record/context/ABI; callbacks execute native code, not arena bytes.
The stricter full-chain preflight policy and limits are explicit in the API.

Added exact resume callback contract: selecting registration is not destination
ownership; a successful context transfer never returns, and any return produces
RESUME_RETURNED. This package does not implement CPU state restoration or
landing pads. Synthetic longjmp only proves callback escape from the helper.

## READY TO COMMIT — exact file list

- runtime/include/d2r/seh.h
- runtime/src/seh.c
- runtime/src/seh_test.c
- docs/reversing/SEH.md
- docs/fleet/status/w13-seh.md
- docs/fleet/outbox/w13-seh.md

## Verification

Private draft passed both compilers before publishing runtime sources. Final
published sources exactly match the final frozen snapshot. Executed:

```sh
nice -n 10 python3 build/w13-seh/verify.py
python3 tools/repo_guard.py tree
```

Actual final output:

```text
gcc normal runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; chain search, disposition/resume gates, malformed chain, mutation; flat + arena)
gcc san runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; chain search, disposition/resume gates, malformed chain, mutation; flat + arena)
clang normal runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; chain search, disposition/resume gates, malformed chain, mutation; flat + arena)
clang san runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; chain search, disposition/resume gates, malformed chain, mutation; flat + arena)
late-advance mutant: rejected at callback-observed level assertion (expected)
illegal-resume mutant: rejected at noncontinuable assertion (expected)
live input drift: []
evidence: build/w13-seh/run-gh_9pbb8
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Commands/flags and logs: build/w13-seh/run-gh_9pbb8/{gcc,clang}-{normal,san}.log.
C11 flags: -std=c11 -O1 -Wall -Wextra -Werror; sanitizer variants additionally
-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer.
Sources: snapshot/runtime/src/{seh_test,seh,address_space}.c, headers under
snapshot/runtime/include. One nice10 compiler at a time; unique run outputs.
Hashes: build/w13-seh/initial-hashes.json (inherited inputs), input-hashes.json
(published sources plus frozen dependencies), and final run verification.json
(snapshot hashes and result manifest). Dependencies: address_space.c/.h only.
Both mutants are deliberately authored sensitivity checks, not old-source
failure claims. Early private test initially exhausted max_frames before its
intended unreadable-record check; corrected fixture budget from 3 to 4 and
reran. Final tests include read-only chain traversal and guest extent overflow.

Re-run standalone from published sources if private snapshots are unavailable:

```sh
out=$(mktemp -d build/w13-seh/review-XXXXXX)
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -O1 -Wall -Wextra -Werror -Iruntime/include \
    runtime/src/seh_test.c runtime/src/seh.c runtime/src/address_space.c \
    -o "$out/$cc" || exit 1
  nice -n 10 "$out/$cc" || exit 1
done
```

The frozen verify.py is preferred for reproducibility and drift detection.
Full make poc/test/runtime is root's integration gate and was not duplicated.
The generic runtime rule already discovers seh_test.c; no Makefile changes.

## Limitations / next blocker

No production handler ABI adapter, Windows exception-record/context serializer,
fault/RaiseException wiring, nested dispatch, collided/global unwind, filters,
C++ EH, or CPU/lifter non-local resume integration. Flags beyond 0/1 are
unsupported. Error statuses do not raise secondary guest exceptions. No game
exception, gameplay, Apple-device or numerical-determinism claim. No private
game material used or published. Root reviews this six-file package; next
blocker is CPU/lifter saved-context resume ownership and adapter integration,
with native synthetic context/chain/pad restoration evidence. Prior objections
about exact owner identity, setjmp lifetime and mutable storage remain open.
