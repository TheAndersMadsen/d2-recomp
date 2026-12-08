# W65 independent primary stop-origin review

2026-10-08 — w65-primary-origin-review

**ACCEPTED for the exact W64 candidate hashes below, within closed authored-only
admission and serialized creator controls. W63-B1 is resolved.** No actionable
blocker was found in this review. This is review acceptance of uncommitted bytes;
no commit or integration was performed.

Read docs/FLEET.md, docs/fleet/README.md (the requested fleet/README.md),
W62_PRIMARY_HOST.md, W63_PRIMARY_HOST_REVIEW.md and W64_PRIMARY_STOP_ORIGIN_FIX.md.
Reviewed production host C/header, the complete fixture/recipe, and the relevant
CPU publication, primary adapter, runtime/session composition, Apple session and
native session paths. No applicable AGENTS.md was found. W64 changes against
retained W63 production are confined to owner-origin bookkeeping and the header
comment; the frozen dependency manifest matches W64's recorded manifest exactly.

Only this report, own status/outbox and build/w65-primary-origin-review were
written. Production and tests were read only. No git writes, nested agents,
schedules, boots, shared archive or aggregate builds. The task's explicit
no-aggregate scope supersedes the generic fleet aggregate check instruction.

## Stop-origin proof

The admission check requires the actual built-in authored function, its exported
certificate identity, fixed entry, two arguments selecting modes 0–2, exactly one
matching stdcall ExitProcess contract/thunk, and no TLS. External guest sessions,
input backend and registry callbacks are refused. Internal immutable target,
contract and certificate storage replaces caller arrays; runtime/primary copy
arguments. The body can return, call cooperative ExitProcess and return, or poll
the shared stop word. It cannot create another guest publisher, child, media
producer, native service wait or asynchronous callback.

The guest session binds ExitProcess to cooperative publication. Its packed atomic
word stores both stop presence and the first code in one release CAS from zero;
code zero still has the stop bit set. Later requests leave that word unchanged.
`d2r_guest_request_stop` reports a bound session, not CAS victory, and the composition
bridge reports Apple stop acceptance. Neither return value alone proves origin.

The worker finishes the primary adapter before sampling the guest stop word into
`stop_at_return`, then publishes `returned` with release semantics. Poll acquires
that notification before reading the sample. Consequently a guest-body publication
precedes its own sample; after this sample the closed guest has no further stop
publisher. The remaining guest-stop publications come from the creator. Both
explicit stop and lifecycle forwarding now sample the actual atomic word after
the bridge call and monotonically latch `owner_stop` when a publication exists.
They preserve any prior stop, regardless of which request won or which code won.

Creator controls check pthread identity and reject reentry with `driving`.
Under the required serialization, a creator publication before notification-time
synthesis has completed its latch before that synthesis can execute. Thus a
false worker sample plus a false owner latch excludes every prior guest-stop
publication admitted by this owner. Before the first notification, composition
poll cannot run, so its additional lifecycle forwarding/cleanup cannot introduce
an unrecorded earlier publication. The notification path still has a prepared
runtime, guest and unjoined session, so its accepted bridge publishes zero when
no earlier publication exists. A lifecycle flag alone is not a guest-stop
publication; attribution concerns the latter.

For W63's exact schedule, the worker reads no stop and waits before returning from
the wrapped read. The creator forwards lifecycle zero while notification remains
absent and now latches the real published word. The worker later publishes its
stale false sample, but `owner_stop` excludes synthesis. The explicit-code-19
paired schedule also preserves its first code and reports no synthesis. The
latch does not distinguish which earlier publisher won; that distinction is not
part of this result contract.

## Join, immutable snapshot and retained retry checks

`notified` assigns synthesis attribution once. Subsequent forwarding can change
only the internal owner latch, not that result field. Return notification is not
a join witness: the native session waits for done and successfully calls real
pthread_join before Apple completion runs its producer/child fence and input
cleanup. The composition then releases media, destroys Apple session, retires
runtime and invokes resource release. A native join failure retains the owner.
The host resource hook independently requires RETIRED before reading primary
status/EAX and guest code into its one-time snapshot.

