# Independent review of the Bink rate query

Reviewer: `w32-cine-rate-review`. Result: no material correctness issue found
in the reviewed rate-query implementation. Production files were read-only.
Read `docs/FLEET.md`, `docs/fleet/README.md`, and `CINE_RATE.md`; no applicable
`AGENTS.md` was found in the worktree or inspected ancestor directories.

## Findings

- The reciprocal relation is correct: frames/second multiplied by
  seconds/tick must equal one frame/tick. Requiring stream duration to equal
  advertised frame count establishes the corresponding frame-tick count.
  A clock with two ticks/frame is conservatively rejected even if its total
  movie duration agrees. This matches the documented contract.
- Each cross product is widened before multiplication. Its largest possible
  value is `(2^32 - 1) * (2^31 - 1) = 9223372030412324865`, below `UINT64_MAX`.
  Positive time-base checks precede unsigned conversion. The header structure
  already rejects zero rate terms. Unreduced ratios remain valid without
  float comparison or normalization.
- A fresh local metadata value leaves rate words zero when rate agreement
  fails. Cache reset occurs before identity/structure early returns. The
  public query resets every non-null output before checking the handle or
  cached count. Count and mode remain independent of rate acceptance.
- Open selects the video stream, initializes its codec, and only then caches
  metadata. The getter reads that cache without advancing decode. The caller
  must honor the documented immutable borrowed-byte lifetime.
- The new native result is 20 bytes, with rate fields at offsets 12 and 16.
  Existing prefix fields retain their layout; old compiled 12-byte callers
  are incompatible and must be rebuilt. This is explicitly documented, not
  a claim of binary compatibility. Repository references use the current
  type rather than hardcoded output allocations or foreign declarations.
  Real-query consumers in `cine_metadata_query_test.c` and the active
  `cine_decoder_bridge.c` mask required count/mode bits, so the added bit does
  not reject successful queries. Synthetic assertions requiring `valid == 3`
  construct no usable stream clock, where that value remains correct.
  `platform/host/host.mk` includes `cine.h` as a prerequisite of both native
  cine targets. External/prebuilt consumers were not available to inspect.

The bridge is independently owned and active. Its scheduling/rate selection
policy is outside this review; its use of the enlarged output was inspected
only for caller compatibility. No bridge work or production change is proposed.

## Focused verification

Added `tests/astra_wave32/cine_rate_review_test.c`, using an authored metadata
envelope that never enters FFmpeg decoding. It exercises maximal cross
products with an unreduced clock, two near-equal mismatches that must not be
rounded into agreement, two-ticks/frame rejection, equivalent unreduced-clock
acceptance, early cache invalidation, and guarded full-size output resets.
Compile-time assertions cover size and appended field offsets. These extend
the previous evidence without repeating its broad suite or private decode.

Actual command:

```sh
nice -n 10 python3 build/w32-cine-rate-review/verify.py
```

Actual output:

```text
FROZEN /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w32-cine-rate-review/verify-0g3vr_hx
gcc compile exit 0
cine_rate_review: PASS (5 boundary clocks, early cache reset, 20-byte caller guards)
clang compile exit 0
cine_rate_review: PASS (5 boundary clocks, early cache reset, 20-byte caller guards)
Source drift: []
```

The runner copies the test, `cine.h`, and `cine_ffmpeg.c` into that unique
directory before compilation, saves their SHA256 hashes, exact compiler
argument arrays and logs, and checks those three live files for drift.
Each compiler runs sequentially at nice 10 with C11, `-Wall -Wextra -Werror`,
and UBSan with recovery disabled. No live production source is compiled.
Reviewed production hashes:

```text
cine.h        7ad850b762715d61aaf81bf8223b144ac5c2ce4b26fa110c451f525c8f4640d9
cine_ffmpeg.c 520baf8bcf26df5241bd808ba41ee57e9d69ee566d665b8d9186f16a8f8cd974
```

Additional actual command and output:

```text
$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Portable focused reproduction from the repository root (assertions enabled):

```sh
mkdir -p build/w32-cine-rate-review
review_out=$(mktemp -d build/w32-cine-rate-review/portable-XXXXXX)
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
    -fsanitize=undefined -fno-sanitize-recover=all \
    tests/astra_wave32/cine_rate_review_test.c \
    $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil) \
    -lm -o "$review_out/$cc" && nice -n 10 "$review_out/$cc" || exit 1
done
```

No global aggregate, canonical build, installed-library source verification,
new private decode, ABI test against precompiled consumers, or evidence-anchor
replay was performed. Root's reported GCC/Clang 6743 checks, 184-frame 12-fps
decode and anchor PASS remain prior evidence, not fresh claims by this review.
