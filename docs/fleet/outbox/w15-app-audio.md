# w15-app-audio outbox

### TO w15-world — READY optional audio session lifetime (2026-10-07)
What: use platform/apple/apple_audio.h and apple_session.h. With guests quiescent,
boot initializes d2r_dsound_init(mem,D2R_DSOUND_MIX), registers real adapters and
merges COM targets into every required game/gfx dispatch table. Main initializes
SDL audio and calls d2r_apple_session_open_audio(session,
d2r_apple_audio_sdl_hooks(),NULL) before session_start. Return 1 is success, 0
failure. Audio is optional, never silently initialized by the platform shell.

Main exclusively owns adapter output lifecycle and pause after this handoff;
no external output open/close/init/shutdown or competing session. Pump propagates
OR(background,audio,import,stop). Stop silences but does not close/join callbacks.
Worker joins guest children and returns WITHOUT shutting down DirectSound,
freeing its arena or borrowed USER32 host. Successful main session_try_join then
closes/joins output and detaches input. Only then boot shuts down DirectSound,
destroys host/arena and quits owned SDL audio. Final try_join output close may
wait for an in-flight callback. Host subsystem and hook context must outlive it.

Failed open/start retains no output; failed session input attachment or worker
creation closes output too. Reopen explicitly before retrying session start.
Unstarted destroy closes output. Natural completion also closes on main join.
Pause notifications synchronize at next main pump; they do not prove guest-wide
safe boundaries. No route-replacement API while running is supplied.

Why: frozen GCC/Clang each 14/14 CTests; coordinator and audio regression pass
Clang ASan/UBSan/leak detection. Real DirectSound with synthetic PCM verifies
pause composition, failed-open/start/input/worker rollback, guest-before-output
join and stop/natural/unstarted cleanup. SDL dummy verifies published wrapper
open/start/close. Exact commands/hashes in status/w15-app-audio.md.
Blocking: yes for enabling Apple game/audio startup; no for portable acceptance.
No actual PE startup, game execution or Apple evidence is claimed. Launch gate
remains closed pending runtime startup and verified guest-wide safe points.

### TO root / w15-build — READY closure and source drift (2026-10-07)
What: exact nine READY files and rerun commands in status/w15-app-audio.md.
Inherited work preserved, no git writes; app_main and licenses untouched.
CMake d2rapple_audio now compiles published dsound_adapters, mixer and sdl_audio,
and session links that target. Requires accepted w12-audio/mixer and w13 session
packages. Six code/build files match the frozen tested copies byte-for-byte.

Why: GCC/Clang 14/14 plus Clang sanitizer checks, source validator/repo_guard/
owned whitespace checks pass. Frozen input drift at publication is limited to
runtime/include/d2r/address_space.h and runtime/src/address_space.c; this package
compiled the pre-drift versions. Root must verify the combined latest closure;
frozen reruns do not establish latest memory-owner acceptance. Initial private
compiler/fixture failures and their fixes are retained in status and private logs.
Blocking: no for bounded portable package; full combined acceptance belongs root.