The fixture's native TLS destructor waits until actual join begins, then remains
active for a 30 ms tail. Result reads, input destruction, arena transfer and
metadata release assert the successful real join and appropriate teardown
ordering. Both new gated schedules forbid joining or releasing while the worker
notification is withheld. This supports actual join ordering, not an unconditional
bounded-join promise.

The checked primary ledger handles healthy and terminal arena failures; transfer
is latched once and retries never bypass the live ledger. Snapshot payload stays
valid after resource release; runtime-destroy retries retain guest/token and do
not reread destroyed primary state. Fresh session borrowing avoids pumping an
already destroyed Apple session. Completion/destroy return the saved result while
cleanup status advances independently. The new lifecycle-origin retry scenario
compares whole result snapshots across two runtime-destroy failures, and all
three added scenarios require one result read, one transfer and one real join.
Existing scenarios retain guest-zero, natural synthesis, first-wins codes,
setup failures, native join error and healthy/terminal cleanup retry coverage.

## Independent execution and negative control

The private baseline driver changes only repository-root resolution and the
output parent of the candidate recipe. It freezes candidate sources/headers
before compiling and runs all 34 scenarios serially in GCC, Clang and Clang
ASan+UBSan. No production file or fixture is patched in place.

A second private closure uses the retained W63 independent fixture from
build/w63-primary-host-review/extra-ufor2va0/source. Its hash is checked against
the retained input manifest. It keeps the original real-read gate and changes
the old defect-confirming assertion to require repaired origin zero. The original
31-scenario main is not executed again in this control. The four historical
probes run in each of the three lanes: lifecycle-first interleaving, paired
explicit stop, caller-configuration lifetime, and preadoption session/runtime
retry. This is a rerun of the old review's schedule in addition to the candidate's
34-scenario matrix, not a new timing-dependent sleep test.

The negative control starts from the new frozen candidate fixture and replaces
only host C with retained W63 bytes of SHA-256
`aba43983890ee7d351edd743d191dd1fcd3b76ecdca1533491897e427211cfdb`.
GCC compilation succeeds; execution fails at the new lifecycle-origin assertion
with SIGABRT (-6), as required. Core dumps are disabled. The driver accepts only
that signal plus that assertion message, not any arbitrary failing process.
The negative executable's failure is expected evidence that the new regression
detects W63-B1; all positive executables exit zero.

Commands executed from repository root (all drivers exited zero):

```sh
nice -n 10 timeout 650 python3 build/w65-primary-origin-review/verify.py > build/w65-primary-origin-review/latest.log 2>&1
nice -n 10 timeout 850 python3 build/w65-primary-origin-review/check_controls.py > build/w65-primary-origin-review/controls.log 2>&1
nice -n 10 timeout 30 python3 build/w65-primary-origin-review/audit.py > build/w65-primary-origin-review/audit.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w65-primary-origin-review/repo-guard.log 2>&1
```

Compiles use C11 -Wall -Wextra -Werror, with individual 180-second bounds;
executions have 25-second bounds and the fixture has alarm(20). Everything is
serial nice 10. Sanitizers enable leak detection and fatal UB. Frozen inputs,
generated authored PE/header, commands, full logs and output hashes are retained.
System headers, compiler/SDL binaries and scheduling are not pinned. This is
selected deterministic interleaving coverage, not TSan or exhaustive race proof.

Decisive output in all three positive lanes:

```text
ORIGIN explicit=0 synthesized_stop=0 expected=0
ORIGIN explicit=1 synthesized_stop=0 expected=0
ORIGIN explicit=0 synthesized_stop=0 expected=0
PASS 34 production host scenarios; actual joins, retained retries, exactly-once release
```

Historical control output in each lane:

```text
ORIGIN explicit=0 synthesized_stop=0 expected=0
PASS independent stop-origin interleaving
ORIGIN explicit=1 synthesized_stop=0 expected=0
PASS independent stop-origin interleaving
PASS independent caller configuration lifetime
PASS independent preadoption session/runtime retries
PASS 4 historical independent probes: repaired lifecycle origin, explicit origin, configuration lifetime, preadoption retries
```

