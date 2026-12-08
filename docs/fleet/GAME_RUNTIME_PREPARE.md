# Loaded-PE runtime preparation and child ownership

2026-10-07 — w39-runtime-quiesce, preserving w37 thread adoption and
w38 native-join-error retry.
The concrete module now adopts [THREAD_MEMBERSHIP](THREAD_MEMBERSHIP.md).
It remains separate from boot and Apple integration. There is no run/start API,
primary-thread exit boundary, cooperative child stop, audio output, decoder
binding or gameplay acceptance claim.

## Preparation and ownership

`platform/host/game_runtime.h` exposes an opaque owner, typed launch spec,
registry records, identity evidence and an inspection ledger. All lifecycle
operations belong to the original host thread. Preparation requires host-proven
process quiescence, including previously detached unmanaged workers, before any
guest entry. No unrelated global runtime may be active; legacy users must obey
external exclusion. A boolean cannot establish that precondition.

The module validates counts/pointers, argument bounds, sorted non-null targets
with matching entry, contract records, bounded paths, registry roots/components,
digest syntax and loaded geometry. It copies launch strings, digests, arguments,
registry records/data and the input backend. Target/contract tables and strings,
input/persistence contexts and arena/image remain borrowed through retirement.
The resource owner verifies the SAME loaded PE bytes and complete generated
closure; this module does not establish authenticity, arena/image pairing,
contract coverage or gameplay acceptance. Sandbox and environment stay stable.

After acquiring its process token and checking legacy dispatcher exclusion,
prepare binds a real thread group **before dispatch or configuration mutation**.
A refused binding releases the new module token/configuration, leaves `*out`
NULL, and does not reset the unrelated group or globals. Later failures retain
an output owner and invoke the same retirement path as successful preparation.
Callers inspect the resulting phase and retain resources unless it is RETIRED.

The concrete registrar order and configuration behavior are unchanged:
kernel32_memory, kernel32_process, kernel32_files, kernel32_sync, kernel32_text,
advapi, user32, gdi32, misc, audio_stubs, import_gap, kernel32_boot, socket_stubs,
winsock. DSOUND has no primary registrar. Positive results succeed; negative
results roll back attempted lanes, including the partially installed failing
lane. Winsock retains its existing environment/explicit mode policy. Registry
import does not notify persistence. No build/boot registration is added here.

## Retirement and retries

`d2r_game_runtime_quiesce(runtime, error, size)` is the owner-thread child
boundary. It transitions to QUIESCING, closes admission, joins admitted native
children (including TLS cleanup), then ends their group. Successful completion
returns 1 and sets QUIESCED. Dispatch, all adapters, copied configuration and the
process token remain live; `spec()` remains available. The host may use this
interval for external output/binding/gfx/cine cleanup **only after separately
fencing primary execution and non-group native/cine/input callbacks**.
Quiesce does not prove those external completions or stop running children.
No further guest work or unrelated group/global mutation is permitted.

BUSY, INCOMPLETE or invalid group state returns 0, retaining all dependencies
and tokens. The ledger exposes the last group result. Successful admission
close and barrier are recorded in `child_admission_closed` and `children_joined`;
retries skip those completed stages, including if group end requires retry.
A failed native join remains retryable in Winshim; an already joined child whose
resource cleanup failed is not joined again. Successful group end clears the
private token once. Destroy refuses QUIESCING/QUIESCED, and the process token
excludes replacement preparation until caller release and destroy.

`retire` retains its existing interface and RETIRING phase on failure. It reuses
quiesce before any adapter reset/dispatch shutdown/config free, then performs
its original cleanup. Existing callers can still retire directly; callers that
need external media cleanup must explicitly quiesce, finish external cleanup,
then retire. Failed retire retains `spec()` as before. Quiesce and retire are
idempotent on completion, and quiesce after RETIRED is a no-op (configuration is
already unavailable). Original phase enum values are preserved; new phases are
appended. Prepare rollback uses the same retirement path.

The runtime holds no mutex across native joins. Do not hold cleanup-dependent
locks or externally cancel the joining thread. All operations remain on the
prepare owner thread. BUSY may persist indefinitely; retain and retry rather
than release resources. This adds no execution entrypoint or core-exit
activation and cannot certify same-thread process exit or callback unwinding.

RETIRED means adapter/dispatch references retired, not memory released. Void
adapter resets cannot certify their own resource release. The module never frees
the borrowed arena/image or installs/clears the caller's arena trap context.
After retirement the caller releases resources, retaining its resource owner and
the runtime token on release failure, then destroys the runtime exactly once.
Destroy does not dereference or independently verify the former arena.

