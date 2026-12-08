# Bink metadata query and isolated guest lifecycle

`d2r_cine_get_bink_metadata` now exposes a separate Bink-only result without
changing `d2r_cine_info`, general decoder acceptance, or Smacker behavior.
The isolated real-media fixture successfully opens the unchanged binding with
query-derived metadata. This closes the metadata/lifecycle fixture gate;
production registration and gameplay playback remain disabled.

## Contract

The public result has three `uint32_t` fields: `valid`, `total_frames`, and
`header_dimension_mode`. `D2R_CINE_BINK_EXACT_TOTAL_FRAMES` is bit 1;
`D2R_CINE_BINK_HEADER_MODE_VERIFIED` is bit 2. These are independent:

- Exact count means the explicitly advertised count passed structural checks.
  It is neither a duration/fps estimate nor decoded-so-far accounting, and does
  not promise that damaged compressed payloads will decode.
- Verified mode retains `LE32(movie + 36) & 0x70000000` without shifting.
  Modes 0 through 5 are classified only for inherited dimension effects.
  Modes 6/7, and known modes whose effective dimensions overflow signed 32-bit,
  preserve a valid count but leave mode unknown (`UINT32_MAX`).
- Return 0 means count valid, including independent unknown mode. Return -1
  means missing session/output, unsupported identity or rejected structure.
  Every non-NULL output is cleared to `{0, 0, UINT32_MAX}` before any error.

The decoder caches this result at successful open, using the original retained
movie-origin slice and its length. It additionally requires FFmpeg demuxer
name `bink`, codec ID `AV_CODEC_ID_BINKVIDEO`, codec tag equal to the exact raw
signature, and encoded width/height equal to decoder dimensions. Queries do
not scan packets, move the cursor, or depend on subsequent decoding progress.
The input still must remain alive and immutable until close.

## Structural acceptance

Implementation follows the complete
[wave-27 ABI evidence](../reversing/CINE_METADATA_ABI.md),
[machine-readable facts](../../metadata/abi/cine_metadata_verified.json) and
[authored model](../../tests/astra_wave27/test_cine_metadata_evidence.py),
including their conservative restrictions rather than accepting offsets alone:

1. All 44 header bytes, exactly `BIKf/g/h/i`, positive signed dimensions,
   positive rate words, 1..1,000,000 frames, at most 256 audio tracks, and
   positive largest-frame size no larger than the declared extent.
2. Widened `LE32(+4) + 8`, within 32-bit, 64 MiB, and the available suffix.
   Archive bytes beyond that extent do not become movie bytes.
3. Independent index-count word at +16 must equal the +8 total. Widened audio
   tables and all index-count-plus-one words must fit the declared extent.
4. Mask each index word's low flag bit. First offset follows the index, final
   sentinel equals the extent, and every span is strictly increasing, bounded
   by the largest-frame word and contained in the supplied extent.
5. Any structural failure clears both validity bits. Effective dimension
   overflow only clears mode validity, as in the evidence model.

These limits are acceptance policy, not recovered vendor maxima. No payload
syntax is inferred. General decoder open may still accept a file outside this
metadata profile; its metadata query then fails closed.

## Fixture and unchanged binding

[The authored fixture](../../tests/astra_wave28/cine_metadata_query_test.c)
includes the decoder implementation for private static-parser tests: malformed
zero-filled envelopes never enter FFmpeg. It tests every truncated prefix,
unsupported/non-Bink signatures, count zero/overflow, extent/index endpoints,
order and span size, independent index count, audio-table bounds, dimensions,
rates, low flag bits, archive suffix/origin, modes 0..7, unrelated flag bits,
effective overflow, decoder identity disagreement, and unknown-output reset.
It also reuses the existing wave-23 lifecycle regression without modifying it.

The optional private lane uses an explicit fixture backend. It calls actual
open and public metadata query, requires both bits, positive representable
values and mode zero, then passes those values into the existing unmodified
`d2r_cine_binding_callbacks` lifecycle. Guest prefix assertions precede
traversal: width 640, height 240, advertised count 184, current frame 1.
The Winshim borrowed file starts at offset seven. Its handle remains open
through guest open; after early caller close and replacement-handle creation,
the retained copied bytes support a complete native decode. Close checks the
entire retained copy's checksum, closes the decoder once, unmaps guest storage,
and leaves the replacement handle open with cursor zero. Repeated close and
binding destruction do not repeat decoder cleanup.

Traversal is bounded to 4096 events and the private process to 45 seconds.
It observes 184 video and 353 audio events through EOF, zero FFmpeg errors,
and an unchanged query count. This is one BIKi native lifecycle fixture, not
vendor execution, guest frame imports, presentation, audio-device playback,
all-version decode coverage, or gameplay playback. No binding, audio stub,
Winshim or frame-copy source was edited; their existing fail-closed gates stand.

## Executed verification

From repository root:

```sh
nice -n 10 python3 build/w28-cine-metadata-query/verify.py
nice -n 10 python3 tests/astra_wave27/test_cine_metadata_evidence.py \
  --private build/w27-bink-metadata/evidence-trz8lach
nice -n 10 python3 tools/repo_guard.py tree
```

Final frozen run: `build/w28-cine-metadata-query/verify-hhdv14yw`.
GCC, Clang and Clang ASan+UBSan each reported:

```text
metadata structural/query: PASS (truncation, versions, extent/index/count, modes, agreement, unknown reset)
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
real decode: advertised=184 video=184 audio=353 EOF=true errors=0 PASS
real guest: prefix=640/240/184/1 origin=7 borrowed ownership, immutable copy, single cleanup PASS
```

Existing general decoder tests, compiled separately with both GCC and Clang:
`cine_test: 6743 checks, 0 failures`. Source drift: none. Historical frozen
wave-27 evidence: `Ran 15 tests ... OK` (no skips). Repository guard:
`clean — no Blizzard binaries/assets tracked (0 violations)`.

Private runner freezes/hashes source and sample, writes unique outputs, retains
exact compiler command JSON and compile/test logs, and runs one nice-10
compiler at a time. Sanitizers enable leak detection and halt on error.
The earlier `verify-ydsw7e3e` passed three lanes before the fixture was tightened
to assert the prefix before traversal; it is historical, not the final source.
Private scripts/media are local evidence, not tracked prerequisites.

Portable synthetic reproduction (no private sample):

```sh
out=$(mktemp -d /tmp/d2r-cine-metadata-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave28/cine_metadata_query_test.c \
  platform/host/cine_binding.c runtime/src/audio_stub_adapters.c \
  runtime/src/winshim.c runtime/src/address_space.c \
  $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil) \
  -pthread -lm -o "$out/query"
nice -n 10 "$out/query"
```

Do not additionally link `cine_ffmpeg.c`: the white-box fixture includes it.
Use Clang with identical flags; sanitizers add
`-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`.
The private runner executed the equivalent frozen compile/link commands and
supplied its private archive directory. Assertions must remain enabled.
Build registration, aggregate acceptance and boot/canonical work remain with
their owners. Nonzero modes and frame/copy/timing/surface/sound gates remain.
