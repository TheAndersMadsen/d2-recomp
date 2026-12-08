# Opt-in real decoder to frame-session bridge

The new [bridge](../../platform/host/cine_decoder_bridge.h) composes the existing
`d2r_cine` decoder with [frame session](CINE_FRAME_SESSION.md) and
[frame copy](CINE_FRAME_COPY.md). It owns one decoder and one bounded RGBA cache.
It does not register imports, write guest movie-object fields, activate playback,
or output audio. Decoder and session APIs are unchanged.

## Ownership and accepted metadata

`d2r_cine_decoder_bridge_open` borrows immutable movie-origin bytes through close.
It queries the actual decoder for dimensions and
[validated Bink metadata](CINE_METADATA_QUERY.md), requiring advertised count,
known dimension mode zero, positive dimensions and at most 64 MiB of pixels.
Input length is also limited to 64 MiB. No count is inferred from duration or
frames decoded so far. Unsupported metadata closes the decoder before returning.
Open failures clear the output and release partial decoder ownership.

The rate comes from `d2r_cine_get_bink_metadata` with
`D2R_CINE_BINK_EXACT_RATE`, as specified in [CINE_RATE.md](CINE_RATE.md).
Pass `0, 0` to select it automatically. Existing positive explicit caller inputs
remain source-compatible assertions: exact rational equality is required using
uint64 cross products. Equivalent unreduced ratios are accepted, but returned
metadata always preserves the decoder's original words. A mismatch or one zero
caller term returns INVALID. A failed metadata query, missing rate validity bit,
or zero query term returns UNSUPPORTED even with explicit caller input. All
post-open failures close the decoder and clear the output. No fps inference or
header parsing is duplicated in this bridge. Consumers must rebuild against the
enlarged native metadata structure; this is not old-binary ABI compatibility.

Caller usage, with return values checked at each step:

```c
d2r_cine_decoder_bridge_open(&bridge, bytes, length,
    0, 0, error, sizeof error);
d2r_cine_decoder_bridge_metadata(bridge, &metadata);
d2r_cine_frame_session_create(&session, &metadata,
    d2r_cine_decoder_bridge_source, bridge);
/* session_do_frame(now_ns), session_copy(...), session_next(), session_wait(...) */
d2r_cine_frame_session_destroy(session);
d2r_cine_decoder_bridge_close(bridge);
/* bytes may now be released */
```

All calls and lifetimes must be serialized externally. Destroy the attached
session before closing the bridge. Do not drive the bridge's selector directly
while an attached session owns sequencing. The callback context is borrowed by
the session; the session does not close the bridge. The bridge does not retain
or own guest memory.

## Sequencing, cache and termination

Frames start at one. The bridge accepts only the current cached frame or the
immediately following frame. Backward and skipped requests are rejected without
decoding or changing the cache. Repeated decode-current and repeated session
DoFrame do not consume events. Returned descriptors are cleared on failure.

Audio events are consumed and discarded while locating video. Video RGBA bytes
are copied into the bridge cache, whose address and content remain stable until
the next accepted decode request or close. Dimensions are checked again at each
video event. Each request is bounded to 4096 decoder events; exceeding this limit
is a sticky failure, not EOF. This is an event bound, not a timeout inside an
individual decoder call.

The bridge preserves distinct terminal results: clean END, EARLY_EOF before the
advertised count, DECODE_ERROR, EXTRA_FRAME after the advertised count, and
EVENT_LIMIT. The callback translates any non-success to the session's generic
SOURCE_ERROR; `terminal()` and `error()` preserve the detailed cause. Terminal
results persist for subsequent accepted requests. Invalid or unsupported
requests do not replace that terminal cause.

The existing session deliberately holds its final frame and returns session END
without further decoding. That is **not evidence of decoder EOF**. After the
session is destroyed, a direct request for `total_frames + 1` explicitly drains
remaining audio and distinguishes clean EOF from extra video/error. The fixture
uses this step to establish actual EOF. It never requests decoder skip.

## Executed checks

Current frozen verification: `build/w32-cine-rate-integration/verify-hx5nxv8b`.
Predecessor runner/results were read before testing:
`build/w31-cine-bridge/verify.py` and `verify-oieoddvi`. Rate provenance and root
verification remain in `build/w31-cine-rate/verify-4bugrgdp`; this integration
uses the actual current decoder query, without rerunning its general suite.

