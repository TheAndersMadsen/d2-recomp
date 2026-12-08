# Native cinematic graphics allocation and lock publication

2026-10-07, w40-graphics-publish. Implements the smallest isolated slice in
[GRAPHICS_LOCK_INTEGRATION.md](GRAPHICS_LOCK_INTEGRATION.md), using the existing
surface owner and completed provider bridge. This is source-only allocation,
publication and copy-composition evidence, not gameplay or production playback.

`platform/host/cine_graphics_lock.c/.h` provides an opaque, explicitly created
host context. Creation takes the live arena, stable context identity, shared
mapping gate, explicit native allocation spec and clock. There is no default VA
or movie-derived allocation. The real owner checks the entire dedicated range
for conflicts, validates packed32/top-down/mode-zero geometry and records exact
capacity only after successful allocation. The existing indexed driver is
unchanged.

`d2r_cine_graphics_lock_publish` acquires a real owner token into local storage.
Inside `with_locked_destination`, it checks the entire 20-byte guest record for
RW permission, 32-bit address bounds and overlap with the exact owned pixel
capacity. It obtains the full record pointer before writing anything, then
writes little-endian base at +4 and pitch at +8. +0/+12/+16 and surrounding bytes
are preserved. Record size/version conventions and +12/+16 semantics remain
unresolved; this does not advertise Glide compatibility.

Only successful scoped publication stores the token at the stable address
borrowed by the embedded bridge. Rejection after acquisition attempts owner
unlock, clears the host token and returns failure. Rejected duplicate lock calls
preserve an already published lock. Pointer and permission failures happen
before writes; there is no fallible operation between the two field stores.

The services accessor returns the actual bridge services, borrowing this object.
Provider callers and graphics operations must be externally serialized; lock,
copy and unlock require the same pthread and exact context. The owner gate pins
publication and pixel-copy scopes against participating mapping actors. All arena
mapping/protection/teardown actors must follow that same gate discipline. An
administrative owner invalidation after publication remains safe because each
provider copy revalidates the token. Guest record words are observations and may
remain stale after invalidation; they cannot authorize pixel access.

Unlock reports the owner's actual result and always clears the host token.
A wrong-context/thread unlock cannot release the owner's lock; explicit
release, resize or close invalidates it before reuse. Release clears the token
before releasing storage. Resize releases the old allocation before attempting
the new explicit spec; a failed resize does not restore the old lock. Close
permanently disables new publication/resize even if unmap fails, retains the
object for retry, and leaves services storage alive for provider teardown.
Destroy retains the object on failure. Context replacement requires closing and
destroying the old context under the same lifetime discipline, then creating a
new one; there is no mutable identity setter.

Setup/teardown remains the application's responsibility: separate provider object
range, explicitly create provider, and install callbacks only with guest callers
quiescent. Teardown order is quiesce/uninstall callbacks, destroy provider (retain
on failure), close/destroy graphics (retain on failure), then clock/context/gate
and arena resources. No production callback table is installed by this module.
No dynamic module/export activation, native guest-call adapter, packed display
upload, channel/alpha conversion or display timing is implemented. The indexed
renderer and production entry points were not modified.

## Verification

`tests/astra_wave40/cine_graphics_lock_test.c` links the real graphics module,
surface owner, provider bridge, playback provider, binding, decoder bridge,
frame session, frame copy and address space. Only the file-input and decoder
boundaries are authored fixtures. It does not link FFmpeg or run guest imports.

Coverage includes explicit range conflict, unaligned publication with unchanged
unknown fields, exact capacity versus page padding, pixel overlap, overflowing
and unmapped records, a record whose first fields are writable but final bytes
are read-only, write-only rejection, injected prewrite pointer failure, pin and
unpublished-token observation, rollback/relock, duplicate lock, wrong context,
wrong thread, wrong arena, stale lock and allocation, release, changed-pitch
resize, allocation collision after release, owner protection invalidation,
failed-unmap retry, terminal close, and arena-first invalidation. Actual provider
copy uses the published record and verifies packed pixel values plus canaries;
copy failure releases the pin. No stub owner or fabricated token is used.

Final frozen inputs: `build/w40-graphics-publish/verify-0aeqn934/src`.
The manifest, `commands.json`, compile/run logs and `drift.json` are alongside it.
Re-freeze and run sequential compilers from repository root:

```
python3 build/w40-graphics-publish/verify.py
```

Actual final output (GCC, Clang and Clang ASan/UBSan each emitted both PASS lines):

```
frozen: build/w40-graphics-publish/verify-0aeqn934
gcc: graphics lock: PASS publication/whole-record-RW/overlap/rollback/context/thread/stale/release/resize/close-retry/arena-teardown
provider composition: PASS real provider/binding/session/copy/bridge/owner; authored file and decoder boundaries; no live playback claim
clang: graphics lock: PASS publication/whole-record-RW/overlap/rollback/context/thread/stale/release/resize/close-retry/arena-teardown
provider composition: PASS real provider/binding/session/copy/bridge/owner; authored file and decoder boundaries; no live playback claim
san: graphics lock: PASS publication/whole-record-RW/overlap/rollback/context/thread/stale/release/resize/close-retry/arena-teardown
provider composition: PASS real provider/binding/session/copy/bridge/owner; authored file and decoder boundaries; no live playback claim
input drift: []
```

The helper lives only in ignored owned build space. Its compiler command is
reproducible without it using the frozen source tree and a unique output:

```
src="$PWD/build/w40-graphics-publish/verify-0aeqn934/src"
out=$(mktemp -d "$PWD/build/w40-graphics-publish/replay-XXXXXX")
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
    -DD2R_CINE_BINDING_PLAYBACK -I"$src/runtime/include" -I"$src/platform/host" \
    "$src/tests/astra_wave40/cine_graphics_lock_test.c" \
    "$src/runtime/src/address_space.c" \
    "$src/platform/host/cine_graphics_lock.c" \
    "$src/platform/host/cine_surface_owner.c" \
    "$src/platform/host/cine_surface_provider_bridge.c" \
    "$src/platform/host/cine_playback_provider.c" \
    "$src/platform/host/cine_binding.c" \
    "$src/platform/host/cine_decoder_bridge.c" \
    "$src/platform/host/cine_frame_session.c" \
    "$src/platform/host/cine_frame_copy.c" -pthread \
    -Wl,--wrap=d2r_mem_unmap -Wl,--wrap=d2r_mem_host_ptr -o "$out/$cc" || exit
  timeout 30s nice -n 10 "$out/$cc" || exit
done
```

The sanitizer run used Clang with `-fsanitize=address,undefined
-fno-omit-frame-pointer`, `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1`. One nice-10 compiler ran at a time. No global
aggregate, canonical game rebuild, install, git write or private bytes were used.
`python3 tools/repo_guard.py tree` returned:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Inherited dirty inputs were preserved; results refer to this frozen worktree
closure, not committed HEAD. Focused test registration is proposed to root.

Handoff recheck after documentation: `handoff input drift: ['runtime/include/d2r/crt_native.h']`.
The compile/run-time drift check was empty. This subsequently changed CRT header
was captured by the broad runtime-header census but is not included by this
test/source closure. Frozen results remain valid; no claim of a fully unchanged
live header tree is made. See `handoff-drift.json` beside the frozen manifest.
