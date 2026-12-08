# Bink exact header rate

The Bink-only metadata query adds `D2R_CINE_BINK_EXACT_RATE` (bit value 4)
and appended `uint32_t rate_num, rate_den`. These are the original, unreduced
header words in frames/second. They are zero unless the bit is set. Count and
mode validity, return codes, structural acceptance, general `get_info` and
playback activation are unchanged. Recompile consumers: this native result
structure grows from 12 to 20 bytes; it is not a stable binary ABI extension
for already compiled callers. No guest structure or imports changed.

## Provenance

Read alongside [metadata ABI](../reversing/CINE_METADATA_ABI.md),
[frame ABI](../reversing/CINE_FRAME_ABI.md), and
[query contract](CINE_METADATA_QUERY.md). That historical query document's
three-field layout is superseded here only for the appended rate fields/bit.

The exact local 1.14b DLL SHA256 is
`3cd2c70b7245d5d358a5d7d36c8ec68195818a3197cf02d72debeb6f7cd4f273`.
Its 44-byte header copy establishes the origin-relative words. Header +28/+32
flow through stack -0x18/-0x14 at 0x10007d5d and 0x10007d72, then into the
temporary object's +0x14/+0x18 at 0x10007d9e–0x10007da4. The object copy at
0x10008072–0x1000807f retains them. An explicit vendor rate override branch
exists at 0x10007d69–0x10007d9c: this query exposes the file rate, not such an
override. Wait's ordinary branch at 0x10009aa6–0x10009afb multiplies processed
frame distance by 1000 and the divisor, then divides by the numerator before
comparing elapsed milliseconds. This corroborates the numerator/divisor order;
it does not establish full timer or sound-service parity.

The saved FFmpeg demuxer `ffmpeg-bink.c` SHA256 is
`37861312f1eb24ea31d89999804e08c49015a8b6e3d6b770ec7688c188c8b5ae`.
Its lines 137–146 read these two words and set the reciprocal video time base;
line 296 increments video PTS by one. It reads advertised frame count into
stream duration. This is the prior owner's saved upstream source, not proof
of the installed library's exact revision. Therefore implementation additionally
requires agreement with the actual opened stream's clock and duration.

The Ghidra service catalogue was inspected read-only; this DLL is not loaded.
Existing private disassembly was reviewed without importing/mutating its project.
A fresh byte comparison against the local DLL confirmed all 88 instructions
in four selected header/copy/wait ranges. Private evidence, hashes and the
replay script reside under `build/w31-cine-rate/evidence/`; no binary bytes
or disassembly are included in tracked artifacts.

## Acceptance and arithmetic

After the existing BIKf/g/h/i structure, demuxer, codec tag and dimension gates,
require a valid video stream index, positive time-base terms, duration equal to
the advertised frame count, and exact integer equality:

`header_num * time_base.num == header_den * time_base.den`.

Both products are widened to uint64 before multiplication; even UINT32_MAX
multiplied by INT32_MAX fits. No float, guessed fps, average-rate field or
rounded rational establishes validity. Full unsigned header words can be
accepted when their ratio is exactly representable (e.g. UINT32_MAX divided
by UINT32_MAX with clock 1/1); unrepresentable approximations fail the equality.
Zero header words retain the previous whole-query structural rejection.
Clock disagreement or missing stream information clears only rate validity;
unknown modes independently retain count and possibly rate. Every query error
resets all rate words to zero and mode to UINT32_MAX. Cache refresh also resets
old values. Queries never advance decoding or depend on progress.

Consumers must widen their own deadline arithmetic and check subsequent
multiplications. This change supplies provenance, not a scheduling policy,
BinkWait implementation, vendor sound synchronization or playback registration.

## Actual verification

Frozen source run: `build/w31-cine-rate/verify-gvo1zijv`.
Commands executed from the repository root:

```sh
nice -n 10 python3 build/w31-cine-rate/verify.py
nice -n 10 python3 build/w31-cine-rate/evidence_check.py
nice -n 10 python3 tools/repo_guard.py tree
```

The runner records exact commands, frozen source hashes and logs, and uses one
nice-10 compiler at a time. GCC and Clang both pass structural, lifecycle and
rate tests, then separately report `cine_test: 6743 checks, 0 failures`.
Source drift: `[]`. A further Clang ASan+UBSan synthetic run uses the frozen
sources and retained `clang-san.command.json`; it does not repeat real decoding.

One GCC real decode, bounded by 4096 events and a 60-second process timeout:

```text
real clock: rate=12/1 video=184 audio=353 duration=15.333333000 last_pts=15.250000000 EOF=true errors=0 PASS
```

Every video event PTS equals its zero-based index times 1/12 within 1e-9
seconds. Duration matches 184/12 within the container's microsecond rounding.
Metadata remains unchanged at EOF. Audio events were counted, not synchronized
or presented. Clang and sanitizer omit the private input and explicitly skip
real decoding. One real BIKi stream is not real coverage of all four versions.

Synthetic cases cover all supported signatures, truncated prefixes, unsupported
versions, zero terms, extent overflow, uint32 boundary ratios, unreduced ratios,
clock mismatch/nonpositive values, missing stream/duration, independent mode
validity, and unknown-output/cache reset. Malformed envelopes never reach FFmpeg.
Local DLL anchors: `PASS [33, 19, 4, 32]`. Repo guard: zero violations.
No full aggregate, canonical rebuild, boot, audio device or playback activation.

Portable reproduction (no private sample; run from repository root):

```sh
out=$(mktemp -d build/w31-cine-rate/portable-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host tests/astra_wave31/cine_rate_test.c \
  platform/host/cine_binding.c runtime/src/audio_stub_adapters.c \
  runtime/src/winshim.c runtime/src/address_space.c \
  $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil) \
  -pthread -lm -o "$out/rate"
nice -n 10 "$out/rate"
```

The test includes cine_ffmpeg.c and the prior lifecycle fixture; do not link
them separately. Keep assertions enabled. Replace GCC with Clang for the second
lane; sanitizer flags are `-fsanitize=address,undefined
-fno-sanitize-recover=all -fno-omit-frame-pointer`.
