# w32-integration-packages status

Current task: DONE — wave-32 read-only integration packaging of terminal
wave-28/29/31 work. Deliverable: `docs/fleet/INTEGRATION_PACKAGES_W32.md`
(five reviewable commit groups, exact paths + live sha256, prerequisites,
verify recipes, active-owner exclusions, deferred candidates). Read-only:
no git writes, no C compilers run, no aggregate, no staging; owned files
only.

## Last verified results (base 80c922e556af, 2026-10-07T19:47Z, 386 dirty paths)

- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- stdlib suite re-runs (THIS-RUN, all OK): acceptance-index `Ran 28 tests`
  (status said 27 — cosmetic drift flagged), gallery `Ran 36 tests`,
  gameplay-input-plans `OK`, collision-temporal-model `Ran 12 tests`.
- `git diff -- platform/host/sdl_input.c` → exactly 1 scoped hunk (11+/6−),
  `git diff --check` clean.
- Shared-pair resolution: live `cine.h`/`cine_ffmpeg.c` byte-identical to
  w31-cine-rate frozen hashes; w28-cine-metadata-query pins are the older
  superseded state (its verify.py would report drift — expected).
- apple_controls inherited dep hashes and w29-current-runtime's sdl_input
  pin both byte-identical to live (drift 0).
- Registration audit: all 7 packaged C fixtures UNREGISTERED ci=no
  (expected; build-owner decision).

## Shared privatebuild status overwrite issue (identified, not touched)

`status/privatebuild.md` was overwritten by successive T3-owned tasks
(w29-docref-fix → w29-gameplay-scripts → w31-milestone-doc); earlier READY
lists (notably w29-gameplay-scripts' three files, packaged as IP1) survive
only in `outbox/privatebuild.md` history. Per `outbox/root-wave32.md` I did
NOT overwrite or restore any privatebuild file; this agent writes only
under its exact task name.

## READY TO COMMIT

- docs/fleet/INTEGRATION_PACKAGES_W32.md
- docs/fleet/status/w32-integration-packages.md
- docs/fleet/outbox/w32-integration-packages.md

Root re-verify (all read-only, <1 min):

```sh
python3 tools/repo_guard.py tree
git diff --check -- docs/fleet/INTEGRATION_PACKAGES_W32.md
sha256sum docs/fleet/INTEGRATION_PACKAGES_W32.md   # compare to status entry below
```

Live self-hash at writing: recorded in the outbox entry for this task.
