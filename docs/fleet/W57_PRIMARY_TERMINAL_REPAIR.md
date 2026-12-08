# W57 primary terminal arena repair

2026-10-08 — w57-primary-terminal-repair

Implementation complete for independent review; primary integration/activation
remains disabled. Addresses W56's terminal ownership dead end without changing
address-space, runtime or runtime-session sources. No boot, aggregate build,
git write, schedule or nested agent. Other owners' Excel/Bink changes preserved.

## Minimal production change

`game_primary.c` adds one ownership bit and
`d2r_game_primary_take_arena(primary, &arena_owner)`. This owner-thread operation
requires an unreleased, non-running adapter, RETIRED runtime, no dispatch memory,
and the matching non-NULL exclusive arena ownership handle. Successful transfer
consumes that handle; refusal changes nothing. It neither destroys resources
nor claims to prove joins. Runtime/session ownership is unaffected.

The existing release operation still requires retirement and external native
join proof. A borrowed healthy arena follows the original region-ledger path.
A borrowed terminal arena remains FAILED without attempting destruction. Its
exclusive owner can now explicitly transfer authority and retry. A transferred
terminal arena skips invalid region operations and calls existing checked
`d2r_mem_destroy`. A transferred healthy arena releases its recorded regions
first and then calls the same checked destroy. If a region operation makes the
arena terminal, that call reports FAILED; the next retry takes the terminal path.

Failed whole-arena destruction preserves the adapter's arena pointer, ownership
bit, remaining ledger, guest-session borrow and runtime dependency. It does not
mark release complete or let the adapter be destroyed. Successful destruction
frees attached loader metadata via the existing arena API; only then does the
adapter discharge its ledger/borrows and latch READY. No arena query or loader
cleanup follows successful destruction. Repeated release and adapter destruction
are idempotent. The existing composition can then destroy its runtime, freeing
an owned guest session and releasing the process token. Borrowed guest sessions
remain with their original owner.

The header documents transferred versus borrowed lifetime and clarifies that
the preceding session destruction is **Apple** session destruction, not shared
guest-session destruction. No second arena destructor API or caller-supplied
"already destroyed" boolean was introduced.

## Integration contract and boundaries

In an existing owner `release_resources` hook, after real primary, child,
callback/producer and output completion, media release, Apple destruction and
runtime retirement: transfer the unique arena destruction handle to the adapter,
then drive `d2r_game_primary_release` until READY. The adapter becomes the retry
handle, so retain it and runtime/composition on FAILED. Transfer may instead be
performed only after borrowed release reports a terminal arena; tests cover
that route. After READY, null invalid image aliases without destroying them,
destroy the adapter, and return READY to the composition. Do not separately
free a transferred arena. Existing healthy borrowed cleanup is unchanged.

The host must prove joins with its actual native lifecycle operations, or prove
unstarted/failed-start exclusion. Neither finished state nor RETIRED is itself
primary/callback join proof. Transfer accepts no boolean in place of actual
checked arena destruction. As with the existing arena API, C cannot distinguish
a copied raw pointer from legitimate exclusive ownership. Passing a borrowed
alias as authority violates the contract. A shared arena's aggregate owner must
consolidate destruction authority and retire every other arena user/CPU/TEB/raw
pointer before transfer; an individual borrower cannot destroy it. This is not
reference counting or enforced capability isolation against incorrect host code.

Terminal recovery is destructive cleanup, never guest resume or arena repair.
Persistent OS destroy failure retains ownership for further retry without a
fixed retry limit. Cancellation, pthread_exit, escaping traps/longjmp, arbitrary
guest certification and asynchronous shutdown remain outside this adapter.
Terminal setup is tested before guest entry; terminal release is tested after
media retirement. This does not establish terminal recovery inside arbitrary
media/service implementations that retain their own arena-dependent cleanup.
No TSan/exhaustive interleaving or native device/gameplay proof is claimed.

## Focused evidence

The updated recipe freezes repository sources/headers, W54/W55/W56 reports and
itself, with manifests, exact commands, logs, output hashes and live drift checks
under `build/w57-primary-terminal-repair/`. It adds only the mprotect wrapper to
its linker wrappers; no game inputs or aggregate targets. Sequential GCC, Clang,
Clang ASan/UBSan, C11, Wall/Wextra/Werror; 180-second compile limits, 25-second
execution limits and fixture alarm 20. Leak detection enabled, normal return.
System headers, compiler binaries, pkg-config and external SDL bytes are not pinned.

