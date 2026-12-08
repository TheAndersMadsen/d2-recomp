# W51 audio activation — verified pre-entry prerequisite, not guest activation

2026-10-08, w51-audio-activation. Corrected ownership accepted and the actual
`platform/host/boot_probe.c` edited. The old nonexistent-path blocker is closed.
STATUS: **PARTIAL for activation; ready for review as a bounded prerequisite.**

## Production behavior

`tools/recomp/run_boot.py --media-preflight --no-run` explicitly builds the
composition source/link closure with `D2R_BOOT_MEDIA_PREFLIGHT`. The default
build does not enable the macro or add host/SDL dependencies. This option
rejects guest plans/entry/arguments, extra source/registrar overrides, scripted
input, trace, state replay, install-data, and workaround flags. It needs no
private assets for the authored recipe below. Root remains the reviewer before
any actual guest activation; W49 remains the only guest boot owner.

The runner hashes its frozen PE and constructs a closure digest over its
frozen link input, compiled units/headers, generated lanes, build commands and
link flags. Both identity inputs and digest are saved in report.json. It refuses
incomplete dependency provenance and passes the hashes, absolute sandbox and
Windows module/cwd configuration to the probe. The probe consumes these trusted
runner assertions; its runtime validates format/geometry, not cryptographic
authenticity. This is not a standalone image authentication mechanism.

The loaded-image branch is exclusive: media prepare owns runtime/dispatch and
baseline registration, followed by explicit DSOUND replacement. It never enters
the legacy dispatch initialization, generated lane loop, main TEB setup, or
`d2r_call_guest`. It uses the PE entry for launch validation, not a placeholder.
The CLI explicitly selects `output=none`; MIX registration is **not native
playback**. The internal owner accepts explicit output hooks, exercised only by
authored test counters here. The binding owns output close; the Apple session
remains audio-unconfigured. No synthetic presents or render calls are made.

The branch has its own condition-variable watchdog. Successful prepare can
start this actual native producer. Abort drives the real composition child
barrier first, then the probe fence closes watchdog admission, wakes it and
**pthread_join**s it. The fence's READY status follows the join, not a flag
substituting for completion. The only admitted probe producer in this
pre-entry mode is that watchdog; no primary or input/script producer starts.
The existing fatal legacy watchdog remains unchanged on the default path.
Expiry or a trap is process containment, never successful retirement.

Optional gfx installs with the SAME media-owned target union. After binding
close finishes, the probe uninstalls gfx while the union/dispatch/arena are
still live, then clears the backend pointer. Composition retires the runtime;
checked image and arena destroy run afterward. The union remains owned across
all pending/failed stages, including resource-release retries. The producer
and successful media stages are latched. Startup failure with no composition
handle takes the same probe fence/resource callbacks directly; failure with a
handle drives checked `abort_unstarted` and never discards it.

The CLI retries cleanup up to 100 times with a 1 ms delay. An unresolved result
returns failure and retains the static owner, arena and callback context until
process termination. Its diagnostic explicitly says this is not retirement;
there is no unconditional arena free. The reusable internal abort step permits
further owner-thread retries. Deadline expiry uses `_exit(4)` and makes no
retirement claim. No cooperative guest stop follows from these mechanisms.

## Verification

Executed sequentially, nice 10, using a unique frozen 140-input snapshot:

```sh
python3 tests/astra_wave50/audio_activation_recipe.py
python3 tools/repo_guard.py tree
git diff --check -- platform/host/boot_probe.c tools/recomp/run_boot.py
```

Final evidence: `build/w51-audio-activation/verify-syq7_68t/`.
GCC, Clang and Clang ASan/UBSan all exited 0, C11 `-Wall -Wextra -Werror`,
ASan leak detection enabled. Each produced these test lines:

```text
PASS actual probe entry selects exclusive preflight; no legacy lanes or guest entry
PASS production fence joined watchdog; FAILED/PENDING retain union/arena; gfx uninstall before free; close once
PASS real child rollback barrier precedes watchdog fence and output close
PASS production startup failures: output open/start, partial registration, runtime, watchdog, identity, gfx
audio activation prerequisite: PASS (no guest boot, no native playback)
```

