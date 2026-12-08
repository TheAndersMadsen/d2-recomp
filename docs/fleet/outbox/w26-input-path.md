# w26-input-path

### TO root / input owner — reproduced scaled letterbox edge admission (2026-10-07)
What: `d2r_host_map_pointer` in platform/host/sdl_input.c must determine inside
from the original half-open window rectangle before scaled signed division.
1800x1400 host / 800x600 game gives view [100,1700)x[100,1300); (99,700) and
(900,99) currently admit guest down/up. Preserve accepted drags' outside ups.
Why: real bridge + USER32 + guest arena fixture, GCC/Clang/ASan+UBSan: core
1840 checks pass, full 1858 checks has 4 semantic failures, exit1. Exact commands
and limits: docs/fleet/GAME_INPUT_PATH.md. Runtime untouched.
Blocking: yes for claiming correct scaled letterbox rejection. Default test is
intentionally red until production fix; do not silently register only --core.

### TO root / w24-world-play / w25-session-check — distinguish scripted and live input (2026-10-07)
What: world-play boot input uses g_input_backend (guest pixels, peek/cursor only),
not SDL bridge. host_main still uses legacy queue; Apple app starts with NULL
host/unstarted session. Session attachment alone does not install USER32 backend.
Future startup must install its input host and choose exactly one physical-event
consumer before guest execution, then cancel/service/drain and detach after idle.
Why: source trace retained under build/w26-input-path/run-73z3qt1f/trace;
docs/fleet/GAME_INPUT_PATH.md maps exact functions. No SetCapture family or
SDL_CaptureMouse/WM_CAPTURECHANGED path found; synthetic delivered-outside-up
and focus tests cannot certify OS delivery. No new gameplay run made.
Blocking: no for existing scripted evidence; yes for claims of live physical
input/capture readiness. No lifecycle, runtime, boot or canonical modifications.
