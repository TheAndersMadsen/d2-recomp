# Portable indexed software raster primitives

Status: implemented and tested on Linux aarch64 (2026-10-07). This module is
independently authored C11 using synthetic pixels only. It does not implement
or assert the original game-driver table ABI, and original game rendering is
not running through it. No binaries, disassembly, assets, or translated game
code were consulted or included.

## Native integration contract

The API is in `runtime/include/d2r/raster.h`; implementation and standalone
tests are `runtime/src/raster.c` and `runtime/src/raster_test.c`. It reuses
`d2r_surface` from `video_driver.h` without changing that descriptor or the
backend vtable. Each pixel is one palette index, rows run downward, and pitch
is a positive byte stride at least the visible width. Surface indices remain
borrowed from the caller.

- `d2r_raster_validate(surface, bytes_available)` checks structural validity
  and storage for the entire visible surface without reading its pixels.
- `d2r_raster_fill(dst, dst_bytes, rect, index)` fills a clipped rectangle.
- `d2r_raster_blit(dst, dst_bytes, dst_x, dst_y, src, src_bytes, src_rect,
  options)` copies the requested source rectangle with linked clipping.

`d2r_raster_rect` has signed `int32_t` x/y and unsigned `uint32_t` extents.
Rects are half-open: `[x,x+w)` by `[y,y+h)`. Destinations also have signed
`int32_t` placement coordinates. Negative screen/source positions are allowed;
there is no unsigned conversion before clipping. Source rect top-left maps
to the requested destination coordinate: removing pixels from a source edge
also advances the corresponding destination edge. For example, source x=-1
placed at destination x=0 leaves destination column 0 unchanged and puts
source column 0 at destination column 1.

NULL blit options mean opaque copy without remapping. Options can enable a
transparent source index and supply a 256-byte index-to-index translation
table for lighting or recoloring. Transparency tests the original source
index before remapping. A skipped pixel preserves its old destination byte;
an opaque pixel mapped to the transparent key is still written. Index zero
has no special meaning unless explicitly configured as the key.

The translation table must contain 256 readable bytes. It may alias either
pixel allocation: the implementation snapshots it before any destination
writes, just like source pixels. Descriptors, rectangles and options must be
valid objects outside the destination's writable pixels. Callers synchronize
access; concurrent pixel or map writes are outside this contract.

DC6 decoded canvases are tightly packed width-by-height arrays with zero
transparent pixels. DCC frame `pixels` likewise has pitch `box_w`, dimensions
`box_w`/`box_h`, and zero transparency. Wrap these arrays in a local
`d2r_surface` and pass their actual remaining allocation length. Decoder
headers preserve placement information; the caller chooses a top-left
screen position after resolving those offsets/anchors. This raster layer
does not infer game-specific anchoring or flip already decoded rows. Combine
screen coordinates and frame offsets in `int64_t`, range-check before
converting to this API's signed 32-bit placement.

After a successful draw the caller owns dirty-region tracking. Add a clipped,
nonnegative destination region to `d2r_dirty_add`, then use the existing
palette conversion/upload path described in `VIDEO_ABI.md`. A conservative
full-visible-surface dirty rect also works. The raster module itself neither
calls palette conversion nor uploads/presents pixels, and makes no claims
about the packed-color/Metal contract in that separate module.

## Validation and overlap guarantees

Every operation validates both descriptor and full visible storage before
clipping, including operations whose requested rect is empty or outside.
The caller supplies remaining bytes starting at each `indices` pointer;
this is essential for subviews into a shared allocation. Required visible
span is `(h-1)*pitch+w`, so padding after the final visible row is optional.
Inter-row padding and all bytes outside the clipped destination are preserved.

