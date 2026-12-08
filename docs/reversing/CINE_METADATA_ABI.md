# Exact 1.14b Bink metadata evidence

The raw advertised count and inherited dimension-mode encoding are now
established for the exact local DLL. The private `BIKi` sample advertises **184
frames**, and a complete traversal of the unchanged native decoder produced
**184 video events** through EOF in GCC, Clang and ASan+UBSan lanes.
This closes the encoding evidence gap, not the implementation or guest-open
gate. Runtime, decoder, Winshim, audio and binding sources remain unchanged.

Machine-readable facts and hashed instruction ranges:
[cine_metadata_verified.json](../../metadata/abi/cine_metadata_verified.json).
The authored [evidence model and tests](../../tests/astra_wave27/test_cine_metadata_evidence.py)
are a conservative metadata validation specification, not production code or
a substitute decoder. Prior contracts remain in [CINE_ABI](CINE_ABI.md),
[CINE_BINDING](CINE_BINDING.md) and the
[wave-26 review](../fleet/BINK_BINDING_REVIEW.md).

## Binary evidence and exact encoding

Authority is `priv/game/1.14b/PC/binkw32.dll`, SHA256
`3cd2c70b7245d5d358a5d7d36c8ec68195818a3197cf02d72debeb6f7cd4f273`.
A fresh LLVM disassembly of the frozen file was checked against the previous
owner's export. The Ghidra skill was used to inspect available programs and
verify the fully analyzed/indexed Game identity. The DLL is not in that shared
project; this work did not import it or mutate the project. Vendor field tracing
uses actual x86 operands, not inferred decompiler types. All binary bytes and
instruction listings remain under ignored `build/w27-bink-metadata/`.

All following offsets are relative to the **movie origin**, which may be inside
a borrowed file. Words are little-endian, 32-bit:

- `+0`: signature. Open accepts precisely `BIKf`, `BIKg`, `BIKh`, `BIKi` at
  `0x10007be4–0x10007c12`. This is not general Bink-version compatibility.
- `+4`: stored extent minus eight. Vendor saves it in object `+0x28` and
  adds eight when sizing the file and remaining data. A new parser must use
  widened arithmetic and check the supplied byte range.
- `+8`: explicit total-frame count. At `0x10007c12` zero is rejected.
  `0x10007d57–0x10007d66` transfers it unchanged to temporary prefix `+8`;
  `0x10008072–0x10008081` copies that prefix into the allocated return object.
  It is not derived from a timebase, duration estimate, or decoder progress.
- `+12`: largest-frame word; `+16`: separate index allocation/read count.
  The vendor transfers `+16` to object `+0xec`, then allocates/reads that many
  index words **plus one**, at `0x10007fef–0x10008009` and
  `0x1000815f–0x10008179`. Do not silently replace this with the logical total.
- `+20`, `+24`: encoded width and height; `+28`, `+32`: rate numerator and
  denominator; `+36`: raw flags; `+40`: audio-track count.
- Fixed header length is 44 bytes, proved by the memory copy and I/O request
  at `0x10007b8b–0x10007be4`. Three four-byte-per-track arrays follow.
  The frame index starts at `44 + 12 * audio_tracks`, proved by the memory
  pointer arithmetic at `0x100080d4–0x10008115` and corresponding I/O reads.
  Frame offsets have a low flag bit; vendor masks it before seeking, including
  `0x100081fd–0x10008213`. Do not count that bit as part of a byte offset.

The instruction-range hashes in the JSON permit identity replay of every
listed tracing interval. They do not automatically prove the prose's semantic
interpretation; the addresses make that inspection repeatable. No vendor code
was executed, and malformed authored envelopes are never sent to the vendor.

## Inherited dimension mode

The exact encoded value is `LE32(movie + 36) & 0x70000000`.
Raw flags come from the header buffer's `+36` at `0x10007c2e`.
The branch at `0x10007caf–0x10007d2a` selects `open_flags & 0x70000000`
when nonzero, or the masked header value when zero. The special explicit
`0x70000000` override bypasses scaling. With zero override, the inherited
values produce these **returned prefix dimension effects**:

- `0x00000000`: encoded width and height unchanged.
- `0x10000000`, `0x20000000`: height doubled, width unchanged.
- `0x30000000`: width doubled, height unchanged.
- `0x40000000`, `0x50000000`: both doubled.
- `0x60000000`, `0x70000000`: this branch makes no dimension change.
  Their supported semantic meaning is unclassified; the evidence model
  deliberately returns unknown mode, not known-zero, for these encodings.

Thus modes 1 versus 2, or 4 versus 5, must retain their distinct encoded values.
Equal prefix dimensions do not establish equal pixel/scaling behavior. No SDK
mode names, filtering, pixel layouts, CopyToBuffer semantics, or nonzero-mode
support are inferred. These remain with `w25-bink-packing` and later owners.

## Conservative authored acceptance profile

This is intentionally narrower than everything the vendor or FFmpeg might
accept. It is a proposed bounded profile, not a claim that the vendor performs
these checks or that every well-formed Bink file obeys them:

1. Require all 44 header bytes and one of the four exact vendor signatures.
   Reject zero count, count above 1,000,000, nonpositive dimensions/rate,
   track count above 256, and zero or impossible largest-frame size.
2. Compute extent as a widened `raw_size + 8`, reject 32-bit overflow, extent
   above 64 MiB, and extent beyond the available suffix. Bytes after the
   declared extent may belong to an archive; the metadata extent excludes them.
3. Require `index_count == total_frames` for this profile. The exact vendor
   behavior for unequal values is not classified here. Widen all table-size
   arithmetic, require the complete audio tables and `index_count + 1` index
   words inside the declared extent before reading entries.
4. Mask the low bit of index words. The first offset must follow the index;
   the final masked sentinel must equal the extent. Require strictly increasing
   offsets, nonempty spans, and each span no larger than the largest-frame word.
   These constraints also imply every frame span lies inside the supplied bytes.
5. Publish only the independent count bit for structurally valid unknown modes.
   Publish the mode bit for encodings 0–5 only when their effective dimensions
   fit positive signed 32-bit values. All structural failures clear both bits,
   count to zero and mode to `UINT32_MAX`; no stale prior result survives.

The 1,000,000-frame, 256-track, 64 MiB and signed-dimension limits are acceptance
policy, not recovered vendor maxima. Payload syntax and decoded image
correctness are outside this metadata model. An **exact advertised count** can
still describe damaged compressed content; future decode errors must remain
errors. The model does not make successful header inspection sufficient to
open media, allocate arbitrarily large images, or activate guest imports.

Authored tests cover every truncated prefix of a representative envelope,
independently short index extent, non-Bink and unsupported versions, zero and
arithmetic-boundary counts, mismatched index count, extent overflow, appended
archive suffix and nonzero origin, bad dimensions/rate/tracks/largest-frame,
index endpoints/order/size, low index bits, each known mode, unrelated flag
bits, unknown modes 6/7, effective dimension overflow, and stale-state clearing.
Authored payloads are zeros and are used only for structural checks.

## Demuxer corroboration and complete decode

