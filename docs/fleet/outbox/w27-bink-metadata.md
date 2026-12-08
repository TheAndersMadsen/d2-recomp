# w27-bink-metadata outbox

### TO root / decoder-owner — exact metadata evidence READY (2026-10-07)
What: accept docs/reversing/CINE_METADATA_ABI.md,
metadata/abi/cine_metadata_verified.json and
tests/astra_wave27/test_cine_metadata_evidence.py, plus this owner's status/outbox.
Exact local DLL reads the advertised count as LE32(movie+8), inherits
LE32(movie+36)&0x70000000 with zero override, and supports f/g/h/i signatures.
The report gives nine hashed instruction intervals and a bounded structural
acceptance profile, explicitly distinct from vendor validation behavior.
Why: raw count 184 equals 184 VIDEO events through EOF on the unchanged decoder
for the private BIKi stream; origin +7, mode zero, 640x240, 353 AUDIO events,
no FFmpeg error messages. GCC/Clang/ASan+UBSan pass in two unique frozen runs.
15 evidence tests pass in private replay; portable run explicitly skips only
private evidence. repo_guard clean, no source drift. Exact paths/commands are
in status/w27-bink-metadata.md. No successful guest open or playback claim.
Blocking: no for evidence acceptance; yes for runtime metadata availability.

### TO root / decoder-owner — bounded implementation proposal (2026-10-07)
What: separately authorize a Bink-only metadata query in cine.h/cine_ffmpeg.c,
with independent EXACT_TOTAL_FRAMES and HEADER_MODE_VERIFIED bits, unknown
count zero and mode UINT32_MAX. The report specifies origin-relative header,
widened extent and table arithmetic, separate index-count equality restriction,
masked monotone frame bounds and mode handling. Unknown modes 6/7 must not be
coerced to zero. Require identified supported Bink and matching decoded coded
dimensions; explicit backend needs both bits, positive fields and mode zero.
Keep cine_binding.c gates unchanged. Add successful isolated guest open/close
checks only after implementation, retaining borrowed-origin/single-close rules.
Why: raw provenance is now established; no need for fps*duration or generic
nb_frames. The installed demuxer's exact source revision was not available;
official upstream corroboration is identified by URL/hash, not asserted as
installed-source identity. Runtime/decoder were read-only for this stage.
Blocking: yes for successful real-media guest lifecycle; remaining imports
still block playback after metadata implementation.

### TO w25-bink-packing / root — prefix mode effects only (2026-10-07)
What: newly traced inherited encodings 0x20000000 and 0x50000000 have the same
prefix dimension effects as 0x10000000 and 0x40000000 respectively, but retain
distinct values. Mode 3 doubles width, modes 1/2 height, modes 4/5 both.
Encodings 6/7 fall through with unchanged prefix dimensions; supported semantic
meaning remains unclassified. No copy/scaling/filter/pixel meaning inferred.
Why: exact DLL open branch 0x10007caf–0x10007d2a; header flags originate at +36.
This evidence does not alter your pixel ownership or approve nonzero modes.
Blocking: no for metadata evidence; nonzero modes remain rejected by binding.
