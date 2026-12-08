# W64 primary stop-origin fix

2026-10-08 — w64-primary-stop-origin-fix

READY for independent review; candidate remains uncommitted. Repairs W63-B1
within the admitted authored closure. Read FLEET.md, fleet/README.md, W61,
W62 and W63; no applicable AGENTS.md. Existing runtime/Apple dependencies were
read only. No git writes, nested agents, schedules, boots, aggregate builds,
shared archive builds or native game activation.

## Repair and ordering argument

The owner now latches published stop state after both explicit stop and lifecycle
forwarding. The latch reads the real guest stop atomic; bridge acceptance alone
is never the evidence for a prior publication. The lifecycle branch previously
omitted this bookkeeping. When the worker samples no stop and stalls before
publishing returned, an owner lifecycle tick now preserves its publication in
owner_stop. The later notification cannot label it natural synthesis.

The worker's stop_at_return remains release/acquire synchronized with returned.
For this closed closure, the guest has finished before that sample and cannot
publish afterward; no children, producers or callbacks are admitted. Every
remaining publisher is the serialized creator: explicit stop or lifecycle
forwarding, now both latched. Thus absence of both the worker sample and owner
latch at notification excludes every prior publisher. Only under that argument
can the accepted notification stop be attributed to synthesis; bridge success
by itself does not establish first-wins publication. The latch is not a claim
about whether explicit host or lifecycle won over an earlier guest stop.

No first-wins code, join, retirement or cleanup ordering changed. Attribution is
assigned once in the notification branch. Later stop forwarding does not mutate
it, and result extraction still occurs only after actual join/retirement.
This proof depends on closed admission and creator serialization; adding another
publisher requires a new publication/origin contract.

## Deterministic regression and evidence

Read-only source evidence:
`build/w63-primary-host-review/extra-ufor2va0/source/tests/astra_wave62/primary_host_test.c`.
The new fixture reuses its linker-wrapper schedule: call real guest_exit_code,
then hold only the worker after its no-stop read until the owner has polled.
The creator pthread ID is set before launch. Atomic gates force the schedule;
no opaque host field, cleanup implementation or returned code is fabricated.

All original 31 scenarios remain. Three additions cover lifecycle-first zero,
explicit host code 19, and lifecycle-first zero followed by two runtime-destroy
failures. They preserve EAX 73, require synthesized_stop=0, prohibit snapshots
and releases while notification is withheld, and check actual join, one transfer,
one result read, and immutable retry results. Existing tests retain natural
synthesis, guest zero, first-wins code, TLS join delay and resource retries.

The negative control copies the frozen candidate closure privately and replaces
only host C with the unchanged W63 source (aba43983…); the new assertion fails
with SIGABRT as expected. Core dumps disabled. Its script is intentionally a
one-shot evidence generator (negative-source must not already exist).

Commands actually executed, all drivers exited zero:

```sh
nice -n 10 timeout 650 python3 tests/astra_wave62/primary_host_recipe.py > build/w64-primary-stop-origin-fix/latest.log 2>&1
nice -n 10 timeout 30 python3 build/w64-primary-stop-origin-fix/audit.py > build/w64-primary-stop-origin-fix/audit.log
nice -n 10 timeout 220 python3 build/w64-primary-stop-origin-fix/negative.py > build/w64-primary-stop-origin-fix/negative.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w64-primary-stop-origin-fix/repo-guard.log 2>&1
```

Actual output (34 scenarios in each compiler lane):

```text
PASS 34 production host scenarios; actual joins, retained retries, exactly-once release
RUN=build/w64-primary-stop-origin-fix/verify-334qfw2j
INPUTS_SHA256=40dcfc27af902f3adcf7eb9c92d74d20166479b72f5c61dfbceac93d355645b0
OUTPUTS_SHA256=9fd124e980edc315360c9ecb3562fe6c4b00b41cf31ea68e6539c5a14f7a63d3
SCENARIOS={"gcc":34,"clang":34,"san":34}
FROZEN_INPUT_HASHES=OK GENERATED_HASHES=OK OUTPUT_HASHES=OK
LIVE_DRIFT=[]
PASS negative control: unchanged W63 host fails new lifecycle-origin assertion (SIGABRT); core disabled
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

```

Each lane printed lifecycle/explicit/lifecycle-retry origin 0, expected 0.
GCC and Clang use C11 -Wall -Wextra -Werror. Clang ASan/UBSan includes leak
checking and fatal UB. All compilation/execution is serial nice 10, bounded
at 180/25 seconds, with alarm(20) and outer 650 seconds. Exact commands, logs,
source/header manifests, generated authored PE/fixture and output hashes live
in the run above. System headers, compiler/SDL bytes and scheduling are not
pinned. This is not TSan or exhaustive interleaving coverage.

## Current integration guidance

Apple arena ownership move API is accepted in commit `119e6cc`
(`Add checked Apple arena ownership transfer`), but is not yet integrated into
this primary host. W61/W62's older no-move-API guidance is superseded by that
acceptance. Host inputs still require unique owning raw handles; borrowed
apple_resources memory/image fields are not a legal substitute for the checked
move contract. This repair neither integrates that API nor activates Apple
startup/gameplay. Real closure/service/media/child and application wiring
acceptance remains separate; do not infer it from these authored tests.

## Exact candidate hashes

```text
adc1084c6eafd33da1ea30c7ac6704d2abfc6e4133e6c96667826955e51fc713  platform/host/game_primary_host.c
0f4fe92cb102a15b600d5f1121885d4a92cd1a8f95e0a26bb4289a14e02f0048  platform/host/game_primary_host.h
ae6af12af74af2ea4f87ecbdc3f840d9ff0c66b4cf424890781a9b927fe80c2f  tests/astra_wave62/primary_host_test.c
9c4d15f2ce19429b2781d168e06a5f387bc79c4a9c9a04d6789d02860d109931  tests/astra_wave62/primary_host_recipe.py
```

FILES: the four candidates above, this report, own status/outbox, and private
build/w64-primary-stop-origin-fix evidence only.
VERIFY: commands/output above; audit.py can be rerun against the frozen run.
STATUS: done; READY for independent hash-bound review, not committed/accepted.
PROPOSALS: none required outside ownership for W63-B1.
NEXT: independent review of these exact hashes and deterministic regression.
