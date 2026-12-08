# Cine destination surface contract (w36)

The integration blocker is **the absence of a native owner for the active
Glide framebuffer lock that can supply allocation capacity and keep it live
through CopyToBuffer**. No existing public GDI/video function supplies that
contract. Keep playback uninstalled; the routing owner's isolated callbacks
can proceed independently. This is a completed source investigation and
public-API evidence test, not an implemented resolver or a playback proof.

## Source-backed provider decision

Read [CINE_PLAYBACK_BINDING](CINE_PLAYBACK_BINDING.md) and
[CINE_FRAME_ABI](../reversing/CINE_FRAME_ABI.md), with the facts in
`metadata/abi/cine_frames_verified.json`. The bounded game helper at
`0x0050de50` gets destination/pitch from a successful `grLfbLock` record at
offsets +4/+8, calls BinkCopyToBuffer at `0x0050deef`, then unlocks `(1,0)`.
The observed lock arguments are `(1,0,5,0,0,record)`; the 20-byte record and
uninterpreted +12/+16 words establish neither capacity nor allocation height.
The copy height argument comes from the movie. It is not allocation evidence.
These are prior reviewed binary facts, not a new private-binary audit.

`rg -n 'grLfbLock|grLfbUnlock' runtime platform` returns no matches in the
reviewed tree. `runtime/include/d2r/misc_adapters.h` documents that unimported
Glide modules cannot be dynamically loaded; its module model does not load
host DLLs. The inspected runtime/host sources provide no native LFB lock
allocation registry. A loader name or guest lock record alone cannot replace
one. Do not turn a dynamic thunk or a host pointer into a guessed framebuffer.

The accepted GDI path is different:

- `runtime/src/user32shim.c`, `d2r_CreateDIBSection`: validated BI_RGB inputs
  produce checked 64-bit stride/size arithmetic. Private `u32_object` stores
  `aux` (guest base), `size` (logical byte extent), `a/b` (normalized width and
  height), `stride`, `bpp`, and `bottom_up`. Allocation capacity must come from
  this owner record, not recalculation from a guest copy call or snapshot.
- `scratch_alloc` serves those objects from `[0x7c000000,0x7d000000)`, advances
  in 16-byte units and maps 4096-byte guest pages. Logical DIB size, allocator
  padding and page commitment are three different bounds. A successful page
  query beyond a DIB's size is not permission to write that next byte.
- `d2r_StretchBlt` publishes an 8-bit DIB with color table to a non-memory DC.
  `d2r_gdi_present_snapshot` copies that record and palette under a leaf lock;
  it releases the lock before returning. It exposes no `size`, arena identity,
  allocation generation, writable pixel lease or active Glide lock. The
  header explicitly excludes pixel synchronization. A 32-bit DIB can be
  allocated, but presenting it does not publish a new accepted GDI record.
- `d2r_DeleteObject` rejects selected objects; after deselection it clears the
  object and sets the current present `dib` to zero. It does not unmap scratch
  pixels. A previously returned snapshot and translated pointer remain stale
  yet readable. `d2r_user32_reset` resets the bump pointer without unmapping
  these pages, allowing address reuse. Handles also lack a generation.
- `platform/host/gdi_host_bridge.c`, `d2r_gdi_bridge_pump`, accepts only the
  indexed 8-bit record. Its checked read span `(height-1)*stride+width` is a
  presentation read extent, not an allocation query or a packed writable
  surface. Staging buffers are host allocations. `d2r_video_backend` in
  `runtime/include/d2r/video_driver.h` exposes create/destroy/upload/present,
  not guest storage acquisition. Neither the bridge nor the video handle is
  a Bink destination provider.

Thus the existing GDI owner knows actual DIB bounds internally, but has no
public lease API and is not the owner of the reviewed Glide lock. Extending
only the GDI snapshot would not unblock this caller.

## Minimal proposed seam and exact call site

