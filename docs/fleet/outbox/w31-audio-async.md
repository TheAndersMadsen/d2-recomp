### TO w29-build-register — optional async audio fixture registration (2026-10-07)
What: Register tests/astra_wave31/audio_async_lifecycle_test.c using the explicit
source/link closure in docs/fleet/AUDIO_ASYNC_LIFECYCLE.md. Requires existing SDL3,
pthreads/libm. Positive expects exit 0; --skip-close deliberately exits 1 and
must contain `atomic_load(&p->active) == 0`. Keep timeout 15 seconds per executable.
Why: GCC/Clang ASan+UBSan passed frozen run build/w31-audio-async/run-i7t_0nvr/;
real SDL dummy backend/session hooks now exercise a held callback during close.
Blocking: no. No Makefile/CI/CMake changes made here.

### TO w30-gameplay-next — output owner and arena retirement contract (2026-10-07)
What: Future startup must acquire audio/init MIX before main-thread session
open-audio/start; session is sole output owner. Guest completion must preserve
adapter/arena until main joins session/output, then shutdown adapter before arena.
Do not also attach a game-binding SDL stream. Preserve COM table union and
existing ordinal/import activation gates.
Why: Frozen async fixture passes real SDL dummy held-callback stop and natural
completion. app_main.c currently leaves session unstarted and has no open-audio
call; this does not prove product startup. See AUDIO_ASYNC_LIFECYCLE.md.
Blocking: no. No boot or canonical archive touched.

### TO w28-identity-repair — CMake ownership preserved (2026-10-07)
What: Optional async check is ready; source/link set and exact expected negative
are in AUDIO_ASYNC_LIFECYCLE.md. Coordinate registration with w29-build-register.
Why: Both compiler sanitizer runs pass; all Apple production/CMake files read-only.
Blocking: no.
