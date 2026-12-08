# glm2-audio-evidence — lane status (wave 44)

Owner: glm2-audio-evidence (flash). Evidence-only lane; mixer/wavfile/
adapter production sources read-only; no git writes, no boot, no Blizzard
bytes in tracked files.

## Delivered

`tests/glm_wave2/audio_production_test.c` — deterministic production-path
composition of the shipped audio stack: real dispatcher binding of
`DSOUND.dll` ordinals 1/2 to the registered audio stub adapters (published
`DSERR_NODRIVER`/`E_INVALIDARG` results, stack balance, counters, no
traps), authored PCM16 WAV assets decoded by `wavfile`, mixer playback as
looping sample voice + one-shot streaming voice, 32 bounded render cycles
of 240 frames hashed to pinned FNV-1a constants (float + s16 paths),
contract-exact gain endpoints, stop/start/stop idempotence with bit-exact
restart, six corrupt-WAV rejections, clean ASan-verified teardown.
124 checks; gcc + clang clean at `-Wall -Wextra -Werror`; identical PASS
at -O0/-O1-san/-O2.

`docs/fleet/AUDIO_PRODUCTION_EVIDENCE.md` — what is proved, exact link set
(shipped `AUDIO_STUB_TEST_SRC` closure + generic-rule `mixer.c`/`wavfile.c`),
reproduction commands, honesty note.

## Verification (2026-10-08, build/glm2-audio-evidence/run-LAOFkQwM)

GCC 16.1.1 and Clang 22.1.8, aarch64 Linux, both compilers:

```text
compile exit 0
audio production: PASS stub dispatch lane, authored WAV -> mixer render with exact FNV-1a oracles, corrupt-wav rejection, stop/start/stop idempotence (124 checks)
run exit 0
```

Also green: both compilers under ASan+UBSan (leak detection on) and at
-O2; sensitivity control with one flipped pin exits 1. `make poc test
runtime` kept green; `python3 tools/repo_guard.py tree` clean.

## Status

Production readiness for audio remains: the guest-facing lane is still the
documented failure stub and no device output exists — but the shipped
host-side production path (asset decode -> mixer render) is now inside a
reproducible, exact-hash, both-compiler, sanitizer-clean test. This is
host-side production-path evidence, not device audio acceptance.
