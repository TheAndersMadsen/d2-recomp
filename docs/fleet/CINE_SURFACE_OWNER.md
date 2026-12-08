# Cinematic surface allocation and scoped lock owner (wave 38)

Implemented opt-in host storage ownership in `platform/host/cine_surface_owner.c`
and `.h`. This is a standalone allocation/lock owner, not a Glide implementation,
installed playback resolver, vendor-format parity claim, or game completion proof.
No existing graphics, GDI, runtime, w37 provider or build registration was changed.

## Ownership and lifetime

Create an owner with a real arena, non-null host context identity and an externally
owned normal pthread mutex. Create attaches an arena lifetime record. All mapping,
protection and teardown actors for that arena MUST share this mutex; owner methods
acquire it themselves. Raw address-space APIs have no automatic pin. The caller
must guarantee the arena is alive when calling create and the mutex/context remain
alive until owner destruction. This is cooperative native bookkeeping, not safety
against arbitrary direct arena mutation. Multiple owners in one arena must share
one mutex; never use an independent per-owner mutex for that arena.

`allocate` maps previously free guest pages at a page-aligned nonzero base and
records the successful request's **exact logical capacity**, separately from page
rounding. The native allocation specification establishes visible width/height,
positive signed pitch, explicit packed32, top-down orientation and dimension mode
zero. Visible row bytes must fit pitch and complete `height * pitch` must fit
capacity. Arithmetic is widened; zero/overflow extents and capacity above the
64 MiB frame-copy limit reject before map. Guest lock words, mapped page queries,
movie height and GDI snapshots are never capacity authorities. Packed32 is a host
storage declaration, not evidence for any particular Glide mode/channel parity.

One allocation and one active lock exist per owner. Lock returns an owner-bound
allocation generation plus a fresh lock generation, from a nonwrapping counter.
Lock and use require exact context and the locking pthread. Unlock requires the
same token/context/thread. An old token cannot unlock or use a newer lock, even
at the same address. Tokens expire when the owner is destroyed; keeping tokens
across destruction/context reuse is prohibited. Guest-thread/context retirement
must invalidate its active allocation before thread identity can be reused.

`with_locked_destination` holds the shared mutex throughout validation and the
synchronous callback: same arena, active token/context/thread, exact base/pitch,
valid stored format/geometry and READ|WRITE access to **all recorded capacity**.
No mapping query manufactures ownership. Callback receives a borrowed descriptor
and arena; return zero means it ran once and `use_result` contains its arbitrary
result, including failure. Rejection preserves `use_result` and calls nothing.
The callback may do synchronous frame copy, but must return normally: no reentry,
longjmp, cancellation, arena mutation or destruction. Callers must arrange these
restrictions; this module does not implement trap-unwind retirement.

Release/protect/close may run administratively on another thread. They wait for
the callback pin, invalidate the active lock, then mutate storage. Unmap failure
retains allocation/owner for retry with no active lock. Close detaches only after
successful cleanup. `destroy` needs quiescent API callers; it does not protect
against another caller retaining a freed owner pointer. Arena destruction under
the shared mutex invokes the attached hook, clears arena/allocation/active state,
and leaves the owner safe to close/destroy. The hook never dereferences the dead
arena. Failed arena destruction keeps the attached ownership for retry.

External actors must not unmap/remap this owner's allocation behind its back;
use release. External protection changes under the gate are safe against a copy
in progress and RW is rechecked on entry, but use the owner's protect API when
protection changes should invalidate the active token. Context replacement,
resize/reset and storage reuse require release/close first. There is no implicit
GDI reset listener or global runtime lock integration.

## Exact w37 integration proposal (read-only API observation)

The current `platform/host/cine_playback_provider.h` has
`d2r_cine_playback_services.with_surface(context, memory, address, pitch, use, user)`.
`provider_copy` in its `.c` counts callback invocations and preserves the nested
copy result. This API was observed on 2026-10-07; w37 remains an active owner, so
reconfirm it before implementing the adapter.

A future native graphics integration context should own this surface owner, the
current host lock token, its context identity and its monotonic-clock state.
Create the surface owner with that exact context identity and the application's
shared arena mutex. Allocate from a dedicated, conflict-checked guest range using
native graphics allocation facts; do not adopt a guessed existing mapped buffer.

The `with_surface` adapter needs a stack bridge `{use, user}`. Its bridge callback
has this owner's `(void *, d2r_memory *, const destination *)` signature, ignores
the supplied memory only because the owner already verified it, and returns
`bridge.use(bridge.user, destination)`. The adapter calls
`d2r_cine_surface_owner_with_locked_destination(owner, context, current_token,
memory, address, pitch, bridge_callback, &bridge, &nested_result)` and returns
that function's status. Preserve **zero if callback ran**, even when nested result
is -1: w37 `provider_copy` already retains that result. Return -1 on owner
rejection. Do not call `d2r_cine_binding_copy` a second time in this adapter.

