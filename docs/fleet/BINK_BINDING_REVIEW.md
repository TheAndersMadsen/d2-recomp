# Wave 26 independent Bink binding review

The terminal wave-23 optional lifecycle package passes this bounded independent
review. No correctness defect was found within its documented serialized,
dedicated-arena-range contract. Successful real-media guest open remains
blocked by missing exact metadata. Nothing here establishes playback or enables
production imports.

Reviewed [CINE_BINDING](../reversing/CINE_BINDING.md),
[CINE_ABI](../reversing/CINE_ABI.md),
[CINE_FRAME_ABI](../reversing/CINE_FRAME_ABI.md), the wave-23
[status](status/w23-bink-lifecycle.md) and
[outbox](outbox/w23-bink-lifecycle.md), and the actual audio adapter, Winshim,
binding and native decoder sources. Scope and ownership follow
[wave26](../FLEET_WAVE26.md) and [fleet rules](../FLEET.md).

## Findings and independent regression

The authored [review fixture](../../tests/astra_wave26/bink_binding_review_test.c)
links the actual binding, audio adapter, Winshim and arena. It captures import
registration bodies; it does not substitute a file backend or implement a
pretend decoder. Its backend supplies explicit synthetic contract metadata.
Existing audio tests separately exercise actual dispatcher/IAT/stdcall behavior.

- Borrowed ownership: Winshim resolves the file under its recursive table lock,
  requires read access, captures its current origin and copies through that same
  stream. It never reopens a path or closes the borrowed handle. The new fixture
  renames the opened file, creates different bytes at its original pathname,
  and proves the backend receives the original inode's tail from offset seven.
  Embedded zero bytes ensure the copy is not a string operation.
- Object prefix: only verified 32-bit fields at offsets 0/4/8/12 are published;
  the fixture checks 320/200/19/1. The page is storage policy, not a recovered
  vendor object size. Failed metadata attempts leave both dedicated pages free
  and do not consume the first successful object address.
- Metadata: absent exact frame count with known-zero mode fails; absent mode
  with positive exact frame count independently fails. Both absent and known
  nonzero mode also fail. No decoder success status overrides these gates.
- Rollback: a partial failed open closes once while source bytes remain valid;
  success without a session fails without calling close. Successful close also
  sees intact source bytes after the caller closes its original file and opens
  a replacement. That replacement remains open at its original cursor.
- Explicit backend: NULL backend and either missing callback are rejected.
  Registration alone leaves open unavailable. Invalid flags fail before cursor
  movement or backend invocation. Optional close preserves incoming EAX;
  repeated close neither repeats decoder cleanup nor accesses freed guest data.

The owner fixture additionally covers registry reset, arena-owner cleanup,
wrong arena, read access, copy limit, address exhaustion, stale object values,
and unsupported source/override flags. Frozen/live replay preserves the existing
522-check async-source suite. Bounds intentionally apply to the entire suffix,
not a recovered movie extent; a large archive suffix can therefore fail.

No fault-injected allocation/unmap failure, concurrent callback execution,
external file mutation during copy, or full guest integration is claimed.
The binding trusts its explicitly supplied backend to validate Bink and tell
truthful metadata; it cannot detect a backend that fabricates positive values.
Raw file-handle generation reuse remains a general Winshim limitation.

## Verification actually run

The original private runners write beneath another owner's directory. To honor
review ownership, copied `build/w23-bink-lifecycle/verify.py` and
`real_verify.py` into `build/w26-bink-review/`, changing **only** their
`tempfile.mkdtemp` output directory. Their suite definitions, input freezing,
compiler flags and real probe are unchanged. All compiler invocations were
sequential `nice -n 10`, C11, Wall/Wextra/Werror, using GCC, Clang and Clang
ASan+UBSan with leak detection. No canonical or aggregate build was run.

Executed from repository root:

```sh
nice -n 10 python3 build/w26-bink-review/verify.py
nice -n 10 python3 build/w26-bink-review/real_verify.py
nice -n 10 python3 build/w26-bink-review/review_verify.py
nice -n 10 python3 build/w26-bink-review/live_verify.py
nice -n 10 python3 build/w26-bink-review/controls.py
nice -n 10 python3 tools/repo_guard.py tree
```

Results, with repetitive lane output condensed:

