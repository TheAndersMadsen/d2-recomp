# w12-seh terminal status — 2026-10-07

STATUS: partial mission, complete bounded package. New local scope-unwind
helper and synthetic tests are ready for root review. Complete guest SEH and
non-local resume remain blocked on integrations listed below. No compiler or
child task remains; stopping after this report. Root alone stages/commits.

## Recovery and concrete delivery

Read FLEET.md, fleet/README.md, FLEET_WAVE10/11/12.md and lifter status/outbox.
Predecessor status/seh.md, outbox/seh.md and all four owned SEH runtime/doc
files are absent at task start (also absent from git ls-files). Only ignored
build/seh/tools/seh_survey.py and survey-1/seh_survey.json remain. Therefore
there is no recovered predecessor runtime or historical pass claim here.
All inherited dirty peer changes were preserved.

Implemented d2r_seh_local_unwind over a bounded guest scope table. It executes
finally scopes inner first, skips except scopes, excludes the target, and
advances the guest level before callback entry. Invalid paths are rejected
before side effects. Callback failure does not replay cleanup. Returning
callbacks that change level stop the traversal explicitly. Tests cover these
semantics with EH3/EH4 sentinels on flat and reserved arenas, malformed scope
graphs, read-only write traps, and scope reentry without repeated cleanup.

This fills an absent local helper, not a demonstrated existing implementation
bug. A deliberately delayed-advance mutant proves regression sensitivity; it
is not misrepresented as predecessor code. No guest filter, exception chain,
C++ EH, landing-pad, or game execution proof is claimed.

## READY TO COMMIT — exact file list

- runtime/include/d2r/seh.h
- runtime/src/seh.c
- runtime/src/seh_test.c
- docs/reversing/SEH.md
- docs/fleet/status/w12-seh.md
- docs/fleet/outbox/w12-seh.md

All six are new. The three C/header files were drafted privately and passed
both compilers before publication. No Makefile edit is needed: the existing
generic runtime rule supplies seh.c and address_space.c.

## Verification

Executed (private frozen inputs, one compiler at a time, nice 10):

```sh
nice -n 10 python3 build/w12-seh/verify.py
```

Actual output:

```text
gcc normal runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; flat + arena)
gcc san runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; flat + arena)
clang normal runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; flat + arena)
clang san runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; flat + arena)
late-advance mutant: rejected at callback-observed level assertion (expected)
live dependency drift: []
```

Exact standalone compile/run equivalent, using the retained frozen snapshot:

```sh
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -O1 -Wall -Wextra -Werror \
    -Ibuild/w12-seh/snapshot/runtime/include \
    build/w12-seh/snapshot/runtime/src/seh_test.c \
    build/w12-seh/snapshot/runtime/src/seh.c \
    build/w12-seh/snapshot/runtime/src/address_space.c \
    -o "build/w12-seh/verify-$cc-normal" || exit 1
  nice -n 10 "build/w12-seh/verify-$cc-normal" || exit 1
  nice -n 10 "$cc" -std=c11 -O1 -Wall -Wextra -Werror \
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
    -Ibuild/w12-seh/snapshot/runtime/include \
    build/w12-seh/snapshot/runtime/src/seh_test.c \
    build/w12-seh/snapshot/runtime/src/seh.c \
    build/w12-seh/snapshot/runtime/src/address_space.c \
    -o "build/w12-seh/verify-$cc-san" || exit 1
  nice -n 10 "build/w12-seh/verify-$cc-san" || exit 1
done
python3 tools/repo_guard.py tree
git diff --check -- runtime/include/d2r/seh.h runtime/src/seh.c runtime/src/seh_test.c docs/reversing/SEH.md docs/fleet/status/w12-seh.md docs/fleet/outbox/w12-seh.md
```

Guard output: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Diff check exits 0. It does not inspect untracked file content; C compiler and
explicit whitespace checks cover the new files. Full make poc/test/runtime
and the reserved build-steward gate were intentionally not duplicated.

Input hashes: build/w12-seh/input-hashes.json. Final compiler commands/logs:
build/w12-seh/{gcc,clang}-{normal,san}.log. Final snapshot hashes and results:
build/w12-seh/verification.json. Final byte comparison of the published three
source files and the frozen address_space.c/.h dependencies reports
`published source + dependency drift: []`.

## Remaining blockers / next step

Root should review this isolated helper first. CPU/lifter/dispatch owners must
implement and test non-local resume. docs/reversing/SEH.md and this agent's
outbox amend the inherited proposal: exact live registration/CPU/stack
ownership, setjmp lifetime and mutable automatic-object rules, guest-context
restoration, surviving FS chain, abandoned host bookkeeping cleanup, and
interior dispatch without an extra guest CALL. The proposed stack-address
inequality alone is insufficient ownership evidence. No cpu/lifter edits.

Do not register this helper as a complete CRT override: nested/collided
unwind registrations, AbnormalTermination, funclet ABI, cookie validation,
filter/global chain dispatch and C++ EH are still absent. Actual game SEH
remains unverified. The confirmed user milestone remains hero-class selection;
this package supplies no world-gameplay, network, device or determinism claim.
