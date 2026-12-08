# W62 child terminal ownership settlement

2026-10-08 — `w62-child-terminal-settlement`. Research complete. W61 blocker 1
is reproduced against frozen production sources with a real pthread child.
A private settlement prototype passes the bounded cases below. No production
implementation, runtime integration, native gameplay, or Apple activation is
accepted by this report. Root alone commits. Only the assigned document,
status/outbox and private build lane were written.

## Confirmed failure and lifetime chain

`runtime/src/winshim.c:thread_finish` unbinds its arena TEB, attempts stack/TEB
cleanup, publishes `exited`, and drops the trampoline reference. `exited` is
not a native join: pthread TLS destructors can still be running.
`thread_release_resources` retains `stack_span`, VM/piece entries and/or
`teb_linear`/slot ownership when `thread_unmap` fails twice.

`d2r_thread_group_join_barrier` reserves the entire member list with `joining`,
joins outside the shim lock, clears `native_valid` only after successful join,
and retries resource release. It returns INCOMPLETE if either allocation still
exists. Successful join with failed cleanup is therefore a distinct retained
state. Subsequent barriers correctly avoid double joining, but cannot discharge
a terminal arena. `address_space.c:restore_pages` latches terminal failure when
host protection rollback fails; region mutations subsequently return -2 even
when the injected host error has stopped. False mapping queries are not proof
that allocations disappeared.

Closing a public handle removes the table reference, not group membership.
The group reference keeps a joined child and its allocation authority alive.
`group_end` refuses a nonempty list; `registry_reset` refuses a bound group.
The reproducer checks this group-only reference after closing the handle.

`game_runtime.c:quiesce` requires barrier COMPLETE before ending the group;
`retire` requires quiesce. `game_runtime_session.c:fence` calls this quiesce
before the producer fence. `game_primary.c:take_arena` requires RETIRED and
retired dispatch. Thus waiting until the primary resource-release hook to
settle child allocations cannot work: that hook is beyond the blocked fence.
W60's whole-arena primary release is not itself wrong and must not be loosened.

## Bounded authored reproducer

Private recipe/source: `build/w62-child-terminal-settlement/{recipe.py,repro.c,prototype.inc}`.
Accepted evidence run: `build/w62-child-terminal-settlement/verify-7wxkkxmz/`.
The earlier `verify-65xu8yk7/` is retained exploratory evidence; the final recipe
also seals its experimental diff automatically.

The fixture includes the exact frozen `winshim.c` translation unit for internal
ledger observation and links unmodified `address_space.c`. Its authored
`d2r_thread_entry_hook` waits on a native condition variable and returns 73;
no dispatcher, game bytes, certificate claims, or guest instructions are used.
It records the real child stack/TEB before poisoning memory and performs no
guest-memory access afterward. This proves winshim lifetime behavior only,
not ordinary-return propagation through generated guest bodies.

A separate two-native-page control allocation is protected read-only. The
linker-wrapped host `mprotect` allows the first change, then fails subsequent
changes including rollback. This produces real `D2R_MEM_FAILED` through
production address-space code, rather than assigning a terminal flag or merely
forcing `d2r_mem_unmap` to return an error. Injection is disabled before retries.
The child then returns normally. One injected join error does not call the real
join; the next attempt calls real `pthread_join` and increments the success
counter only after return. The baseline observes a 65536-byte retained stack,
retained TEB, three additional INCOMPLETE barriers, and BUSY group end.

Every executable also has a 10-second alarm. The recipe runs serial nice 10,
60-second compile limits, 15-second run limits, and an outer 480-second bound.
C11 `-O1 -g -Wall -Wextra -Werror`; GCC 16.1.1, Clang 22.1.8, and Clang
ASan+UBSan with halt-on-error/leak detection. Six compilations and twelve case
runs pass. Healthy controls actually destroy their arenas. Terminal baseline
intentionally retains reachable group/arena state until process exit; sanitizer
silence there is NOT leak-free teardown. Prototype terminal cases perform
checked teardown and an exactly-once receipt-release assertion.

## Proposed API and settlement transaction

Proposed new host-only API in `runtime/include/d2r/winshim.h`, implemented in
`runtime/src/winshim.c` (neither changed this round):

```c
int d2r_thread_group_settle_terminal(uint64_t owner, d2r_memory *arena);
```

The arena argument is an identity/lifetime borrow, not a new owning handle.
The caller must be the serialized host group controller and must retain its
existing unique whole-arena destruction owner, including on every subsequent
failure. Same-pointer identity and the group token do not prove unique arena
ownership. Follow the existing address-space requirement to externally
serialize attach/detach/destroy; the shim lock alone does not serialize arena
owners. Do not call settlement from a guest import or worker exit.

