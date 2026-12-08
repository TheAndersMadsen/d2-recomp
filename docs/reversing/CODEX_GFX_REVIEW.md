# Codex graphics decoder review

Reviewed on 2026-10-07 in the shared fleet worktree. Scope: independently
authored DC6, DCC and DAT/PL2 parsers, their public headers, and synthetic
tests. No game code or asset bytes are included in this report or fixtures.
Private inputs were read from existing `build/assets/` files; there was no
archive enumeration or extraction. Verification ran on a Linux arm64 host
with GCC 16.1.1 and Clang 22.1.8. macOS/iOS builds and execution were not tested.

FILES:

- `runtime/include/d2r/dc6.h`, `runtime/src/dc6.c`, `runtime/src/dc6_test.c`
- `runtime/include/d2r/dcc.h`, `runtime/src/dcc.c`, `runtime/src/dcc_test.c`
- `runtime/include/d2r/d2pal.h`, `runtime/src/d2pal.c`, `runtime/src/d2pal_test.c`
- `docs/reversing/CODEX_GFX_REVIEW.md`

Only these owned tracked files were edited. Temporary harnesses, binaries,
logs and private smoke hashes are under `build/codex-graphics_decoders/`.
No git writes or subdelegation were performed.

## Findings and changes

1. **DC6 decode errors had the wrong sign.** The public contract returns
   `width*height` on success and a negative error on failure, but the
   implementation returned positive error enums. Small positive errors
   could therefore look like valid pixel counts. Decode failures now return
   `-D2R_DC6_ERR_*`; parse errors retain their positive enum values.
   `d2r_dc6_errstr` accepts both conventions. The active asset viewer's
   negative-result checks now receive the promised behavior.
2. **PL2 green/blue tone tables pointed inside the red table.** Their starts
   were `0x5A401` and `0x5A402`; three consecutive 256-byte LUTs require
   `0x5A400`, `0x5A500`, `0x5A600`. The existing linear markers accidentally
   matched a one-byte shift and a one-table shift. New distinct patterns
   check every byte of each tone table. Layout evidence is
   `docs/reversing/GFX_FORMATS.md` and the separate tone-transform fields in
   the local reference's `d2pl2/pl2.go`; only layout facts were used.
3. **DCC top-row calculation could overflow signed 32-bit arithmetic.**
   Even a representable final top row can overflow the intermediate
   `y_offset - height`. Compute it in `int64_t`, then validate before
   narrowing. Zero-width/height frames are rejected as bad dimensions.
   Signed 1-bit and 32-bit extrema have hand-written fixtures. Signed
   conversion in both decoders now avoids implementation-defined unsigned
   to signed narrowing.
4. **DCC moving equal cells could corrupt their source.** Row `memcpy`
   permits overlapping spans, and top-to-bottom copying overwrites unread
   source rows when a cell moves down. Use `memmove` for each span, choosing
   bottom-to-top order for a downward move. Nonperiodic pixel patterns test
   upward/downward and left/right shifts. Equal cells with changed size
   still clear to transparent index zero.
5. **DCC reads could cross stream and direction boundaries.** Every bit
   reader now has an exclusive bit limit. Equal-cell, mask, encoding and
   raw-code streams stop at their declared ends; pixel codes stop at the
   next greater direction offset or file end. Out-of-order and duplicate
   direction offsets work. Compression flags determine whether a stream
   must supply bits, so a present but empty stream cannot silently fall
   back to another coding mode. Reading past a limit returns an error;
   unused declared bits remain observable through `streams_exact`.
6. **DCC displacement codes could wrap before validation.** Previously a
   code such as 256 narrowed to `uint8_t` before the palette-range check.
   Validate the full code first and stop invalid displacement chains early.
   A synthetic out-of-range chain is rejected.
7. **DCC could report success with missing frame pixels after allocation
   failure.** Failed frame bitmap allocation now returns `NOMEM` and frees
   earlier outputs. Pixel-buffer totals/cursors use checked `size_t`
   arithmetic rather than a potentially wrapping 32-bit aggregate count.
   A private link-time allocation harness covers all nine `malloc` sites
   reached by a one-cell decode, including its final pixel buffer.

Public function signatures, enum values and structure layouts are preserved.
Free functions now clear the released structures. File-loader errors clear
their owning outputs, and a failed PL2 parse cannot expose stale pointers.

DC6 synthetic fixtures additionally cover bottom-up/top-down orientation,
negative and extreme placement offsets, short/empty rows, literal index
zero, a zero-length literal control, maximum transparent skips, row
overruns, caller output guards, two directions, reordered/shared frame
pointers and output reuse. Synthetic file construction explicitly writes
little-endian integers.

DCC fixtures exercise two-pass multi-frame inheritance, partial masks,
unaligned frame boxes, bit-phased raw streams, palette index zero, equal
cells and independently owned output frames. DC6 output belongs to the
caller; parsed DC6/DCC/PL2 input is borrowed. Decoded DCC pixel allocations
remain valid after releasing the parsed file/input. Optional DCC bytes and
bottom-up DCC frames remain unsupported and return the existing error.

## Verification