The span expression widens before multiplication, checks `SIZE_MAX` and
`PTRDIFF_MAX`, and checks the supplied byte length before pointer arithmetic.
Signed clipping uses `int64_t` intermediate intervals, including for
`INT32_MIN` positions and `UINT32_MAX` extents. Scratch multiplication has
its own explicit representation checks. No relational comparison or
subtraction of unrelated pointers is used to identify overlap.

Pitch shorter than width returns `D2R_RASTER_ERR_PITCH`. NULL descriptors,
required pixel pointers or required rect pointers return `ERR_ARG`.
Unrepresentable spans return `ERR_OVERFLOW`; short allocations return
`ERR_BOUNDS`. A surface with either dimension zero requires no pixel storage
and may have NULL indices, but its pitch must still be at least its width.
Zero-area or fully clipped draws on valid surfaces return `D2R_RASTER_OK`
without touching pixels, reading the translation table, or allocating scratch.

A nonempty blit first copies **every clipped source pixel** into a packed
temporary buffer before writing any destination pixel. This gives snapshot
semantics for left/right/up/down/diagonal moves, identical source and
destination, and different pitches or base pointers into the same allocation.
Translation and transparency have the same semantics under overlap.
Allocation failure returns `ERR_NOMEM` without destination writes. All other
errors likewise preserve the destination. C cannot verify whether a caller's
claimed allocation length or non-NULL pointer is truthful.

## Limitations

Every nonempty blit allocates `clipped_width * clipped_height` bytes and
performs a source copy, even when the surfaces are disjoint. This favors
portable correctness over throughput while the video seam is being mapped.
There are no performance claims, scratch-pool API, SIMD paths, alpha blends,
scaling, rotation, negative pitches, coverage masks, custom scissor rects,
or original game ABI thunks. A future optimization must preserve complete
snapshot semantics and allocation-error behavior, especially for differently
pitched aliasing views. No macOS/iOS build or device testing was performed
on this Linux host.

## Verification

The test has no dependency on palette.c or either sprite decoder. It links
with `raster.c + address_space.c`, which matches the existing generic Makefile
rule. No Makefile or dependency-list change is required. All test inputs are
synthetic. The reference scans destination pixels instead of reproducing the
implementation's interval-clipping algorithm, then compares whole buffers.

Coverage includes explicit pixel fixtures, each clipping edge, negative source
and destination coordinates, empty/outside rects, padded independent pitches,
minimal final-row storage and guard bytes, all 256 translation entries,
nonzero transparent keys, transparency-before-translation, 25,600 grid cases,
signed-coordinate/extent extremes, every same-surface overlap direction,
4,096 deterministic shared-allocation view cases, maps aliasing source,
destination or both, and atomic failure for invalid descriptors/storage.

Strict C11 build and run (compiler emits no warnings):

```sh
mkdir -p build/codex-raster
cc -std=c11 -O0 -g -Wall -Wextra -Werror -pedantic -Iruntime/include \
  -o build/codex-raster/raster_test runtime/src/raster_test.c \
  runtime/src/raster.c runtime/src/address_space.c
build/codex-raster/raster_test
```

ASan/UBSan build and run (no sanitizer diagnostics):

```sh
clang -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer -Iruntime/include \
  -o build/codex-raster/raster_test_san runtime/src/raster_test.c \
  runtime/src/raster.c runtime/src/address_space.c
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  build/codex-raster/raster_test_san
```

Both runs print:

```text
runtime raster: PASS (25600 grid cases, 4096 overlapping-view cases; edges, padding, transparency, maps, extremes, validation, empty)
```

A test-only fixture under ignored `build/codex-raster/alloc_failure_test.c`
injects an always-failing allocator by compiling only `raster.c` with
`-Dmalloc=d2r_test_malloc`; production sources require no test hooks. Under
ASan/UBSan this confirms `ERR_NOMEM` and unchanged pixels, plus zero allocator
calls for empty/outside/invalid operations. Its output is:

```text
runtime raster allocation failure: PASS (no writes; empty/outside/invalid skip allocation)
```
