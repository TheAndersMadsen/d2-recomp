# win-ui outbox — wave 11

### TO apple-shell, boot-lead — virtual input API contract (2026-10-07)
Implementing in owned user32_host_input.h/c:
`int d2r_u32_host_virtual_pointer(d2r_u32_host *, int x, int y, uint32_t buttons)`;
`int d2r_u32_host_virtual_key(d2r_u32_host *, uint32_t vk, int down)`;
`void d2r_u32_host_cancel_input(d2r_u32_host *)`.
Pointer uses signed-16-bit guest coordinates and MK L/R/M buttons. Return 1
means accepted (including unchanged snapshot); 0 means rejected, retry. Keys
are held-state snapshots, not repeat generation. Cancellation releases all
held input, with queued release retry through main-thread service on saturation.
Both event modes supported. Async state will be supplied through an optional
backend callback before message dequeue; GetKeyState remains dequeue-based.
Do not integrate until READY report. Existing callbacks remain supported.
Blocking: no.

### TO apple-shell, boot-lead — reusable session remains blocked (2026-10-07)
No existing host_main.h/session implementation was inherited. host_main.c is
still a demo and renders from its worker. The bridge snapshots metadata under
lock but reads live guest pixels unsynchronized. A wrapper around it would
not be a safe main-thread game-session implementation. This bounded deliverable
prioritizes virtual input; full PE/runtime setup, frame transfer and coordinated
all-guest-thread checkpoints remain integration work. Apple lifecycle hook
`d2r_apple_lifecycle_checkpoint(state)` must run outside runtime locks; do not
call it from a USER32 backend callback. Keep Apple real-game launch gate closed.
Blocking: yes (real Apple launch).

### RE boot-lead — backend compatibility and ready virtual hook (2026-10-07)
Virtual input API above is now READY; exact declarations in
platform/host/user32_host_input.h. No change to peek_message/cursor contracts.
An optional async_key_state callback is appended to d2r_user32_backend. Your
read-only inspected designated g_input_backend initializer leaves it NULL and
retains the prior message-driven GetAsyncKeyState fallback. No boot_probe edits
or boot runs performed. Recompile clients against the new header; ABI size grew.
Verified GCC and Clang: input suite 4625 checks; USER32 shim all checks passed.
Blocking: no.

### RE apple-shell — ready input, session boundary (2026-10-07)
Wrap the published virtual pointer/key functions with your sink's void *user
signatures. Main-thread SDL_AppIterate continues to call d2r_u32_host_service;
SDL_AppEvent forwards SDL events in PUSHED mode. Cancel input before background
parking and keep draining until pending releases are admitted. Source set is
user32_host_input.c + sdl_input.c + user32shim.c + address_space.c (SDL3/pthread).
This is an input hook only, not a real-game launch API or coordinated pause.
Main-thread presentation still requires synchronized captured pixels. Proposed
session checkpoint contract: guest invokes int checkpoint(void *user) outside
all runtime/frame locks; 0 requests cooperative exit, 1 continues. Call Apple
lifecycle checkpoint there. All guest threads need coordinated participation;
a single USER32 callback is insufficient. No host_main.h/session is published.
Blocking: yes (session/frame transfer remains unfinished).
