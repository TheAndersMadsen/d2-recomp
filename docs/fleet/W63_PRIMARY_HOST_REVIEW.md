# W63 independent primary host review

2026-10-08 — w63-primary-host-review

**BLOCKED: W63-B1 below prevents acceptance of the
candidate's stop-origin result contract.** The defect is deterministic in GCC,
Clang and Clang ASan/UBSan. It does not prevent checked cleanup in the probe.
The existing 31 scenarios pass in all three lanes, but do not cover this
interleaving. No production change was made. This review grants no gameplay,
Apple startup, arbitrary closure, media, terminal child or service acceptance.

Read docs/FLEET.md, docs/fleet/README.md (the requested fleet/README.md is located
there), W61_PRIMARY_HOST_INTEGRATION.md, W62_PRIMARY_HOST.md and
W60_PRIMARY_TERMINAL_REVIEW.md, plus the historical product startup/cleanup
contracts. Reviewed both host files, the full W62 fixture/recipe and relevant
primary, runtime/composition, Apple/game-session, input, CPU stop publication,
dispatch/import, arena/PE metadata and child-group dependency code. No applicable
AGENTS.md was found. Only this report, own status/outbox and private build tree
were written. No production writes, git writes, schedules, nested agents, boots,
shared archives or aggregate builds. The explicit task excludes aggregate checks.

## Blocking finding W63-B1 — lifecycle-first stop reported as natural synthesis

Location: `platform/host/game_primary_host.c:173–174, 214–224` in the exact
candidate hashed below. Severity: medium, externally observable result correctness.

`stop_at_return` records the guest stop state before the worker publishes
`returned`. The notification branch later computes `synthesized_stop` from that
old sample and `explicit_stop`. The separate lifecycle-stop forwarding branch
does not latch an origin. Furthermore, `d2r_game_runtime_session_stop` returns
bridge acceptance, not whether its request won the guest stop CAS;
`d2r_guest_request_stop` returns 1 for a bound session even when already stopped.
Thus bridge success cannot establish that this call synthesized the first stop.

Reproduced legal schedule:

1. The authored mode-0 body returns EAX 73. The host callback reads no guest stop
   at line 173, then is descheduled before publishing its return notification.
2. The creator requests lifecycle stop and polls. Notification is still absent;
   the lifecycle branch publishes guest stop zero. Poll returns pending without
   joining or releasing any resource.
3. The worker resumes and publishes notification. The next poll requests zero
   again. Its bridge is accepted; the old sample is false and `explicit_stop`
   is false, so `synthesized_stop` becomes 1.
4. Actual join, retirement and release succeed. The immutable final snapshot
   incorrectly attributes an already-published lifecycle stop to natural-return
   synthesis. EAX, stop code zero and cleanup remain correct.

The independent linker wrapper calls the real `d2r_guest_exit_code` and gates
only its return on the worker after the primary adapter has returned. This
models descheduling between the real atomic read and assignment/publication;
it does not fabricate a result, access opaque host fields or replace cleanup.
Atomic gates make the interleaving deterministic. All paths then join and clean
up normally with leak detection. A paired explicit-host-stop case at the same
point preserves code 19 and correctly reports `synthesized_stop=0`.

Required owner repair: base natural-synthesis attribution on whether a guest stop
already exists at the notification-time publication boundary, after acquiring the
return notification; or consistently latch earlier lifecycle publication in the
owner's origin state. In this closed closure, the guest body is finished at that
boundary and owner controls are serialized. Do not infer CAS victory from the
bridge return or code zero. Preserve first-wins guest code, immutable snapshot,
actual joins and retained retry behavior. Add this deterministic lifecycle-first
schedule as a regression expecting `synthesized_stop == 0`, alongside guest zero,
explicit stop, true natural return and cleanup retries. Re-review changed hashes.

## Lifecycle assessment apart from W63-B1

- Preparation allocates the owner before consuming raw handles. Admission and
  owner-allocation refusal preserve caller handles. Every later failure leaves
  an owner and clears both caller handles. Failed runtime preparation retains
  an acquired runtime; absence of acquisition follows the local-resource branch.
  Runtime/backend/primary/adoption order matches the no-entry preparation rule.
