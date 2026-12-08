# W48 audio composition — implementation, not in-game activation

2026-10-08 — w48-audio-compose. T1 from `W47_MEDIA_NEXT.md`.

Implemented `platform/host/game_media_session.c/h`, a host-thread owner using
actual `game_audio_binding`, `game_runtime`, `game_runtime_session` and
`apple_session`. Existing production files, Makefile, boot runner/artifacts and
Apple sources were read-only. This new production-source helper has authored
test callers only. Neither boot nor the Apple app calls it; no game audio,
hardware output, guest boot, or complete activation is claimed.

## Ownership and sequence

`d2r_game_media_session_prepare(&owner, &config, error, size)`:

1. Requires explicit `D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED` and all three
   caller teardown hooks. Rejects invalid output hooks before side effects.
2. Allocates the sorted base+audio COM union, rejecting collisions/malformed
   input before runtime/adapter mutation. Creates its own unstarted Apple
   session, with no Apple-owned audio attached.
3. Passes that union through a local launch specification to the actual runtime
   prepare. Its baseline registration lanes (including audio_stub) finish first.
4. Adopts runtime/session into the real runtime-session coordinator. Initializes
   DirectSound MIX, registers the approved real imports, then attaches explicitly
   supplied output hooks. Only full success exposes the borrowed session.
   There is no implicit SDL init, SDL backend selection, or hardware open.
   `output == NULL` initializes/registers MIX without opening any backend.
5. The host still validates entry capability, establishes primary CPU/TEB/group
   binding, installs any gfx using `d2r_game_media_session_spec(owner)`'s SAME
   union/count, and uses the existing Apple start/pump/stop APIs. This component
   does not certify generated game code or provide a guest entry wrapper.

The owner owns the binding, union, runtime and new session. Memory/image,
contract strings, lifecycle/input/destination context and callback contexts are
borrowed. The host's `release_resources` callback remains the checked owner of
CPU/TEB/image/arena and its other resources. The composition never substitutes
an unconditional arena destroy for incomplete audio cleanup.

The coordinator joins primary/child workers, then invokes the REQUIRED producer
fence. A READY fence must close admission and join all non-group producers;
the composition cannot infer this from a flag. Apple join closes no output in
this route because it never acquired any. The new media hook calls the real
checked binding close, mapping **1→READY, 0→PENDING, -1→FAILED** (Apple FAILED
is -2). Only after audio completes does the caller's `release_media` release
other media such as gfx/cine. READY must drop all gfx references to the union.
Then the real coordinator destroys the session, retires runtime/dispatch,
and calls the checked resource hook. The union remains allocated through that
hook, including PENDING/FAILED retries, and is freed after its READY result.
Successful stages are latched; destroy refuses incomplete cleanup.

All lifecycle operations require the creator/SDL thread and external process
serialization, no unrelated legacy audio/dispatch owner, no recursive lifecycle
callbacks, and no cancellation/longjmp. Polling retains the session view for
input pumping/stop until the coordinator destroys it; no new start is allowed
once teardown begins. Abort of a started session is rejected; use poll.

## Startup failure

A failure with `owner == NULL` acquired no retained runtime owner; the caller
still releases its original resources. A failure with `owner != NULL` exposes
no runnable session and MUST be retried with `abort_unstarted` until 1, then
destroyed. Never discard that handle or release its arena early.

Registration is not transactional: failure can leave some real dsound names
or ordinals installed. The retained abort route closes the binding before
retiring dispatch; it never retries registration or silently continues startup.
Open/start failure similarly retains the initialized binding. Output-start
failure is closed once by the real output API during prepare, before any
producer is permitted; later binding cleanup does not close that stream again.
A failed primary worker launch leaves binding-owned output for fenced abort.

If runtime prepare itself failed after taking ownership, or coordinator
adoption failed, a small unstarted fallback performs checked runtime quiesce,
producer/media hooks, session destruction, runtime retirement and resource
release. No session was exposed and no audio initialized on that route. Normal
startup, audio failures and running completion use the real coordinator.

## Portable verification

Run from any directory (the recipe resolves the repository from its own path):

```sh
python3 tests/astra_wave48/game_media_session_recipe.py
python3 tools/repo_guard.py tree
git diff --check
```

