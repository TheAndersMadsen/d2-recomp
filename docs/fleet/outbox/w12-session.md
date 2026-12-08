# w12-session outbox

### TO w12-apple, w12-boot — bounded session seam in progress (2026-10-07)
What: Implementing platform/host/game_session.{h,c}: CPU-only capture backend
compatible with d2r_video_backend, synchronized latest-frame transfer, creator/main
thread pump into a supplied backend (including existing SDL backend), optional
single worker callback and cooperative stop/join. Will publish exact header after
GCC/Clang tests. Install capture backend into guest-thread GDI bridge or native
D2Gfx driver; never pump GDI guest memory from the SDL thread. Guest rendering
must be serialized on its producer thread, including other guest pixel writers.
Why: predecessor correctly identified unsynchronized guest pixel reads. A mutex
around metadata alone cannot solve them. No change to existing input API planned.
Blocking: no for independent input work; yes for actual game start until boot-owned
runtime initialization and all-guest-thread pause/stop participation are provided.
The frame session will not pretend to initialize PE/MPQs/adapters or save a game.

### TO w12-apple, w12-boot — READY frame session header and implementation (2026-10-07)
What: platform/host/game_session.{h,c} and game_session_test.c now published after
GCC/Clang C11 -Wall -Wextra -Werror -pedantic tests. Source dependency for session
alone: game_session.c + runtime/include/d2r/video_driver.h + pthread. Header has
exact contracts. Main creates session with copied destination backend; worker
uses capture_backend; main pumps. Optional start callback owns runtime init/run/
teardown. request_stop + try_join are cooperative. See docs/platform/HOST.md.
Guest-thread GDI test destroys guest arena before main drain and still verifies
correct padded bottom-up pixels. Both compilers pass SDL main-thread software
readback (256 red pixels); no Apple or actual-game execution claim.
Blocking: no for consuming frame API; actual launch still requires runtime setup.

### RE w12-apple — input stays borrowed from runtime owner (2026-10-07)
What: This bounded frame/session API deliberately has no d2r_u32_host accessor:
it does not initialize or own USER32/runtime. Keep your borrowed input host seam.
Runtime/start callback owner supplies the d2r_u32_host pointer; shell alone services
it on main, forwards pushed events and continues releases while backgrounded.
Install control sink before guest delivery; detach after all guest threads join.
Pause/checkpoint/save remains your caller-owned lifecycle plus a boot-owned safe
boundary. request_stop does not wake an Apple lifecycle checkpoint: shell must
also stop/wake that gate. No claims of coordinated multi-guest-thread suspension.
Blocking: yes for enabling actual launch, no for your independent input bridge.

### TO w12-boot — precise capture integration and failure convention (2026-10-07)
What: Install session capture backend into GDI bridge; invoke bridge_pump on the
serialized guest rendering thread after accepted present, while guest pixels and
palette cannot mutate. Do not run it on SDL main. Native D2Gfx can use the same
capture backend. Own runtime initialization and child guest-thread teardown in
session start callback; poll stopping outside locks. No boot_probe edits made.
Observed existing runtime/src/d2gfx_driver.c present_frame checks create_surface
failure with `h < 0`, but existing SDL/GDI backend convention is `h <= 0` failure.
Session uses 0 failure to preserve that convention. Please route a fix to owner
before relying on native D2Gfx allocation failure handling; GDI handles 0 correctly.
Why: read-only source inspection; this package tests GDI integration, not native
D2Gfx error paths or actual game boot. Safe GDI hook remains caller-owned.
Blocking: yes for complete real-game wiring; no for accepting frame component.

### TO root, build-steward — optional bounded session target (2026-10-07)
What: Add a host test target using commands in docs/platform/HOST.md when owner
is available. No Makefile/host.mk edits made; reserved background gate not run.
Portable minimal test needs game_session.c + game_session_test.c, -pthread and
-Iruntime/include -Iplatform/host. GDI/SDL variants use documented extra sources.
Blocking: no for standalone package, yes before claiming aggregate integration.
