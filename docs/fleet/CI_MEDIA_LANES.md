# CI media + save/input/dispatch lane wiring (wave 35)

Owner: **w35-ci-media-preflight** (succeeds completed w28-ci-next as CI
owner). This document is the wiring map and frozen evidence for the lanes
wired into `.github/workflows/ci.yml` this round. Read with
`docs/fleet/CINE_RATE.md`, `docs/fleet/AUDIO_ASYNC_LIFECYCLE.md`,
`docs/fleet/GAME_INPUT_PATH.md`, and the prior contract suite
`tests/astra_wave25/test_ci_lane_contract.py` (16 checks, unchanged).

## Rule followed

No lane was referenced in CI before it existed as a published Makefile
target AND ran green on this tree. Nothing was wired by name-guessing; the
`media` job's dependency preflight names are parsed from the Makefile
variable `CINE_RATE_PKGS` plus host.mk's `sdl3` by
`tests/astra_wave35/test_ci_media_lanes.py`, so a rename fails the contract
instead of rotting silently.

## Wiring map

| Lane | CI home | Needs | Local proof (this tree, 2026-10-07) |
|---|---|---|---|
| `test-cine-rate` | new `jobs.media` (macos) | pkg-config FFmpeg dev (`CINE_RATE_PKGS`) | PASS; real clock SKIP by design (no private sample) |
| `test-audio-async` | `jobs.media` | pkg-config sdl3 (`host.mk HOST_CFLAGS`) | PASS incl. skip-close negative control (exit 1, published text) |
| `test-game-input-path` | `jobs.media` | sdl3 | PASS bare recipe, 2091 checks / 0 failures, headless (no display needed) |
| `test-d2s-bundle` | `jobs.synthetic` "Synthetic Python suites" | stdlib python | `Ran 29 tests ... OK`; real-bundle cases structurally skip without `priv/` |
| `test-save-itemdb` | `jobs.synthetic` "Synthetic Python suites" | python + cc | VERIFY PASS (unit 119 / integration 139 / sanitize 139 / baseline 199), frozen drift 0, per-run dir under `build/` |
| `test-d2s-initial` | `jobs.synthetic` "Synthetic C lanes" | C11 only | 5897 checks / 0 failures |
| `test-dispatch-integration` | `jobs.synthetic` "Synthetic C lanes" | C11 + pthread | PASS sessions=3 checked_transfers=27 shim_calls=12 |

Run dirs (unique per lane, gitignored): `build/w35-ci-media-preflight/<UTC
timestamp>-<lane>/` with `lane.log` each.

## Environment contract

- FFmpeg dev libraries via pkg-config, exactly `CINE_RATE_PKGS`:
  `libavformat libavcodec libswscale libswresample libavutil`
  (this host: libavformat 63.1.102).
- SDL3 dev via pkg-config (`host.mk`: SDL >= 3.2 verified on 3.4.x; this
  host: 3.4.16).
- macOS leg installs `brew install pkg-config ffmpeg sdl3`; a preflight
  step fails with the missing package name before any lane runs.

## Why the media job is macOS-only today

GitHub's `ubuntu-latest` image archive (24.04) predates SDL3 and ships no
`libsdl3-dev` package. Wiring a Linux `apt-get install libsdl3-dev` would be
a guessed, unverifiable reference — the exact thing the mission forbids —
so the first media leg pins `macos-latest` (Homebrew carries both formulae).
Linux enablement proposals are in `docs/fleet/outbox/w35-ci-media-preflight.md`.

## Sanitize twins stay aggregate-only

`test-d2s-initial-sanitize`, `test-dispatch-integration-sanitize`,
`test-game-input-path-sanitize` (and the four inherited twins) are never
invoked by CI; the fleet runner suite (`tools/check_all.sh`) enforces them.
`test-save-itemdb` runs its own sanitize lane internally; `test-d2s-bundle`
and `test-apple-identity` have no twins.

## Preserved inherited state

- Prior CI lane contract: `tests/astra_wave25/test_ci_lane_contract.py`
  still exactly 16 checks, `Ran 16 tests ... OK` after this round's edit.
- The pre-existing workflow diff vs HEAD keeps its 3 deleted lines
  byte-identical (`git diff .github/workflows/ci.yml | grep -cE '^-[^-]'`
  → 3); this round's delta is purely additive lines + comments.
- Makefile, host.mk, tools/check_all.sh NOT touched (w34-build-media-lanes
  owns them); every wired target was consumed as published.
- No remote GitHub Actions run was triggered or observed; first push is
  the remaining proof for runner-side behaviour (package availability,
  Apple-clang asan in the save-itemdb driver).

## Frozen hashes (2026-10-07, this tree)

Drift against these means a lane moved before CI did — re-run
`tests/astra_wave35/test_ci_media_lanes.py`, which re-derives the
structure live; hashes below are the record of what was verified.

```
2a1597cdfb04c345c2d3543c70f554b5c577012deb812b43b9ac074f8f84e181  .github/workflows/ci.yml
c6f8709d0f8a5651addf084a69c0020781e35c2d7664a6abe728a424a6d8d48c  tests/astra_wave35/test_ci_media_lanes.py
89379d0ddc6f3bd9a60bf128942dfd503bd232d7d2b496267b69fc47030fe00b  tests/astra_wave31/cine_rate_test.c
922d60ce3b66f8af0a01ff011686f4196945371162ea14aa3feba853e95d8eb4  tests/astra_wave31/audio_async_lifecycle_test.c
a55303c3149a98553f29a29bdec651641ff4a4dffd18e97988b1f5dc7ed3a563  tests/astra_wave26/game_input_path_test.c
4c02b8eca3ea2007f0825b1f40596125196dfb1405900e174c6f1f16d30dd938  tests/astra_wave24/d2s_initial_test.c
68eb12b3294075ad5e94454705175d15abf531ac6a5c389b2cae1749dce377b0  tests/astra_wave25/dispatch_integration_test.c
34efb6befba73e931ad774eebcc1c659f4f987d1e738991c888150fbe190e15b  tests/astra_wave20/save_itemdb_verify.py
670ce01146fe37908154b0cb64c25dd4625cdb056dfb7b8fdceb23b18c53ceea  tests/test_d2s_bundle.py
d3dc211bbea2b6e557fce99a65cead8522685bb74800216fcc2c1c3ec9608509  platform/host/cine_binding.c
520baf8bcf26df5241bd808ba41ee57e9d69ee566d665b8d9186f16a8f8cd974  platform/host/cine_ffmpeg.c
```