Dependencies: installed Python 3, GCC, Clang, pkg-config, SDL3 development
headers/libraries, pthreads and libm. Missing dependencies fail instead of
skipping; the recipe installs nothing. It freezes the explicit real-module
closure and headers, records SHA256 manifests, compiles sequentially at
`nice -n 10`, C11 `-Wall -Wextra -Werror`, then runs GCC, Clang and Clang
ASan/UBSan with leak detection. Each compiler has 180 seconds; executables
have a 20-second internal alarm and 25-second parent timeout. Each run has its
own `build/w48-audio-compose/verify-*` directory.

Final executed closure: `build/w48-audio-compose/verify-yi2ftr67/`.
All three lanes exited 0 with identical output:

```text
PASS close FAILED/PENDING/READY: fence once, close once, union/arena retained, reinit refused
PASS actual child rollback barrier: incomplete worker cleanup precedes every release hook
PASS failed primary launch: checked rollback retains arena until audio completes
PASS real primary session: registration/attach before entry, single output close
PASS partial registration, output open/start and runtime prepare failures: retained abort ownership
PASS union collision/undecided approval rejected without activation; NULL output has no backend effects
game media session: PASS (authored portable composition; no game/device activation)
```

Input manifest SHA256:
`101911fc9232b21b6e1dd64ddb39a2f6f0e435cffed94f2037b7b4148b56b210`.
Output manifest SHA256:
`57f2138709e682ddfdf8f62f44524bd8e694d96f14c89a92d7975ffb359e3d89`.
Recipe final line: `LIVE_DRIFT=[]`. Input hashes, compiler commands/logs,
executable logs/hashes and drift are in that directory. The source recipe is
self-contained; it does not execute an ignored helper or historical recipe.
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
`git diff --check` exited 0 without output; explicit owned-file whitespace
checking also passed (new untracked files are not covered by git diff).

The fixture uses a tiny authored PE and inert native primary callback, never
executed guest instructions. Actual binding/runtime/session/dispatch/worker
implementations are linked. Narrow wrappers inject one registration-ordinal
failure, native thread creation failure, audio/worker unmap failure, runtime
add-image failure, and a one-shot checked-close -1. The last is explicitly
synthetic: an opaque correctly owned binding cannot naturally be foreign; the
wrapper tests defensive status translation while subsequent retries run the
real close. Output hooks are counters, not acoustic/callback-thread evidence.
Prior W45/W46 evidence covers real callback joining; this lane claims only its
own runs. No aggregate tests or boot/device/SDL audio playback were run.

## Exact unresolved production integration

`platform/host/boot_probe.c:1478` still initializes dispatch with only
`g_d2r_targets`, `:1486` supplies that original base to `d2r_d2gfx_install`,
and the `g_d2r_boot_lanes` loop at `:1518` still has no post-lane binding
composition. No changes were made there. The probe currently uses its own
registration/tracing/startup path, not the validated runtime/session owner;
inserting a call after its dispatch init would conflict with runtime prepare's
exclusive ownership. This is not a one-line activation patch.

Root/world owner proposal: at the loaded-image-to-runtime boundary, compose
this helper instead of duplicating legacy dispatch/runtime initialization,
with a verified launch specification and real producer/resource hooks; pass
its union to gfx before entry. Route startup failure to checked abort and
normal completion to poll, retaining the owner until complete. Preserve the
probe's tracing/registration policy explicitly during that migration. Obtain
actual audio_stub/Bink-owner approval before choosing the replacement enum;
the code requires approval but does not establish social ownership agreement.
Keep Bink imports/lifecycle separate; do not remove the whole audio_stub lane.

`platform/apple/app_main.c:111` still creates its plain session and `:114-115`
explicitly leaves startup unwired. The future Apple owner must choose whether
to adopt this binding-output route or keep Apple-session output ownership.
This helper ONLY supports binding-output ownership; never call
`d2r_apple_session_open_audio` on its borrowed session. Apple automatic pause
updates are conditioned on Apple-owned audio, so this route requires explicit
host pause/resume/stop policy and audio-subsystem lifetime validation before
Apple adoption. No Apple migration/ownership/pause claim is made here.

Makefile owner w47-audio-registration: proposed focused lane invoking the
tracked recipe above, with a direct C-test reference for census visibility.
No Makefile edits or registration claims are part of this deliverable.

FILES: new helper C/header, authored integration C test, portable Python
recipe, this report, own status/outbox, and ignored lane evidence.
STATUS: DONE for bounded T1 composition and portable checks; production
callsite/Apple policy/Makefile registration remain proposals.
NEXT: root reviews this concrete owner and supplies the real production
startup/producer-fence/resource-release callsites before claiming activation.