Use the existing group status values with a deliberately narrow contract:
COMPLETE means this settlement operation finished or had no remaining records;
it does not mean the group barrier, runtime, producers, or arena teardown are
complete. A distinct settlement enum would also be reasonable when making the
public API; never treat this result as resource READY.

The exact private implementation is `prototype.inc`. The final run contains
`private-winshim.diff`, an append-only unified diff against its frozen winshim
source. The fixture includes exactly those additions under `W62_PROTOTYPE`.
The diff includes test-only allocation-failure and release-count hooks and a
static function; it is experimental code, not a production-ready patch.

Transaction, entirely under the shim lock except later existing joins:

1. Validate current nonzero generation, exact group arena, arena backend and
   terminal status. Require closed admission. Validate every retained member:
   `exited`, no `joining` reservation, and `native_valid == 0`. A real launched
   child reaches that last state only through successful native join. An
   admitted native-launch failure is a cleanup-only member and legitimately
   has no native thread to join. Do not use `exited` alone or call joins here.
2. Count members with residual stack/TEB records; check allocation-size overflow.
   Allocate one receipt containing an intrusive `d2r_mem_owner`, generation,
   count and copied child ID/stack base/span/TEB extents. Allocation failure
   leaves every member, reference, mapping and global registry entry unchanged.
   Fill the complete receipt before any ownership mutation.
3. Attach the receipt to this terminal arena using `d2r_mem_attach_owner` before
   clearing the old records. Attachment has no failing return in today's API;
   all remaining transition steps are allocation-free. Physical mappings remain
   owned by the arena reservation, and their copied obligation survives in the
   attached receipt until successful whole-arena destruction.
4. Remove only each child's exact VM/piece records with
   `pieces_release_region`/`vm_remove`, release only its TEB slot, clear its
   allocation fields and arena borrow. Do not globally reset VM tables or
   silently forget mappings. Slot release is bookkeeping, not a claim of host
   unmap; this terminal arena cannot admit successful new mappings, and another
   arena may safely reuse the same linear TEB address after normal ownership
   sequencing. The receipt callback must never later touch those reused slots.
5. Leave `grouped`, `group_next`, `refs`, handle slots, exit code and group owner
   untouched. Retry the existing join barrier: it sees already-joined members
   with no per-region obligations and performs its normal list detachment and
   group unrefs. Only then call group end. A surviving handle is still valid
   until close/reset and cannot replay old stack/TEB unmaps.
6. Receipt release runs only after successful whole-arena munmap. It frees host
   metadata only, dereferencing neither arena nor child/VM registries. Failed
   `d2r_mem_destroy` keeps the receipt and all attached owners for retry. Do not
   call detach on failure, drop the external arena handle, or double-release
   attached image metadata after eventual success.

The function can settle child allocation obligations before primary retirement
because it neither destroys memory nor transfers the whole-arena handle.
Primary/producer/media borrowers remain subject to their own later fences.
This breaks the ownership-order cycle without claiming those fences are done.

## Production integration scope and failure policy

Production work should own winshim `.c/.h`, focused tests/recipe, and a separately
reviewed `platform/host/game_runtime.c/.h` bridge. No address-space implementation
change is needed by this prototype: existing owner attachment/destroy ordering
is sufficient under its serialization contract.

Keep terminal settlement opt-in for the first implementation. A proposed
`d2r_game_runtime_enable_terminal_child_settlement(runtime)` is creator-thread
only, before adoption/entry, with an explicit retained whole-arena-owner lifetime
contract; default remains disabled. The flag conveys host policy, not evidence
of completed joins. In quiesce, only after the actual barrier returns INCOMPLETE
and the bound memory is terminal, call the narrow settlement operation. On its
success retry the real barrier and end as usual. Set `children_joined` only on
that barrier's COMPLETE, never directly from settlement. Expose a separate
ledger observation that child allocation obligations were transferred; it must
not be called arena/resource cleanup. If a different public bridge is chosen,
it still must run before the composition's blocked fence, not in its later
resource hook. Do not expose or forge runtime's private group token externally.

Failures and retries:

- Invalid/stale token, wrong/null arena, flat or healthy arena: INVALID with no
  mutation. Healthy transient unmap failure stays on the ordinary retry path.
- Open admission, running/suspended child, pending TLS cleanup with join still
  owned, or unsuccessful native join: BUSY with no mutation. Wake/resume policy
  and join errors remain the real controller's responsibility. Deadline expiry
  retains state; it never authorizes cancellation or freeing.
- Receipt allocation/size failure: INCOMPLETE, fully retained, retryable. Prefer
  all-member preflight before mutation so a later unsafe child cannot leave a
  partially settled group.