The following is a **proposed host API**, not a symbol claimed to exist. Place
it beside a future native Glide surface owner, not in the generic Bink import
adapter. A scoped callback avoids returning a descriptor after its pin expires:

```c
typedef struct d2r_cine_surface_provider d2r_cine_surface_provider;
typedef int (*d2r_cine_surface_use_fn)(void *user, d2r_memory *memory,
    const d2r_cine_copy_destination *destination);

/* 0: callback ran, *use_result is its host result.
 * -1: rejected, callback did not run, *use_result untouched. */
int d2r_cine_surface_with_locked_destination(
    d2r_cine_surface_provider *provider, d2r_memory *memory,
    uint32_t destination, int32_t pitch,
    d2r_cine_surface_use_fn use, void *user, int *use_result);
```

The provider is bound to the graphics context/guest thread that owns the active
lock, not a process-global address lookup. Its private allocation record must
contain arena identity/lifetime, allocation generation, guest base, actual
usable capacity, visible width/height, signed byte pitch, orientation, format,
and active lock identity. Capture capacity from the successful allocation or
mapping owner at creation. Never manufacture it as `movie_height*pitch`, infer
it from mapped pages, or copy it from guest-written record words.

On a successful native `grLfbLock`, publish base/pitch into the guest record
only after validating that record's writable range and registering this active
lock. Failed lock publication must roll back the active lock. On unlock,
release, resize, reset, context replacement or arena teardown, invalidate the
active record before allowing storage reuse. Serialize those operations with
the scoped copy; either wait for an in-flight use to finish or reject mutation.
Generation tracking protects owner-held records/leases. The raw guest ABI has
no generation token, so it cannot distinguish an old numeric pointer from a
new valid active lock at the same address; require the correct current lock
context and never cache a destination between copies.

At the playback host wrapper's `copy(context, memory, object, destination,
pitch, movie_height, x, y, flags)` call site, invoke the proposed API before
`d2r_cine_binding_copy`. The scoped callback calls exactly
`d2r_cine_binding_copy(binding, memory, object, descriptor, x, y,
movie_height, flags)` and returns that host result. Release the pin on every
return path. Map provider rejection or non-`D2R_CINE_COPY_OK` to callback -1,
using the routing owner's explicit diagnostic/trap path. Do not report vendor
success. No clock, decode, next-frame or presentation operation belongs here.

Under the provider's lifetime/mapping serialization, reject before callback:

- null/invalid context or output arguments; wrong arena; dead allocation;
  absent, failed, unlocked or released lock; wrong lock owner/context;
- destination unequal to the active lock's base (interior pointers rejected),
  pitch unequal to the recorded pitch, unsupported orientation/format, or
  nonpositive pitch; initially support only independently established packed
  32-bit, top-down, mode-zero storage for the existing copy policy;
- zero/overflowing or inconsistent recorded extents, capacity exceeding the
  copy API's limit, terminal/flat arena, or a capacity range lacking both READ
  and WRITE permission.

Validate the complete **owner-recorded capacity** with
`d2r_mem_can_access(memory, base, capacity, D2R_PROT_READ|D2R_PROT_WRITE)`.
`d2r_mem_host_ptr(memory, base, capacity)` translates a validated readable guest
range; it does not check write permission, object identity or lock ownership.
Never cast the 32-bit guest address to a native pointer or truncate a host
pointer into the record. Keep mapping/protection changes and arena destruction
serialized through callback return; the address-space APIs do not pin pages.
Existing `cine_frame_copy` still validates copy placement/access and the binding
still rejects object-page aliasing. Format/channel vendor parity remains outside
this source investigation and must not be inferred from GDI pixel storage.

The callback must not re-enter the surface provider or destroy/reset its arena.
Its descriptor is borrowed only for the callback. These requirements describe
the missing production implementation; there is deliberately no always-success
resolver or test-only surface registry presented as that implementation.

## Authored public-API evidence

`tests/astra_wave36/cine_surface_resolution_test.c` links actual `user32shim.c`
and `address_space.c`. It rejects an invalid DIB, allocates indexed and packed
DIBs, verifies the accepted 8-bit snapshot geometry and 32-bit non-publication,
checks selected/deleted object rejection, and demonstrates stale snapshots,
mapped bytes beyond a logical allocation, readable-but-not-writable translation,
reset address reuse and unmapped-range rejection. It never copies a movie frame.

The fixture uses 5x2 indexed storage (stride 8, logical size 16) and 3x2 packed
storage (stride 12, logical size 24), based on the actual allocator's source.
Those fixture facts are not a general resolver. No public function presently
tests "unlocked Glide surface"; that future rejection is specified above and
is explicitly **not verified** by this GDI evidence test.

## Reproduction and recorded result

No installs, game assets, global aggregate, canonical library, boot, or shared
build-rule changes. GCC/Clang compile sequentially under nice 10. From repo root:

```sh
mkdir -p build/w36-cine-surface-contract
out=$(mktemp -d build/w36-cine-surface-contract/verify-XXXXXX)
export out
python3 - <<'PY'
import hashlib, json, os
from pathlib import Path
out = Path(os.environ['out'])
paths = list(Path('runtime/include').rglob('*.h'))
paths += [Path(p) for p in (
    'runtime/src/user32shim.c', 'runtime/src/address_space.c',
    'tests/astra_wave36/cine_surface_resolution_test.c')]
