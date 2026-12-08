# W56 independent primary adapter review

2026-10-08 — w56-primary-review

**REJECT W55 for runtime-session integration pending terminal-arena cleanup
repair. ACCEPT the inspected ordinary-outcome implementation and its focused
authored evidence only.** Terminal retention is memory-safe fail-closed behavior
at the reviewed release boundary, but is a blocking lifecycle defect, not an
accepted bounded limitation. No arbitrary guest body, game activation, native
playback or nonlocal unwind is certified.

Reviewed HEAD: `87a8441008ece10173a9b8465504a7dcc8048625`. Read FLEET.md,
fleet/README.md, W55_PRIMARY_ADAPTER.md, W54_COOPERATIVE_STOP_REVIEW.md, both
adapter files, the complete W55 fixture/recipe, and relevant address-space,
dispatch, runtime, runtime-session, Apple and game-session implementation.
Production/tests remained read-only. No boot, aggregate build, git write,
schedule or nested agent. Root retains the unchanged recipe rerun obligation.

## Blocking finding: terminal arena has no legal release transition

`platform/host/game_primary.c:88` returns FAILED whenever the arena is terminal;
lines 98–102 refuse destruction until state 3. A real unmap host-protection
failure followed by a rollback failure sets terminal state in
`runtime/src/address_space.c:343–356`. Restoring host service does not repair it:
all future region operations fail until whole-arena destruction. This can occur
during the adapter's own cleanup, after successful guest return, actual native
join and runtime retirement; it does not require arbitrary guest behavior.

The documented resource hook releases the adapter before destroying its arena.
Consequently it cannot reach whole-arena destruction in this case. Calling arena
destruction first without a new ownership protocol would violate the adapter
lifetime contract and leave its next release dereferencing a freed arena.
Destroying the adapter is also refused. This is retained, still-reachable
ownership, not an immediate use-after-free; silently dropping the owner would
turn it into a leak and is not an acceptable workaround.

The integration consequence is source-established: runtime-session `cleanup`
does not destroy the runtime until `release_resources` returns READY. Runtime
destruction is what frees an owned guest session and clears the process token.
Thus this path indefinitely retains the adapter, arena/attached image metadata,
runtime/composition, owned session (or external borrowed-session obligation),
and process token. A fixed maximum reservation is not a bounded recovery policy:
there is no permitted completion transition or agreed process-fatal policy.
Existing retryable whole-arena `munmap` failure is different: that failure
retains a valid cleanup handle and can succeed on the next call.

Private authored witness: after real setup-worker join and runtime retirement,
fail exactly two real-address-space `mprotect` calls (initial unmap and rollback).
First release returns FAILED with `d2r_mem_failed` true. Three retries remain
FAILED and three adapter destroys are refused; only one stack unmap attempt
occurs, and no TEB/PEB unmap or guest-session free occurs. GCC, Clang and
ASan/UBSan reproduce this. The witness exits its isolated process with retained
ownership intentionally: it is not evidence of leak-free terminal cleanup.

W55's proposed checked whole-arena destruction witness is directionally sound,
but proposal text is not a working ownership transition. Required repair:
provide an owner-controlled terminal cleanup operation/protocol, after proven
joins and runtime retirement, that can perform checked arena destruction and
invalidate every affected borrow/region ledger only on success. Failed arena
destruction must preserve retry handles; successful destruction must not be
followed by an arena dereference. Do not accept a caller-supplied boolean as
proof. Test the actual host rollback failure, failed/successful destruction
retries, exactly-once ownership discharge, session lifetime and subsequent
runtime preparation. Cover terminal setup as well as terminal release. This
requires explicit address-space/runtime/adapter ownership coordination.

## Ordinary-path assessment

- **Owned/borrowed lifetime:** create borrows a PREPARED runtime, its existing
  guest session and dispatch arena, and copies entry/arguments. Owner checks
  follow runtime inspection. No second session/stop owner is created. CPU bind
  borrows; normal cleanup unbinds before return. Owned session destruction occurs
  after checked resources; borrowed-session mode proves it survives composition
  teardown and is freed explicitly by its original owner. These are contractual
  lifetimes, not reference counting.
- **Partial setup:** all three full fixed ranges are checked free before maps;
  same-protection idempotent map cannot adopt foreign pages. Each successful map
  sets its bit; failure of map 1/2/3 or TEB pointer acquisition skips CPU/TEB
  installation. Retry clears only successfully unmapped bits. Eighteen setup
  cases cover ordinary success, stop-before-entry, map/pointer refusals, each
  foreign range and every acquired region's cleanup failure. External mapping
  serialization remains required; checking free does not provide locking.
- **CPU/current CPU/TLS:** setup mirrors existing stack/TEB/PEB initialization.
  `d2r_call_guest_ex` saves/restores ESP and current CPU on ordinary dispatch
  completion; early STOPPED leaves that context untouched. Adapter saves/restores
  TEB, unbinds its local CPU and clears it. Setup fixtures use a non-NULL outer
  current CPU plus prior TEB and assert both restored; composed fixture checks
  NULL current CPU and its prior TEB. No claim covers cancellation, pthread_exit,
  longjmp or escaping traps.
