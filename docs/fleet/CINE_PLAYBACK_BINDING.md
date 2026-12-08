# Opt-in cine playback binding (w34)

The authored host integration is complete; **guest playback dispatch is blocked**.
`d2r_bink_lifecycle` in `runtime/include/d2r/audio_stub_adapters.h` contains only
context/open/close. `vendor_call()` in `runtime/src/audio_stub_adapters.c` routes
only those two operations. DoFrame, Wait, CopyToBuffer and NextFrame still
return the default stub result. Installing lifecycle callbacks does not activate
this implementation. Do not install this binding in boot or production imports.

## Implemented surface and ownership

Compile `cine_binding.c` and its callers with `D2R_CINE_BINDING_PLAYBACK` and
link `cine_decoder_bridge.c`, `cine_frame_session.c`, `cine_frame_copy.c`,
`cine_ffmpeg.c`, the arena and file shim. Without the macro the preexisting
lifecycle module retains its original source/link dependencies and ABI.
`d2r_cine_binding_info` and `d2r_cine_binding_backend` were not enlarged.

`d2r_cine_binding_create_playback` selects the real bridge backend; the existing
`d2r_cine_binding_callbacks` exposes its open/close for explicit host use.
`d2r_cine_binding_metadata`, `_do_frame`, `_wait`, `_copy`, and `_next` operate
on the live object identified by binding, arena and page-aligned guest address.
They return **host results**, never vendor EAX values. They reject stale,
misaligned, wrong-arena, destroyed-arena and non-playback backend objects.

Open accepts exactly `0x00800000` (borrowed file at its current position).
The bounded immutable file-tail copy lives until decoder close; closing the
original file does not invalidate the decoder. Failure closes partial resources
and frees bytes without consuming an object slot. File-position consumption is
inherited from `d2r_file_copy_borrowed_tail`: decoder-open failure does not rewind
the borrowed file. A successful open consumes one slot permanently.

The bridge is opened with rate assertion `0/0`, requiring its actual exact Bink
header rate query. Unknown count/mode/rate, zero rates, unsupported dimensions
and nonzero dimension mode are rejected by the bridge. Metadata preserves the
unreduced rate numerator/denominator. Floating-point fps is not used.

Ownership order is binding -> playback session -> frame session -> bridge ->
decoder/cache; close destroys the frame session before bridge and retained file
bytes. Partial open, repeated close/reset, retryable unmap and arena-owner
teardown retain the existing lifecycle guarantees. No pixel pointer is exposed
by the binding; a decoded frame remains cached through repeated DoFrame/Copy.
Next invalidates the frame selection only after a successful advance.

Only the verified guest prefix width/height/total/current at +0/+4/+8/+12 is
published. Next writes +12 after success; guest fields are observations, not
host selection authority. No guessed vendor object layout, rate words or
object flags are exposed. Metadata is queried through the host API.

The host supplies monotonic nanoseconds to DoFrame/Wait. Session rational
scheduling, not vendor timer/audio behavior, determines readiness. Wait does
not decode. Copy and Next require a decoded current frame. Final Next returns
END and holds the last frame (the bounded reviewed game caller avoids final
Next); it does not emulate vendor wrap. Session END does not drain decoder EOF.
The bridge bounds each decode to 4096 events, discards audio, and latches source
errors; tests additionally bound advertised frame count to 256.

Copy requires live host-established allocation/lock facts: address, capacity,
visible width/height and signed pitch. Movie height is never substituted for
allocation height. Only positive-pitch mode 0 and copy flags `2`/`0x10002` are
supported; object mode is host-owned zero. Every guest range is checked by
`cine_frame_copy`. Rejections preserve bytes. Any destination capacity range
intersecting the binding's reserved object pages is rejected as aliasing.
The RGBA-to-packed conversion is the existing host policy, not a claim of
vendor channel/alpha/converter equivalence.

## Exact minimal runtime extension proposal (not implemented)

Evidence: `metadata/abi/cine_frames_verified.json` documents x86 stdcall
`_BinkDoFrame@4`, `_BinkWait@4`, `_BinkNextFrame@4`, and
`_BinkCopyToBuffer@28`. Copy arguments are object, destination, signed pitch,
movie-height argument, x, y, flags, all 32-bit words. No calling convention,
stack shape or allocation size should be inferred from the implementation here.

In `runtime/include/d2r/audio_stub_adapters.h`, add a separately named opt-in
versioned playback table and setter. Keep the existing lifecycle struct intact
because existing positional initializers depend on its three fields. Proposed
minimal callback signatures (besides the existing open/close):

```c
int (*do_frame)(void *context, d2r_memory *, uint32_t object);
int (*wait)(void *context, d2r_memory *, uint32_t object);
int (*copy)(void *context, d2r_memory *, uint32_t object,
            uint32_t destination, int32_t pitch, uint32_t movie_height,
            uint32_t x, uint32_t y, uint32_t flags);
int (*next)(void *context, d2r_memory *, uint32_t object);
```

The new table should embed `d2r_bink_lifecycle` plus these four pointers and be
installed atomically only when all six callbacks exist, with guest threads
quiescent. NULL uninstalls. Old lifecycle installation must clear playback and
new playback installation must replace lifecycle, preventing mismatched owners.
Neither setter automatically registers imports, resets bindings or destroys
contexts. Counters retain their existing semantics.

The host callback context needs two additional capabilities: a fallible
monotonic clock, and a resolver for the currently locked destination surface
returning `d2r_cine_copy_destination` with trusted allocation dimensions/capacity.
The resolver must verify destination/pitch against the active lock and keep it
live through the call. The runtime must not infer these facts from raw guest
arguments. Host wrappers then call the implemented functions as follows:

