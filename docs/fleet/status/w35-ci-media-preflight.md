# w35-ci-media-preflight — CI wiring for wave-31 media + wave-24/26 save/input/dispatch lanes

Updated: 2026-10-07T20:2xZ

Current: mission complete for this round. Succeeds completed w28-ci-next as
CI owner. All seven wired lanes were RUN GREEN on this tree first (one
`nice -n 10` compiler at a time, unique frozen outputs under
`build/w35-ci-media-preflight/<ts>-<lane>/`), then wired:

- `jobs.media` (new, `macos-latest`): `test-cine-rate`, `test-audio-async`,
  `test-game-input-path` — the pkg-config lanes (FFmpeg `CINE_RATE_PKGS`,
  SDL3 via host.mk). Step 1 `brew install pkg-config ffmpeg sdl3`; step 2
  preflight fails naming any missing package before any lane; step 3 the
  lanes with the inherited conventions (`nice -n 10 make -k -j3`, tee'd to
  `build/ci/media.log`, artifact upload). macOS-only today: ubuntu-latest
  ships no `libsdl3-dev`; a Linux apt reference would be a guessed,
  unverifiable name — left as a proposal instead.
- `jobs.synthetic` "Synthetic Python suites": + `test-d2s-bundle`,
  `test-save-itemdb` (stdlib/freezing drivers; d2s-bundle's two real-bundle
  cases structurally skip without `priv/`; save-itemdb freezes only tracked
  `runtime/` sources, drift must be 0).
- `jobs.synthetic` "Synthetic C lanes": + `test-d2s-initial`,
  `test-dispatch-integration` (synthetic C11).
- The three new `-sanitize` twins stay aggregate-only (fleet runner suite
  enforces them); CI never references them.

Preserved: prior w25/w28 contract suite still exactly 16 checks (OK); the
workflow's inherited diff vs HEAD keeps its 3 deleted lines byte-identical;
Makefile/host.mk/check_all.sh untouched (w34-build-media-lanes owns them) —
every wired target consumed exactly as published. Registration audit now
`RESULT 12 candidate(s), 0 gap(s)` with the two known gaps
(save_itemdb driver, test_d2s_bundle standalone) closed as `ci=yes`.

New contract suite `tests/astra_wave35/test_ci_media_lanes.py` (24 checks,
stdlib-only, read-only): media job shape + macOS pin; media step invokes
EXACTLY the three published lanes; preflight names parsed live from
Makefile `CINE_RATE_PKGS` + host.mk sdl3 (no guessed names); per-step
placement of the four synthetic additions; no double registration in
`test:`/RUNTIME_EXTRA_TARGETS; aggregate-only twins absent from ci.yml but
still `.PHONY` + discovered by `check_all.sh --list`; every make target in
synthetic+media defined (extends the guard to the media job the prior
suite doesn't know); lane sources exist; save driver reads no `priv/` path
and d2s-bundle's priv reference is its published structural skip; prior
suite pinned at 16 checks; local pkg-config/compiler environment contract
(skips, not fails, where absent); `make -n` dry-runs resolve to the owners'
published link sets incl. FFmpeg `-l*` flags, `-lSDL3`, and the audio-async
published negative control (`--skip-close` exit 1,
`atomic_load(&p->active) == 0`, `timeout 15s`).

## Last verified results (this tree, 2026-10-07)

- Lanes, one compiler at a time, `nice -n 10`, unique
  `BUILD_DIR=build/w35-ci-media-preflight/<ts>-<lane>`:
  `make test-cine-rate` → EXIT=0 (metadata/lifecycle/rate PASS, real clock
  SKIP by design); `make test-audio-async` → EXIT=0 (stop+natural PASS,
  skip-close control tripped as published); `make test-game-input-path` →
  EXIT=0 (2091 checks, 0 failures; bare recipe, no display needed);
  `make test-d2s-initial` → EXIT=0 (5897/0); `make test-dispatch-integration`
  → EXIT=0 (sessions=3, transfers=27); `make test-save-itemdb` → EXIT=0
  (VERIFY PASS 119/139/139/199, frozen drift 0); `make test-d2s-bundle` →
  EXIT=0 (`Ran 29 tests ... OK`).
- `PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B tests/astra_wave25/test_ci_lane_contract.py`
  → `Ran 16 tests ... OK` (prior contract preserved).
- `PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B tests/astra_wave35/test_ci_media_lanes.py`
  → `Ran 24 tests ... OK`.
- Negative controls (synthetic-only scratch tree, no priv//build//metadata/
  assets; both suites 16+24 OK there first): dropping `test-audio-async`
  from the media step → FAIL (exact lane set); inserting unregistered
  `test-cine-real-sanitize` → FAIL (exact lane set); moving
  `test-d2s-initial` to the Python step → FAIL (placement); referencing
  `test-game-input-path-sanitize` → FAIL (aggregate-only twin). Scratch
  removed afterwards.
- `python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))"`
  → YAML_OK, jobs = test, runtime-matrix, synthetic, media, guard.
- `nice -n 10 python3 tools/check_test_registration.py` → ci invocations
  include all seven new lanes; `RESULT 12 candidate(s), 0 gap(s)`.
- `git diff .github/workflows/ci.yml | grep -cE '^-[^-]'` → 3 (inherited
  deletions byte-identical).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.

## Remaining validation (NOT done here, deliberately)

- No GitHub Actions run triggered or observed — first push is the remaining
  proof for runner-side behaviour: brew formula availability on the macOS
  image, and Apple-clang running the save-itemdb driver's internal asan
  lane (gcc/asan verified here on aarch64 Linux only).
- Linux media legs blocked on a supported `libsdl3-dev` source for the
  ubuntu runner image — proposed, not installed, not guessed.

## READY TO COMMIT

- `.github/workflows/ci.yml` (media job + 4 synthetic lane additions;
  `2a1597cdfb04c345c2d3543c70f554b5c577012deb812b43b9ac074f8f84e181`)
- `tests/astra_wave35/test_ci_media_lanes.py` (new;
  `c6f8709d0f8a5651addf084a69c0020781e35c2d7664a6abe728a424a6d8d48c`)
- `docs/fleet/CI_MEDIA_LANES.md` (new; wiring map + frozen hashes)
- `docs/fleet/status/w35-ci-media-preflight.md`,
  `docs/fleet/outbox/w35-ci-media-preflight.md` (mine, by convention)

Verify commands (repo root):

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B tests/astra_wave25/test_ci_lane_contract.py  # → Ran 16 tests ... OK
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B tests/astra_wave35/test_ci_media_lanes.py    # → Ran 24 tests ... OK
python3 -c "import yaml;yaml.safe_load(open('.github/workflows/ci.yml'))" && echo YAML_OK
nice -n 10 python3 tools/check_test_registration.py | grep RESULT            # → 12 candidate(s), 0 gap(s)
git diff .github/workflows/ci.yml | grep -cE '^-[^-]'                        # → 3
python3 tools/repo_guard.py tree                                             # → clean, 0 violations
```

No git writes, no installations, no nested agents, no Makefile/global
edits, no remote CI claims.
