# w23-seh-integrate — terminal handoff (2026-10-07)

STATUS: blocked for production CPU/lifter integration; done for the requested
precise tested-objection fallback. No compiler remains active. No production
integration or enablement API was published. Inherited dirt preserved;
cpu.c, cpu.h and pcodelift.py were read-only. No git writes, delegation,
installations, schedules, boot, shared outputs or cross-owner edits.

Read fleet/wave23 guidance, full w20/w21/w22 reports and actual activation,
lifetime and recovery tests, retained w12/w13/w16/w18/w19 reports and the
independent integration review. The wave22 outbox is at
`outbox/w22-seh-recovery.md`, not under docs/fleet/outbox.

## FILES / READY TO COMMIT — exact list

- tests/astra_wave23/seh_integration_test.py
- docs/reversing/SEH_INTEGRATION.md
- docs/fleet/status/w23-seh-integrate.md
- docs/fleet/outbox/w23-seh-integrate.md

READY TO COMMIT applies only to these four completed test/report files.
Do not include runtime/src/cpu.c, runtime/include/d2r/cpu.h or
tools/recomp/pcodelift.py in this agent's package. C candidates remain private
under ignored build/w23-seh-integrate/. All compiled C was outside runtime.

## VERIFY — exact command and actual output

```sh
nice -n 10 python3 tests/astra_wave23/seh_integration_test.py
```

```text
gcc normal emitted: emitted controls: PASS (return, nested, recursive, returning trap, close)
emitted recovery: PASS (trap/unresolved escapes, pre/catch retirement, surviving emitted parent, no abandoned return)
objection: REPRODUCED (memory escape bypasses CPU hooks; marked boundary retains 2 abandoned owners)
memory control: PASS (explicit catch retirement stales both owners)
gcc normal w22: seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)
seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)
gcc san emitted: emitted controls: PASS (return, nested, recursive, returning trap, close)
emitted recovery: PASS (trap/unresolved escapes, pre/catch retirement, surviving emitted parent, no abandoned return)
objection: REPRODUCED (memory escape bypasses CPU hooks; marked boundary retains 2 abandoned owners)
memory control: PASS (explicit catch retirement stales both owners)
gcc san w22: seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)
seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)
clang normal emitted: emitted controls: PASS (return, nested, recursive, returning trap, close)
emitted recovery: PASS (trap/unresolved escapes, pre/catch retirement, surviving emitted parent, no abandoned return)
objection: REPRODUCED (memory escape bypasses CPU hooks; marked boundary retains 2 abandoned owners)
memory control: PASS (explicit catch retirement stales both owners)
clang normal w22: seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)
seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)
clang san emitted: emitted controls: PASS (return, nested, recursive, returning trap, close)
emitted recovery: PASS (trap/unresolved escapes, pre/catch retirement, surviving emitted parent, no abandoned return)
objection: REPRODUCED (memory escape bypasses CPU hooks; marked boundary retains 2 abandoned owners)
memory control: PASS (explicit catch retirement stales both owners)
clang san w22: seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)
seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)
input drift: []
evidence: build/w23-seh-integrate/verify-dc0hk_z4
```

All eight C11 O1 Wall/Wextra/Werror builds/executions passed, serial nice10;
san adds ASan/UBSan without sanitizer recovery. verification.json retains exact
commands, stdout/stderr, exit codes, frozen source hashes and generated-C hash.
The passing objection assertion intentionally observes two falsely-live owners
before test teardown. Positive memory catch retirement stales them correctly.
This is not evidence of safe CPU-only enablement or a wave22 registry defect.

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Root should rerun those two commands. Aggregate make/check_all gates remain
with w21-aggregate and were not duplicated against shared outputs.

## PROPOSALS

Own outbox requests memory/host admission and configuration mutation rules.
An opaque memory object's independent trap can bypass CPU hooks. Its API has
no contract query, prior-hook return or configuration generation; a CPU-only
declaration cannot reject that unsupported configuration. Declaring a mark
without a cooperating catch does not retire anything. A future gate must reject
unsupported configurations before registering owners and cover hook replacement,
memory replacement, adapters, budgets and signal recovery. No partial gate or
unsafe tracking configuration was published. Optional focused registration
must call this an objection gate, not successful SEH integration.

## NEXT / limitations

Root coordinates the explicit memory/host admission boundary, then CPU/lifter
entry/leave can be integrated and every ordinary/alternate/CRT/jumptable exit
audited. Dynamic coverage here is bounded to the documented authored bodies;
signals and budget exits were inspected, not executed. No arbitrary-longjmp
detection, guest continuation, CPU/FS/stack restoration or host-resource cleanup.
Saved-context exact owner/live-pad/interior-target requirements remain open.

Preserved inherited root _flag_facts null-output fix, FISTTP463 work and CRT
routing by leaving all CPU/lifter source untouched. Their suites were not rerun.
No game assets used. Reported native menu/hero/save and 15/46 reviewed-target
recovery are context only; no world frame, Apple launch or multiplayer claim.
w22-world-unit retains exclusive boot/canonical ownership.
