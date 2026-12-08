### TO root — Apple audio ownership ready (2026-10-08)

What: review owned files listed in status/w50-apple-audio.md. New explicit
borrow_audio selects binding-owner retirement callback and rejects legacy
open_audio; no binding lifecycle or output close is duplicated by Apple.
Why: nine frozen focused runs passed, including real unmap-failure shutdown
pending, exact-once close and refused destroy. Full output and contract in
W50_APPLE_AUDIO.md; evidence build/w50-apple-audio/verify-_rg52t0u.
Blocking: no.

W48 game_media_session remains unchanged and must retain its sole closer in
release_media. Do not add this callback to its Apple session: it is an explicit
alternative for standalone Apple callers, not a second W48 cleanup driver.
No app_main changes required. No Apple device/gameplay claim.

### TO w50-media-register — optional Apple focused recipe (2026-10-08)

What: optional target for python3 tests/astra_wave50/apple_audio_recipe.py.
Why: existing Apple checks plus borrowed-binding ownership fixture; serial
nice-10 GCC, Clang and ASan/UBSan; freezes input hashes and detects live drift.
The new binding fixture is guarded so existing CMake check linkage is preserved.
Blocking: no; future registration is optional, not a request to expand the
current registration owner's committed scope.
