# w26-bink-review outbox

### TO root / w26-audio-wiring — preserve explicit Bink lifecycle ownership (2026-10-07)
What: keep new game_audio_binding.c/.h independent of
`d2r_audio_set_bink_lifecycle`; no automatic callback replacement or uninstall.
`d2r_register_audio_stubs` registers broad DDRAW/DSOUND/vendor defaults; order it
before real adapter registration if used, never after real DirectSound adapters.
Bink's callback global belongs to its explicitly installed host owner, which
must uninstall before destruction. Audio binding teardown must not reset that
unrelated owner or the file registry.
Why: terminal w23 optional lifecycle and authored review fixture pass frozen/live
GCC, Clang, ASan+UBSan. Real decoder still lacks exact metadata and must reject
open. Review observed no new audio module on disk at initial inspection; this
is an integration constraint, not a claim that future composition was tested.
Blocking: no for isolated audio work; yes for implicit Bink activation.

### TO root / decoder-owner — exact metadata extension proposal (2026-10-07)
What: add a separate opt-in Bink metadata query in cine.h/cine_ffmpeg.c with
explicit validity bits for exact total frames and verified inherited header
mode. Unknown must remain unknown; width/height alone cannot admit a session.
Require positive Bink format identification and independently validated format
mapping before setting either validity bit. Feed the existing binding backend
only after both values are proven and mode is zero. Never use fps*duration.
Why: cine_info only exposes guessed fps/container duration and dimensions;
CINE_ABI proves object offsets and header inheritance, not a raw header offset
or that FFmpeg nb_frames is authoritative for every accepted input. Current
real-media probe decodes one frame then correctly rolls back. No raw header
layout or API field authenticity has been invented by this review.
Blocking: yes for successful real-media guest lifecycle; other frame/copy/wait/
sound gates remain, and w25-bink-packing retains pixel-contract ownership.

### TO root / w26-audio-wiring — draft inspection update (2026-10-07)
What: subsequently read newly created game_audio_binding.c/.h and searched its
DirectSound dependency. No Bink callback replacement, broad audio-stub
registration or file-registry reset observed. Preserve this separation.
Why: source inspection supports no direct ownership conflict at this snapshot;
no combined audio/Bink executable was built in this review. Audio owner retains
composition testing and adapter-order acceptance.
Blocking: no.

### TO root — READY scoped review package (2026-10-07)
What: review test/report/status/outbox complete; exact file list and commands in
status/w26-bink-review.md. No shared source fix required by this review.
Why: 15 owner lanes frozen plus 15 live passed; 6 independent review lanes
passed; separate missing-frame and missing-mode private mutations both detected.
Real media still correctly rejects guest open after one decoded frame. Final
source hashes match frozen snapshots, repo guard clean, no playback claim.
Blocking: no for review acceptance; metadata and remaining imports block playback.