Negative-control driver output:

```text
PASS negative control: unchanged W63 host fails new lifecycle-origin assertion (SIGABRT); core disabled
```

Independent audit output, including exact accepted hashes:

```text
RUN=build/w65-primary-origin-review/verify-tcqfok_s
INPUTS_SHA256=40dcfc27af902f3adcf7eb9c92d74d20166479b72f5c61dfbceac93d355645b0
OUTPUTS_SHA256=7ad61f81cbd7a85a8bef98d35be3b8608cc558a7570ee8686d2882d1fb45091d
SCENARIOS={"clang": 34, "gcc": 34, "san": 34}
FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK
RUN=build/w65-primary-origin-review/historical-cq3y5p2y
INPUTS_SHA256=012801c72192f118f7632620315ba746365fbb5c4f495b446a0300884c34901f
OUTPUTS_SHA256=cb10c30255904d461b60eaa63920a17055f5e6b85db15024acaa7d7eccdf16bb
HISTORICAL_PROBES={"clang":4,"gcc":4,"san":4}
FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK
RUN=build/w65-primary-origin-review/negative-qnkofjau
INPUTS_SHA256=3cf349cf2a71d8e4cf810633e7eac8ee342dc7aab8e55b5e774af8bef93a45f2
OUTPUTS_SHA256=4d1238d37395ff2cbddff5fa8af4cd9d25a13b896811922c8f311c99fc1c5e3a
NEGATIVE_CONTROL=expected lifecycle-origin assertion; only old host C substituted
FROZEN_INPUT_HASHES=OK OUTPUT_HASHES=OK
LIVE_DRIFT=[]
REVIEW_DOCUMENT_DRIFT=[]
adc1084c6eafd33da1ea30c7ac6704d2abfc6e4133e6c96667826955e51fc713  platform/host/game_primary_host.c
0f4fe92cb102a15b600d5f1121885d4a92cd1a8f95e0a26bb4289a14e02f0048  platform/host/game_primary_host.h
ae6af12af74af2ea4f87ecbdc3f840d9ff0c66b4cf424890781a9b927fe80c2f  tests/astra_wave62/primary_host_test.c
9c4d15f2ce19429b2781d168e06a5f387bc79c4a9c9a04d6789d02860d109931  tests/astra_wave62/primary_host_recipe.py
PASS W65 evidence integrity; W63-B1 repaired within authored-only admission
```

The audit verifies frozen source/header and output hashes, generated PE/header
identity, scenario counts, driver hashes, review-document snapshots and live
drift. It checks that the historical closure changes only the fixture and the
negative closure changes only host C relative to the candidate source manifest.
All dependency hashes are retained in the baseline inputs.json identified above.

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Acceptance boundary and next step

This acceptance covers reusable primary-host lifecycle plumbing with its closed
authored fixture. It does not establish a general game launcher, actual gameplay,
arbitrary certified closure, native-service cancellation, child/media settlement
for a real closure, presentation/save behavior, or Apple application activation.
The caller's unique arena authority, image attachment and exclusion of external
global mutation remain contracts that C pointers cannot prove. Expanding the
publisher set requires a new publication/origin proof.

Apple's checked arena ownership move API is separately accepted in `119e6cc`
and is not yet integrated into this primary host. This review neither reopens
that acceptance nor treats borrowed Apple memory/image fields as owning inputs.
Host/Apple integration remains separate work.

FILES: this report, docs/fleet/status/w65-primary-origin-review.md,
docs/fleet/outbox/w65-primary-origin-review.md and private build evidence only.
VERIFY: exact commands and actual output above.
STATUS: done; W63-B1 resolved and exact candidate accepted within stated scope.
PROPOSALS: no production changes required for this repair.
NEXT: root may accept/commit the reviewed W64 bytes after checking hashes;
keep subsequent Apple ownership integration and real-closure acceptance separate.
