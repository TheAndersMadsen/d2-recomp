# glm2-audio-evidence — outbox (wave 44)

## FILES

- `tests/glm_wave2/audio_production_test.c` — new; deterministic
  production-path composition: real-dispatcher DSOUND ordinal binding to
  the audio stub adapters, authored WAV assets -> `d2r_wav_parse` ->
  mixer (looping sample voice + one-shot streaming voice), 32 bounded
  render cycles of 240 frames with pinned FNV-1a oracles (float
  `compose_cycle1 8e5f18b0` / `compose_full 0a9c7aa4`, s16 `f7edd721`,
  lifecycle `6ec7c885`), contract-exact gain endpoints, stop/start/stop
  idempotence with bit-exact restart, six corrupt-WAV rejections, clean
  teardown. 124 checks, alarm(60)-guarded, `--print-hashes` regen aid.
- `docs/fleet/AUDIO_PRODUCTION_EVIDENCE.md` — what is proved, exact link
  set, gcc+clang reproduction, honesty note (80 lines).
- `docs/fleet/status/glm2-audio-evidence.md` — lane status.

## VERIFY

`build/glm2-audio-evidence/run-LAOFkQwM`, GCC 16.1.1 + Clang 22.1.8
(aarch64); documented commands (`-std=c11 -O0 -g -Wall -Wextra -Werror
-ffp-contract=off`, exact shipped link closure, `-pthread -lm`):

```text
gcc compile exit 0 / clang compile exit 0
audio production: PASS stub dispatch lane, authored WAV -> mixer render with exact FNV-1a oracles, corrupt-wav rejection, stop/start/stop idempotence (124 checks)
gcc run exit=0 / clang run exit=0
```

Also green: both compilers at `-O1` ASan+UBSan (`detect_leaks=1`,
`-fno-sanitize-recover=all`; no leaks, identical 124 checks) and at `-O2`
(same pins). Sensitivity control: private copy with one flipped pin exits
1 naming the check (`build/glm2-audio-evidence/negctl-uqWM1gv3`).
Aggregate gates at close of work: `make poc test runtime` exit 0;
`python3 tools/repo_guard.py tree` -> `repo_guard: clean — no Blizzard
binaries/assets tracked (0 violations)`.

## STATUS

done — recorded evidence gap closed at the test layer: the shipped
host-side audio production path (stub-lane guest binding + WAV asset
decode + mixer render) now has a reproducible, exact-hash, both-compiler,
sanitizer-clean fixture. This is host-side production-path evidence, not
device audio output; the guest-facing lane remains the documented failure
stub (`DSERR_NODRIVER`); no DSOUND activation, boot, or gameplay claim.

## PROPOSALS

- Makefile (build owner): register
  `test-audio-production: $(BUILD_DIR)/audio_production_test` with the
  exact link set documented in
  `docs/fleet/AUDIO_PRODUCTION_EVIDENCE.md`
  (`tests/glm_wave2/audio_production_test.c runtime/src/{audio_stub_adapters,dispatch,cpu,pe_image,address_space,mixer,wavfile}.c`,
  `-pthread -lm`), flags as published there.
- VERIFIED_MILESTONES owner: when counting, cite this fixture as
  host-side production-path evidence only; the "audio production"
  milestone stays gated on device/output acceptance elsewhere.

## NEXT

Highest-value follow-up: a world-owner startup trace composing this exact
render path with the wave-31 SDL dummy output lane (real callback pulls of
`d2r_mixer_render` fed from parsed WAV assets), still host-side, to close
the gap between "mixer renders deterministically" and "the published SDL
backend consumes exactly those bytes".