```sh
nice -n 10 python3 build/w32-cine-rate-integration/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

One nice-10 compiler at a time, C11 `-Wall -Wextra -Werror -O1 -g`:
GCC, Clang and Clang ASan+UBSan with leak detection each reported:

```text
authored bridge: PASS checks=24838 opens=30 closes=30 (failure cleanup; not codec proof)
```

GCC additionally ran one real lane (Clang/sanitizer real lanes were omitted):

```text
real bridge: PASS advertised=184 copied=184 audio_discarded_reference=353 EOF=true rate=12/1 dimensions=640x240 checks=345934921
Source drift: none
```

Exact argv, logs, frozen sources/media, SHA256 hashes and drift results reside
in that run. Every test process has a 60-second timeout; real input is bounded
to 256 advertised frames and each video request to 4096 decoder events.
No aggregate, canonical build or boot was run. Additional authored cases cover
query error despite populated output, missing validity bit despite nonzero words,
either zero query term, rejection even with caller input, automatic selection,
exact/equivalent explicit ratios, mismatches, full unsigned boundary products,
unchanged decode progress and balanced cleanup. Deliberately wrong floating fps
cannot influence selected metadata.

The [authored fixture](../../tests/astra_wave31/cine_decoder_bridge_test.c) links
controlled implementations of the frozen decoder symbols only in its default
lane. It exercises partial-open cleanup, metadata rejection, early EOF, error
with untouched event kind, extra video, audio-event exhaustion, invalid events,
null pixels and changed dimensions. It checks sticky session failures, balanced
open/close counts, rational timing, non-consuming seeks, decode idempotence and
cache independence by overwriting the authored decoder's output buffer. These
are boundary/lifetime tests, not codec evidence. Allocation-failure injection is
not covered; sanitizer runs observed no leaks on exercised paths.

The `D2R_CINE_BRIDGE_REAL` lane links the actual decoder implementation and opens
the private BIKi sample independently through the bridge and a reference decoder.
All 184 frames are compared byte-for-byte with the independently decoded RGBA.
Every frame passes through the actual session and copy helper into a real arena:
both B,G,R,0 and R,G,B,0 output orders, every zero alpha byte, destination borders,
row padding, trailing mapped bytes and unsupported-copy no-write behavior are
checked. The reference stream emits 353 discarded audio events; both streams
reach EOF. The bridge's count/dimensions/mode match the query-derived facts
required by `d2r_cine_binding_info`. No guest lifecycle registration or movie
object is created in this fixture; the earlier lifecycle evidence remains in
[CINE_METADATA_QUERY.md](CINE_METADATA_QUERY.md).

For the real BIKi sample, the bridge receives `0/0`; its selected raw rate is
compared with an independent actual decoder query before any frame is consumed.
The fixture also opens with the matching explicit rate and rejects a mismatched
rate. It takes only a movie path, never caller-provided rate words or header
reads. This is one real version/sample, not coverage of every supported format.

Actual decoder pixels are the input contract. Matching them establishes frame
routing and copy semantics, not vendor colorimetry, all-format codec correctness,
vendor audio synchronization, presentation, guest playback or boot parity.

## Portable authored verification and integration handoff

No FFmpeg dependency or private media is needed for the authored lane:

```sh
mkdir -p build/w32-cine-rate-integration
out=$(mktemp -d build/w32-cine-rate-integration/portable-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iplatform/host -Iruntime/include \
  tests/astra_wave31/cine_decoder_bridge_test.c \
  platform/host/cine_decoder_bridge.c platform/host/cine_frame_session.c \
  platform/host/cine_frame_copy.c runtime/src/address_space.c \
  -lm -o "$out/bridge"
nice -n 10 "$out/bridge"
```

Use Clang with identical flags; sanitizer flags are
`-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`.
Keep assertions enabled. For the real lane, add `-DD2R_CINE_BRIDGE_REAL`,
`platform/host/cine_ffmpeg.c` and pkg-config flags for libavformat, libavcodec,
libswscale, libswresample and libavutil, then supply only movie-path. Real fixtures are bounded to 256
advertised frames. Private sample availability must be reported explicitly.

Build registration belongs to w32buildfinish; Apple CMake belongs to
w28-identity-repair. This package proposes only a focused optional test lane.
Production activation and sole boot/canonical ownership remain elsewhere.

Exact link closure: authored lane uses the five C sources listed above; real
adds only `platform/host/cine_ffmpeg.c` and pkg-config libraries `libavformat`,
`libavcodec`, `libswscale`, `libswresample`, `libavutil`, plus `-lm`. No
`cine_binding.c`, audio adapters, winshim, guest registration, SDL or canonical
archive is linked. Project include dependencies are the bridge/session/copy
headers, `cine.h`, `cine_binding.h`, and runtime `d2r/address_space.h` plus `d2r/audio_stub_adapters.h` (included
by the fixture’s binding header; its implementation is not linked). The frozen
manifest conservatively includes every runtime `d2r/*.h`; compiler-generated
`dependencies.txt` records the precise project closure. The installed FFmpeg
libraries/system headers are external unfrozen dependencies. Production changes
are confined to the new opt-in bridge pair. Boot owner is w32bridgeexit.
