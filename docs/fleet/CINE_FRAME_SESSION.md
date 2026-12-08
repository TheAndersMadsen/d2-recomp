# Opt-in cinematic frame session

The [session helper](../../platform/host/cine_frame_session.h) provides generic,
backend-neutral frame orchestration. It is not a decoder, vendor object, import
adapter, or playback implementation. It registers nothing and has no FFmpeg,
SDL, sound, binding, boot, or production build dependency. The authored test
provider is confined to the test; it is not a fallback decoder.

## Evidence and supported policy

[CINE_FRAME_ABI](../reversing/CINE_FRAME_ABI.md) establishes that DoFrame decodes
current without advancing, repeated decoding is guarded, NextFrame changes the
selected frame separately, and Wait returns zero when ready and nonzero early.
The game copies and compares current with total before advancing, and can revisit
the final decoded frame. This helper preserves those sequencing properties.

The host API deliberately differs from vendor entrypoints:

- Create selects frame 1 without calling the source. Successful DoFrame requests
  that exact frame once and retains its descriptor. Repeated successful DoFrame
  calls do not call the source again. They never advance, sleep, or enforce Wait.
- Next requires successful decode, selects current+1, and invalidates the cached
  descriptor without decoding. Copy before the next DoFrame fails. The source
  is called strictly in ascending order; there is no seek or hidden frame skip.
- At current==total, Next returns END and retains the frame indefinitely. Vendor
  Next itself wraps to 1, but the reviewed game caller avoids that call. This is
  an explicit bounded caller policy, not an implementation of vendor wrapping.
- Source callback failure or a malformed returned frame is sticky. Subsequent
  decode/advance fail without retrying a possibly consumed backend event. No EOF
  inference, count adjustment, frame fabrication, or decoder recovery occurs.
- Session result codes are host diagnostics, not vendor EAX. In particular the
  vendor DoFrame zero-return behavior is not used as a decode-success test.

## Explicit source and metadata contracts

Create accepts a copied host metadata snapshot with explicit known bits for
exact total count, verified dimension mode, and exact rational rate. All three
bits must be present, with no unknown bits. Count, width, height and both rate
components must be positive. Only known dimension mode zero is supported;
unknown/other modes reject. Tight RGBA image size must fit the copy helper's
64 MiB policy. No count is estimated from duration/fps or decoder progress.

The borrowed callback receives the one-based selected frame number and must
return that frame as truthful top-down RGBA8 storage, positive byte pitch,
capacity, dimensions matching metadata, and explicit dimension mode zero.
The helper checks descriptors before marking the frame decoded. The backend
must keep pixels alive and immutable until its next callback or destruction
of the session, and must itself remain alive through session destruction.
Destroy frees only helper state; it neither closes nor frees the backend.
Invalid pointers or dishonest capacities remain host contract violations.
All calls, decoder activity, and memory mappings must be externally serialized;
callbacks must not reenter. An interleaved decoder adapter would need its own
bounded event handling and sound policy; none is supplied here.

The active metadata query in cine.h/cine_ffmpeg.c remains untouched. Its exact
count and verified-mode facts can be explicitly translated by a future owner,
but this helper's known-bit namespace is separate. The query does not currently
supply an exact rational rate. Floating `get_info().fps` is guessed metadata and
must not be promoted to a known exact rate. A future bridge must establish that
rate independently before creating a session. This package does not claim that
real-media metadata-to-session integration is ready.

## Clock and copy behavior

DoFrame and Wait accept caller-injected monotonic nanoseconds; no ambient clock
is read. The first successful DoFrame establishes origin. The selected frame's
deadline is `origin + floor((current-1)*1000000000*rate_den/rate_num)`.
Implementation carries the division remainder at each advance, avoiding both
cumulative truncation drift and a potentially overflowing frame-count product.
Deadline addition overflow is a sticky CLOCK_ERROR, without advancing.

Wait is a pure query returning 0 ready, 1 early, and -1 on invalid session,
sticky error, or a timestamp before origin. Before first decode it returns 0.
DoFrame also rejects timestamps before origin, without poisoning the session.
Monotonicity between individual calls is the caller's responsibility: only the
origin lower bound is checked, and Wait does not mutate timing state. The
already-selected frame's deadline remains unchanged after decoding, including
the final frame. Late calls are immediately ready and do not rebase the schedule.
There is no vendor timer wrap, pause/service, Sleep(0), lateness rebasing, sound
synchronization, or full timing parity. Zero rate is rejected rather than
imitating the vendor zero-rate ready branch.

Copy delegates to the completed [frame-copy helper](CINE_FRAME_COPY.md), using
only the cached successfully decoded source. It never decodes or advances.
Detailed copy results propagate unchanged; invalid/not-decoded/failed sessions
return COPY_INVALID. Its positive-pitch, explicit guest surface, permissions,
bounds, alias, flags and packing rules remain authoritative. Rejected copies
do not poison sequencing. No guest current/total fields are published by this
helper; a future binding must do that explicitly.

## Verification

No proprietary assets or original decoder execution are used. The deterministic
[authored fixture](../../tests/astra_wave29/cine_frame_session_test.c) checks
separate decode/advance, callback counts and indices, idempotence, predecode
rejections, final-frame retention and copying, single-frame completion,
ready/early/deadline boundaries, lateness, backwards-before-origin rejection,
fractional rates, maximum denominator, deadline overflow, sticky source errors,
ten malformed/error source cases, metadata rejection, and NULL arguments.
It composes the real copy implementation into a real guest arena, checks both
channel orders and sentinel preservation on copy rejection, and destroys both
sessions and arena. This does not replace the copy helper's broader guard-page
suite or prove any real-media, renderer, guest-import, or Apple integration.

Executed from repository root:

```sh
nice -n 10 python3 build/w29-cine-sequence/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

Frozen run: `build/w29-cine-sequence/verify-vkh5s3js`. The private runner snapshots
and hashes the test, session/copy source and headers, address-space source, and
runtime public headers. It retains exact compiler commands and per-lane logs.
One compiler runs at a time at nice 10; outputs are unique to the frozen run.

```text
gcc: cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
clang: cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
clang-san: cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
Source drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Portable reproduction without the private runner (keep assertions enabled):

```sh
out=$(mktemp -d /tmp/d2r-cine-session-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave29/cine_frame_session_test.c \
  platform/host/cine_frame_session.c platform/host/cine_frame_copy.c \
  runtime/src/address_space.c -o "$out/test"
nice -n 10 "$out/test"
```

Clang uses the same arguments. The sanitizer lane additionally uses
`-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`
and runs with `ASAN_OPTIONS=detect_leaks=1`. All lanes passed C11
`-Wall -Wextra -Werror`. No aggregate build, canonical archive, boot, gameplay,
FFmpeg decode, production registration, or Apple launch was performed. Build
registration is deferred to its owner; all existing dirty work was preserved.
