# Opt-in concrete cine playback provider

`platform/host/cine_playback_provider.c` owns an actual playback binding and
adapts its six lifecycle/frame operations to `d2r_bink_playback`. Build with
`D2R_CINE_BINDING_PLAYBACK` and the decoder closure. Creation does not install
callbacks or register imports. The embedding host explicitly registers the
runtime imports, obtains `d2r_cine_playback_provider_callbacks(provider)`, and
passes that complete table to `d2r_audio_set_bink_playback`. Invalid tables
preserve the previous installation; creation rejects missing services before
creating a binding. No partial table is ever installed by this module.

## Ownership and status policy

The provider owns its binding and copies the injected services table. The host
owns the services context, serializes every callback and keeps guest execution
quiescent during setup and teardown. The binding owns immutable input bytes,
decoder sessions and a dedicated initially unmapped page range. Its slots are
consumed monotonically, including across close. Do not replace a provider at
the same range in the same guest session.

The injected fallible nanosecond clock is read only after object/arena
validation. Failure and reversal against the provider's last successful read
return -1 before decoding; equal timestamps are allowed. Clock history spans
objects and close/open cycles. Binding session errors remain binding-owned.
The provider converts session/copy enums to the runtime's host status contract:
frame/copy 0 or -1, wait 0/1/-1, next 0/1/-1 (1 means held END). The runtime
retains its exact import-specific EAX/stdcall behavior and traps on host errors.
No host enum is returned as vendor EAX.

Teardown: quiesce guest threads, explicitly remove callbacks with
`d2r_audio_set_bink_playback(NULL)`, then destroy the provider before arena
teardown. If destroy returns -1, retain it and retry. Arena-first cleanup is
also supported by the binding owner callback, but no callbacks may run after
the arena dies. Destroy deliberately does not clear global callback tables:
the existing setter has no owner query and clearing could remove a replacement.
No callback may reenter, longjmp, run asynchronously or destroy its arena.

## Strict scoped surface contract

The resolver follows the scoped proposal in
[CINE_SURFACE_RESOLUTION.md](CINE_SURFACE_RESOLUTION.md). It receives only the
arena, requested address/pitch, and a synchronous use callback. It receives no
movie height to use as a capacity hint. It must authenticate the current lock,
owner context, allocation generation, arena identity and lifetime, and establish
top-down packed 32-bit mode-zero storage from private owner records. On success
it invokes use exactly once while pinning storage/mappings and returns zero;
on rejection it returns -1 without invoking use. All pins end before return.
Unlock, release, resize, reset, protection changes, address reuse and arena
teardown must be serialized with that use. Never derive capacity from guest
words, committed pages or movie dimensions. Never cache a destination.

The adapter additionally validates exact base/pitch, positive pitch, nonzero
geometry/capacity, 64 MiB maximum, overflow-safe complete visible extent and
full owner-supplied capacity READ|WRITE access. The real binding/copy modules
validate object-page aliasing, source state, placement, flags and copy bounds.
Copy happens inside use, not after the lease expires. It writes no frame bytes
on ordinary preflight rejection. Missing/duplicate use or resolver failure
returns -1; a contract-violating resolver that invokes use and then reports
failure may already have copied pixels. The adapter cannot undo that write or
authenticate opaque owner facts. Duplicate use never performs a second copy.
There is no concurrent pinning implementation hidden in address-space queries.

**Production integration remains blocked.** The reviewed game call uses a
Glide framebuffer lock. No native Glide owner exposes this lease, and the
current GDI snapshot is neither a writable lease nor capacity evidence. The
injected resolver in this test is an authored allocation owner only. No
automatic Bink activation, boot/runtime adoption, presentation, audio, timing
parity, vendor colorimetry or independent FFmpeg correctness is claimed.
Existing modules and build rules were read-only.

## Verification

The test includes the unchanged authored PE/IAT fixture with its two fake TEB
symbols renamed locally so the real winshim supplies runtime TEB functions.
It links actual dispatcher/CPU/PE/audio adapters/winshim/arena and actual
binding/decoder bridge/frame session/copy. The authored lane supplies only the
low-level decoder, with two known frames and injected partial-open, metadata
and sticky decode failures. The real lane links FFmpeg and uses the existing
private `build/dbg_bliz.bik` copied into the unique ignored verification tree.
No game-derived bytes were placed in source or docs.

Both lanes exercise explicit installation, invalid replacement preservation,
unsupported open flags, real IAT/stdcall/EAX, file-close ownership, repeat decode,
early wait, rational schedule, held END, both pixel orders, every output/guard
byte against a separate decoder, bad capacity/geometry/pitch, unmapped tail,
read-only storage, missing lock, no-use/duplicate-use/failure resolver contracts,
wrong arena, clock failure/reversal, invalid object after close, repeated close,
new monotonic object slot, arena-first cleanup and provider-first destruction.
Clock and lock errors are also routed through actual imports in forked children
and must reach the import-specific fatal trap, never guest continuation.
Unmap failure injection, concurrent graphics leases and production Glide locks
are not tested.

