# W50 audio activation — blocked before implementation

2026-10-08, w50-audio-activation.

The explicitly owned `tools/recomp/boot_probe.c` does not exist. The actual
production file is `platform/host/boot_probe.c`: it contains exactly the cited
1478/1486/1518 callsites, and `tools/recomp/run_boot.py:82` selects it.
`docs/FLEET.md` prohibits editing files outside the ownership list. Both the
task and `docs/fleet/FLEET_WAVE50.md` name the nonexistent tools path. No
replacement file, duplicate probe, or edit to the actual probe was made.
Root must explicitly correct production ownership before this implementation
can proceed. The abbreviated prerequisite paths were resolved to
`docs/fleet/README.md` and `docs/fleet/FLEET_WAVE50.md` and read in full.

## Inspected lifecycle boundary

W48 `game_media_session.c/h` was inspected, along with runtime/session contracts.
It already owns the sorted base/audio target union, baseline runtime prepare,
explicitly approved DSOUND registration, optional output attachment, checked
binding close, and cleanup retries. Its coordinator supplies the child barrier.
These capabilities are present; this report does not claim they are missing.

The probe still initializes dispatch directly at 1478, gives gfx the base
targets at 1486, and runs its generated registration lanes at 1518. Inserting
media prepare after that initialization would introduce competing runtime
ownership. Running the legacy lanes after media prepare could also overwrite
the approved real audio registration. Activation needs an exclusive opt-in
branch at the loaded-image boundary, retaining the existing default branch.

The existing primary is a direct `d2r_call_guest` at 1609. The watchdog at
1322 sleeps and can terminate the process with `_exit`; main creates it at
1605 without joining it. Trap/signal handlers also terminate the process.
There is no probe child-group setup, media owner, or checked resource-release
path. A truthful producer fence must actually stop/join the watchdog and close
any other admitted producers before audio/gfx/resource release. A flag alone
cannot establish this. Fatal process termination is not successful cleanup.

The W48 runtime requires the PE entry, verified PE/closure identity strings,
absolute module/cwd/root configuration, and validated target/contracts.
The legacy probe supports arbitrary entries and optional configuration; it
cannot silently substitute placeholder identity strings or pretend that its
current arguments constitute this launch specification. A new explicit mode
needs a concrete identity/configuration handoff and a primary entry lifecycle
compatible with the runtime/session contract. Runtime currently begins an
ordinary child group; cooperative stop capability must not be inferred from
the existence of separate winshim `begin_stop` APIs.

Gfx does expose `d2r_d2gfx_uninstall`; it must release references to the SAME
media union before resource cleanup. Output hooks must be explicitly selected,
with the binding owning close and the host retaining the SDL subsystem until
close has joined callbacks. NULL output is supported by W48 but is not native
playback. No missing gfx API or successful output activation is asserted here.

The boot runner's default source/link closure also does not supply W48's host
composition. It supports extra sources/libraries, so a concrete opt-in build
recipe may be possible without editing the runner. That recipe and its real
production-path authored fixture remain unimplemented. No copied-logic test
or stub-success test was created to disguise this blocker.

## Frozen inspection verification

Evidence: `build/w50-audio-activation/inspect-yfv90xwa/`. Seventeen authored
source/doc inputs are copied under `source/`, with hashes in `inputs.json`.
Input-manifest SHA256:
`7f6cddfbdeef283f4888b590fff30cb6aaf70c9b99fb5713ff04513a42127fa4`.
This freezes the final inspection basis, not a compiled activation closure.
The inspection verifier checks frozen source facts and live-input drift.

Executed command:

```sh
python3 build/w50-audio-activation/inspect-yfv90xwa/verify.py
```

Actual output (exit 0):

```text
owned_probe_missing=True
runner_uses_platform_probe=True
legacy_dispatch_at_1478=True
probe_has_no_media_session_call=True
probe_has_no_watchdog_join=True
probe_has_no_child_group=True
legacy_primary_calls_guest=True
LIVE_DRIFT=[]
ACTIVATION_EXECUTIONS=0
GUEST_BOOTS=0
```

No compiler, aggregate, guest boot, device/hardware playback, reverse
engineering, install, git write, schedule, or nested agent was used. Existing
W48 test results are historical evidence, not verification performed here.
No gameplay or activation acceptance follows from these inspection checks.

STATUS: BLOCKED by explicit production file ownership mismatch. Lifecycle
migration above remains required after correction; it is not implemented.
NEXT: root assigns `platform/host/boot_probe.c` to this lane, then implement
and test the exclusive opt-in production path using authored PE/output hooks,
including failed startup, cleanup retries, child barrier and watchdog fence.