- Successful settlement may be repeated before barrier/end without duplicate
  attachment. After group end the old token is INVALID. Partial native-join
  success still retains the whole group until remaining joins succeed.
- Later producer/media failure or arena-destroy failure retains the host's arena,
  receipt, runtime/token and remaining owners as their existing contracts demand.
  Child settlement cannot turn any such failure into READY. Actual final arena
  destruction still requires all primary/child/producer joins, borrowed TEB/CPU/
  dispatch/raw pointers cleared, retirement, and unique whole-arena authority.

## Executed versus required tests

Executed for every compiler lane, baseline and prototype: healthy child control;
real rollback-induced terminal state; join-error retention then successful real
join; three no-double-join retries. Baseline also closes the public handle and
checks group-only retention/reset refusal. Prototype additionally checks healthy,
null/wrong arena identity (NULL), stale generation, open admission, running child,
and failed-join refusals; allocation failure preserves stack/TEB records; repeated
settlement; normal barrier/group end; surviving handle cleanup via registry reset;
and arena-destroy failure followed by one receipt release on success.

Required before accepting production integration, NOT claimed by this run:

- Deterministically delayed native TLS destructor plus concurrent barrier/close/
  settlement, self-call rejection, and group generation races. Join must finish
  before settlement; no shim/runtime locks may span a blocking join.
- Multiple members with mixed joined/join-error/running states; all-member atomic
  refusal; closed handles and >32 reused handle slots; admitted pthread-create
  failure with rollback-only membership; suspended child wake/cancel policy.
- Stack-only, TEB-only, partially released, zero-residual and mixed healthy/
  terminal member ledgers; healthy transient cleanup retry; wrong non-NULL arena
  and flat arena; preservation of unrelated VM/piece entries and TEB slots.
- Allocation OOM/overflow, duplicate settlement, repeated munmap failure, exact
  copied extent audit, multiple attached loader/receipt owners, callback order
  independence, and no later callbacks touching reused global registries.
- Exercise the actual runtime/session/primary bridge, enabled and disabled:
  terminal quiesce recovery, producer/media failure after child settlement,
  token held through failed destruction, exclusive primary take_arena only after
  retirement, result retention and exactly-once final owner destruction.
- Retain existing thread lifetime/membership/cooperative-stop regressions. Native
  Darwin/16KiB validation is separate; this run is aarch64 Linux with native host
  mmap/protection and no device/application activation.

## Verification and provenance

Run from repository root (serial, private output only):

```sh
nice -n 10 timeout 480 python3 build/w62-child-terminal-settlement/recipe.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Actual final-run output excerpts (exit 0; the full 12-case log is
`build/w62-child-terminal-settlement/verification-final.log`):

```text
RUN=build/w62-child-terminal-settlement/verify-7wxkkxmz
INPUTS_SHA256=36976cdb03282690fa8a1f0b0da89e969273c9601402beb2c5aa2a1c94e7453d
REPRO terminal: join_attempts=2 actual_joins=1 stack_span=65536 TEB=retained barrier=INCOMPLETE retries=3 end=BUSY
PASS blocker reproduced: group-only authority retained at process exit (no successful teardown claim)
PASS private settlement: refusals + allocation retry; group refs drained; surviving handle reset; destroy failure retained receipt; success released once
LIVE_DRIFT=[]
FAILED=[]
OUTPUTS_SHA256=62d05dd89b946196b956724e444bb0d47af8f9049e060ad310b685e343849e7c
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`inputs.json` pins frozen compiled sources, all runtime public headers, reviewed
host implementations, guidance and authored fixture/recipe/prototype.
`outputs.json` pins executables, exact command JSONs, compiler versions, logs,
result codes, drift observation and experimental diff. System compiler/library/
header bytes are not frozen. Each rerun creates a unique directory.
Key frozen inputs:

```text
34b49057992025346f0d8fa96ce67eb6822321a2a75322f89051c4d34a3f22f5 runtime/src/winshim.c
839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8 runtime/src/address_space.c
4148a1327c551189beeafd1930b1d13515de26f08f39c886ac8ae8ecffe41b66 runtime/include/d2r/winshim.h
183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b runtime/include/d2r/address_space.h
257a96a3526ca9f03e223b4d3fcccc5593020015c48fd878d60dad56e5df846d platform/host/game_runtime.c
acd3d817b592b9e88f412ce20aaa2a3bfc864c6a96fd889a77b7fd311074982e platform/host/game_primary.c
```

No applicable AGENTS.md was found for these paths. No git writes, nested agents,
schedules, game binaries, boots, shared archive rebuilds, broad exports or
aggregate build were used. The explicitly bounded research task supersedes
FLEET's aggregate-build default. Pre-existing shared-worktree changes were left
alone. Evidence applies to frozen sources; the recipe reported no live drift.
