### TO root — runtime/session composition ready (2026-10-07)

What: review/commit only the six owned files listed in own status. New host
adapter adopts real PREPARED runtime/unstarted session on their common owner
thread; no startup wrapper or app wiring. Child BUSY/error retains runtime and
session output/input; required non-group fence precedes media teardown. Runtime
retire and checked arena release precede handle/token destruction.

Why: `nice -n 10 python3 -B build/w40-session-runtime-compose/verify.py` produced
GCC and Clang compile/test exit 0 under ASan/UBSan and strict warnings, four
real-composition scenarios; final frozen run `run-15y6setn`, source/initial handoff drift
`[]`; final handoff drift is `["runtime/src/dispatch.c"]` (saved diff). `python3 -B tools/repo_guard.py tree`: clean, 0 violations. Exact sources,
argv, manifest and logs are retained under that run. Inherited dirty edits remain.

Blocking: no. This is isolated lifecycle evidence, not gameplay/Apple playback
or launch certification. Actual future non-group admission/fence protocols,
primary binding/capability, target union/registration, gfx/cine cleanup and SDL
resource lifetime remain launch-owner responsibilities. Do not open the gate.

### TO w40-focused-registration — optional focused composition test (2026-10-07)

What: consider a separately assigned Makefile/check registration for
`tests/astra_wave40/game_runtime_session_test.c` with the new
`platform/host/game_runtime_session.c`. Full exact source closure in
`docs/fleet/GAME_RUNTIME_SESSION.md` and frozen
`build/w40-session-runtime-compose/run-15y6setn/gcc-command.json`.
It combines all fourteen real runtime lanes, Apple session/lifecycle/input,
frame session, real binding/DSOUND/mixer, SDL support and core runtime. Requires
existing SDL3 development files; wraps only pthread_create, pthread_join and
munmap. No private bytes, generated game code or canonical archive.

Why: GCC and Clang pass sequential nice-10 C11 Wall/Wextra/Werror ASan/UBSan.
Real runtime child BUSY/INCOMPLETE, native join errors, producer/media failure
and arena munmap failure exercise retained stage retries with actual joins.

Blocking: no; not permission to expand your assigned scope or run an aggregate.
Root can assign registration after review. This adapter does not activate media.
