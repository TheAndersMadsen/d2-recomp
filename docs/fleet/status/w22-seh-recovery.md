# w22-seh-recovery — terminal handoff (2026-10-07)

STATUS: done for the optional explicit host recovery-boundary protocol and
real CPU callback proof. Full wrapper/guest SEH integration remains partial.
No compiler or delegated task remains. No boot, git writes, installs,
schedules, shared outputs, peer edits or default enablement. Inherited dirt
preserved, including prior cpu.h changes. CPU.c and pcodelift.py unchanged.
Read fleet guidance, prior SEH status/outboxes, activation/lifetime reports,
independent review and prior tests. Guidance paths resolve to docs/fleet/README.md
and docs/FLEET_WAVE22.md in this worktree.

## FILES / READY TO COMMIT — exact list

- runtime/include/d2r/cpu.h
- runtime/include/d2r/seh_activation.h
- runtime/src/seh_activation.c
- tests/astra_wave22/seh_recovery_test.c
- docs/reversing/SEH_RECOVERY.md
- docs/fleet/status/w22-seh-recovery.md
- outbox/w22-seh-recovery.md

READY TO COMMIT applies only to this bounded seven-file package. cpu.h's delta
is callback-contract comments only; preserve all inherited changes. Private
before/snapshot copies are under build/w22-seh-recovery/draft-r_n8c13f. Do not
include cpu.c, pcodelift.py or any peer work in this agent's delta.

## VERIFY — executed commands and actual output

```sh
nice -n 10 python3 build/w22-seh-recovery/verify.py
```

GCC and Clang each ran normal and ASan/UBSan builds with C11 O1
Wall/Wextra/Werror. Each of those four combinations printed these suite outputs:

```text
seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)
seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)
seh activation: PASS (CPU/registry identity, nested/recursive generations, child context, bounds, leave/invalidate, exhaustion; no transfer)
runtime cpu: PASS
input drift: []
```

Evidence: build/w22-seh-recovery/verify-rk6x5byi/verification.json (all twelve
executions, compiler commands, source hashes, stdout/stderr and return codes).
Drafts were warning-clean under both compilers before copying to shared source.
Publication script verified original hashes first and printed:

```text
published: runtime/include/d2r/seh_activation.h, runtime/src/seh_activation.c, runtime/include/d2r/cpu.h, tests/astra_wave22/seh_recovery_test.c
publication drift: []
cpu.c: unchanged
```

```sh
nice -n 10 python3 build/w22-seh-recovery/controls.py
```

```text
retain-abandoned: rejected by assertion (expected)
retire-parent: rejected by assertion (expected)
retain-equal-depth-marks: rejected by assertion (expected)
revive-anchor: rejected by assertion (expected)
```

Evidence: build/w22-seh-recovery/controls-9toh8jlr/verification.json.
These deliberate mutations are sensitivity checks, not predecessor defects.

```sh
nice -n 10 python3 "$(cat build/w22-seh-recovery/w21-control)/tests/astra_wave21/seh_lifetime_test.py"
```

All four compiler/mode combinations printed:

```text
controls: PASS (return, nested, recursive, returning trap early exit, capacity cleanup)
objection: REPRODUCED (nested trap escape: 2 abandoned owners still validate)
objection: REPRODUCED (unresolved adapter escape: abandoned owner still validates)
input drift: []
```

Full path: build/w22-seh-recovery/w21-control-7dvbncf_/snapshot/build/w21-seh-lifetime/verify-jrrp1mv4/verification.json.
This intentionally verifies the protocol remains opt-in, with no transparent
arbitrary-longjmp detection. All output stayed under this agent's owned build/.

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Rerun published inputs with `nice -n 10 python3 build/w22-seh-recovery/verify.py --live`,
or use the portable frozen commands in SEH_RECOVERY.md. Broad make/check_all
checks belong to w21-aggregate and were not duplicated here.

## PROPOSALS

Owned outbox proposes focused test registration to w21-aggregate and an
all-exits integration audit to the CPU/lifter/dispatch/host recovery owners.
Registry layout grew; consumers must rebuild. cpu.c needs no new dependency.
No automatic wrapper integration until every permitted escape participates;
no patch to peer-owned pcodelift.py, memory hooks, host harness or build rules.

## NEXT

Root reviews this bounded package and coordinates every host recovery boundary
and ordinary wrapper exit before enabling tracking. Native guest continuation
still needs exact saved-context owner/live pad/interior target, stable context,
ABI CPU/FS/stack restoration and host cleanup. No native guest resume or full
restoration is delivered. Native menu/creation/save is reported context only;
no world proof, and missing-branch recovery is still separate work. Sole boot
ownership remains w21-world-inputs.