No installed `libavformat/bink.c` was found in the searched build, system-source,
cache and temporary trees. The installed tools report FFmpeg `n9.0.2` and
libavformat `63.1.102`. The saved official upstream
[Bink demuxer source](https://raw.githubusercontent.com/FFmpeg/FFmpeg/master/libavformat/bink.c)
independently reads `+8` into video-stream duration and constructs frame index
entries from that explicit count. It reads the same extent, dimensions, flags
and audio-table layout. Its last index boundary comes from declared extent;
it does not enforce this proposal's explicit sentinel check. That source does
not assign `nb_frames`. Its downloaded hash is in the facts JSON; equivalence
to the installed library source revision is **unverified**. We therefore do
not expose or trust generic `nb_frames`, or infer a count from fps times duration.

The real comparison links frozen `platform/host/cine_ffmpeg.c` unchanged,
with its existing API and installed FFmpeg libraries. The private sample is
1,121,060 bytes, `BIKi`, 640×240, count 184, mode zero, one audio track.
Its independent index-count word is 184; the full sentinel and all extents
pass the authored structural checks. The harness stores it after an authored
seven-byte prefix and passes the movie-origin slice to the decoder. It counts
VIDEO events until EOF, with a separate event/time bound, no skip request,
and no rendering or audio device. It compares the result to the raw count;
`d2r_cine_frames` is only an additional end-of-run diagnostic cross-check.

Each sequential nice-10 GCC, Clang and Clang ASan+UBSan lane returned:

```text
advertised=184 video_events=184 audio_events=353 diagnostic_frames=184
EOF=true FFmpeg error messages=0 width=640 height=240 PASS
Source drift: none
```

Sanitizers used leak detection and halt-on-error. The successful EOF observation
is the existing decoder API's EOF behavior, not an independent vendor decode.
This is one complete native real-stream check, not playback, successful guest
open, proof for every version/mode, or proof that corrupt payloads decode.

## Minimal implementation proposal and remaining gate

A separately authorized decoder change can add a Bink-only query without
changing `d2r_cine_info` or Smacker behavior:

```c
/* Proposed shape only; not compiled into runtime. */
struct d2r_cine_bink_metadata {
    uint32_t valid;
    uint32_t total_frames;
    uint32_t header_dimension_mode;
};
/* valid bit 1: EXACT_TOTAL_FRAMES; bit 2: HEADER_MODE_VERIFIED */
int d2r_cine_get_bink_metadata(const d2r_cine *cine,
                              struct d2r_cine_bink_metadata *out);
```

Initialize outputs to `{0, 0, UINT32_MAX}` even on error/unsupported format.
Use the retained original movie-origin bytes and checked length, require the
identified decoder format/version and dimensions to agree, and cache the
validated advertised count and unshifted masked mode independently. Handle
missing output/session safely. Unknown mode must never become zero by default.
Implement the widened extent/index checks before trusting raw values. Treat
resource limits and decoder acceptance as additional independent gates.

An explicit backend may populate `d2r_cine_binding_info` only with **both bits**,
positive representable dimensions/count, mode **zero**, and an actually opened
session. Preserve existing borrowed-origin, source-lifetime and single-close
rollback semantics. Do not change `cine_binding.c`'s fail-closed checks. A
successful isolated real-media guest-open fixture must follow implementation;
it has not been run or claimed here. Frame/copy/timing/surface/sound gates and
production registration remain closed.

## Reproduction

Portable authored checks (no proprietary inputs or compiler needed):

```sh
nice -n 10 python3 tests/astra_wave27/test_cine_metadata_evidence.py
```

Observed: 15 tests, OK, one explicit private-evidence skip. On this workspace:

```sh
nice -n 10 python3 tests/astra_wave27/test_cine_metadata_evidence.py \
  --private build/w27-bink-metadata/evidence-qli53u18
nice -n 10 python3 build/w27-bink-metadata/decode_verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

Private replay: 15 tests, OK, no skips; checks frozen input identities, nine
vendor range hashes, raw sample metadata and all three complete-decode records.
The private decode runner creates new unique frozen outputs on each run and
prints its directory; it refuses to overwrite a previous compiled run.
The initial executed directory is `evidence-qli53u18`; a fresh runner replay in
`evidence-trz8lach` also passed all three lanes and all 15 private tests,
with no source drift. Exact compiler arguments,
logs, retained probe source, frozen sources, media and decode result JSON are
there. The Python private replay validates recorded evidence; it does not itself
rerun the compiler or decoder. The separate runner does.

No canonical/aggregate/game/boot run, vendor execution, package installation,
git write, nested agent or schedule occurred. Aggregate acceptance remains with
its existing owner. Only this wave's owned evidence/test/status/outbox and
private build paths were written.
