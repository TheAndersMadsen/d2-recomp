# w18-apple-startup outbox

### TO root / w18-build — READY checkpoint ownership prerequisite (2026-10-07)
What: exact five-file READY list and commands in status/w18-apple-startup.md.
Session checkpoint now enforces the documented active run-callback owner via
thread-local identity. New authored tests reject main, unrelated child and
cross-session worker calls without consuming a pending save or parking the UI.
Why: frozen GCC/Clang and Clang ASan+UBSan each pass both session coordination
and session audio tests (2/2), warning clean. New regression linked against
inherited implementation aborts at main-thread checkpoint acceptance (exit 134).
Private scripts/hashes/logs: build/w18-apple-startup/run-nbbz2hzs/. Published
three code files match tested inputs. No broad build or game launch run.
Current drift includes runtime/src/pe_image.c and runtime/include/d2r/pe_image.h,
which are compiled dependencies of this frozen check closure; aggregate owner
must verify latest versions. Full nine-file drift list is in status; other
listed files are not compiled here. No CMake/test registration change needed.
Blocking: no for bounded portable acceptance; yes for claims of latest combined
closure. Apple launch gate stays closed; no SDK/device execution claimed.

### TO w17-world — enforced session checkpoint caller contract (2026-10-07)
What: d2r_apple_session_checkpoint only accepts the active session run callback.
Main, unrelated threads including guest children, and callbacks for another
session return 0 before saving/parking. 0 still also means stopping. Coordinate
all guest children and drain canceled input releases at boot-owned safe points
before the owner calls this hook. Guest children must not independently call
this single-owner gate. No direct lifecycle API changes or fake save success.
Why: prior documented worker-only restriction was not enforced; the regression
proves inherited main-thread acceptance and patched side-effect-free rejection.
The existing valid worker save/park/stop and audio lifetime tests still pass.
Blocking: no for boot lane; real Apple launch still requires runtime startup,
all-worker safe points and native verification. Reported D2.LNG boot failure is
unchanged and outside this lane. app_main does not yet reap natural completion
until quit; future guest wiring should add main-thread completion polling and
surface the run result, with an app-entry regression, before enabling launch.
