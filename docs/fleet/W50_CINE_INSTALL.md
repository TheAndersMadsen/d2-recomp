# W50 explicit cine installer

## Current installation guidance (W58/W59)

The historical findings below describe the original W50 implementation.
The accepted W58 change supersedes its requirement to install before native
DirectDraw: installation now registers only the nine Bink rows, preserving
DirectDraw, Smacker and DSOUND handlers. Initialize dispatch and failure
registrars first, then install Bink routes and publish callbacks. Keep guest
producers quiescent, serialize setup/teardown, retain exclusive callback
ownership, and prohibit later Bink overwrites while active.

Close still unpublishes callbacks before decoder destruction. Partial
registration has no rollback: abort startup, close, and reset or retire dispatch
before reuse. The current fixture injects a mid-row failure and checks all nine
attempts, absent callback publication, unrelated cached-IAT behavior, and reset
before a fresh session. Borrowed resources must survive failed-close retries.

Run `python3 tests/astra_wave50/cine_install_recipe.py`; current evidence goes
under `build/w58-bink-apply/run-*`. Root reran GCC, Clang and ASan/UBSan plus
legacy regression checks with zero input drift. See [W59 review](W59_BINK_REVIEW.md)
for the exact accepted closure. This remains authored RAW2/IAT evidence, not
real-movie playback or gameplay activation.

## Historical W50 implementation

Scope: T2 of W47_MEDIA_NEXT. `game_cine_session.c/h` composes the existing
playback provider, routing registrar and callback setter. No boot path or
runtime adapter was edited. No real movie, hardware, gameplay or device
acceptance is claimed. The fixture's decoder is the authored RAW2 seam; the
installer, IAT dispatch, file registry, provider, binding, frame scheduler,
frame copy and graphics lock/owner are production implementations.

## Host contract

1. Initialize dispatch and optional failure registrars with guest producers
   quiescent. Begin with no externally installed Bink callbacks.
2. Create the graphics owner with a trusted allocation, gate and fallible
   monotonic clock; pass `d2r_cine_graphics_services` to session create. The
   mandatory `with_surface` callback is the synchronous trusted resolver and
   surface lease. It must retain the allocation lock through use; guest words
   do not establish capacity or ownership. Both service callbacks are required.
3. Create the cine session with a dedicated unused object range and bounded
   capture size. Create has no import/callback side effects. Movie file handles
   resolve through the existing winshim registry; the binding captures a
   bounded immutable tail. There is no new arbitrary filename/pointer resolver.
4. Explicitly install with `D2R_GAME_CINE_REPLACE_AUDIO_STUBS_APPROVED`, after
   any Bink/Smacker failure registrar and before native DirectDraw registration.
   The current audio-stub registrar also replaces DirectDraw and Smacker. It
   does not register DSOUND, so audio composition remains independently owned.
   Registration precedes callback publication. No further Bink registrar,
   global setter, shim reset or dispatch reinitialization is permitted while
   active. Host setup/teardown is serialized; the installer guards against
   competing installer instances, not against outside global API users.
5. Fence guest producers, then try_close. It uninstalls callbacks before
   provider destruction, which resets the binding and closes open decoders.
   An unmap failure retains the session and its exclusive installer slot for
   retry, while callbacks remain absent and decoder close is not repeated.
   Hold the arena owner's gate for mutation/setup/teardown, but never while
   running copy callbacks that acquire that same gate.
6. Only after try_close returns zero release borrowed graphics/bridge, clock
   context, owner gate and arena. The installer never destroys those resources
   or dispatch. Successful close clears the caller's session pointer; repeat
   close is harmless. Do not recycle binding object addresses in the same
   guest session; a new session needs a fresh dedicated range.

A registrar failure may leave some routes replaced. Installation then becomes
terminal, publishes no provider callbacks, and must be closed. The host must
abort startup and retire/reset dispatch before reuse; registry rollback is not
available. An uninstalled sibling can be destroyed without clearing another
session's callbacks. A successfully installed session does not save or restore
an external callback table.

## Precedence finding

`dispatch.c:reg_add` replaces duplicate import keys and invalidates cached IAT
bindings. Thus existing APIs express the required order: failure registrar →
installer's audio registrar → provider publication. Installing callbacks alone
cannot override Bink failure shims. A later failure registrar takes precedence
even while callbacks remain installed. The test intentionally demonstrates this
invalid host order, then restores routes while quiescent. After uninstall, all
six playback routes return default zeros rather than using freed context.

No runtime edit is needed for this documented order. Proposed follow-up:
expose a Bink-only registrar using existing playback-aware vendor bodies, so a
cine installer does not replace unrelated DirectDraw/Smacker imports. Runtime
owner-query/CAS support would be needed to protect against arbitrary external
setter use; today's host-exclusive global ownership contract is explicit.

## Focused verification

Run `python3 tests/astra_wave50/cine_install_recipe.py` from the checkout.
The stdlib-only recipe snapshots its sources, included authored IAT fixture,
headers and itself into a unique `build/w50-cine-installer/run-*` directory,
writes hashes before compilation, then sequentially compiles/runs GCC, Clang,
and Clang ASan/UBSan with C11, `-Wall -Wextra -Werror` and one nice-10 compiler.
Compiler timeout is 120 seconds, executable timeout 30 seconds. No SDL or
FFmpeg installation is needed. It records exact argv/logs, checks live-input
drift at the end (including failure paths), and fails on drift.

Coverage includes:

- Missing resolver/lease or clock rejected; explicit acknowledgement required;
  create does not activate callbacks; invalid file handle does not open decoder.
- Authored PE/IAT failure-stub binding cached before installation; real installer
  replaces it. RAW2 movie opens at the expected guest object address; original
  file closes while retained decoder bytes remain usable.
- Two exact 3×2 frames, all 4096 destination bytes checked including padding and
  guards, due/early clock transitions, decode caching and stdcall/EAX contracts.
- Both registrar orders, route restoration, default-zero uninstalled behavior.
- Duplicate install and competing installer rejection; uninstalled sibling
  cleanup does not affect active callbacks; open-movie shutdown uninstalls
  before decoder close; injected unmap failure keeps ownership for retry;
  decoder closes exactly once; retired object mapping disappears.
- A wrapper lets the real registrar run then reports failure, verifying terminal
  partial-registration handling without callback publication. Another fresh
  session can install and close after successful retirement.

The only seams are authored RAW2 decoding and wrappers for unmap failure,
registration failure, and observing the real callback setter. This is not a
concurrent-producer test and does not validate real Bink decoding or playback
through a game boot. Aggregate checks belong to w50-aggregate; this lane ran
only its focused checks. Exact final output and evidence path are in
`status/w50-cine-installer.md`. Audio coordination is recorded in the brief's
owned `outbox/w50-cine-installer.md`, without shared-file edits.