All 22 ordinary W55 scenarios remain. Twelve additional scenarios cover:

- Two full compositions with owned/borrowed guest sessions, actual primary,
  child, producer/output joins and nested callback completion, terminal rollback
  on primary unmap, failed arena destruction, then complete composition cleanup.
- Two healthy arena transfers after unstarted abort/actual pthread-create
  refusal, each with failed destruction retained and successful retry.
- Eight native-join/retired-runtime cases: terminal setup at each of stack, TEB,
  PEB mapping and terminal release, each with owned and borrowed guest sessions.
  Real mprotect operation and rollback failures create terminal state. Borrowed
  release refuses without destruction; wrong-thread, wrong-arena, pre-retirement,
  NULL, empty and duplicate transfers refuse. Two real arena munmap failures
  retain metadata/session/token before successful cleanup. Attached metadata is
  released exactly once, unmap counters remain fixed on terminal retries,
  repeated READY does not destroy again, and a separate valid arena proves token
  busy during retention and successful new runtime preparation after discharge.

The original W56 private witness is copied and minimally adapted under this
lane's private build directory, leaving the reviewer's artifact untouched.
Its original three borrowed FAILED/destroy-refused retries still execute; it
then transfers authority, injects two failed destroys, succeeds, frees the owned
session and returns normally. No `_Exit` leak-check bypass. It also runs the
original 22 ordinary scenarios against the repaired frozen production inputs.

Development failures retained privately: a nonexistent test session query was
replaced with the existing exit-code query; composed mprotect injection was
moved from before media cleanup to the exact primary unmap under test. An early
private run passed all compiler lanes but correctly failed its final drift check
when another owner's Bink inputs changed; final evidence uses a fresh freeze.

## Final verification (all exit 0)

```sh
nice -n 10 python3 tests/astra_wave55/recipe.py > build/w57-primary-terminal-repair/latest.log 2>&1
nice -n 10 python3 build/w57-primary-terminal-repair/verify_private.py > build/w57-primary-terminal-repair/private-latest.log 2>&1
nice -n 10 python3 tools/repo_guard.py tree
```

Selected actual focused output (34 scenarios per compiler lane):

```text
RUN=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w57-primary-terminal-repair/verify-phjerijt
INPUTS_SHA256=366ac9868ff3a53d7ce39836a856f63b76c6638e42e740af665dea2abe141e4a
PASS mode 0 arena-policy=1: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 3 arena-policy=2: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS terminal setup-map=3 borrowed-session=1: checked destroy retry, exact discharge, token reacquired
LIVE_DRIFT=[]
```

Actual private output:

```text
RUN=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w57-primary-terminal-repair/private-0wi2eq1a
INPUTS_SHA256=196586caa4786c3ff227926d4e3d3b981ba129dc4ba9babd8fdaef2d51cf2e03
gcc: PASS repaired private witness: actual join/retire; failed destroy retains; checked cleanup frees owned session
clang: PASS repaired private witness: actual join/retire; failed destroy retains; checked cleanup frees owned session
san: PASS repaired private witness: actual join/retire; failed destroy retains; checked cleanup frees owned session
LIVE_DRIFT=[]
PASS private terminal cleanup witness (normal return; leak detection enabled)
```

Repository guard output:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Final implementation hashes:

```text
acd3d817b592b9e88f412ce20aaa2a3bfc864c6a96fd889a77b7fd311074982e  platform/host/game_primary.c
940f14499c565836e67285b97374b11a6f08b5c8f28a1268192ccf15ad3cc473  platform/host/game_primary.h
304c129739b32648bdb964965381acc5e8cf26f89b0235a2aca8ecd21584aca1  tests/astra_wave55/primary_adapter_test.c
89de8898124bfafd60a6e4222043d0c8de0e6ffec9627ef17ac5f8f4804f5cca  tests/astra_wave55/recipe.py
```

Only these four implementation/test inputs and this report plus this lane's
status/outbox were edited; private evidence is under the named build directory.
Address-space and runtime/runtime-session sources remain unchanged by this lane.
Independent review should check the ownership handoff, exact checked destruction
boundary and external join/authority obligations before considering integration.
