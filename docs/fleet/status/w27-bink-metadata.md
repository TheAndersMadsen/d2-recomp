# w27-bink-metadata — 2026-10-07

STATUS: done for authorized evidence stage. Exact raw count and inherited mode
encoding established; complete real native decode agrees. Production query and
successful real-media guest open remain unimplemented and gated. No runtime,
decoder, Winshim, audio, binding, pixel-owner or canonical source was changed.

## READY TO COMMIT

- docs/reversing/CINE_METADATA_ABI.md
- metadata/abi/cine_metadata_verified.json
- tests/astra_wave27/test_cine_metadata_evidence.py
- docs/fleet/status/w27-bink-metadata.md
- docs/fleet/outbox/w27-bink-metadata.md

Ignored evidence is under build/w27-bink-metadata only. No git writes, installs,
nested agents, schedules, canonical/aggregate/game/boot runs or vendor execution.
Existing dirty work preserved. One sequential nice-10 compiler at a time.

## Verified facts

Exact DLL SHA256 matches CINE_ABI. Nine new hashed vendor instruction ranges
trace the 44-byte header, supported f/g/h/i signatures, count at LE32(+8),
separate index count at +16, movie extent LE32(+4)+8, audio-table/index location,
and returned object fields. Mode is LE32(+36)&0x70000000; 1/2 double height,
3 doubles width, 4/5 double both, zero leaves dimensions unchanged. Encodings
6/7 have no dimension effect in that branch but retain unknown semantic status;
the conservative evidence model keeps their mode-validity bit clear.

Authored envelope tests enforce explicit unknown values, independent validity
bits, truncation/version/count/extent/index/mode checks and positive representable
effective dimensions. Acceptance-policy restrictions are marked separately from
vendor facts. This is an evidence model, not a deployed parser.

Private BIKi sample: 1,121,060 bytes, 640x240, mode zero, raw count 184,
index count 184. The unchanged cine_ffmpeg.c produced exactly 184 VIDEO events
through EOF, 353 AUDIO events, no FFmpeg error messages, and diagnostic frames
184, with origin slice at +7. No fps*duration or nb_frames inference.

No installed demuxer source found in searched trees. Official upstream source
corroborates count-to-stream-duration provenance; its equivalence to installed
FFmpeg n9.0.2/libavformat 63.1.102 is unverified. Query proposal uses checked raw
metadata instead of trusting generic nb_frames. Ghidra existing Game identity
was checked; vendor analysis used fresh frozen LLVM disassembly, with no shared
project import/mutation.

## VERIFY

Commands actually executed, from repository root:

```sh
nice -n 10 python3 tests/astra_wave27/test_cine_metadata_evidence.py
nice -n 10 python3 tests/astra_wave27/test_cine_metadata_evidence.py --private build/w27-bink-metadata/evidence-qli53u18 -v
nice -n 10 python3 build/w27-bink-metadata/decode_verify.py
nice -n 10 python3 tests/astra_wave27/test_cine_metadata_evidence.py --private build/w27-bink-metadata/evidence-trz8lach
nice -n 10 python3 tools/repo_guard.py tree
git diff --check -- docs/reversing/CINE_METADATA_ABI.md metadata/abi/cine_metadata_verified.json tests/astra_wave27/test_cine_metadata_evidence.py docs/fleet/status/w27-bink-metadata.md docs/fleet/outbox/w27-bink-metadata.md
```

Actual condensed output:

```text
Ran 15 tests ... OK (skipped=1)  [portable synthetic run]
Ran 15 tests ... OK            [initial private replay, no skips]
RUN build/w27-bink-metadata/evidence-trz8lach
gcc: advertised=184 video_events=184 audio_events=353 diagnostic_frames=184 eof=true ffmpeg_errors=0 width=640 height=240 pass=true
clang: advertised=184 video_events=184 audio_events=353 diagnostic_frames=184 eof=true ffmpeg_errors=0 width=640 height=240 pass=true
clang-san: advertised=184 video_events=184 audio_events=353 diagnostic_frames=184 eof=true ffmpeg_errors=0 width=640 height=240 pass=true
Source drift: none
Ran 15 tests ... OK            [fresh private replay, no skips]
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Two unique frozen real runs passed all three compiler lanes (six complete
native decodes total), including ASan+UBSan with leak detection. Reproduction
runner creates fresh outputs and refuses overwrite of previous compiled runs.
Private replay hashes the recorded probe/results and exact decoder/header,
checks all frozen input hashes and vendor spans, parses the real metadata,
and compares it with recorded complete-decode output. It does not rerun C;
use decode_verify.py for that. Whitespace check exits zero without output.

## PROPOSALS / NEXT

Authorize decoder owner to add the separate Bink-only metadata query described
in CINE_METADATA_ABI, returning total_frames, unshifted header_dimension_mode
and independent EXACT_TOTAL_FRAMES/HEADER_MODE_VERIFIED bits. Preserve unknown
sentinels and current binding gates. Then add successful isolated real guest
open/close assertions for the four prefix fields, origin and cleanup. Nonzero
modes, production imports and remaining frame/copy/timing/surface/audio work
remain gated; pixel contract remains w25-bink-packing. Aggregate owner retains
aggregate acceptance. No shared source edits are prerequisites to accepting
this completed evidence package.
