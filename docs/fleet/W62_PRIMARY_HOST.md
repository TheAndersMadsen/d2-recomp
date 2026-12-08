# W62 portable authored primary host owner

2026-10-08 — w62-primary-host. Done within the opt-in authored closure below.
No native gameplay, Apple application activation, media playback, arbitrary
cooperative closure, or production resource transfer is claimed.

Read FLEET.md, fleet/README.md, W61_PRIMARY_HOST_INTEGRATION.md, W60's report
and outbox, PRODUCT_RUNTIME_STARTUP.md and PRODUCT_CLEANUP_CONTRACT.md.
W31/W32's historical cleanup suggestions do not replace the current composition.
Existing production dependencies are unchanged. Root alone commits and owns
build registration/aggregate checks. No git writes, nested agents, schedules,
boots, shared archive builds, exports or Apple game activation were performed.

## Implementation and admitted closure

`platform/host/game_primary_host.c/.h` implement the six requested functions:
prepare, start, stop, poll, abort_unstarted and destroy. All control operations
belong to one creator thread. An opaque owner exposes neither its runtime nor
its Apple session, and offers no producer/media installation hook.

Admission is narrower than trusting caller certificates: the sole target must
match the actual built-in authored function and its exported certificate. Its
entry is 0x401000; the PE must have exactly one named KERNEL32.dll!ExitProcess
import at D2R_PE_THUNK_BASE, no TLS directory, and exactly two arguments.
Only the exported matching stdcall contract is accepted. Borrowed/legacy guest
sessions, extra targets/contracts/certificates, external input backends, registry
persistence callbacks and unknown modes are refused before consuming resources.
After validation the runtime receives internal immutable target/contract/
certificate storage, not the caller's mutable arrays.

The three modes are deliberately small: return the second argument; call the
existing cooperative ExitProcess shim with that value and return normally; or
poll the shared atomic stop state until stopped and return normally. The latter
has no native wait. The ExitProcess shim publishes into the bound owned session
and returns; its legacy process-exit branch is unreachable under this binding.
No child creation, native callback, USER32 guest call, media call, resolver,
nonlocal exit or new producer is reachable. The ordinary return updates guest
EAX/EIP/ESP using the primary adapter's valid stack. The certificate is authored
alongside this compiled body, not manufactured for an arbitrary target address.

The runtime requires a nonempty import-contract list even for a hypothetical
import-free closure. This implementation uses a real authored ExitProcess import
and exercises it; it does not inject a fake contract or bypass runtime validation.
Supporting a genuinely import-free spec remains a runtime-owner API question.

Prepare allocates the host owner before acquiring raw arena/image handles.
Pre-acquisition refusal leaves both untouched. Once acquired, both caller handles
are cleared and every failure returns a retained owner. USER32 host and Apple
session are created before runtime prepare, primary before adoption. Failed runtime
prepare retains any acquired runtime. Preparation never starts a guest.

Start is one attempt. A failed pthread creation requires abort; a rejected repeated
start never changes a running worker into the abort path. The run callback invokes
the existing primary adapter and publishes only a completion notification plus
atomic stop-origin bookkeeping. It does not release resources. Stop invokes the
runtime-session bridge first. The concrete wake policy for this closure is shared
stop publication to the polling body plus the bridge's Apple lifecycle wake;
there is no generic callback claiming to wake arbitrary native services.

Poll pumps a freshly borrowed Apple session on every pending tick, including
background ticks, forwards lifecycle stop and handles natural return by requesting
stop once. It waits for the return notification before allowing composition
completion, preventing a return racing the tick from skipping stop/wake policy.
The notification is not a join witness: composition still performs the actual
pthread join, child barrier, producer fence, output/input cleanup, media stage,
Apple destruction and runtime retirement. The closed producer/media stages can
return READY because no admitted configuration/body can install them.

The resource hook independently checks RETIRED through its retained runtime
borrow, copies primary result/EAX and the first-wins guest stop code once, then
releases resources. EAX is valid only for RETURNED; SETUP_FAILED and STOPPED are
separate results. A flag distinguishes synthesized natural-completion zero from
a previously published stop, including a guest-published zero. Stop inspection
in the worker is atomic origin bookkeeping; primary-result extraction occurs
only after the real join and retirement. Cleanup status advances independently
of the latched result snapshot, which is also copied out before host destruction.

USER32 survives until input detachment and backend retirement. Its destruction
precedes transfer of the sole arena handle to the primary. Successful transfer
is latched; image is then only a disabled alias. The existing checked primary
release handles healthy regions, a region operation turning terminal, terminal
whole-arena destruction, and repeated destroy failure. No live primary ledger is
bypassed. Only READY clears image and destroys primary. Runtime destruction then
disposes the owned guest session and releases the token. A resource retry obtains
no Apple-session pointer once that session is gone, and never rereads the destroyed
primary. Runtime-destroy retries retain the already saved result and guest/token.

Abort permanently forbids start. After adoption it uses the existing abort API.
Before adoption, proven no entry permits quiesce, empty producer/media stages,
unstarted Apple cleanup, retirement, checked resource cleanup and runtime destroy.
If primary was never acquired, the owner uses checked arena destruction directly.
Successful stages latch. Destroy refuses incomplete owners; negative poll/abort
statuses retain ownership and dependencies.

## Executed verification

`tests/astra_wave62/primary_host_test.c` calls the new production functions;
it does not recreate a test-local teardown composition. Link wrappers inject
failures and observe ordering; all successful joins and releases call the real
implementations. There are 31 normally returning scenarios per compiler lane:

- Natural return/EAX, cooperative ExitProcess with 73 and zero, explicit stop
  91 then 92, and lifecycle stop observed by polling. Later host stop 99 cannot
  overwrite either guest exit value. Repeated start and started-abort are refused.
- Actual join after completion notification, injected native join error/retry,
  and a TLS destructor held until real join begins, followed by a 30 ms tail.
  Primary result reads, arena transfer, metadata release and host destruction
  assert actual join and finished TLS cleanup. Wrong-thread controls are refused.
- Stack/TEB/PEB setup failures; actual mprotect mutation/rollback failures at each
  setup region; healthy cleanup failure; region release making the arena terminal.
  Terminal paths skip further region operations and retry whole-arena destruction.
- Host/session creation, runtime validation and acquired runtime setup failures;
  primary creation/adoption failures; pthread-create failure; unstarted abort;
  stop-before-start refusal/abort. None of these unstarted cases enters guest code.
- Two consecutive failed arena destroys before success, Apple destruction retry,
  and two runtime-destroy refusals after arena release. Token-busy preparation
  checks retain ownership until successful discharge; subsequent cases reacquire.
  Snapshot reads and arena transfer occur once. A pump wrapper rejects use of any
  session after its destruction. Attached metadata marker and owned guest session
  are released exactly once; ASan leak detection also covers real loader metadata.
- Five pre-acquisition refusals preserve both owning handles; after correction
  the same resources prepare and clean up successfully.

The recipe creates a unique private frozen closure, generates the authored PE
bytes and their SHA-256 together, and supplies source-manifest identity as the
closure digest. The C fixture loads those exact generated bytes. GCC and Clang
use C11, -Wall -Wextra -Werror; Clang ASan+UBSan enables leak detection and fatal
undefined behavior. Compiles are bounded at 180 seconds, runs at 25 seconds,
fixture watchdog at alarm(20), serial nice 10. The outer recipe has a 650-second
bound. System headers, external SDL/compiler bytes and scheduling are not pinned;
this is not TSan or a cryptographic authenticity assertion.

Exact commands executed from repository root (exit 0):

```sh
nice -n 10 timeout 650 python3 tests/astra_wave62/primary_host_recipe.py > build/w62-primary-host/latest.log 2>&1
nice -n 10 timeout 30 python3 build/w62-primary-host/audit.py > build/w62-primary-host/audit.log
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Actual final fixture summary, repeated in gcc-primary, clang-primary, san-primary:

```text
PASS 31 production host scenarios; actual joins, retained retries, exactly-once release
FROZEN_INPUT_HASHES=OK
LIVE_DRIFT=[]
```

Actual independent evidence audit:

```text
RUN=build/w62-primary-host/verify-btzbnl4d
INPUTS_SHA256=c85184cae0ae4cf8500d340bf902daa41f9c7432d3b9a935b4e089add86c29aa
OUTPUTS_SHA256=1b48ab5201e16fe9d9a7bec906d7fbee60a2f5ea8b55b60f9b43229e69e61072
SCENARIOS={"clang": 31, "gcc": 31, "san": 31}
FROZEN_INPUT_HASHES=OK GENERATED_HASHES=OK OUTPUT_HASHES=OK
LIVE_DRIFT=[]
PASS W62 evidence integrity
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Earlier private runs record two fixture mistakes corrected before final acceptance:
a required destination was NULL, and the TLS-restoration assertion incorrectly
expected an empty baseline TEB. The final fixture supplies never-called destination
callbacks and compares the actual prior CPU/TEB. Later successful runs strengthened
hash pinning and the TLS join witness. Final acceptance applies only to the run above.

## API limits and follow-up ownership

No existing API can prove that a C arena pointer is unique, that the supplied image
belongs to that arena, or that unrelated code has not secretly mutated process-wide
media/dispatch state. These are explicit caller ownership/exclusion contracts,
not claims made by pointer equality, certificates or the empty stage hooks. The
owner's API admits no media configuration; external mutation would violate its
contract. No alias introspection, private-layout casts or forced cleanup bypasses
were added. Identity syntax checking in runtime is not loaded-byte authentication;
the caller must establish that separately (the authored recipe pins its bytes).

Apple resources still offers borrows, not a move operation, so it cannot supply
this owner legally. Apple startup/control integration and its game gate remain
unchanged. W61's terminal child/media retirement blockers, real reachable closure
audit, native-service wake inventory, output fencing, save/pause and presentation
contracts still block real-game use. An arbitrary certified target cannot be
passed to this deliberately closed owner without a new reviewed admission design.
Build registration remains root/build-owner work; no aggregate/shared builds ran.

## Exact implementation hashes

```text
aba43983890ee7d351edd743d191dd1fcd3b76ecdca1533491897e427211cfdb  platform/host/game_primary_host.c
701385837f7f227f66476e731e3a576f94e4b202f8d8120b1d00fc1e5a34488b  platform/host/game_primary_host.h
e4083c25edb2e9212a9df7a5fedbb9d5d7da78b27e9de34301317001e749a0c2  tests/astra_wave62/primary_host_test.c
81633b1de7d9b52bcb9a72d279d5efb54d1ec42345ee31c5537a4296b3bc77a1  tests/astra_wave62/primary_host_recipe.py
```

The four W60/W61 key dependency hashes still match their accepted snapshots:
primary.c acd3d817…, primary.h 940f1449…, runtime.c 257a96a3…,
runtime_session.c a8e19967…. Full hashes are in the frozen inputs manifest.