Additional recipe output:

```text
runner-media: PASS frozen runner identity/link closure and exclusive/default path
runner-default: PASS frozen runner identity/link closure and exclusive/default path
LIVE_DRIFT=[]
BYTES=28246711
```

`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Scoped `git diff --check` exited 0 with no output. A separate nice-10 GCC
preprocessor comparison of HEAD's probe and this probe (both passed through
stdin, `-std=c11 -E -P -x c -Iruntime/include -`, no opt-in macro) yielded
identical bytes; both SHA256:
`ecbfe5bba8b7775bc3ade579d8c7043265188d2af091bd9c0ab4173319d270c0`.
See `default-compatibility.json` in the evidence directory. This proves the
legacy probe translation unit is unchanged when the feature is disabled;
the runner default was also compiled and executed with an authored PE.

The C test includes the actual probe source, renames only its main symbol, and
executes both the actual CLI entry branch and the same internal prepare/abort
functions. No lifecycle implementation is copied into the test. The recipe
also executes the real frozen runner twice (opt-in/default) using an authored
link object and PE. It creates no archives and never calls the authored target.
The forbidden target traps if accidentally invoked.

Link wrappers observe the actual pthread join and gfx union identity, and
inject registration, output, runtime, watchdog-create, unmap, image-destroy and
arena-destroy failures. The checked-close -1 is a synthetic defensive mapping
case, not a naturally foreign binding. The child test exercises actual failed
CreateThread rollback with retained worker mappings: child cleanup precedes
all probe/media release. It does not demonstrate stopping a running guest
child. Output hooks count open/start/close; they do not prove acoustic output
or SDL device callback joining. No actual output callback is synthesized.

## Frozen latest inputs and drift

Input manifest SHA256:
`36d5983b62a2d0bdef151719228860cd7c203898f3b764985542a0bacdc01146`.
Output manifest SHA256:
`cd009f510fbc55445256c996f56de0f178a5a42becb81d3b1f3eaf19ec03226d`.
The compatibility JSON was recorded alongside the recipe artifacts.

Latest Apple inputs (not the older W48-reviewed closure):

- apple_session.c: `cc77a464e4f2b756af69d28bb2ed5cd482d2b105aa3ad23e4c9f7c7925880eab`
- apple_session.h: `269e7cb7fe29d4e463df2378875fd10146f0de7d6965f250ec7be71b096b4988`
- game_media_session.c: `014a53a72ebf8cbb4952ecc5495091a1a6d56186913ff6c8737b7aa1424bb5b3`
- game_media_session.h: `d4ec5bc4a19f7570879d509009c198e090b7015a7b366b550aa644bd16e49f3e`

Recipe end and handoff recheck both reported no drift. Apple and composition
files were read/frozen/compiled only. Total lane evidence is about 61 MiB,
including an earlier fixture assertion correction and a prior passing run;
each run is well below 1 GiB. No aggregate, relift, guest boot, archive build,
private asset, git write, nested agent, schedule or install was used.

## Remaining activation path

This is deliberately pre-entry. Full activation still needs a real primary
session callback establishing CPU/TEB and child-group binding, checked primary
cleanup and join, and a demonstrated guest/child safe stop boundary. The legacy
probe directly calls guest entry on main and has process-exit/trap handlers;
none constitute cooperative retirement. The ordinary runtime child group
provides an end barrier but does not request or prove running-child stop.
Generated guest execution cannot be declared stoppable from API existence.

The future host must choose real output explicitly, own SDL subsystem lifetime
until binding close joins device callbacks, and define pause/input/presentation
policy. It must migrate probe diagnostics and any input/cine/native producers
into the exclusive session path and fence them before media retirement.
Root can review this smaller production prerequisite now. No further change
in Apple/composition is requested based on these tests; the next implementation
scope should establish the primary/child stop contract before enabling entry.