## Verification

The authored fixture links the real runtime, Winshim, dispatcher and adapters.
It preserves all fourteen partial-registrar failure cases, image insertion,
registry and cwd rollback, copied config, persistence, wrong-thread/token
exclusion, repeated retirement and failed caller arena-release retry. Every
rollback now checks that a real group was bound and ended once and its token is
stale. An unrelated real group proves binding refusal leaves it intact.

A real CreateThread child executes an authored C target through dispatch. A
condition handshake holds it live while its public handle closes. Two retirement
attempts prove BUSY and retention, closed admission and no early native unmap.
A wrapper injects persistent child-resource unmap failure; a native TLS destructor
handshake proves trampoline cleanup occurred before two INCOMPLETE attempts.
Clearing the fault permits cleanup without a second native join. Assertions
cover registry/cwd/config/dispatch/arena/stack/TEB retention, token exclusion,
refused destroy and exactly-once join/end after retry. Wrappers observe real
begin/end/join and inject allocation cleanup faults; they do not replace the
membership or runtime lifecycle implementation. Five-second condition deadlines,
20-second process alarm and external 25-second timeout bound the fixture only.

Historical w37 frozen build (serial nice-10 GCC and Clang, C11 -Wall -Wextra -Werror):

```sh
python3 build/w37-runtime-thread-adoption/verify.py
```

Passing snapshot: `build/w37-runtime-thread-adoption/verify-p27adph9`.
`inputs.json` seals inputs; `gcc.command`, `clang.command`, `sanitize.command`
record exact expanded compiler commands with `source/` as working directory.
Build/test logs and drift audits reside alongside them. Retained binaries:

```sh
timeout 25 build/w37-runtime-thread-adoption/verify-p27adph9/gcc
timeout 25 build/w37-runtime-thread-adoption/verify-p27adph9/clang
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 timeout 25 build/w37-runtime-thread-adoption/verify-p27adph9/sanitize
python3 tools/repo_guard.py tree
```

No game bytes or archive are used. No global aggregate, canonical rebuild, boot,
Apple gate, Winshim or build-registration files were changed. Historical w33
verification/drift and its unapplied boot proposal remain recorded in
[status/w33-runtime-prepare.md](status/w33-runtime-prepare.md); that proposal is
not live integration evidence. Current boot ownership is w36combatreload;
build registration is w36buildframe, header checking w36headers.

## Wave39 verification

The extended fixture preserves the above rollback/adoption coverage, injects
one native `pthread_join` EINVAL, retries the real join, and repeats INCOMPLETE
resource cleanup without another native join. An authored host cleanup hook is
never called on BUSY/INCOMPLETE, runs once after real child stack/TEB release
while dispatch/config are live, and precedes retirement. Wrong-thread quiesce,
quiesced-token exclusion, repeated quiesce and subsequent retire are checked.
The hook is an ordering probe, not actual audio/gfx/cine integration or proof of
external callback fencing. No new linker wrappers: retain all historical ones,
including `d2r_mem_unmap`, `pthread_join`, `d2r_thread_group_begin/end`.

Reproduce the bounded frozen test, serial nice-10 GCC/Clang/Clang ASan+UBSan:

```sh
python3 -B build/w39-runtime-quiesce/verify.py
python3 tools/repo_guard.py tree
```

The ignored local verifier freezes all source/header dependencies and records
SHA256 `inputs.json`, exact compiler `.command` files, build/test logs and live
`drift.json`. It is not a tracked portable recipe. The active runtime build
owner is w38-runtime-build; API/wrapper coordination is in this worker's outbox.
No global aggregate, game boot, Apple activation or core-exit edits are included.

Final tested snapshot: `build/w39-runtime-quiesce/verify-xif1aspa/`.
All three compile/test pairs returned 0; `DRIFT []`. Every variant reported:

```text
PASS validation, legacy exclusion, partially installed image rollback
PASS second-seed failure removes imported registry and persistence
PASS all 14 actual registrars fail after partial registration and retire
PASS post-registration cwd mutation rollback
PASS 3 sequential prepare/retire cycles, copied config, input, persistence,
     owner-thread/token exclusion and retry after actual arena release failure
PASS actual group binding refusal, closed-handle child BUSY retention,
     join-error + INCOMPLETE retry, quiesce/media/retire order, one successful join/end
```

The USER32 registration-failure diagnostic in each log is expected fault
injection. `python3 tools/repo_guard.py tree` returned
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Green applies only to this frozen closure, not concurrent live core changes.
