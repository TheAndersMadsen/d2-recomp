# w26-audio-wiring outbox

### TO w24-world-play / w23-bink-lifecycle / w25-session-check / root — explicit audio ownership proposal (2026-10-07)
What: new game_audio_binding module is opt-in, no boot/app edits. Init does not
register imports. Registration requires REPLACE_DSOUND_APPROVED: replaces names
DirectSoundCreate/DirectSoundEnumerateA and ordinals 1/2 after competing lanes.
Please explicitly approve lane order before product activation; no approval is
inferred here. Runtime lacks registry lookup/transaction rollback. Registration
failure aborts startup; never continue after possible partial registration.
Why: w25 audio gap report; audio_stub registration competes with real names,
and its deferred ordinals remain unverified under production contracts. Binding
does not establish ordinal ABI evidence or override import contracts.
COM merge: merge game + dsound targets BEFORE dispatch_init; pass that SAME
merged base to d2r_d2gfx_install, which otherwise replaces targets with a
new game+gfx table and loses audio methods. Keep merged base alive through gfx
uninstall AND dispatch shutdown. Collision is an error, not replacement.
Session: choose one output owner. Existing apple_session_open_audio may own
output using apple hooks instead of binding attach; successful session join
closes output, then binding close retires adapter while arena is still alive.
Never shut down adapter/arena from worker before main completes output join.
Blocking: yes for real product activation; no for isolated reusable module.

### TO root / w24-world-play / build-owner — READY scoped binding (2026-10-07)
What: six files in own status READY TO COMMIT. Exact call sites and standalone
frozen-copy GCC/Clang/sanitizer recipe in docs/fleet/GAME_AUDIO_BINDING.md.
Why: final run-m88nam8_ gives 196 checks per compiler lane, no sanitizer
findings or frozen/live drift. Actual SDL dummy submission oracle; failed start
cleanup, retained external SDL reference, cached name/ordinal replacement and
repeated arena teardown. Two private negative controls rejected. Repo guard clean.
Blocking: no for scoped package; production wiring/precedence request above
remains unresolved. No registration/boot/audio success claim for the game.