m = {}
for p in paths:
    data = p.read_bytes()
    dest = out / 'src' / p
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(data)
    m[str(p)] = hashlib.sha256(data).hexdigest()
(out / 'manifest.json').write_text(json.dumps(m, indent=2) + '\n')
PY
src="$out/src"
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
    -I"$src/runtime/include" \
    "$src/tests/astra_wave36/cine_surface_resolution_test.c" \
    "$src/runtime/src/user32shim.c" "$src/runtime/src/address_space.c" \
    -pthread -o "$out/test-$cc" && \
    nice -n 10 "$out/test-$cc" >"$out/$cc.log" 2>&1 || exit 1
  cat "$out/$cc.log"
done
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g \
  -fsanitize=address,undefined -fno-sanitize-recover=all \
  -fno-omit-frame-pointer -I"$src/runtime/include" \
  "$src/tests/astra_wave36/cine_surface_resolution_test.c" \
  "$src/runtime/src/user32shim.c" "$src/runtime/src/address_space.c" \
  -pthread -o "$out/test-san" && \
  ASAN_OPTIONS=detect_leaks=1 nice -n 10 "$out/test-san" \
  >"$out/san.log" 2>&1 || exit 1
cat "$out/san.log"
python3 - <<'PY'
import hashlib, json, os
from pathlib import Path
out = Path(os.environ['out'])
m = json.loads((out / 'manifest.json').read_text())
drift = [p for p, h in m.items()
         if hashlib.sha256(Path(p).read_bytes()).hexdigest() != h]
print('input drift:', drift)
assert not drift
PY
python3 tools/repo_guard.py tree
```

2026-10-07: frozen run `build/w36-cine-surface-contract/verify-n2zn7xqg`,
GCC, Clang and Clang ASan/UBSan (leak detection enabled) each exited zero:

```text
d2r-user32: StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
cine surface evidence: PASS public-GDI lifecycle / stale mapped address / snapshot-not-lease / RW translation
cine surface provider: BLOCKED no native Glide lock owner or public capacity+lease API
input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The first line is the expected existing shim diagnostic, not a test failure.
`manifest.json` identifies the frozen compile inputs; `evidence-manifest.json`
and `evidence/` retain separately hashed source/document evidence. This proves
the public GDI limitations on that snapshot, not concurrent lease behavior,
Glide integration, vendor pixel parity, game playback, sound or presentation.
