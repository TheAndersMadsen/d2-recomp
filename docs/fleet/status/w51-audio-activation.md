# w51-audio-activation status

PARTIAL activation; **READY TO COMMIT as pre-entry prerequisite only**.
Corrected ownership used. Exclusive opt-in `--media-preflight --no-run`, real
runner identity/config/link closure, actual watchdog stop/join, composition
child barrier, same-union gfx and checked retained cleanup implemented.
Default preprocessed probe identical to HEAD; default runner authored preflight
passed. No guest start/native playback. Primary/child cooperative stop and real
output/SDL lifetime policy still need implementation and root review.

Exact ready file list:

- platform/host/boot_probe.c
- tools/recomp/run_boot.py
- tests/astra_wave50/audio_activation_test.c
- tests/astra_wave50/audio_activation_recipe.py
- docs/fleet/W51_AUDIO_ACTIVATION.md
- docs/fleet/status/w51-audio-activation.md
- docs/fleet/outbox/w51-audio-activation.md

Verification to rerun:

```sh
python3 tests/astra_wave50/audio_activation_recipe.py
python3 tools/repo_guard.py tree
git diff --check -- platform/host/boot_probe.c tools/recomp/run_boot.py
```

Final run build/w51-audio-activation/verify-syq7_68t: GCC, Clang, ASan/UBSan
PASS; real frozen runner media/default PASS; LIVE_DRIFT=[]; BYTES=28246711.
Handoff recheck no drift. Input manifest SHA256
36d5983b62a2d0bdef151719228860cd7c203898f3b764985542a0bacdc01146.
Full evidence, exact limits and Apple/composition hashes in W51_AUDIO_ACTIVATION.md.
No unowned production edits, guest boots, archive builds or aggregate runs.
