# w24-memory-recovery — terminal handoff (2026-10-07)

STATUS: done for bounded opt-in memory admission/recovery. Production CPU/lifter
tracking integration remains partial and is not enabled. No compiler remains.
Read full w23 status/outbox/test and w22 recovery status/outbox/test/contracts.
No git writes, installs, delegation, schedules, shared builds, boot or peer edits.
No game bytes used. Inherited dirt preserved, including address-space permission
queries and lifetime changes. CPU/lifter/SEH source files remained unchanged.

## FILES / READY TO COMMIT — exact list

- runtime/src/address_space.c
- runtime/include/d2r/address_space.h
- tests/astra_wave24/memory_recovery_test.c
- docs/reversing/MEMORY_RECOVERY.md
- docs/fleet/status/w24-memory-recovery.md
- docs/fleet/outbox/w24-memory-recovery.md

READY TO COMMIT applies only to this six-file package. Preserve inherited
address-space edits; entry hashes are in
build/w24-memory-recovery/draft-b86v8bvl/before.json. That private tree contains
the final candidate and frozen peer inputs, not original address-space copies.
Other ignored build/w24-memory-recovery artifacts are verification only.

## Implementation and scoped limits

The new begin/ready/close/recover API requires the exact callback/user pair and
a returning catch participant that PROBEs its declared boundary, CLOSEs normal
completion, and RETIREs abandoned owners at the catch. Configuration is frozen
while active: both setters reject replacement, latch admission off, and leave
the old pair untouched; destruction is refused. Tokens are memory-specific and
nonwrapping. Returning traps preserve owners; escaped traps leave a pending
latch preventing admission/normal close until explicit catch recovery. Invalid
faulting scopes abort without dispatching the installed callback.

The test participant uses real w22 mark/close/retire with actual memory callbacks.
Catch retirement stales two abandoned children and preserves the parent; a
missing catch, mutation, binding mismatch and retirement failure cannot silently
admit/reuse a scope. Legacy default behavior is unchanged and its two-owner
negative control remains reproducible. All guarded access failure sites route
through the opt-in dispatch. No runtime dependency on CPU or SEH was introduced.

A participant is a trusted host declaration, not proof of a native live setjmp.
It exclusively owns boundary consumption; userdata semantics, immutable context
configuration, all permitted destinations and CPU/memory identity are host duties.
No arbitrary-longjmp detection, nested faulting callback support, pre-escape
memory recovery call, asynchronous signal safety, host cleanup, guest restoration
or guest resume. Tracking still needs every other escape and wrapper exit audited.

## VERIFY — exact commands and real output

```sh
nice -n 10 python3 build/w24-memory-recovery/verify.py --live
```

For each of GCC normal, GCC san, Clang normal and Clang san, the three suites
printed the following (no suppressed failures or sanitizer diagnostics):

```text
memory admission: PASS (exact pair, declared catch, binding, mutation rejection, destroy lock, stale/foreign tokens, retry)
memory returns: PASS (owners remain live, normal epilogues, callback mutation latched)
memory escape: PASS (legacy negative retains two owners; admitted catch retires two, preserves parent; no abandoned return)
memory permissions: PASS (guard, straddle, wrap, read-only, write-only, unmap, nontrapping queries)
memory recovery: PASS (flat and arena; no guest resume)
runtime address_space: arena suite PASS
runtime address_space: boundary suite PASS
runtime address_space: PASS
seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)
seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)
```

Each of those four combinations also printed:

```text
fail-closed: PASS (poison/probe/recursive/pending abort as expected)
```

The actual prefix includes its compiler/mode. Those 16 subprocesses intentionally
exit via SIGABRT and emit the default `d2r: TRAP` message; the verifier checks both
and disables core dumps. The final actual output was:

```text
frozen input drift: []
evidence: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w24-memory-recovery/verify-352g1cbf
```

12 successful normal suite executions + 16 expected-abort checks, serial nice10.
Each compile used -D_DEFAULT_SOURCE -std=c11 -O1 -Wall -Wextra -Werror;
san adds ASan/UBSan, no sanitizer recovery, frame pointers. Full exact commands,
input SHA256, stdout/stderr and exit codes are in that verification.json.
Draft verification before publication: verify-z7mdtnqn (same 12 + 16 checks).
Both compilers were warning-clean before any shared runtime source was changed.

```sh
nice -n 10 python3 build/w24-memory-recovery/controls.py
```

```text
allow-setter-mutation: rejected by assertion (expected)
forget-pending: rejected by assertion (expected)
ignore-retirement: rejected by assertion (expected)
accept-missing-catch: rejected by assertion (expected)
evidence: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w24-memory-recovery/controls-wppt25hp
```

These are deliberate authored mutation controls, not predecessor defects.
Unchanged w23 runner also executed from the frozen private tree; evidence:
build/w24-memory-recovery/draft-b86v8bvl/build/w23-seh-integrate/verify-ef415570/verification.json.
All eight inherited builds/executions passed; each emitted test printed:

```text
objection: REPRODUCED (memory escape bypasses CPU hooks; marked boundary retains 2 abandoned owners)
memory control: PASS (explicit catch retirement stales both owners)
```

It ended `input drift: []`. The emitted normal/nested/recursive and cooperating
CPU-escape controls also passed. This test intentionally does not opt in.

```sh
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/address_space.c runtime/include/d2r/address_space.h
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Diff check exited 0 without output. Publication hash validation printed:

```text
pre-publication owned input drift: []
published: 3 tested files; inherited address-space changes preserved
peer input drift since entry: []
publication drift: []
```

Published SHA256 are recorded in build/w24-memory-recovery/publication.json and
own outbox for Bink/world/header readers. Rerun verify.py --live and repo_guard;
MEMORY_RECOVERY.md also supplies a portable frozen compile/test command.
Aggregate make poc test runtime is NOT run here, to avoid shared outputs and
duplicate the active aggregate owner. No claim that the full aggregate passed.

## PROPOSALS

Root/host owners must supply reviewed participant adapters and coordinate all
CPU, adapter, budget, signal and memory-replacement paths before optional
wrapper entry/leave enablement. CPU/lifter/SEH changes are proposals only.
Own outbox asks w21-aggregate/w24-test-catalogue to register the focused C test
and rerun aggregate checks; no Makefile/CI edits. Bink/world readers should
freeze the published header/source pair, with hashes provided in own outbox.

## NEXT

Review the six-file bounded package, then integrate a real host catch adapter
and global admission rules before enabling any production tracking. Native
menu/hero/save and 15/46 reviewed targets at last known check remain inherited
context; unit-creation recovery is active under the world owner. No world-frame,
Apple-launch, multiplayer or guest-resume proof, and no actual guest resume.