- **Stop inside nested callback:** entered gate is published within the callback
  while primary/import/callback remain on stack. Owner publishes stop only after
  that gate. Callback returns ordinarily, import checks its explicit outcome,
  and primary checks STOPPED with unchanged EAX. The fixture executes a real
  authored PE thunk and cooperative `authored.dll!Spawn`; its callback directly
  invokes the native CreateThread primitive. This does not certify the baseline
  kernel32 import or any lifted function. Setup success verifies copied argument
  55 and full-width EAX `0xfedcba98`; STOPPED/setup failure preserve caller EAX.
- **Actual joins:** adapter state 2 and runtime RETIRED are not join witnesses.
  Header correctly requires external proof. Game-session calls `pthread_join`
  before setting joined; Apple invokes completion fence afterward. Composition
  then closes/joins the child group, fences producers, joins output during close,
  releases media, destroys Apple session, retires runtime and calls resources.
  Fixture wrappers count only successful real joins; primary/child join failure
  tests retain the appropriate earlier stage. Child TLS tail alone is not used
  as permission to free: the real join still follows it. Setup-only cases also
  call real pthread_join before release.
- **Retained ordinary retries:** blocked child and suspended resume/close paths,
  producer PENDING/FAILED/invalid status, media PENDING/FAILED, region unmap and
  whole-arena destroy failure preserve dependencies. Successful stages latch.
  Producer/output joins bypass the join wrapper but call the real pthread_join
  and assert success. The W55 prose overstates media invalid-status coverage:
  code sets media statuses 0, -2 and 1, not 77; invalid producer status is tested.
  Shared status normalization is source-inspected, not independent media-invalid
  execution evidence.

The callback signature and existing composition hook ordering are suitable for
this adapter once terminal cleanup is repaired. Direct callback return is the
adapter enum, not guest EAX; an integration needing EAX must read it after join
and before release/destroy. The header's release comment should clarify that
“session destruction” means Apple session, since the shared guest session must
remain alive. No build registration or start wiring should precede the repair
and a separate exact reachable guest/import/callback/blocking-service audit.

## Frozen evidence and commands

W55 evidence directory: `build/w55-primary-adapter/verify-vdpoafrv/`.
Its 131-input manifest hashes both live and frozen repository bytes identically:

```text
INPUTS_SHA256=b73a7913a401dc9829bbf2a6ab57f3d4ecfca970d8611d7d595e3c02b83748e3
FROZEN_INPUTS=131 LIVE_DRIFT=[]
W55_OUTPUT_HASH_MISMATCHES=[]
```

Original recorded logs contain 22 scenario passes in each GCC/Clang/sanitizer
lane. Output-manifest hashes were independently checked. The recipe builds
relative source/include inputs with the frozen tree as cwd; repository headers
are included in the manifest. System headers, compiler executables, pkg-config
and SDL library bytes are not frozen. Certificates remain trusted declarations;
this build closure is not automatic reachable-guest certification.

Private command, exit 0:

```sh
nice -n 10 python3 build/w56-primary-review/verify.py > build/w56-primary-review/latest.log 2>&1
cat build/w56-primary-review/latest.log
```

Actual output:

```text
FROZEN_INPUTS=131 LIVE_DRIFT=[]
gcc: CONFIRMED terminal rollback: actual join/retire; repeated release FAILED; adapter destroy refused; no ordinary retry progress
clang: CONFIRMED terminal rollback: actual join/retire; repeated release FAILED; adapter destroy refused; no ordinary retry progress
san: CONFIRMED terminal rollback: actual join/retire; repeated release FAILED; adapter destroy refused; no ordinary retry progress
PASS private terminal defect witness (intentional retained ownership at process exit)
```

The private derivative executes all 22 ordinary scenarios before its additional
terminal scenario. It uses the W55 frozen production closure, stored compiler
arguments plus the mprotect wrapper, C11/Wall/Wextra/Werror, sequential nice-10
builds, 180-second compile and 25-second run limits and the fixture's alarm.
ASan/UBSan instrumentation runs, but `_Exit` deliberately bypasses final leak
checking in this defect witness. No TSan/exhaustive concurrency claim.

`nice -n 10 python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Exact reviewed SHA-256 values:

```text
1677b58e6f7655bfbdd801f43a24fb96b347c5acb457912df04d92780f2a7d6e  platform/host/game_primary.c
5856eba2b5c9a927e260148c947314fa075bf0114273ef442948bd3cf6f50d5c  platform/host/game_primary.h
ef5165aacd31928e426bb74f5ce2c3c5e713e1325a50e8820d95300f5ca4e3f6  tests/astra_wave55/primary_adapter_test.c
f396a82b6984faf86ae8e40a012836c9c3ad4a61b14cf8a48fec5dbb4653ae82  tests/astra_wave55/recipe.py
f252c124ca274f5076811163b61f628ec8730407893dea2f6276221d7ba7f284  docs/fleet/W55_PRIMARY_ADAPTER.md
e4ba3420da3f76e006f69cf0303848537c00309ec42f96907fb895d2928136e2  build/w56-primary-review/terminal_probe.c
c2d015bd9ded6c2de733403a3c8b4154762dd37d65df8528c75a833dbed4191b  build/w56-primary-review/verify.py
```

Smallest next step: implement and independently verify the terminal ownership
transition with authored inputs; then revisit the existing callback integration.
Root should separately rerun `nice -n 10 python3 tests/astra_wave55/recipe.py`.
