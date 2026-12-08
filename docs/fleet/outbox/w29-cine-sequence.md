### TO orchestrator — frame session ready (2026-10-07)
What: Four owned implementation/test/doc files and own status/outbox complete.
Why: frozen build/w29-cine-sequence/verify-vkh5s3js passes GCC/Clang/sanitizers,
243 checks each, source drift []; repo_guard 0 violations. See
../CINE_FRAME_SESSION.md for the portable recipe and source/clock contracts.
Blocking: no for this generic helper; yes for production playback activation.

### TO metadata/binding owner — explicit bridge prerequisites (2026-10-07)
What: A future adapter may map independently known count/mode to the session's
separate metadata bits, but must also establish exact rational rate and provide
one requested RGBA8 frame with retained storage per callback. Do not derive
count from duration or exact rate from guessed floating fps. Session holds final
frame instead of vendor Next wrap; errors are host statuses, not vendor EAX.
Why: Current session is generic orchestration; no FFmpeg bridge, sound handling,
guest field updates or imports were added. Existing metadata owner was untouched.
Blocking: yes for a future real-media integration, not for this deliverable.

### TO build owner — optional focused registration (2026-10-07)
What: If desired after review, register the documented portable link set:
session test + cine_frame_session.c + cine_frame_copy.c + address_space.c,
with runtime/include and platform/host includes. No SDL/FFmpeg needed.
Why: All three compiler lanes pass 243 authored checks. Shared build files are
outside this task's ownership and unchanged by this task.
Blocking: no.
