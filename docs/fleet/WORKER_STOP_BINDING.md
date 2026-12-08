# Opt-in worker stop binding

2026-10-07 — w41-worker-stop-binding. Winshim now accepts an explicit,
versioned host entry adapter through `d2r_thread_group_begin_stop`. This is a
bounded implementation of the group/trampoline side of worker adoption. The
production dispatcher adapter is still missing: `d2r_thread_entry_hook` in
read-only `dispatch.c` continues to allocate an unbound CPU and use the legacy
`d2r_call_guest` boundary. No existing caller automatically opts in.

## Contract

`d2r_thread_stop_binding` contains ABI 1, the borrowed shared session pointer,
an atomic stop/code query callback, and an audited entry callback. Begin rejects
wrong ABI or missing callbacks/session before changing ownership. It copies the
descriptor while creating the group under the shim lock; each child copies it
before `pthread_create`. Existing begin/end token validation and host-proven
quiescence requirements remain in force. There is no late binding or reset.

Version validation is a trusted host capability declaration, not a mechanical
audit of arbitrary function pointers. The adapter must initialize and bind a
fresh CPU to the supplied session before entry, use `d2r_call_guest_ex`, restore
and release its CPU on ordinary unwind, and explicitly return RETURNED or
STOPPED. RETURNED alone supplies EAX. The real core still checks guest target
certificates. A query callback must acquire the same session's atomic stop/code,
must not block, and must not call guest code or reenter winshim. CreateThread
invokes it under the shim lock. No callback registration is automatic.

Creation refuses a visible stop with ACCESS_DENIED. Stop publication and
CreateThread are not one transaction: a racing create may be admitted before
it observes stop. The trampoline checks again before invoking the adapter;
`d2r_call_guest_ex` performs its own stopped-entry check for a stop racing that
check. A running certified guest must still obey its ordinary-return guards.
STOPPED is consumed at the native trampoline boundary by querying the published
session exit code and calling the existing `thread_finish`, then returning
normally. It does not invoke ExitThread or pthread_exit. Invalid adapter outcomes,
or STOPPED without a published stop, abort rather than manufacture completion.

Legacy `d2r_thread_group_begin` and ungrouped CreateThread continue to call the
unchanged dispatcher hook. There is no default CreateThread import certificate,
no all-threads-stopped flag, and no modification to process-exit imports.

## Lifetime and cleanup

The host must retain the session, callbacks, memory arena, dispatcher and other
worker dependencies through successful group end. An independently bound
primary CPU must use the same session; the API cannot discover unrelated CPUs.
The descriptor storage itself can be discarded after begin. Group end clears
its binding only after closed admission and successful membership retirement.
Stop does not imply closure, join, cleanup or group end.

The existing membership list, public-handle independence, unique join ownership,
and retry authority are unchanged. BUSY retains blocked workers and their
stacks/TEBs. INCOMPLETE retains allocations for cleanup retry without a second
native join. Suspended workers require resume or pre-start handle closure;
stop does not wake or cancel them. Blocking native calls remain uninterruptible.
Native joins may wait for TLS destructors. No bounded production shutdown is
claimed. See [THREAD_MEMBERSHIP.md](THREAD_MEMBERSHIP.md).

## Authored evidence

`tests/astra_wave41/worker_stop_binding_test.c` supplies an explicit authored
adapter using real CPU allocation, session binding, TEB/ESP initialization,
`d2r_call_guest_ex`, CPU restoration/unbinding/free, and real CreateThread
trampolines. The adapter is a tested integration example, not an installed
production dispatcher replacement. The child stop case calls the real
`d2r_guest_request_stop` API; it does not test a lifted ExitProcess import.

Seven modes cover normal EAX return; host stop while a worker is held inside its
body; child publication with full 32-bit code reaching the primary CPU;
persistent stack/TEB unmap failure and repeated retry without rejoin; legacy
unbound entry despite an independent stopped session; stop while suspended;
and stop after CPU binding but before guest boundary entry. The last two prove
zero guest-body entries. Checks cover exact adapter CPU allocation/free counts,
restored ESP/current CPU, fallback TEB restoration, actual arena stack/TEB
mapping release, descriptor validation, failed native creation, stale tokens,
closed running handles, and reset refusal. Condition handshakes establish
blocked lifetime; timeouts only bound failures.

Each of the first five modes also runs 64 native stop/admission races. Native
create/join and unmap wrappers observe calls or inject failures; they do not
replace group membership, dispatch, CPU/session logic, or resource cleanup.
Observed race winners vary. Deterministic suspended and post-stop rejection
checks cover both relevant orders independently of scheduler luck.

GCC and Clang C11 `-Wall -Wextra -Werror` passed all seven modes. Clang
ASan/UBSan passed all seven; leak detection was disabled because arena/dispatch
globals intentionally live until standalone process exit. Existing real
membership tests passed all four modes with GCC/Clang (including native TLS
join and ExitThread), as did standalone winshim tests. No TSan, Apple/device,
real game boot/retranslation, production activation or gameplay parity claim.

Exact commands, output and input hashes are recorded in
[status/w41-worker-stop-binding.md](status/w41-worker-stop-binding.md).

## Required follow-up

The dispatch owner must supply a production adapter matching the new contract,
with real CPU allocation/bind/free and explicit cooperative outcomes, or propose
a jointly owned change to the existing entry hook. The authored test adapter
shows the narrow integration shape. The host session owner must opt in before
any worker entry and retain its full resource graph on BUSY/INCOMPLETE. Future
CreateThread import certification requires a separate audit and explicit
registration; this API does not authorize one. Requests are in
[outbox/w41-worker-stop-binding.md](outbox/w41-worker-stop-binding.md).