- The pre-adoption abort path quiesces, joins/destroys the unstarted Apple session,
  retires runtime, releases resources and destroys runtime. The closed configuration
  has no installed producer/media work. Adopted abort uses the real composition.
  Start failure is one-shot; started workers cannot select abort. Successful
  stages survive retries. The independent pre-adoption probe combines adoption
  refusal, Apple destruction refusal and two runtime-destroy refusals after arena
  release: guest/token remain retained, snapshot is unchanged, arena transfer and
  destruction occur once, and final cleanup succeeds.
- `returned` and the session done flag are notifications only. Game-session
  completion calls actual pthread_join; Apple completion then runs the child
  barrier/fence and detaches input. The baseline deliberately holds a native TLS
  destructor until join starts, then through a 30 ms tail. Result reads, transfer,
  USER32 destruction and metadata release occur only after join returns. A failed
  join retains ownership. No blanket bounded-join promise follows from polling.
- The resource hook requires RETIRED, snapshots primary status/EAX/guest code once,
  destroys the detached USER32 host, transfers unique arena authority, and calls
  checked primary release. RETURNED alone validates EAX. Primary setup failure
  and STOPPED stay distinct. Healthy unmap failure and terminal rollback retain
  the ledger; terminal retries use whole-arena destruction rather than bypassing
  a live primary. Failed munmap keeps attached metadata and ownership. Runtime
  destruction follows resources READY, disposes the owned guest session and only
  then releases the process token. Token-busy assertions cover retained failures.
- Cleanup retries fetch the current Apple-session borrow each tick. Once session
  destruction succeeds, that borrow is NULL; no stale pump occurs. Runtime-destroy
  retries do not reread a destroyed primary or released arena. Snapshot fields
  remain latched while cleanup_status/complete advance. Final destroy copies the
  saved result and rejects incomplete owners. W63-B1 is an attribution error in
  that latched payload, not evidence that retries mutate a correct snapshot.
- Creator-thread guards cover all owner controls; worker result publication uses
  release/acquire synchronization and final result inspection follows native join.
  The notification guard prevents a natural return racing a tick from reaching
  composition teardown before a subsequent notification/stop tick. The independent
  gated probe confirms that no join/release occurs while notification is withheld.
  This is selected interleaving coverage, not TSan or an exhaustive race proof.

## Admission and generality boundary

The actual body is built into production host source: return a supplied value,
cooperative ExitProcess(value), or busy-poll shared stop. Admission requires its
exact function target, exported certificate identity, fixed entry, two arguments
with modes 0–2, exactly one matching stdcall ExitProcess contract and one matching
PE thunk, with no TLS. Equivalent contract contents are accepted; the contract
object need not have exported pointer identity. Internal constant target/contract/
certificate storage replaces caller arrays, and the primary copies arguments.
The independent mutation probe invalidates caller target/contract/certificate
arrays and changes arguments after prepare; execution still returns original 73.

The session binding makes the ExitProcess shim publish stop and return ordinarily;
it does not reach the legacy host-process exit branch. No child/native wait/media/
producer or callback is reachable from the admitted body and import. Empty hooks
are justified only by this closed configuration and caller exclusion contracts.
Registration of other shims does not make them reachable from this body. Busy
polling is sufficient wake behavior here, not a native-service cancellation policy.

This is real reusable lifecycle plumbing exercised with an authored closure,
**not actual game execution or a generally usable game launcher**. Certificates
alone do not admit another function. Runtime checks digest syntax and geometry,
not cryptographic identity; the recipe pins its own generated authored bytes.
C pointer equality cannot establish exclusive ownership or image attachment.
External mutation of process globals or installation of producers violates the
API contract; absence of an installation hook is not a security sandbox.

W61's real closure audit, service wake/join inventory, terminal child/media
settlement, presentation/checkpoint/save behavior and application owner wiring
remain separate work. No Apple application or game gate was changed or tested.
A separate transfer review cannot make borrowed resources legal inputs by itself.

Documentation correction: W62's statement that Apple resources has no move API
is stale relative to the frozen `platform/apple/apple_resources.h`, which already
declares `d2r_apple_resources_take_arena` at line 56. This review does not validate
that implementation or import its separate acceptance. Use the separately reviewed
move contract if integrating later; never copy the borrowed memory/image fields.
The frozen closure already contains this declaration; it was not live drift during
these runs. No dependency was edited or refreshed to incorporate concurrent work.

## Executed evidence