Native lock publication should call `owner_lock`, then perform guest lock-record
validation/publication inside `with_locked_destination` using that token. Validate
the complete guest record's writable range before the first write and publish
only the actual ABI fields established by the native graphics implementation.
This second scoped check handles administrative invalidation between acquisition
and publication. If publication fails, unlock the token (an already-invalidated
token may reject) and report failure. Never publish a raw token to guest memory.
Native unlock uses owner_unlock on the guest thread. Reset/resize/context teardown
uses release/close; all arena teardown actors must use the shared gate. No clock,
decode, advancement or presentation work belongs inside the surface adapter.

The raw guest ABI carries no generation, so an old numeric address matching a
new current lock remains indistinguishable. Require the current host context and
token each call; never cache a destination descriptor between calls. The native
lock owner, guest publication path, full arena gate adoption, verified Glide
format mapping and actual provider composition remain integration blockers.
This patch does not activate any of them.

## Authored verification and retained evidence

`tests/astra_wave38/cine_surface_owner_test.c` uses actual address_space allocation,
unmap, lifetime callbacks and frame_copy. It checks invalid geometry/format,
occupied allocation, inactive/unlocked/released/closed state, wrong context,
thread, arena, token, base and pitch; exact capacity vs page rounding; RW over
capacity beyond visible pixels; unlock/relock and release/reallocate ABA;
callback result propagation; actual copy and placement rejection; and cleanup
retry through one linker-injected unmap failure followed by real unmap.

Four two-thread cases hold a callback open while release/protect/close/arena
teardown is requested. A condition handshake plus `pthread_mutex_trylock == EBUSY`
proves the shared gate is held during callback, without sleep-based ordering.
The callback writes the final logical byte before returning; mutations complete
afterward. These are real owner operations, not mock barrier return values.
Host terminal rollback, counter exhaustion, pthread cancellation and host munmap
failure during arena destruction are not fault-injected by this suite.

Frozen accepted focused run: `build/w38-surface-lease/verify-ca36jio_`.
`manifest.json` records input SHA-256s; `src/` contains the frozen closure;
`commands.json`, compile logs, gcc.log, clang.log, san.log and drift.json retain
commands and results. `verify.py` is retained there and at the worker build root.
Initial run `verify-fg0zfdm9` retained a Clang warning on uninitialized test identity
markers; fixed before the accepted fresh run. No accepted seal was modified.

Exact command used for the accepted run:

```sh
python3 build/w38-surface-lease/verify.py
```

This freezes the source closure and runs sequential nice-10 GCC, Clang, and Clang
ASan/UBSan (leak detection enabled), with 30-second execution timeouts. All use
C11 `-Wall -Wextra -Werror`, `-pthread`, and `-Wl,--wrap=d2r_mem_unmap`.
Observed output (the three surface lines repeat for gcc, clang and san):

```text
surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
input drift: []
```

Portable focused reproduction, without the ignored helper (from repo root):

```sh
mkdir -p build/w38-surface-lease
out=$(mktemp -d build/w38-surface-lease/reproduce-XXXXXX)
mkdir -p "$out/src/runtime" "$out/src/platform/host" "$out/src/tests/astra_wave38"
cp -R runtime/include "$out/src/runtime/"
cp runtime/src/address_space.c "$out/src/runtime/"
cp platform/host/cine_surface_owner.c platform/host/cine_surface_owner.h \
   platform/host/cine_frame_copy.c platform/host/cine_frame_copy.h "$out/src/platform/host/"
cp tests/astra_wave38/cine_surface_owner_test.c "$out/src/tests/astra_wave38/"
src="$out/src"
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
    -I"$src/runtime/include" -I"$src/platform/host" \
    "$src/tests/astra_wave38/cine_surface_owner_test.c" \
    "$src/platform/host/cine_surface_owner.c" "$src/platform/host/cine_frame_copy.c" \
    "$src/runtime/address_space.c" -pthread -Wl,--wrap=d2r_mem_unmap \
    -o "$out/test-$cc" || exit 1
  timeout 30s nice -n 10 "$out/test-$cc" >"$out/$cc.log" 2>&1 || exit 1
  cat "$out/$cc.log"
done
```

`python3 tools/repo_guard.py tree` also returned:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
No global aggregate, private assets, installs, boot, git writes or new playback
registration. Focused fixture passes do not establish current whole-tree health.