Frozen run: `build/w37-cine-provider/verify-e1ug324l` (2026-10-07).
GCC and Clang with C11/-Wall/-Wextra/-Werror, plus Clang ASan/UBSan with leak
detection, all passed authored and real lanes. Each compiler ran sequentially
under nice 10. No aggregate or canonical build was run. The first exploratory
run `verify-6w3jn82i` failed because the test did not rewind the file cursor
after failed opens; the fixture was fixed before creating the final snapshot.

Exact commands for the recorded frozen run:

```sh
ulimit -c 0
bash build/w37-cine-provider/verify-e1ug324l/verify.sh > build/w37-cine-provider/verify-e1ug324l/results.log 2>&1
cat build/w37-cine-provider/verify-e1ug324l/results.log
python3 - <<'PYDRIFT'
import hashlib, json
from pathlib import Path
out = Path('build/w37-cine-provider/verify-e1ug324l')
m = json.loads((out / 'manifest.json').read_text())
drift = [p for p, h in m.items() if hashlib.sha256(Path(p).read_bytes()).hexdigest() != h]
print('input drift:', drift)
assert not drift
PYDRIFT
python3 tools/repo_guard.py tree
```

Actual output:

```text
authored provider: PASS frames=2 IAT/binding/copy/clock/lease/rollback/teardown
real provider: PASS frames=184 dimensions=640x240 IAT/binding/FFmpeg/copy/guards/teardown (no vendor parity)
authored provider: PASS frames=2 IAT/binding/copy/clock/lease/rollback/teardown
real provider: PASS frames=184 dimensions=640x240 IAT/binding/FFmpeg/copy/guards/teardown (no vendor parity)
authored provider: PASS frames=2 IAT/binding/copy/clock/lease/rollback/teardown
real provider: PASS frames=184 dimensions=640x240 IAT/binding/FFmpeg/copy/guards/teardown (no vendor parity)
input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Reproduce from current source

Create a unique frozen tree first; this manifest captures every compilation
input owned by this repository. FFmpeg headers/libraries are system inputs.
Missing FFmpeg development libraries or the private fixture is an explicit
real-lane not-run, not a request to install dependencies.

```sh
mkdir -p build/w37-cine-provider
out=$(mktemp -d build/w37-cine-provider/verify-XXXXXX)
export out
python3 - <<'PYFREEZE'
from pathlib import Path
import os, hashlib, json
out = Path(os.environ['out'])
paths = list(Path('runtime/include').rglob('*.h')) + list(Path('platform/host').glob('cine*.h'))
paths += [Path('platform/host/' + n + '.c') for n in (
    'cine_playback_provider', 'cine_binding', 'cine_decoder_bridge',
    'cine_frame_session', 'cine_frame_copy', 'cine_ffmpeg')]
paths += [Path('runtime/src/' + n + '.c') for n in (
    'audio_stub_adapters', 'dispatch', 'cpu', 'pe_image', 'address_space', 'winshim')]
paths += [Path('tests/astra_wave37/cine_playback_provider_test.c'),
          Path('tests/claude_wave4/audio_stub_test.c')]
manifest = {}
for p in paths:
    data = p.read_bytes()
    dest = out / 'src' / p
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(data)
    manifest[str(p)] = hashlib.sha256(data).hexdigest()
(out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
(out / 'real').mkdir()
(out / 'real/movie.bik').write_bytes(Path('build/dbg_bliz.bik').read_bytes())
PYFREEZE
```

Save the following as `$out/verify.sh`, then run `bash "$out/verify.sh"`.
This is the exact recorded compiler script:

```sh
#!/bin/bash
set -eu
out=$(dirname "$0")
src="$out/src"
sources=("$src/tests/astra_wave37/cine_playback_provider_test.c")
for n in cine_playback_provider cine_binding cine_decoder_bridge cine_frame_session cine_frame_copy; do sources+=("$src/platform/host/$n.c"); done
for n in audio_stub_adapters dispatch cpu pe_image address_space winshim; do sources+=("$src/runtime/src/$n.c"); done
for cc in gcc clang; do
 for lane in authored real; do
  extra=()
  if [ "$lane" = real ]; then extra=(-DD2R_CINE_BINDING_REAL "$src/platform/host/cine_ffmpeg.c" $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil)); fi
  nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g -DD2R_CINE_BINDING_PLAYBACK -I"$src/runtime/include" -I"$src/platform/host" "${sources[@]}" "${extra[@]}" -pthread -lm -o "$out/$lane-$cc"
  mkdir -p "$out/$lane"
  nice -n 10 "$out/$lane-$cc" "$out/$lane"
 done
done
for lane in authored real; do
 extra=()
 if [ "$lane" = real ]; then extra=(-DD2R_CINE_BINDING_REAL "$src/platform/host/cine_ffmpeg.c" $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil)); fi
 nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -DD2R_CINE_BINDING_PLAYBACK -I"$src/runtime/include" -I"$src/platform/host" "${sources[@]}" "${extra[@]}" -pthread -lm -o "$out/$lane-san"
 ASAN_OPTIONS=detect_leaks=1 nice -n 10 "$out/$lane-san" "$out/$lane"
done
```

Run the drift check above with the new output path. Keep all media and derived
outputs under this private build directory. Shared Makefile integration is a
proposal for its owner, not part of this change.