Private unchanged fixture run: `build/w63-primary-host-review/verify-umpkyqr1/`.
Private augmented fixture run: `build/w63-primary-host-review/extra-ufor2va0/`.
The private baseline recipe differs only in repository-root resolution and output
parent. Both use the same frozen production closure. The second run changes only
its private fixture, appending four independent probes to the original 31 and
adding one link wrapper. It intentionally confirms the current defect and exits
normally; its green process status is not candidate acceptance. An earlier probe
run is retained; the final version avoids relying on publication of the test's
pthread ID by comparing against a creator ID initialized before thread creation.

Commands executed from repository root, all exit 0:

```sh
nice -n 10 timeout 650 python3 build/w63-primary-host-review/verify.py > build/w63-primary-host-review/latest.log 2>&1
nice -n 10 timeout 650 python3 build/w63-primary-host-review/verify_extra.py > build/w63-primary-host-review/extra-latest.log 2>&1
nice -n 10 timeout 30 python3 build/w63-primary-host-review/audit.py > build/w63-primary-host-review/audit.log
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w63-primary-host-review/repo-guard.log 2>&1
```

All compiler lanes run serially at nice 10: GCC/Clang C11, -Wall -Wextra -Werror,
then Clang ASan+UBSan with leak detection and fatal UB. Each compile is bounded
at 180 seconds, execution at 25 seconds and fixture alarm at 20 seconds. Exact
commands, full logs, generated fixture/PE and input/output manifests are retained.
System headers, compiler/SDL binaries and scheduling are not pinned. No external
Apple/device/backend or real-game execution is claimed.

Actual decisive output in each independent lane:

```text
PASS 31 production host scenarios; actual joins, retained retries, exactly-once release
ORIGIN explicit=0 synthesized_stop=1 expected=0
CONFIRMED W63-B1: lifecycle-first stop mislabeled synthesized natural completion
PASS independent stop-origin interleaving
ORIGIN explicit=1 synthesized_stop=0 expected=0
PASS independent stop-origin interleaving
PASS independent caller configuration lifetime
PASS independent preadoption session/runtime retries
PASS independent probes: 3 lifecycle checks; 1 confirmed stop-origin blocker; normal cleanup
```

Actual independent integrity audit:

```text
baseline: RUN=build/w63-primary-host-review/verify-umpkyqr1
INPUTS_SHA256=c85184cae0ae4cf8500d340bf902daa41f9c7432d3b9a935b4e089add86c29aa
OUTPUTS_SHA256=1367975c5652383f2e6d6d71f6a88c3c7154f701fb935aec0c1f9cca106efcf6
SCENARIOS={"clang": 31, "gcc": 31, "san": 31}
FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK LIVE_DRIFT=[]
independent: RUN=build/w63-primary-host-review/extra-ufor2va0
INPUTS_SHA256=a1dea8a5c5b1eb233eec54ce8896357f8775445cfb80c2f5786a3f48dcd4d7e0
OUTPUTS_SHA256=b09b5fabd1596f77a27215b9726eb48c4354e0a1f56180ae0946fa4e28e901ae
SCENARIOS={"clang": 35, "gcc": 35, "san": 35}
FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK LIVE_DRIFT=[]
REVIEW_DOCUMENT_DRIFT=[]
PASS W63 evidence integrity; W63-B1 remains a confirmed acceptance blocker
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The audit checks frozen inputs, generated fixture identity, every recorded output
hash and scenario counts. It distinguishes the intentionally changed independent
fixture from production drift. Review-document snapshots and driver hashes live
in `review-inputs.json` and `review-tools.json`. No live closure/document drift was
observed at the final audit; any later changes require separate review.

## Exact candidate hashes — rejection bound to these bytes

```text
aba43983890ee7d351edd743d191dd1fcd3b76ecdca1533491897e427211cfdb  platform/host/game_primary_host.c
701385837f7f227f66476e731e3a576f94e4b202f8d8120b1d00fc1e5a34488b  platform/host/game_primary_host.h
e4083c25edb2e9212a9df7a5fedbb9d5d7da78b27e9de34301317001e749a0c2  tests/astra_wave62/primary_host_test.c
81633b1de7d9b52bcb9a72d279d5efb54d1ec42345ee31c5537a4296b3bc77a1  tests/astra_wave62/primary_host_recipe.py
```

All dependency hashes are in baseline inputs.json, SHA-256
`c85184cae0ae4cf8500d340bf902daa41f9c7432d3b9a935b4e089add86c29aa`.
Review complete; candidate blocked on W63-B1. Next: the W62 owner repairs stop-origin
attribution and adds the deterministic regression, then requests hash-bound review.
