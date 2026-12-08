# w29-cine-sequence — complete

READY TO COMMIT (owned new files only):
- platform/host/cine_frame_session.c
- platform/host/cine_frame_session.h
- tests/astra_wave29/cine_frame_session_test.c
- docs/fleet/CINE_FRAME_SESSION.md
- docs/fleet/status/w29-cine-sequence.md
- docs/fleet/outbox/w29-cine-sequence.md

Generic opt-in sequencing, explicit source contract and clock, sticky source
errors, final-frame hold, real copy composition. No imports or decoder adapter.
Read docs/FLEET.md, fleet README, wave28 and wave29 rosters; no applicable
AGENTS.md found. No git writes, installs, delegation, shared builds or edits
outside owned paths/private build. Active boot, Apple and metadata ownership
preserved.

Verify commands:
`nice -n 10 python3 build/w29-cine-sequence/verify.py`
`nice -n 10 python3 tools/repo_guard.py tree`
Portable compiler recipe and limitations: ../CINE_FRAME_SESSION.md.

Frozen run build/w29-cine-sequence/verify-vkh5s3js:
GCC, Clang, Clang ASan+UBSan each PASS 243 checks; source drift []; repo_guard
clean (0 violations). Exact commands, snapshots, hashes and logs retained.
One nice-10 compiler at a time. No aggregate/canonical/boot testing.

Limits: authored provider only, no actual movie playback or vendor timing parity.
Known exact rate must be independently supplied; active Bink metadata query
only establishes count/mode. Next holds final frame (game-caller policy), not
vendor wrap. No external resource ownership or concurrent operations supported.
