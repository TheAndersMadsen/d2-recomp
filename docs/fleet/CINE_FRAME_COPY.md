# Bounded cinematic frame copy

`d2r_cine_frame_copy` is an opt-in host helper for copying explicitly described
backend pixels into a validated guest surface. It registers no imports and
implements no decoder, frame advance, timing, audio or presentation. Production
playback remains gated. The helper does not establish decoder colorimetry
parity with the original Bink converter.

## Source contract established before implementation

The existing [cine.h](../../platform/host/cine.h) defines VIDEO data as
interleaved RGBA bytes, width × height × 4, owned by the decoder until next
`d2r_cine_next` or close. [cine_ffmpeg.c](../../platform/host/cine_ffmpeg.c)
requests `AV_PIX_FMT_RGBA` from swscale and supplies destination pitch width × 4.
These source facts establish byte layout, not numerical equivalence to Bink's
CPU-dependent YUV conversion. No FFmpeg link or decoder call is needed here.

The new [header](../../platform/host/cine_frame_copy.h) requires a trusted host
to explicitly describe RGBA8 source bytes, positive byte pitch, readable byte
capacity, positive width/height and independently established zero dimension
mode. Format zero/unknown is rejected. Alpha is discarded. No RGB premultiplying,
YUV conversion, cropping, resampling or color adjustment occurs. A generic
backend must supply truthful values; a zero-initialized mode field does not
prove header mode. The helper cannot validate host allocation provenance.
Keep source storage alive and immutable throughout the call, and serialize
mapping changes, guest writes and decoder advancement through return.

The existing `d2r_cine_blit` was inspected for reuse. It scales/centers native
RGBA host surfaces and has neither the guest permission/capacity contract nor
the required output packing, so it cannot replace this helper. No equivalent
bounded guest cinematic copy helper was found.

## Supported output and rejection policy

The [frame ABI](../reversing/CINE_FRAME_ABI.md) and
[metadata](../../metadata/abi/cine_frames_verified.json) establish placement
`destination + y*pitch + x*4` and the inherited flag merge. The later
[pixel ABI](../reversing/CINE_PIXEL_ABI.md) and
[metadata](../../metadata/abi/cine_pixels_verified.json) resolve packing:

- Effective flags `copy_flags | (object_flags & 0x70030000)` equal to `2`:
  write B,G,R,0 bytes.
- Effective flags `0x10002`: write R,G,B,0 bytes.
- Every other effective value is rejected, including gray `0x20000`, scalar
  converter override `0x40000`, other formats and every nonzero scaling mode.
  Gray is deliberately absent because scalar/MMX rounding differs.

Both pitches must be positive. Negative and zero pitch are explicitly
unsupported; the movie-height argument is ignored for this positive-pitch
subset and never becomes a framebuffer capacity. Vendor raw object layouts
are not read. Host result codes are not vendor EAX values.

Destination address, full allocation byte capacity, visible width, surface
height and pitch come from independent host allocation/lock facts. The helper
checks visible row width, full pitch × surface height, x/y rectangle placement,
last written byte and the guest 4 GiB boundary using widened arithmetic.
Source extent is `(height-1)*pitch + width*4`; final source-row padding need not
exist. Both declared capacities are bounded to 64 MiB as an explicit policy.
It neither allocates a staging image nor trusts movie dimensions as surface
bounds. Missing/zero dimensions, NULL destination and impossible extents fail.

Before touching source pixels or writing anything, the complete declared
destination allocation must be an arena mapping with READ and WRITE permission.
READ is needed by the existing `d2r_mem_host_ptr` API; WRITE-only surfaces and
flat fallback storage are conservatively rejected. Mapping lifetime must be
externally serialized; preflight does not pin pages. Host pointer interval
arithmetic is checked, and overlapping source/destination storage is rejected.
Descriptors are copied before writes. Every returned rejection leaves guest
storage unchanged. Invalid host pointers, dishonest capacities or concurrent
mutation violate the trusted-host contract, and are not made safe by this API.

Each copied pixel's fourth byte is zero, independent of source alpha or prior
destination contents. Row padding and pixels outside the rectangle are
preserved. No alpha-enabled presentation policy follows from these zeros.

## Verification

The authored [fixture](../../tests/astra_wave28/cine_frame_copy_test.c) checks
channel-distinguishing exact pixels with two poison backgrounds, explicit and
inherited swap, unaligned/nonzero x/y destination, source/destination row
padding, source immutability, one-pixel and exact terminal-byte writes. Host
source storage ends at a PROT_NONE guard page; guest storage ends at an unmapped
page. Read-only, write-only and unmapped later rows fail before earlier rows
change. Invalid geometry also rejects an inaccessible source before reading it.

Rejections cover every unsupported copy-flag bit, all seven nonzero inherited
modes, unknown source format/mode, gray, NULL/zero fields, negative pitch,
short capacity, oversized dimensions/pitches, UINT32_MAX coordinate/address
wrap, SIZE_MAX capacity, full-allocation coverage outside the copied rectangle,
source alias and flat fallback. Rejection snapshots compare the entire readable
destination mapping, not just output pixels.

Executed from repository root:

```sh
nice -n 10 python3 build/w28-cine-copy/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

Final frozen run: `build/w28-cine-copy/verify-qywsj43k`. The ignored runner freezes
and hashes all five source/header inputs, uses sequential nice-10 compilers,
retains exact command JSON and compile/test logs in unique directories, and
checks live source drift. GCC and Clang use C11, Wall/Wextra/Werror, O1 and debug
symbols. Clang additionally runs ASan+UBSan with leak detection and no recovery.

```text
gcc: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
clang: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
clang-san: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
Source drift: none
```

Portable standalone command (no private assets required):

```sh
out=$(mktemp -d /tmp/d2r-cine-copy-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave28/cine_frame_copy_test.c platform/host/cine_frame_copy.c \
  runtime/src/address_space.c -o "$out/test"
"$out/test"
```

Use Clang with the same command; add `-fsanitize=address,undefined
-fno-sanitize-recover=all -fno-omit-frame-pointer` for its sanitizer lane and
`ASAN_OPTIONS=detect_leaks=1` when running. Keep assertions enabled.

## Integration gates

Read [BINK_BINDING_REVIEW](BINK_BINDING_REVIEW.md) and
[CINE_BINDING](../reversing/CINE_BINDING.md) before wiring anything.
Metadata owner w27 owns exact frame-count/mode work; its evidence and any
ongoing implementation are not replaced by this helper. No successful production
open/playback claim is made. The caller must still retain each decoded frame
until its separate copy operation, keep DoFrame idempotence separate from
NextFrame, publish truthful current/total fields and implement Wait independently.
Destination allocation/lock ownership, decoder metadata, frame sequencing,
colorimetry, sound and presentation remain integration gates.

No Bink registration, cine_binding, audio stubs, Winshim, boot, Makefile or host
build file changed. No aggregate/canonical build or gameplay run was performed;
those remain with their fleet owners. This focused fixture uses only authored
pixels, not movie assets or original converter output.