- DoFrame: clock -> `d2r_cine_binding_do_frame`; return 0 on OK, -1 on error.
- Wait: clock -> `d2r_cine_binding_wait`; retain 0 ready / 1 early / -1 error.
- Copy: resolve lock -> `d2r_cine_binding_copy`; return 0 on COPY_OK, -1 otherwise.
- Next: `d2r_cine_binding_next`; return 0 on OK, 1 on held END, -1 otherwise.

In `audio_stub_adapters.c`, route only those four IDs when the complete playback
table is installed, using the documented argument ordering. Successful DoFrame
maps to EAX=0; Wait maps to 0/1; successful Copy maps to 1; Next preserves incoming
EAX because its vendor return is unspecified. Callback -1 must enter an explicit
host diagnostic/trap path before guest continuation, not leak a host enum as
vendor EAX, report ready after a decode failure, or cause an endless wait loop.
The host wrapper/resolver and runtime setter/routing remain proposals pending
ownership and a concrete surface provider. No placeholder callbacks were added.

This change requires isolated routing tests for every stack argument and return,
uninstalled defaults, partial-table rejection, replacement/uninstall, failure
trapping, and counters before any opt-in guest playback experiment. Sound
callbacks, vendor color matching, wrap, clock overflow parity and presentation
remain outside this proposal.

## Reproduction (no retained private runner)

Run from repo root, one compiler at a time, assertions enabled. Freeze inputs
and hash them before compiling. This captures all headers used by the closure:

```sh
mkdir -p build/w34-cine-playback-adapter
out=$(mktemp -d build/w34-cine-playback-adapter/verify-XXXXXX)
export out
python3 - <<'PY'
import hashlib, json, os
from pathlib import Path
out = Path(os.environ['out'])
paths = list(Path('runtime/include').rglob('*.h')) + list(Path('platform/host').glob('cine*.h'))
paths += [Path(p) for p in '''platform/host/cine_binding.c
platform/host/cine_decoder_bridge.c
platform/host/cine_frame_session.c
platform/host/cine_frame_copy.c
platform/host/cine_ffmpeg.c
runtime/src/address_space.c
runtime/src/winshim.c
runtime/src/audio_stub_adapters.c
tests/astra_wave34/cine_playback_binding_test.c
tests/astra_wave23/bink_lifecycle_test.c'''.splitlines()]
manifest = {}
for p in paths:
    data = p.read_bytes()
    dest = out / 'src' / p
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(data)
    manifest[str(p)] = hashlib.sha256(data).hexdigest()
(out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
PY
src="$out/src"
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
    -DD2R_CINE_BINDING_PLAYBACK -I"$src/runtime/include" -I"$src/platform/host" \
    "$src/tests/astra_wave34/cine_playback_binding_test.c" \
    "$src/platform/host/cine_binding.c" "$src/platform/host/cine_decoder_bridge.c" \
    "$src/platform/host/cine_frame_session.c" "$src/platform/host/cine_frame_copy.c" \
    "$src/runtime/src/winshim.c" "$src/runtime/src/address_space.c" \
    -pthread -lm -o "$out/authored-$cc" && \
    nice -n 10 "$out/authored-$cc" "$out" || exit 1
done
```

For the real lane, place a valid bounded mode-0 Bink sample at
`$out/real/movie.bik` (derived game bytes stay under ignored build). Add
`-DD2R_CINE_BINDING_REAL`, `"$src/platform/host/cine_ffmpeg.c"` and
`$(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil)`
to the compiler command, name the output `real-$cc`, and pass `$out/real` to it.
No install is needed; missing FFmpeg or private media is an explicit not-run.
For sanitizers add `-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` and run with `ASAN_OPTIONS=detect_leaks=1`.

For the legacy regression, omit both playback defines and compile the frozen
`tests/astra_wave23/bink_lifecycle_test.c`, `platform/host/cine_binding.c`,
`runtime/src/audio_stub_adapters.c`, `runtime/src/winshim.c` and
`runtime/src/address_space.c` with the same includes/warnings and `-pthread -lm`.
Run with no arguments. No build-rule or portable-recipe edits are required.

Check drift after testing:

```sh
python3 - <<'PY'
import hashlib, json, os
from pathlib import Path
out = Path(os.environ['out'])
m = json.loads((out / 'manifest.json').read_text())
drift = [p for p, h in m.items() if hashlib.sha256(Path(p).read_bytes()).hexdigest() != h]
print('input drift:', drift)
assert not drift
PY
python3 tools/repo_guard.py tree
```

## Verified result and limits

Frozen run `build/w34-cine-playback-adapter/verify-fsatid2f`, 2026-10-07:
GCC/Clang authored and real tests passed; Clang ASan/UBSan authored and real
passed; GCC/Clang unchanged lifecycle regression passed. Commands and stdout
are recorded in this owner's status file and the run directory. The real sample
was copied from existing ignored `build/dbg_bliz.bik`; no asset is tracked.

```text
authored binding: PASS frames=2 rate=30000/1001 opens=closes=5 rollback/sticky-error/ownership
real binding: PASS frames=184 rate=12/1 dimensions=640x240 exact-copy/guards/order/ownership (no vendor parity)
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
```

The real test compares every byte for both copy orders with a separate FFmpeg
decoder instance and checks untouched border/padding bytes, unsupported flags,
large placement, read-only destinations, object-page aliasing, repeat decode,
early wait, backward time, advance/copy before decode, held final frame,
closed objects, replacement slot and arena teardown. The authored lane adds
partial decoder-open rollback, missing exact-rate rollback and sticky decode
failure. This proves host integration, not independent decoder correctness,
actual vendor parity, guest import routing, presentation, audio or boot.
No aggregate/canonical build was run, per task ownership restrictions.