```text
RUN build/w26-bink-review/verify-9tz0vu3t
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
audio stubs: PASS
runtime winshim: PASS
async_source_test: 522 checks, 0 failures
Source drift: none
RUN build/w26-bink-review/real-ktf4mi97
private Bink: decoded 1 frame from origin 7; unknown metadata rejected; decoder closed once; caller handle preserved: PASS
Source drift: none
RUN build/w26-bink-review/review-wf_5nemo
bink binding review: PASS (metadata gates independent; borrowed inode/origin; prefix; rollback; explicit backend; replacement handle preserved)
Source drift: none
RUN build/w26-bink-review/live-icqb8beu
verify-9tz0vu3t source drift: none
real-ktf4mi97 source drift: none
RUN build/w26-bink-review/controls-2xxa7fd7
omit-frame-gate: expected rejection assertion fired (SIGABRT); PASS
omit-mode-gate: expected rejection assertion fired (SIGABRT); PASS
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Owner replay: 12 frozen synthetic lanes and 3 frozen real lanes passed. Live
replay compiled those same 15 commands against the worktree after checking
hash equality; all passed. The authored review fixture passed all three
compiler configurations both frozen and live (6 lanes). Negative controls
removed each metadata rejection guard independently in private binding copies;
both were killed by the fixture's failed-open assertion. Core dumps disabled.
All normal run source-drift checks reported none.

Full outputs are the `verification.log`, `real-verification.log`,
`review-verification.log`, `live-verification.log`, and `controls.log` under
ignored `build/w26-bink-review/`. Unique directories contain source hashes,
frozen inputs, exact command JSON and per-binary compile/test logs. Real sample
bytes stay private. Private scripts are retained local evidence, not commit
prerequisites. A portable standalone recipe is:

```sh
out=$(mktemp -d /tmp/d2r-bink-review-build-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave26/bink_binding_review_test.c \
  platform/host/cine_binding.c runtime/src/audio_stub_adapters.c \
  runtime/src/winshim.c runtime/src/address_space.c -pthread -lm \
  -o "$out/review"
"$out/review"
```

Use Clang with the same flags; sanitizer flags are
`-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`.
This recipe describes the executed link set; exact executed paths are in the
command JSON. Assertions must remain enabled.

## Next decoder implementation proposal

A safe API shape can be specified now; raw-header extraction cannot be approved
from the current reviewed facts. Preserve `d2r_cine_info`'s general Bink/Smacker
contract and add a separate Bink-only metadata query, for example
`d2r_cine_get_bink_metadata(cine, out)`, returning:

- `uint32_t total_frames`, with an explicit `EXACT_TOTAL_FRAMES` validity bit;
- `uint32_t header_dimension_mode`, with a separate `HEADER_MODE_VERIFIED` bit;
- a `uint32_t valid` mask, cleared on error/unsupported format.

Zero-valued mode is meaningful only when its validity bit is present. Keep
unknown count at zero and unknown mode at UINT32_MAX. A future explicit backend
must require both validity bits, positive representable dimensions/count,
positively identified supported Bink format, and mode zero before copying
values into `d2r_cine_binding_info`. Do not change the binding's fail-closed
gates. A decoder session already created on any failure still follows its
existing single-close rollback contract.

Before implementing extraction, the decoder owner must establish the supported
format/version's raw count encoding, truncation and extent/index checks, and
mapping from encoded header bits to the exact vendor inherited dimension mode.
CINE_ABI establishes inheritance and object semantics, not the byte offset of
that encoded mode. The current decoder exposes guessed fps and container
duration; neither their product nor decoded-so-far `d2r_cine_frames` is an exact
total. Merely exposing FFmpeg `nb_frames` without verifying its provenance for
this demuxer/input class is insufficient. No header offset, bit mask or SDK
structure layout is inferred here.

Acceptance should include authored truncated/non-Bink/unsupported-version
inputs, zero/overflow/unknown counts, each known inherited mode and unknown
mode, plus a bounded real stream whose accepted count is independently checked
against complete decode. Only then add a successful isolated guest-open case
and check all four fields, borrowed origin and cleanup. This is a precise
metadata interface and validation proposal, not a completed format parser.

## Concurrent owners and remaining gates

The new `game_audio_binding.c/.h` appeared during review. A read-only inspection
of that draft and its DirectSound adapter dependency found no call replacing
Bink callbacks, registering broad audio stubs, or resetting the shared file
registry. It registers DirectSound adapters with explicit approval. Register
broad fallback audio stubs before real DirectSound adapters, preserve unrelated
Bink callback ownership, and uninstall Bink callbacks before its binding dies.
This is source inspection of concurrent work, not a built composition test;
the audio owner retains that verification. Coordination is in the review
[outbox](outbox/w26-bink-review.md).

`w25-bink-packing` was still in progress at inspection and retains the exact
pixel-contract work. This review does not assume a conversion layout from the
native RGBA decoder, activate CopyToBuffer, or supersede that owner. Frame,
copy, timing, surface and sound gates still block real playback even after a
future metadata extension. World/aggregate owner alone handles boot, canonical
outputs and aggregate acceptance.