Exact expanded compiler commands, test stdout/stderr and exit codes are in
the private log files below. The runner links each decoder test directly
with its decoder and `address_space.c`; it does not depend on another
agent's partially edited Makefile dependencies. `D2R_TEST_TMPDIR` confines
the palette file fixture to the review's build directory.

Command:

```sh
python3 build/codex-graphics_decoders/verify.py
```

Output:

```text
dc6 gcc: PASS
dcc gcc: PASS
d2pal gcc: PASS
dc6 clang: PASS
dcc clang: PASS
d2pal clang: PASS
dc6 asan-ubsan: PASS
dcc asan-ubsan: PASS
d2pal asan-ubsan: PASS
Full commands/output: build/codex-graphics_decoders/verification.log
```

Normal builds use C11, `-O2 -g -Wall -Wextra -Werror`; sanitized Clang
builds use `-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined
-fno-omit-frame-pointer`. Sanitizer runs set
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`. Existing truncation and
per-byte garbling loops and 300 random DCC buffers also run in these tests.

For an independent command without the private runner:

```sh
cc -std=c11 -O2 -g -Wall -Wextra -Werror -Iruntime/include \
  -o build/codex-graphics_decoders/dc6_gcc \
  runtime/src/dc6_test.c runtime/src/dc6.c runtime/src/address_space.c
```

The same expanded command with `dcc` or `d2pal` is in `verification.log`.

Allocation-failure command:

```sh
clang -std=c11 -O1 -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer -Iruntime/include \
  -Wl,--wrap=malloc -o build/codex-graphics_decoders/dcc_alloc_test \
  build/codex-graphics_decoders/dcc_alloc_test.c runtime/src/dcc.c
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  build/codex-graphics_decoders/dcc_alloc_test
```

Output:

```text
dcc: all 9 malloc failures, including frame pixels, return NOMEM without leaks
```

Original-implementation regression command:

```sh
python3 build/codex-graphics_decoders/regressions.py
```

It reads original owned decoder sources with `git show HEAD:...` into
the private build directory, then runs six new fixtures against them.
All six fail as expected: DC6 error sign, PL2 tone offsets, DCC signed
overflow, moved equal-cell corruption, substream overread and crossing
the next direction boundary. Full commands/errors are in
`build/codex-graphics_decoders/original-regressions.log`. No index or
repository history is modified by these read-only git operations.

Private smoke command:

```sh
python3 build/codex-graphics_decoders/private_smoke.py
```

Output:

```text
Private smoke: PASS; DC6 22 frames, DCC 192 frames / 16 exact directions, 13 DAT palettes, PL2 256 RGB entries + 3 tone tables.
C indices and coordinates match tools/celview.py for every tested frame.
No archive scan/extraction performed; private read-only inputs, hashes in build/codex-graphics_decoders/private-smoke.json.
```

This compares every frame of two already-extracted DC6 files and all
directions/frames of one already-extracted DCC file against the independent
Python decoder. All tested DCC directions have `streams_exact=1`. Thirteen
DAT palettes are checked against independent BGR-to-`0xAABBGGRR` packing;
PL2 base RGB channels and all three tone tables are checked directly.
Asset paths and per-frame hashes remain in the private JSON report.

Repository integration command:

```sh
D2R_TEST_TMPDIR=build/codex-graphics_decoders make poc test runtime
```

Observed output includes:

```text
fib(10) = 55
PASS: recompiled x86 matched expectation
test_pe: PASS (headers, sections, imports, exports, relocations)
runtime/src/winshim.c:524:9: error: implicit declaration of function 'vm_overlap'
runtime/src/winshim.c:525:9: error: implicit declaration of function 'vm_insert'
runtime/src/winshim.c:525:39: error: 'D2R_VM_KIND_HEAP' undeclared (first use in this function)
make: *** [Makefile:37: build/winshim_test] Error 1
exit=2
```

The full output (including further VM declaration-order failures) is in
`build/codex-graphics_decoders/make-poc-test-runtime.log`. This failure is
in another agent's active, unowned file. No changes or retries were made
to that work; the isolated graphics checks complete independently.

Commands:

```sh
git diff --check -- runtime/include/d2r/dc6.h runtime/src/dc6.c \
  runtime/src/dc6_test.c runtime/include/d2r/dcc.h runtime/src/dcc.c \
  runtime/src/dcc_test.c runtime/include/d2r/d2pal.h runtime/src/d2pal.c \
  runtime/src/d2pal_test.c
python3 tools/repo_guard.py tree
```

Output: diff check exits zero with no output; repo guard prints:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

STATUS: Decoder review and fixes done; isolated C11/compiler/sanitizer/private
asset checks pass. Global runtime verification is incomplete because the
observed winshim build failure prevented the aggregate runtime target from
running. Apple targets remain untested.

PROPOSALS: The winshim owner should resolve its declaration-order build
failure before root reruns the aggregate checks. Root can link this report
from graphics/fleet documentation; no Makefile dependency change is required
for these decoder tests. The existing asset-viewer negative DC6 error checks
are compatible; its files and the palette/video/MPQ modules were not edited.

NEXT: Integrate the decoder fixes with the active viewer, then run its
directory-backed cursor/menu/DCC playback smoke and the aggregate checks
after the other owners' edits settle.
